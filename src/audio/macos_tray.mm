#include "macos_tray.hpp"

#ifdef PLATFORM_MACOS

#import <Cocoa/Cocoa.h>
#import <MediaPlayer/MediaPlayer.h>
#include <chrono>
#include <cmath>
#include <curl/curl.h>
#include <rapidjson/document.h>
#include <thread>

namespace {

size_t CurlVecWriteCallback(void *contents, size_t size, size_t nmemb,
                            void *userp) {
  size_t total = size * nmemb;
  auto *vec = static_cast<std::vector<uint8_t> *>(userp);
  const auto *bytes = static_cast<const uint8_t *>(contents);
  vec->insert(vec->end(), bytes, bytes + total);
  return total;
}

size_t CurlStrWriteCallback(void *contents, size_t size, size_t nmemb,
                            void *userp) {
  size_t total = size * nmemb;
  auto *str = static_cast<std::string *>(userp);
  str->append(static_cast<const char *>(contents), total);
  return total;
}

std::vector<uint8_t> downloadBytes(const std::string &url) {
  std::vector<uint8_t> buffer;
  if (url.empty()) {
    return buffer;
  }
  CURL *curl = curl_easy_init();
  if (!curl) {
    return buffer;
  }
  curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, CurlVecWriteCallback);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &buffer);
  curl_easy_setopt(curl, CURLOPT_USERAGENT, "Mozilla/5.0");
  curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
  curl_easy_setopt(curl, CURLOPT_TIMEOUT, 8L);

  CURLcode res = curl_easy_perform(curl);
  long http_code = 0;
  curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);
  curl_easy_cleanup(curl);

  if (res != CURLE_OK || http_code < 200 || http_code >= 300) {
    buffer.clear();
  }
  return buffer;
}

std::string upgradeCoverUrl(const std::string &raw_url) {
  std::string url_str = raw_url;
  size_t pos150 = url_str.find("150x150");
  if (pos150 != std::string::npos) {
    url_str.replace(pos150, 7, "500x500");
    return url_str;
  }
  size_t pos50 = url_str.find("50x50");
  if (pos50 != std::string::npos) {
    url_str.replace(pos50, 5, "500x500");
    return url_str;
  }
  return url_str;
}

std::string lookupCoverUrlFromSaavn(const std::string &track_name,
                                    const std::string &artist_name) {
  if (track_name.empty() || track_name == "🎵TUISIC 🎵" ||
      track_name == "Home" || track_name == "Recently Played" ||
      track_name == "Favorites" || track_name == "Local Music" ||
      track_name == "Fetching tracks...") {
    return "";
  }

  CURL *curl = curl_easy_init();
  if (!curl) {
    return "";
  }

  std::string query = track_name;
  if (!artist_name.empty() && artist_name != "Welcome back, User!" &&
      artist_name != "Local file") {
    query += " " + artist_name;
  }

  char *escaped =
      curl_easy_escape(curl, query.c_str(), static_cast<int>(query.length()));
  if (!escaped) {
    curl_easy_cleanup(curl);
    return "";
  }

  std::string api_url =
      "https://www.jiosaavn.com/api.php?p=1&q=" + std::string(escaped) +
      "&_format=json&_marker=0&api_version=4&ctx=web6dot0&n=1&__call=search."
      "getResults";
  curl_free(escaped);

  std::string response;
  curl_easy_setopt(curl, CURLOPT_URL, api_url.c_str());
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, CurlStrWriteCallback);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
  curl_easy_setopt(curl, CURLOPT_USERAGENT, "Mozilla/5.0");
  curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
  curl_easy_setopt(curl, CURLOPT_TIMEOUT, 6L);

  CURLcode res = curl_easy_perform(curl);
  curl_easy_cleanup(curl);

  if (res != CURLE_OK || response.empty()) {
    return "";
  }

  rapidjson::Document doc;
  doc.Parse(response.c_str());
  if (doc.HasParseError() || !doc.IsObject()) {
    return "";
  }
  if (doc.HasMember("results") && doc["results"].IsArray() &&
      !doc["results"].Empty()) {
    const auto &first = doc["results"][0];
    if (first.IsObject() && first.HasMember("image") &&
        first["image"].IsString()) {
      return first["image"].GetString();
    }
  }
  return "";
}

NSImage *createFallbackCoverImage(NSSize targetSize) {
  NSInteger width =
      targetSize.width > 0 ? static_cast<NSInteger>(targetSize.width) : 500;
  NSInteger height =
      targetSize.height > 0 ? static_cast<NSInteger>(targetSize.height) : 500;
  NSBitmapImageRep *rep = [[NSBitmapImageRep alloc]
      initWithBitmapDataPlanes:NULL
                    pixelsWide:width
                    pixelsHigh:height
                 bitsPerSample:8
               samplesPerPixel:4
                      hasAlpha:YES
                      isPlanar:NO
                colorSpaceName:NSCalibratedRGBColorSpace
                   bytesPerRow:0
                  bitsPerPixel:0];
  if (!rep) {
    return [[NSImage alloc] initWithSize:NSMakeSize(width, height)];
  }

  [NSGraphicsContext saveGraphicsState];
  NSGraphicsContext *ctx =
      [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
  [NSGraphicsContext setCurrentContext:ctx];

  NSColor *topColor = [NSColor colorWithCalibratedRed:0.10
                                                green:0.14
                                                 blue:0.26
                                                alpha:1.0];
  NSColor *bottomColor = [NSColor colorWithCalibratedRed:0.05
                                                   green:0.06
                                                    blue:0.12
                                                   alpha:1.0];
  NSGradient *gradient = [[NSGradient alloc] initWithStartingColor:topColor
                                                       endingColor:bottomColor];
  [gradient drawInRect:NSMakeRect(0, 0, width, height) angle:270.0];

  [NSGraphicsContext restoreGraphicsState];

  NSImage *image = [[NSImage alloc] initWithSize:NSMakeSize(width, height)];
  [image addRepresentation:rep];
  return image;
}

} // namespace

@interface TuisicTrayTarget : NSObject {
  MacOSTray *_tray;
}
- (instancetype)initWithTray:(MacOSTray *)tray;
- (void)onStatusItemClicked:(id)sender;
@end

@implementation TuisicTrayTarget

- (instancetype)initWithTray:(MacOSTray *)tray {
  self = [super init];
  if (self) {
    _tray = tray;
  }
  return self;
}

- (void)onStatusItemClicked:(id)sender {
  (void)sender;
  if (!_tray) {
    return;
  }
  NSEvent *event = [NSApp currentEvent];
  if (event && (event.type == NSEventTypeRightMouseUp ||
                event.type == NSEventTypeRightMouseDown ||
                (event.modifierFlags & NSEventModifierFlagControl))) {
    _tray->handle_next();
  } else {
    _tray->handle_click();
  }
}

@end

MacOSTray::MacOSTray() = default;

MacOSTray::~MacOSTray() { shutdown(); }

void MacOSTray::initialize(std::function<void()> on_toggle_play_pause,
                           std::function<void()> on_next_track,
                           std::function<void()> on_previous_track,
                           std::function<void(double)> on_seek) {
  if (initialized.load()) {
    return;
  }
  toggle_callback = std::move(on_toggle_play_pause);
  next_callback = std::move(on_next_track);
  previous_callback = std::move(on_previous_track);
  seek_callback = std::move(on_seek);

  @autoreleasepool {
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
    [NSApp finishLaunching];

    NSStatusItem *item = [[NSStatusBar systemStatusBar]
        statusItemWithLength:NSVariableStatusItemLength];
    status_item = (__bridge_retained void *)item;

    TuisicTrayTarget *target =
        [[TuisicTrayTarget alloc] initWithTray:this];
    target_delegate = (__bridge_retained void *)target;

    NSStatusBarButton *button = item.button;
    if (button) {
      button.title = @"🎵 ▶";
      button.toolTip =
          @"tuisic — Left-click: Play/Pause | Right-click: Next Track";
      button.target = target;
      button.action = @selector(onStatusItemClicked:);
      [button sendActionOn:NSEventMaskLeftMouseUp | NSEventMaskRightMouseUp];
    }

    MPRemoteCommandCenter *commandCenter =
        [MPRemoteCommandCenter sharedCommandCenter];

    commandCenter.playCommand.enabled = YES;
    [commandCenter.playCommand
        addTargetWithHandler:^MPRemoteCommandHandlerStatus(
            MPRemoteCommandEvent *_Nonnull event) {
          (void)event;
          this->handle_play();
          return MPRemoteCommandHandlerStatusSuccess;
        }];

    commandCenter.pauseCommand.enabled = YES;
    [commandCenter.pauseCommand
        addTargetWithHandler:^MPRemoteCommandHandlerStatus(
            MPRemoteCommandEvent *_Nonnull event) {
          (void)event;
          this->handle_pause();
          return MPRemoteCommandHandlerStatusSuccess;
        }];

    commandCenter.togglePlayPauseCommand.enabled = YES;
    [commandCenter.togglePlayPauseCommand
        addTargetWithHandler:^MPRemoteCommandHandlerStatus(
            MPRemoteCommandEvent *_Nonnull event) {
          (void)event;
          this->handle_click();
          return MPRemoteCommandHandlerStatusSuccess;
        }];

    commandCenter.nextTrackCommand.enabled = YES;
    [commandCenter.nextTrackCommand
        addTargetWithHandler:^MPRemoteCommandHandlerStatus(
            MPRemoteCommandEvent *_Nonnull event) {
          (void)event;
          this->handle_next();
          return MPRemoteCommandHandlerStatusSuccess;
        }];

    commandCenter.previousTrackCommand.enabled = YES;
    [commandCenter.previousTrackCommand
        addTargetWithHandler:^MPRemoteCommandHandlerStatus(
            MPRemoteCommandEvent *_Nonnull event) {
          (void)event;
          this->handle_previous();
          return MPRemoteCommandHandlerStatusSuccess;
        }];

    commandCenter.changePlaybackPositionCommand.enabled = YES;
    [commandCenter.changePlaybackPositionCommand
        addTargetWithHandler:^MPRemoteCommandHandlerStatus(
            MPRemoteCommandEvent *_Nonnull event) {
          MPChangePlaybackPositionCommandEvent *posEvent =
              (MPChangePlaybackPositionCommandEvent *)event;
          this->handle_seek(posEvent.positionTime);
          return MPRemoteCommandHandlerStatusSuccess;
        }];

    initialized.store(true);
    state_dirty.store(true);
    apply_pending_state();
  }
}

std::vector<uint8_t>
MacOSTray::get_or_wait_for_artwork_bytes(uint64_t track_token) {
  std::unique_lock<std::mutex> lock(state_mutex);
  artwork_cv.wait_for(lock, std::chrono::seconds(5), [&] {
    return !initialized.load() || artwork_token != track_token ||
           artwork_fetch_done;
  });
  if (artwork_token == track_token) {
    return artwork_bytes;
  }
  return {};
}

void MacOSTray::start_artwork_fetch(uint64_t token,
                                    const std::string &track_name,
                                    const std::string &artist_name,
                                    const std::string &cover_url) {
  std::thread([this, token, track_name, artist_name, cover_url]() {
    std::string effective_url = cover_url;
    if (effective_url.empty()) {
      effective_url = lookupCoverUrlFromSaavn(track_name, artist_name);
    }

    std::vector<uint8_t> bytes;
    if (!effective_url.empty()) {
      std::string hi_res_url = upgradeCoverUrl(effective_url);
      bytes = downloadBytes(hi_res_url);
      if (bytes.empty() && hi_res_url != effective_url) {
        bytes = downloadBytes(effective_url);
      }
    }

    bool should_refresh = false;
    {
      std::lock_guard<std::mutex> lock(state_mutex);
      if (initialized.load() && artwork_token == token) {
        artwork_bytes = std::move(bytes);
        artwork_fetch_done = true;
        should_refresh = true;
      }
    }
    artwork_cv.notify_all();
    if (should_refresh) {
      state_dirty.store(true);
    }
  }).detach();
}

void MacOSTray::update_state(bool is_playing, const std::string &track_name,
                             const std::string &artist_name,
                             const std::string &cover_url) {
  bool should_fetch = false;
  uint64_t token_for_fetch = 0;
  std::string track_for_fetch;
  std::string artist_for_fetch;
  std::string url_for_fetch;

  {
    std::lock_guard<std::mutex> lock(state_mutex);
    playing_state = is_playing;
    if (!track_name.empty()) {
      current_track = track_name;
      has_active_track = true;
    }
    if (!artist_name.empty()) {
      current_artist = artist_name;
    }
    if (!cover_url.empty()) {
      current_cover_url = cover_url;
    }

    std::string new_key = current_track + "|" + current_artist + "|" +
                          (cover_url.empty() ? current_cover_url : cover_url);
    if (has_active_track && new_key != current_track_key) {
      current_track_key = new_key;
      if (cover_url.empty()) {
        current_cover_url.clear();
      }
      artwork_token++;
      artwork_fetch_done = false;
      artwork_bytes.clear();

      if (current_mp_artwork) {
        MPMediaItemArtwork *old =
            (__bridge_transfer MPMediaItemArtwork *)current_mp_artwork;
        (void)old;
        current_mp_artwork = nullptr;
      }

      uint64_t captured_token = artwork_token;
      MPMediaItemArtwork *newArtwork = [[MPMediaItemArtwork alloc]
          initWithBoundsSize:NSMakeSize(500, 500)
              requestHandler:^NSImage *_Nonnull(CGSize requestedSize) {
                std::vector<uint8_t> data_vec =
                    this->get_or_wait_for_artwork_bytes(captured_token);
                if (!data_vec.empty()) {
                  NSData *ns_data =
                      [NSData dataWithBytes:data_vec.data()
                                     length:data_vec.size()];
                  NSImage *img = [[NSImage alloc] initWithData:ns_data];
                  if (img && img.size.width > 0 && img.size.height > 0) {
                    if (requestedSize.width > 0 && requestedSize.height > 0) {
                      img.size = requestedSize;
                    }
                    return img;
                  }
                }
                return createFallbackCoverImage(requestedSize);
              }];
      current_mp_artwork = (__bridge_retained void *)newArtwork;

      should_fetch = true;
      token_for_fetch = artwork_token;
      track_for_fetch = current_track;
      artist_for_fetch = current_artist;
      url_for_fetch = current_cover_url;
    }
  }

  state_dirty.store(true);
  if (should_fetch) {
    start_artwork_fetch(token_for_fetch, track_for_fetch, artist_for_fetch,
                        url_for_fetch);
  }
}

void MacOSTray::update_progress(double position_seconds,
                                double duration_seconds) {
  bool should_mark_dirty = false;
  {
    std::lock_guard<std::mutex> lock(state_mutex);
    if (std::abs(duration_seconds - total_duration) > 0.5 ||
        std::abs(position_seconds - current_position) >= 1.0) {
      current_position = position_seconds;
      total_duration = duration_seconds;
      should_mark_dirty = true;
    }
  }
  if (should_mark_dirty) {
    state_dirty.store(true);
  }
}

void MacOSTray::apply_pending_state() {
  if (!initialized.load() || !status_item) {
    return;
  }
  if (!state_dirty.exchange(false)) {
    return;
  }

  bool is_playing = false;
  bool active = false;
  std::string track;
  std::string artist;
  double position = 0.0;
  double duration = 0.0;
  MPMediaItemArtwork *artwork = nil;
  {
    std::lock_guard<std::mutex> lock(state_mutex);
    is_playing = playing_state;
    active = has_active_track;
    track = current_track;
    artist = current_artist;
    position = current_position;
    duration = total_duration;
    if (current_mp_artwork) {
      artwork = (__bridge MPMediaItemArtwork *)current_mp_artwork;
    }
  }

  @autoreleasepool {
    NSStatusItem *item = (__bridge NSStatusItem *)status_item;
    NSStatusBarButton *button = item.button;
    if (button) {
      button.title = is_playing ? @"🎵 ⏸" : @"🎵 ▶";

      std::string tooltip = "tuisic";
      if (!track.empty()) {
        tooltip += " — " + track;
        if (!artist.empty()) {
          tooltip += " (" + artist + ")";
        }
      }
      tooltip += is_playing
                     ? " [Left-click: Pause | Right-click: Next]"
                     : " [Left-click: Play | Right-click: Next]";
      NSString *ns_tooltip =
          [NSString stringWithUTF8String:tooltip.c_str()];
      if (ns_tooltip) {
        button.toolTip = ns_tooltip;
      }
    }

    MPNowPlayingInfoCenter *center = [MPNowPlayingInfoCenter defaultCenter];
    if (active || is_playing) {
      NSMutableDictionary *info = [NSMutableDictionary dictionary];
      NSString *ns_title =
          [NSString stringWithUTF8String:track.empty() ? "tuisic"
                                                       : track.c_str()];
      NSString *ns_artist =
          [NSString stringWithUTF8String:artist.c_str()];
      if (ns_title) {
        info[MPMediaItemPropertyTitle] = ns_title;
      }
      if (ns_artist) {
        info[MPMediaItemPropertyArtist] = ns_artist;
      }
      if (duration > 0.0) {
        info[MPMediaItemPropertyPlaybackDuration] = @(duration);
      }
      info[MPNowPlayingInfoPropertyElapsedPlaybackTime] = @(position);
      info[MPNowPlayingInfoPropertyPlaybackRate] = @(is_playing ? 1.0 : 0.0);
      info[MPNowPlayingInfoPropertyDefaultPlaybackRate] = @(1.0);
      info[MPNowPlayingInfoPropertyMediaType] =
          @(MPNowPlayingInfoMediaTypeAudio);

      if (artwork) {
        info[MPMediaItemPropertyArtwork] = artwork;
      }

      center.nowPlayingInfo = info;
      center.playbackState = is_playing ? MPNowPlayingPlaybackStatePlaying
                                        : MPNowPlayingPlaybackStatePaused;
    } else {
      center.playbackState = MPNowPlayingPlaybackStateStopped;
    }
  }
}

void MacOSTray::poll_events() {
  if (!initialized.load()) {
    return;
  }

  apply_pending_state();

  @autoreleasepool {
    while (true) {
      NSEvent *event = [NSApp nextEventMatchingMask:NSEventMaskAny
                                          untilDate:[NSDate distantPast]
                                             inMode:NSDefaultRunLoopMode
                                            dequeue:YES];
      if (!event) {
        break;
      }
      [NSApp sendEvent:event];
    }
    [NSApp updateWindows];
  }

  apply_pending_state();
}

void MacOSTray::handle_click() {
  if (toggle_callback) {
    toggle_callback();
  }
}

void MacOSTray::handle_play() {
  bool is_playing = false;
  {
    std::lock_guard<std::mutex> lock(state_mutex);
    is_playing = playing_state;
  }
  if (!is_playing && toggle_callback) {
    toggle_callback();
  }
}

void MacOSTray::handle_pause() {
  bool is_playing = false;
  {
    std::lock_guard<std::mutex> lock(state_mutex);
    is_playing = playing_state;
  }
  if (is_playing && toggle_callback) {
    toggle_callback();
  }
}

void MacOSTray::handle_next() {
  if (next_callback) {
    next_callback();
  }
}

void MacOSTray::handle_previous() {
  if (previous_callback) {
    previous_callback();
  }
}

void MacOSTray::handle_seek(double position_seconds) {
  if (seek_callback) {
    seek_callback(position_seconds);
  }
}

void MacOSTray::shutdown() {
  if (!initialized.exchange(false)) {
    return;
  }
  artwork_cv.notify_all();

  @autoreleasepool {
    MPNowPlayingInfoCenter *center = [MPNowPlayingInfoCenter defaultCenter];
    center.nowPlayingInfo = nil;
    center.playbackState = MPNowPlayingPlaybackStateStopped;

    MPRemoteCommandCenter *commandCenter =
        [MPRemoteCommandCenter sharedCommandCenter];
    [commandCenter.playCommand removeTarget:nil];
    [commandCenter.pauseCommand removeTarget:nil];
    [commandCenter.togglePlayPauseCommand removeTarget:nil];
    [commandCenter.nextTrackCommand removeTarget:nil];
    [commandCenter.previousTrackCommand removeTarget:nil];
    [commandCenter.changePlaybackPositionCommand removeTarget:nil];

    if (status_item) {
      NSStatusItem *item = (__bridge_transfer NSStatusItem *)status_item;
      [[NSStatusBar systemStatusBar] removeStatusItem:item];
      status_item = nullptr;
    }
    if (target_delegate) {
      TuisicTrayTarget *target =
          (__bridge_transfer TuisicTrayTarget *)target_delegate;
      (void)target;
      target_delegate = nullptr;
    }
    {
      std::lock_guard<std::mutex> lock(state_mutex);
      if (current_mp_artwork) {
        MPMediaItemArtwork *art =
            (__bridge_transfer MPMediaItemArtwork *)current_mp_artwork;
        (void)art;
        current_mp_artwork = nullptr;
      }
    }
  }
}

#endif // PLATFORM_MACOS
