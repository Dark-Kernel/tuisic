#include "ftxui/dom/elements.hpp"
#include "../services/justmusic/justmusic.cpp"
#include "../services/lastfm/lastfm.cpp"
#include "../storage/localStorage.cpp"
#include "../storage/local_music.cpp"
#include "../audio/player.cpp"
#include "../storage/playlist_handler.cpp"
#include "../services/saavn/saavn.cpp"
#include "../services/soundcloud/soundcloud.cpp"
#include <array>
#include <cstdio>
#include <chrono>
#include <cstdlib>
#include <curl/curl.h>
#include <curl/urlapi.h>
#include <exception>
#include <fmt/core.h>
#include <fmt/format.h>
#include <ftxui/component/component.hpp> // for Renderer, Input, Menu, etc.
#include <ftxui/component/component_base.hpp>
#include <ftxui/component/component_options.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/loop.hpp>
#include <ftxui/component/screen_interactive.hpp> // for ScreenInteractive
#include <ftxui/screen/color.hpp>
#include <iostream>
#include <map>
#include <sched.h>

#ifdef WITH_MPRIS
#include <sdbus-c++/IConnection.h>
#include <sdbus-c++/Message.h>
#include <sdbus-c++/Types.h>
#include <sdbus-c++/VTableItems.h>
#include <sdbus-c++/sdbus-c++.h>
#endif

#include <string>
#include <fcntl.h>
#include <unistd.h>
#include <vector>

#include "../common/notification.hpp"
#include "../ai/json_output.hpp"
#include "../ai/command_handler.hpp"
#include "../ai/mcp_server.hpp"
#ifdef PLATFORM_MACOS
#include "../audio/macos_tray.hpp"
std::unique_ptr<MacOSTray> macos_tray;
#endif

// Data in string to render in UI
std::vector<std::string> track_strings;
std::vector<std::string> home_track_strings;
std::vector<std::string> recently_played_strings;
std::vector<std::string> trending_track_strings;

// Actual track data
std::vector<Track> track_data;
std::vector<Track> home_track_data;
std::vector<Track> track_data_saavn;
std::vector<Track> track_data_lastfm;
std::vector<Track> track_data_soundcloud;
std::vector<Track> track_data_forestfm;
std::vector<Track> track_data_local;
std::vector<Track> next_tracks;
std::vector<Track> recently_played;
std::vector<Track> trending_tracks;

std::string current_track = "🎵TUISIC 🎵";
std::string current_artist = "Welcome back, User!";
std::string current_cover = "";

static std::atomic<bool> daemon_mode_active{false};

// Playlist track index
int current_track_index = 0;

int selected_trending = 0;

// Sources
Lastfm lastfm;
SoundCloud soundcloud;
Saavn saavn;
Justmusic justmusic;

// Player instance
auto player = std::make_shared<MusicPlayer>();

// Playlist source
enum class PlaylistSource { None, Search, Local, ForestFM, ClassicFM };
PlaylistSource current_source = PlaylistSource::None;

// Screen
auto screen = ftxui::ScreenInteractive::Fullscreen();

// Menu selection
int selected = 0;
int selectedd = 0;

std::string get_current_cover() {
  if (!current_cover.empty()) {
    return current_cover;
  }
  if (!next_tracks.empty() && current_track_index >= 0 &&
      current_track_index < static_cast<int>(next_tracks.size())) {
    return next_tracks[current_track_index].coverImage;
  }
  if (!track_data.empty() && selected >= 0 &&
      selected < static_cast<int>(track_data.size())) {
    return track_data[selected].coverImage;
  }
  if (!trending_tracks.empty() && selected_trending >= 0 &&
      selected_trending < static_cast<int>(trending_tracks.size())) {
    return trending_tracks[selected_trending].coverImage;
  }
  return "";
}

// For song duration and position formatting
std::string format_time(double seconds) {
  int minutes = static_cast<int>(seconds) / 60;
  int secs = static_cast<int>(seconds) % 60;
  return fmt::format("{:02d}:{:02d}", minutes, secs);
}

// ASCII Art Collection for different music genres/moods
std::map<std::string, std::vector<std::string>> ascii_art = {
    {"Equalizer",
     {
         R"(         ██            )",
         R"(         ██            )",
         R"(      ▁▁ ██ ▂▂ ▆▆      )",
         R"(      ██ ██ ██ ██      )",
         R"(      ██ ██ ██ ██      )",
         R"(   ██ ██ ██ ██ ██ ██   )",
         R"(██ ██ ██ ██ ██ ██ ██   )",
         R"(██ ██ ██ ██ ██ ██ ██ ██)",
     }},
    {"default",
     {
         R"(   /\___/\    )",
         R"(  ( o   o )   )",
         R"(  (  =^=  )   )",
         R"(  (        )  )",
         R"(  (         ) )",
         R"(  (          ))",
         R"(   ( ______ )  )",
     }}};

// Select ASCII art based on genre
std::vector<std::string> get_track_ascii_art(const Track &track) {
  // Yet to be implement
  std::string genre = "Equalizer";
  return ascii_art[genre];
}

auto searchQuery(const std::string &query) {
  current_source = PlaylistSource::Search;
  track_data_saavn = saavn.fetch_tracks(query);
  track_data = track_data_saavn;
  track_data_lastfm = lastfm.fetch_tracks(query);
  track_data_soundcloud = soundcloud.fetch_tracks(query);
  for (const auto &track : track_data_soundcloud) {
    track_data.push_back(track);
  }
  for (const auto &track : track_data_lastfm) {
    track_data.push_back(track);
  }

  home_track_data = track_data;
  track_strings.clear();

  // Convert tracks to display strings for menu UI
  for (const auto &track : track_data) {
    track_strings.push_back(track.to_string());
  }
  home_track_strings = track_strings;
  return track_strings;
}

void load_local_music(const std::string &music_root) {
  track_data_local = discover_local_tracks(music_root);
  track_data = track_data_local;
  track_data_forestfm.clear();
  next_tracks.clear();
  track_strings.clear();
  for (const auto &track : track_data) {
    track_strings.push_back(track.to_string());
  }
  selected = 0;
  current_track_index = 0;
  current_source = PlaylistSource::Local;
  current_track = track_data.empty() ? "No local music found" : "Local Music";
  current_artist = track_data.empty()
                       ? "Add audio files to ~/Music/mp4s or ~/Music/mp3s"
                       : std::to_string(track_data.size()) + " local tracks";
}

auto fetch_recent() {
  // Clear previous data
  recently_played_strings.clear();
  track_data.clear();

  // Limit recently played to last 10 unique tracks
  std::vector<Track> unique_recently_played;
  for (const auto &track : recently_played) {
    // Check if this exact track is not already in unique list
    auto it = std::find_if(unique_recently_played.begin(),
                           unique_recently_played.end(),
                           [&track](const Track &existing) {
                             return existing.to_string() == track.to_string();
                           });

    if (it == unique_recently_played.end()) {
      unique_recently_played.push_back(track);
    }
  }

  // Keep only the last 10 tracks
  if (unique_recently_played.size() > 10) {
    unique_recently_played = std::vector<Track>(
        unique_recently_played.end() - 10, unique_recently_played.end());
  }

  // Populate track_data and recently_played_strings
  track_data = unique_recently_played;
  for (const auto &recent : track_data) {
    recently_played_strings.push_back(recent.to_string());
  }

  return recently_played_strings;
}

void switch_playlist_source(const std::vector<Track> &new_tracks) {
  // Stop current playback
  player->stop();

  // Update track data and strings
  track_data = new_tracks;
  track_strings.clear();
  for (const auto &track : track_data) {
    track_strings.push_back(track.to_string());
  }

  // Reset selection and current track
  selected = 0;
  if (!track_data.empty()) {
    current_track = track_data[0].name;
    current_artist = track_data[0].artist;
  }

  // Update UI
  screen.PostEvent(ftxui::Event::Custom);
}

#ifdef WITH_CAVA
// Visualizer data storage
std::vector<double> visualizer_bars;
std::vector<double> smoothed_bars(16, 0.0);  // For smooth animations
std::mutex visualizer_mutex;
std::atomic_bool visualizer_animation_running{false};

// Fixed number of bars like CAVA
static constexpr int NUM_BARS = 16;

// Visualizer component creator
ftxui::Element create_visualizer_bars() {
  using namespace ftxui;

  std::lock_guard<std::mutex> lock(visualizer_mutex);

  // Create fixed number of bars
  std::vector<Element> bars;
  const int MAX_HEIGHT = 8;  // Keep the visualizer compact in the sidebar
  const int BASE_HEIGHT = 1;  // Minimum bar height (base indicator)
  static constexpr std::array<char const *, 8> LEVELS = {
      "▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"};

  // Always create exactly NUM_BARS bars
  for (int bar_index = 0; bar_index < NUM_BARS; bar_index++) {
    double target_height = BASE_HEIGHT;

    // Get height from visualizer data if available
    if (visualizer_bars.size() >= NUM_BARS * 2) {
      // CAVA stores all left-channel bands first, then all right-channel
      // bands; the channels are not interleaved.
      const double value =
          (visualizer_bars[bar_index] +
           visualizer_bars[NUM_BARS + bar_index]) /
          2.0;

      // Reduced sensitivity like CAVA's down arrow (lower multiplier)
      target_height = std::clamp(value * MAX_HEIGHT * 1.2, static_cast<double>(BASE_HEIGHT), static_cast<double>(MAX_HEIGHT));
    }

    // Filter on the UI frame rather than on audio-buffer arrival. This keeps
    // the animation stable when PulseAudio's callback cadence fluctuates.
    if (target_height > smoothed_bars[bar_index]) {
      smoothed_bars[bar_index] =
          smoothed_bars[bar_index] * 0.82 + target_height * 0.18;
    } else {
      smoothed_bars[bar_index] =
          smoothed_bars[bar_index] * 0.94 + target_height * 0.06;
    }

    const double filtered_height =
        std::clamp(smoothed_bars[bar_index], static_cast<double>(BASE_HEIGHT),
                   static_cast<double>(MAX_HEIGHT));
    const int height = static_cast<int>(filtered_height);
    const int partial_level = std::clamp(
        static_cast<int>((filtered_height - height) * LEVELS.size()), 0,
        static_cast<int>(LEVELS.size()) - 1);

    // Create colored bar based on height
    Color bar_color;
    Color base_color = Color::GrayDark;  // Dim base color

    if (height <= MAX_HEIGHT / 3) {
      bar_color = Color::Green;
    } else if (height <= (MAX_HEIGHT * 2) / 3) {
      bar_color = Color::Yellow;
    } else {
      bar_color = Color::Red;
    }

    // Keep the fractional top segment so small changes are visible between
    // terminal rows instead of making the bars appear stuck or jumpy.
    std::vector<Element> bar_segments;
    for (int h = 0; h < MAX_HEIGHT; h++) {
      if (h < BASE_HEIGHT) {
        bar_segments.push_back(text("▁") | color(base_color));
      } else if (h < height - 1 ||
                 (h == height - 1 &&
                  (partial_level == LEVELS.size() - 1 || height == MAX_HEIGHT))) {
        bar_segments.push_back(text("█") | color(bar_color));
      } else if (h == height - 1 && height > BASE_HEIGHT) {
        bar_segments.push_back(text(LEVELS[partial_level]) |
                                 color(bar_color));
      } else {
        bar_segments.push_back(text(" "));
      }
    }

    // Reverse so bars grow upward
    std::reverse(bar_segments.begin(), bar_segments.end());
    // Use a real separator cell. Trailing spaces in text elements may be
    // collapsed by terminal rendering and make neighboring bars touch.
    bars.push_back(hbox({
        vbox(std::move(bar_segments)) | size(WIDTH, EQUAL, 1),
        text(" "),
    }));
  }

  return hbox(std::move(bars)) | center;
}
#endif

#ifdef WITH_MPRIS
#include "../audio/mpris_handler.cpp"
std::unique_ptr<MPRISHandler> mpris_handler;
bool is_mpris_active = false;

std::unique_ptr<TUIMPRISIntegration> tui_mpris;
#endif

#ifdef WITH_DISCORD
#include "../audio/discord_handler.cpp"
std::unique_ptr<TUIDiscordIntegration> tui_discord;
bool is_discord_active = false;

// In TUI mode initialization:
void setupMPRISForDaemon(std::shared_ptr<MusicPlayer> player,
                         std::vector<Track> next_tracks,
                         int current_track_index) {
  mpris_handler = std::make_unique<MPRISHandler>(player);
  mpris_handler->initialize();
  //system("notify-send 'MPRIS integration initialized'");
  notifications::send("MPRIS integration initialized");


  mpris_handler->setTrackCallbacks(
      [&]() -> std::string {
        return next_tracks.empty() ? "" : next_tracks[current_track_index].id;
      },
      [&]() -> std::string {
        return next_tracks.empty() ? "" : next_tracks[current_track_index].name;
      },
      [&]() -> std::string {
        return next_tracks.empty() ? ""
                                  : next_tracks[current_track_index].artist;
      },
      [&]() {
        // Update TUI state when next track is triggered via MPRIS
        if (current_track_index < track_data.size() - 1) {
          // current_track_index++;
          // current_track_index = (current_track_index + 1) %
          // track_data.size();

          current_track_index = (current_track_index + 1) % next_tracks.size();
          // screen.PostEvent(ftxui::Event::Custom);
        }
        // correct logic to next track:
        //
        //                                             current_track_name =
        //                                             next_tracks[current_track_indexx-1].name;
        //                                             current_track_artist =
        //                                             next_tracks[current_track_indexx-1].artist;

        current_track = next_tracks[current_track_index-1].name;
        current_artist = next_tracks[current_track_index-1].artist;
        // screen.PostEvent(ftxui::Event::Custom);
        //       current_track_index = (current_track_index + 1) %
        //       track_data.size();
        // player->play(track_data[current_track_index].url);

        // Trigger UI refresh if needed
      },
      [&]() {
        // Update TUI state when previous track is triggered via MPRIS
        if (current_track_index > 0) {
          // current_track_index--;
          // current_track_index = (current_track_index - 1) %
          // track_data.size();
          current_track_index = (current_track_index - 1) % next_tracks.size();
          // screen.PostEvent(ftxui::Event::Custom);
        }
      }
      );

  mpris_handler->startEventLoop();
}
#endif

#ifdef WITH_MPRIS
sdbus::IObject *g_concatenator{};
#endif

int main(int argc, char *argv[]) {

  if (argc >= 2) {
    std::string arg1 = argv[1];
    if (arg1 == "--help" || arg1 == "-h") {
      Config cfg;
      std::cout
          << "tuisic v1.0.0 — TUI Online & Local Music Streaming Player\n\n"
          << "Usage:\n"
          << "  tuisic                        Launch interactive TUI player\n"
          << "  tuisic --daemon, -d [query]   Start in background daemon mode (plays query or recent/trending)\n"
          << "  tuisic --daemon --local       Start background daemon playing local music library\n"
          << "  tuisic --stop-daemon          Stop any running background tuisic daemon\n"
          << "  tuisic --cmd \"<cmd>\"          Execute a CLI/AI command (e.g. \"play jazz\", \"status\")\n"
          << "  tuisic --mcp-server           Run Model Context Protocol (MCP) server over stdio\n"
          << "  tuisic --help, -h             Show this help message\n"
          << "  tuisic --version, -v          Show version information\n\n"
          << "Keyboard Shortcuts (TUI):\n"
          << "  Space                   Play / Pause\n"
          << "  > / <                   Next / Previous track\n"
          << "  . / ,                   Seek forward / backward (5s)\n"
          << "  + / -                   Volume up / down\n"
          << "  m                       Mute / Unmute\n"
          << "  d                       Download selected track\n"
          << "  a                       Add selected track to Favorites\n"
          << "  L                       Toggle synced lyrics\n"
          << "  Alt+l                   Copy current track URL to clipboard\n"
          << "  w                       Detach playback into background daemon mode\n"
          << "  q                       Quit\n\n"
#ifdef PLATFORM_MACOS
          << "macOS Integration:\n"
          << "  Menu Bar Left-Click     Play / Pause\n"
          << "  Menu Bar Right-Click    Next track\n"
          << "  Control Center          Now Playing widget & media keys support\n\n"
#endif
          << "Paths:\n"
          << "  Config file:            " << paths::get_config_dir() << "/config.json\n"
          << "  Data directory:         " << paths::get_data_dir() << "\n"
          << "  Music directory:        " << cfg.get_local_music_path() << "\n";
      return 0;
    }

    if (arg1 == "--version" || arg1 == "-v") {
      std::cout << "tuisic 1.0.0" << std::endl;
      return 0;
    }

    if (arg1 == "--stop-daemon") {
      system("pkill -f 'tuisic --daemon' >/dev/null 2>&1");
      std::cout << "Stopped tuisic daemon." << std::endl;
      return 0;
    }
  }

  // AI/CLI Command Mode: tuisic --cmd "play jazz"
  if (argc >= 3 && std::string(argv[1]) == "--cmd") {
    auto cmd_handler = std::make_shared<ai::CommandHandler>(player, soundcloud, saavn);
    std::string command = argv[2];
    std::string result = cmd_handler->execute(command);
    std::cout << result << std::endl;
    return 0;
  }

  // MCP Server Mode: tuisic --mcp-server
  if (argc >= 2 && std::string(argv[1]) == "--mcp-server") {
    auto cmd_handler = std::make_shared<ai::CommandHandler>(player, soundcloud, saavn);
    ai::MCPServer mcp_server(cmd_handler);
    mcp_server.run();
    return 0;
  }

#ifdef WITH_MPRIS
      tui_mpris = std::make_unique<TUIMPRISIntegration>(track_data, next_tracks, current_track_index);
      // tui_mpris->setup(player);
#endif

#ifdef WITH_DISCORD
      tui_discord = std::make_unique<TUIDiscordIntegration>(track_data, next_tracks, current_track_index, player);
      // Discord will be initialized when user starts playing
#endif

  // Direct CLI Daemon Mode:
  //   tuisic --daemon               (or -d: plays first track in trending/recent/local list)
  //   tuisic --daemon "query"       (or -d "query": searches and plays first result in background)
  //   tuisic --daemon --local       (or -d --local: plays local music in background)
  if (argc >= 2 && argc < 6 &&
      (std::string(argv[1]) == "--daemon" || std::string(argv[1]) == "-d")) {
    curl_global_init(CURL_GLOBAL_ALL);
    auto config = std::make_shared<Config>();
    notifications::init(config.get());

    std::string query_arg = "";
    for (int i = 2; i < argc; ++i) {
      if (!query_arg.empty()) {
        query_arg += " ";
      }
      query_arg += argv[i];
    }

    Track chosen_track;

    if (query_arg == "--local" || query_arg == "-l" || query_arg == "local") {
      auto local_tracks = discover_local_tracks(config->get_local_music_path());
      if (local_tracks.empty()) {
        std::cerr << "No local music found in "
                  << config->get_local_music_path() << std::endl;
        return 1;
      }
      chosen_track = local_tracks[0];
      chosen_track.id = "--local";
    } else if (!query_arg.empty()) {
      auto results = saavn.fetch_tracks(query_arg);
      if (results.empty()) {
        results = soundcloud.fetch_tracks(query_arg);
      }
      if (results.empty()) {
        std::cerr << "No tracks found for query: " << query_arg << std::endl;
        return 1;
      }
      chosen_track = results[0];
    } else {
      // Pick the first track in the list (trending -> recently played -> favorites -> local)
      auto trending = saavn.fetch_trending();
      if (!trending.empty()) {
        chosen_track = trending[0];
      } else {
        loadData(recently_played, favorite_tracks);
        if (!recently_played.empty()) {
          chosen_track = recently_played.front();
        } else if (!favorite_tracks.empty()) {
          chosen_track = favorite_tracks.front();
        } else {
          auto local_tracks =
              discover_local_tracks(config->get_local_music_path());
          if (!local_tracks.empty()) {
            chosen_track = local_tracks[0];
            chosen_track.id = "--local";
          }
        }
      }
      if (chosen_track.url.empty()) {
        std::cerr << "No tracks available to start daemon. Try: tuisic --daemon \"<song name>\""
                  << std::endl;
        return 1;
      }
    }

    std::cout << "🎵 Starting tuisic daemon: " << chosen_track.name << " — "
              << chosen_track.artist << " (volume: " << config->get_volume()
              << "%)\n"
              << "   Stop anytime with: tuisic --stop-daemon" << std::endl;
    notifications::send("Daemon playing: " + chosen_track.name + " - " +
                        chosen_track.artist);

    // Stop any previous background daemon worker before spawning a new one
    system("pkill -f 'tuisic --daemon-worker' >/dev/null 2>&1");

    pid_t pid = fork();
    if (pid < 0) {
      std::cerr << "Failed to fork daemon process." << std::endl;
      return 1;
    }
    if (pid == 0) {
      setsid();
      int devnull = open("/dev/null", O_RDWR);
      if (devnull >= 0) {
        dup2(devnull, STDIN_FILENO);
        dup2(devnull, STDOUT_FILENO);
        dup2(devnull, STDERR_FILENO);
        if (devnull > STDERR_FILENO) {
          close(devnull);
        }
      }
      char *daemon_args[] = {
          argv[0],
          const_cast<char *>("--daemon-worker"),
          const_cast<char *>(chosen_track.id.c_str()),
          const_cast<char *>(chosen_track.name.c_str()),
          const_cast<char *>(chosen_track.artist.c_str()),
          const_cast<char *>(chosen_track.url.c_str()),
          const_cast<char *>(chosen_track.coverImage.c_str()),
          nullptr};
      execvp(argv[0], daemon_args);
      _exit(1);
    }
    return 0;
  }

  if (argc >= 6 &&
      (std::string(argv[1]) == "--daemon-worker" ||
       std::string(argv[1]) == "--daemon")) {
    curl_global_init(CURL_GLOBAL_ALL);
    auto config = std::make_shared<Config>();
    notifications::init(config.get());
    auto player = std::make_shared<MusicPlayer>();
    player->set_volume(config->get_volume());
    std::string current_track_id = argv[2];
    std::string current_track_name = argv[3];
    std::string current_track_artist = argv[4];
    std::string current_track_url = argv[5];
    std::string current_track_cover = (argc >= 7) ? argv[6] : "";

    std::vector<Track> next_tracks;
    if (current_track_id == "--local") {
      next_tracks = discover_local_tracks(config->get_local_music_path());
    } else if (!current_track_id.empty()) {
      try {
        next_tracks = saavn.fetch_next_tracks(current_track_id.c_str());
      } catch (...) {
      }
    }
    if (next_tracks.empty() && current_track_id != "--local") {
      try {
        next_tracks = saavn.fetch_trending();
      } catch (...) {
      }
    }
    std::vector<std::string> next_track_urls;
    if (current_track_id != "--local") {
      next_track_urls.push_back(current_track_url);
    }
    for (const auto &track : next_tracks) {
      if (track.url != current_track_url) {
        next_track_urls.push_back(track.url);
      }
    }
    player->create_playlist(next_track_urls);
    Track current_track_obj{current_track_name, current_track_artist,
                            current_track_url,  current_track_id,
                            current_track_id == "--local" ? "local" : "saavn",
                            current_track_cover, ""};
    if (current_track_id != "--local") {
      next_tracks.erase(
          std::remove_if(next_tracks.begin(), next_tracks.end(),
                         [&](const Track &t) {
                           return t.url == current_track_url;
                         }),
          next_tracks.end());
      next_tracks.insert(next_tracks.begin(), current_track_obj);
    }
    player->play(current_track_obj);
    int current_track_indexx = 0;
    // system(("notify-send 'Tuisic' 'Playing'" +
    //         std::to_string(current_track_indexx))
    //            .c_str());

    double current_position = 0.0;
    double total_duration = 0.0;
    int progress_percentage = 0;

    double seek_position = (progress_percentage / 100.0) * total_duration;
    seek_position = std::min(seek_position, total_duration);

    player->set_time_callback([&](double pos, double dur) {
      current_position = pos;
      total_duration = dur;
      // system("notify-send 'Tuisic' 'Changing position'");
      // Prevent division by zero and ensure valid percentage
      if (total_duration > 0) {
        progress_percentage = static_cast<int>((pos / dur) * 100.0);
        screen.PostEvent(ftxui::Event::Custom);
      }
    });

#ifdef WITH_MPRIS
    sdbus::ServiceName serviceName{"org.mpris.MediaPlayer2.tuisic"};
    auto connection = sdbus::createSessionBusConnection(serviceName);
    // connection->requestName(serviceName);
    sdbus::ObjectPath objectPath{"/org/mpris/MediaPlayer2"};
    //setupMPRISForDaemon(player, next_tracks, current_track_indexx);


     auto object = sdbus::createObject(*connection, std::move(objectPath));
     g_concatenator = object.get();

     sdbus::InterfaceName interfaceName{"org.mpris.MediaPlayer2"};
     sdbus::InterfaceName interfaceName2{"org.mpris.MediaPlayer2.Player"};
     auto getPlaybackStatus = [&]() -> std::string {
       if (player->is_playing_state()) {
         return "Playing";
       } else if (player->is_paused_state()) {
         return "Paused";
       } else {
         return "Stopped";
       }
     };

     auto getMetadata = [&]() -> std::map<std::string, sdbus::Variant> {
       std::map<std::string, sdbus::Variant> metadata;
       metadata["mpris:trackid"] = sdbus::Variant(current_track_id);
       metadata["xesam:title"] = sdbus::Variant(current_track_name);
       metadata["position"] = sdbus::Variant(int64_t(current_position * 1000000));
       metadata["xesam:artist"] =
           sdbus::Variant(std::vector<std::string>{current_track_artist});
       metadata["mpris:length"] =
           sdbus::Variant(int64_t(total_duration * 1000000)); // 3 minutes in microseconds
       return metadata;
     };

     auto updatePlaybackStatus = [&]() {
       std::map<std::string, sdbus::Variant> properties;
       std::vector<sdbus::PropertyName> propNames;

       properties["PlaybackStatus"] = sdbus::Variant(getPlaybackStatus());
       properties["Position"] = sdbus::Variant(int64_t(current_position * 1000000));
       g_concatenator->emitPropertiesChangedSignal(interfaceName2);
       // g_concatenator->emitSignal(sdbus::SignalName{"PropertiesChanged"}).onInterface(interfaceName2).withArguments(sdbus::Signature{"sa{sv}as"}, properties, std::vector<std::string>{});
       // emitPropertiesChanged("org.mpris.MediaPlayer2.Player", properties);
     };

     auto updateMetadata = [&]() {
         //system(("notify-send 'Tuisic' 'Updating metadata'"));
         notifications::send("updating songs");
       std::map<std::string, sdbus::Variant> properties;
       properties["Metadata"] = sdbus::Variant(getMetadata());
       g_concatenator->emitPropertiesChangedSignal(interfaceName2);
       // emitPropertiesChanged("org.mpris.MediaPlayer2.Player", properties);
     };

     g_concatenator
         ->addVTable(sdbus::MethodVTableItem{sdbus::MethodName{"Stop"},
                                             sdbus::Signature{""},
                                             {},
                                             sdbus::Signature{""},
                                             {},
                                             [&](sdbus::MethodCall call) {
                                               player->stop();
                                               updatePlaybackStatus();
                                               auto reply = call.createReply();
                                               reply.send();
                                               exit(0);
                                             },
                                             {}},
                     sdbus::MethodVTableItem{sdbus::MethodName{"PlayPause"},
                                             sdbus::Signature{""},
                                             {},
                                             sdbus::Signature{""},
                                             {},
                                             [&](sdbus::MethodCall call) {
                                               player->togglePlayPause();
                                               updatePlaybackStatus();
                                               auto reply = call.createReply();
                                               reply.send();
                                             },
                                             {}},
                     sdbus::MethodVTableItem{sdbus::MethodName{"Next"},
                                             sdbus::Signature{""},
                                             {},
                                             sdbus::Signature{""},
                                             {},
                                             [&](sdbus::MethodCall call) {
                                               player->next_track();
                                                 current_track_indexx = (current_track_indexx + 1) % next_tracks.size();
                                                 current_track_name = next_tracks[current_track_indexx-1].name;
                                                 current_track_artist = next_tracks[current_track_indexx-1].artist;
                                               updateMetadata();
                                               updatePlaybackStatus();
                                               auto reply = call.createReply();
                                               reply.send();
                                             },
                                             {}},
                     sdbus::MethodVTableItem{sdbus::MethodName{"Pause"},
                                             sdbus::Signature{""},
                                             {},
                                             sdbus::Signature{""},
                                             {},
                                             [&](sdbus::MethodCall call) {
                                               player->pause();
                                               updatePlaybackStatus();
                                               auto reply = call.createReply();
                                               reply.send();
                                             },
                                             {}},
                     sdbus::MethodVTableItem{sdbus::MethodName{"Play"},
                                             sdbus::Signature{""},
                                             {},
                                             sdbus::Signature{""},
                                             {},
                                             [&](sdbus::MethodCall call) {
                                               player->resume();
                                               updatePlaybackStatus();
                                               auto reply = call.createReply();
                                               reply.send();
                                             },
                                             {}})
         .forInterface(interfaceName2);

     // Properties for MediaPlayer2 interface
     g_concatenator
         ->addVTable(sdbus::registerProperty("Identity").withGetter([]() {
           return "tuisic";
         }),
                     sdbus::registerProperty("CanQuit").withGetter(
                         []() { return true; }),
                     sdbus::registerProperty("CanRaise").withGetter([]() {
                       return false;
                     }),
                     sdbus::registerProperty("DesktopEntry").withGetter([]() {
                       return "tuisic";
                     }))
         .forInterface(interfaceName);

     // Properties for Player interface
     g_concatenator
         ->addVTable(
             sdbus::registerProperty("PlaybackStatus")
                 .withGetter(
                     [getPlaybackStatus]() { return getPlaybackStatus(); }),
             sdbus::registerProperty("CanGoNext").withGetter([]() {
               return true;
             }),
             sdbus::registerProperty("CanGoPrevious").withGetter([]() {
               return true; // TODO
             }),
             sdbus::registerProperty("CanPause").withGetter([]() {
               return true;
             }),
             sdbus::registerProperty("CanPlay").withGetter(
                 []() { return true; }),
             sdbus::registerProperty("CanSeek").withGetter(
                 []() { return true; }),
             sdbus::registerProperty("Position").withGetter([&]() {
               return int64_t(current_position * 1000000);
             }),
             sdbus::registerProperty("Volume").withGetter([]() { return 1.0; }),
             sdbus::registerProperty("Metadata").withGetter([&]() {
               return getMetadata();
             }),
             sdbus::SignalVTableItem{sdbus::SignalName{"PropertiesChanged"},
                                     sdbus::Signature{"sa{sv}as"},
                                     {}})
         .forInterface(interfaceName2);

    player->set_end_of_track_callback([&] {
      current_track_indexx = (current_track_indexx + 1) % next_tracks.size();
      current_track_name = next_tracks[current_track_indexx-1].name;
      current_track_artist = next_tracks[current_track_indexx-1].artist;
    });

    // Run the I/O event loop on the bus connection.
    std::thread([&connection] { connection->enterEventLoop(); }).detach();
    updateMetadata();
    updatePlaybackStatus();

    #endif
    #ifdef PLATFORM_MACOS
    if (current_track_cover.empty() && !next_tracks.empty()) {
      current_track_cover = next_tracks[0].coverImage;
    }
    MacOSTray daemon_tray;
    daemon_tray.initialize(
        [&] {
          player->togglePlayPause();
          daemon_tray.update_state(player->is_playing_state(),
                                   current_track_name, current_track_artist,
                                   current_track_cover);
        },
        [&] {
          if (!next_tracks.empty()) {
            current_track_indexx =
                (current_track_indexx + 1) % next_tracks.size();
            current_track_name = next_tracks[current_track_indexx].name;
            current_track_artist = next_tracks[current_track_indexx].artist;
            current_track_cover = next_tracks[current_track_indexx].coverImage;
            player->next_track(next_tracks, current_track_indexx);
            daemon_tray.update_state(player->is_playing_state(),
                                     current_track_name, current_track_artist,
                                     current_track_cover);
          }
        },
        [&] {
          if (!next_tracks.empty()) {
            current_track_indexx =
                (current_track_indexx - 1 + next_tracks.size()) %
                next_tracks.size();
            current_track_name = next_tracks[current_track_indexx].name;
            current_track_artist = next_tracks[current_track_indexx].artist;
            current_track_cover = next_tracks[current_track_indexx].coverImage;
            player->next_track(next_tracks, current_track_indexx);
            daemon_tray.update_state(player->is_playing_state(),
                                     current_track_name, current_track_artist,
                                     current_track_cover);
          }
        },
        [&](double seek_pos) {
          player->seek(seek_pos);
          daemon_tray.update_progress(seek_pos, total_duration);
        });
    player->set_state_callback([&] {
      daemon_tray.update_state(player->is_playing_state(), current_track_name,
                               current_track_artist, current_track_cover);
    });
    player->set_time_callback([&](double pos, double dur) {
      current_position = pos;
      total_duration = dur;
      daemon_tray.update_progress(pos, dur);
    });
    player->set_end_of_track_callback([&] {
      if (!next_tracks.empty()) {
        current_track_indexx = (current_track_indexx + 1) % next_tracks.size();
        current_track_name = next_tracks[current_track_indexx].name;
        current_track_artist = next_tracks[current_track_indexx].artist;
        current_track_cover = next_tracks[current_track_indexx].coverImage;
        player->next_track(next_tracks, current_track_indexx);
        daemon_tray.update_state(player->is_playing_state(), current_track_name,
                                 current_track_artist, current_track_cover);
      }
    });
    daemon_tray.update_state(true, current_track_name, current_track_artist,
                             current_track_cover);
    while (true) {
      daemon_tray.poll_events();
      std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
    #else
    // keep alive
    std::this_thread::sleep_for(std::chrono::hours(24 * 365));
    #endif
    return 0;
  }
  curl_global_init(CURL_GLOBAL_ALL);
  auto config = std::make_shared<Config>();

  // Initialize notification system with config
  notifications::init(config.get());

#ifdef WITH_CAVA
  // Set up audio callback for visualizer
  player->set_audio_callback([&](const std::vector<double>& audio_data) {
    static int ui_callback_count = 0;
    ui_callback_count++;

    if (ui_callback_count == 1) {
      std::cout << "[Main] UI callback working! Received " << audio_data.size() << " bars" << std::endl;
    }

    std::lock_guard<std::mutex> lock(visualizer_mutex);
    visualizer_bars = audio_data;

    if (ui_callback_count % 100 == 0) {
      std::cout << "[Main] UI updated " << ui_callback_count << " times, bars: " << visualizer_bars.size() << std::endl;
    }

    screen.PostEvent(ftxui::Event::Custom);
  });

  std::cout << "[Main] Audio callback set up successfully" << std::endl;

  // Audio callbacks arrive in chunks and are not a reliable UI clock. Drive
  // redraws at a steady cadence so the renderer can interpolate between them.
  visualizer_animation_running = true;
  std::thread visualizer_animation_thread([] {
    using namespace std::chrono_literals;
    while (visualizer_animation_running) {
      screen.PostEvent(ftxui::Event::Custom);
      std::this_thread::sleep_for(16ms);
    }
  });
#endif

  using namespace ftxui;

  // Placeholder for search input
  std::string search_query;
  std::string current_album = "";
  std::string button_text = "Play";
  std::mutex playlist_mutex;
  std::vector<std::string> next_playlist;

  // Placeholder track list
  std::vector<std::string> tracks = {};

  // Selected track index
  auto reset_player_state = [&current_album, &button_text] {
    current_track = "🎵TUISIC 🎵";
    current_artist = "Welcome back, User!";
    current_album = "";
    button_text = "Play";
    selected = 0;
    current_track_index = 0;
  };

  // for progress
  int progress = 0;

  // Volume control (initialized from config.json)
  int volume = config->get_volume();
  player->set_volume(volume);

  // std::vector<Element> trending_elements;
  // std::thread trending_thread([&]() {
  //   trending_tracks = saavn.fetch_trending();
  //   for (const auto &track : trending_tracks) {
  //     trending_track_strings.push_back(track.name);
  //   }

  //   for (const auto &track : trending_tracks) {
  //     trending_elements.push_back(
  //         vbox({
  //             hbox({vbox({
  //                       text(track.name) | bold | color(Color::White),
  //                       text(track.artist) | dim,
  //                   }) | flex,
  //                   text(" ▶ ") | color(Color::White) | border}),
  //         }) |
  //         bgcolor(Color::HSV(0.5, 0.2, 0.2)) | border | size(HEIGHT, EQUAL,
  //         5));
  //   }
  //   screen.PostEvent(Event::Custom);
  // });
  // trending_thread.detach();

  std::thread trending_thread([&]() {
    trending_tracks = saavn.fetch_trending();
    for (const auto &track : trending_tracks) {
      trending_track_strings.push_back(track.to_string());
    }
    screen.PostEvent(Event::Custom);
  });
  trending_thread.detach();

  // Components
  Component input_search = Input(&search_query, "Search for music...");
  input_search = Input(&search_query, "Search for music...") |
                 CatchEvent([&tracks, &search_query](Event event) {
                   if (event == Event::Return) {
                     tracks = searchQuery(search_query);
                     return true;
                   }
                   return false;
                 });

  std::vector<std::string> test_track = {"Track 1", "Track 2", "Track 3"};
  auto menu2 = Menu(&test_track, &selectedd, MenuOption::Horizontal());

  auto menu = Menu(&tracks, &selected);
  menu =
      Menu(&tracks, &selected) |
      CatchEvent([&button_text, &next_playlist, &playlist_mutex, &config,
                  argv](Event event) {
        if (event == Event::Return) {
          // std::cerr << "Selected: " << selected << std::endl;
          if (selected >= 0 && selected < track_data.size()) {
            current_source = track_data[selected].source == "local"
                                 ? PlaylistSource::Local
                                 : PlaylistSource::Search;
            if (!track_data_forestfm.empty()) {
              player->stop();
            }
            /* player->stop(); */
            /* player->play(track_data[selected].url); */
            recently_played.push_back(track_data[selected]);
            current_track = track_data[selected].name;
            current_artist = track_data[selected].artist;
            current_cover = track_data[selected].coverImage;
            button_text = "Pause";
#ifdef PLATFORM_MACOS
            if (macos_tray) {
              macos_tray->update_state(true, current_track, current_artist,
                                       current_cover);
            }
#endif
            screen.PostEvent(Event::Custom);

            if (track_data[selected].id != "") {

              std::thread next_tracks_thread([&]() {
                try {
                  /* std::cerr << "Fetttchiing nextttttttttttttt"; */
                  // system(("notify-send 'Tuisic' " + track_data[selected].id +
                  //         track_data[selected].url)
                  //            .c_str());
                if(track_data[selected].source=="lastfm"){
                    player->play(track_data[selected]);
                    return;
                }
                if(track_data[selected].source=="soundcloud"){
                    next_tracks = soundcloud.fetch_next_tracks(track_data[selected].url);
                }else {//if(track_data[selected].source=="saavn"){
                    // system(("notify-send 'Tuisic' 'Fetching next'" + track_data[selected].id).c_str());
                    next_tracks = saavn.fetch_next_tracks(track_data[selected].id, track_data[selected].language);
                    // system(("notify-send 'Tuisic' 'Fetching next'" + next_tracks[0].id).c_str());

                }
                // else if(track_data[selected].source=="lastfm"){

                // }

                  // next_tracks =
                  //     saavn.fetch_next_tracks(track_data[selected].id);
                  // if (next_tracks.empty()) {
                  //   system(("notify-send 'Tuisic' 'No next track available'" + track_data[selected].url).c_str());
                  //   player->play(track_data[selected].url);
                  //   return;
                  // }
                  std::vector<std::string> next_track_urls;
                  next_track_urls.push_back(track_data[selected].url);
                  for (const auto &track : next_tracks) {
                    next_track_urls.push_back(track.url);
                  }
                  next_tracks.insert(next_tracks.begin(), track_data[selected]);

                  {
                    std::lock_guard<std::mutex> lock(playlist_mutex);
                    next_playlist = next_track_urls;
                  }
                  player->create_playlist(next_track_urls);
                  current_track_index = 0;
                  player->play(next_tracks[0]);


                #ifdef WITH_MPRIS
                  if(!is_mpris_active){
                      tui_mpris->setup(player);
                      is_mpris_active = true;
                  } else {
                      tui_mpris->notifyTrackChange();
                      tui_mpris->notifyPlaybackChange();
                  }
                #endif

                #ifdef WITH_DISCORD
                  if(!is_discord_active && config->get_discord_enabled()){
                      tui_discord->setup(config->get_discord_client_id());
                      is_discord_active = true;
                  } else if(is_discord_active) {
                      tui_discord->notifyTrackChange();
                  }
                #endif

                  screen.PostEvent(Event::Custom);
                } catch (const std::exception &e) {
                  // std::cerr << e.what() << std::endl;
                    notifications::send("Error: " + std::string(e.what()));
                }
              });
              next_tracks_thread.detach();
            } else {
              // Track has no ID - play directly without fetching next tracks
              player->play(track_data[selected].url);
#ifdef WITH_MPRIS
              if(!is_mpris_active){
                  tui_mpris->setup(player);
                  is_mpris_active = true;
              } else {
                  tui_mpris->notifyTrackChange();
                  tui_mpris->notifyPlaybackChange();
              }
#endif

#ifdef WITH_DISCORD
              if(!is_discord_active && config->get_discord_enabled()){
                  tui_discord->setup(config->get_discord_client_id());
                  is_discord_active = true;
              } else if(is_discord_active) {
                  tui_discord->notifyTrackChange();
              }
#endif
            }

            /* player->create_playlist(next_tracks_strings); */
            /* current_track_index = 0; */
            /* player->play(next_tracks[0].url); */
          }
          return true;
        }
        // press Alt+l to copy url
        if (event == Event::AltL) {
          std::string url = player->get_current_track();
          if (url.empty() && selected >= 0 && selected < track_data.size()) {
            url = track_data[selected].url;
          }
          if (!url.empty()) {
#ifdef PLATFORM_MACOS
            system(("printf \"%s\" \"" + url + "\" | pbcopy").c_str());
            notifications::send_url_copied();
            return true;
#else
            const char *xdg_session = getenv("XDG_SESSION_TYPE");
            std::string is_wayland = xdg_session ? xdg_session : "";
            if (is_wayland == "wayland") {
              system(("echo \"" + url + "\" | wl-copy").c_str());
              notifications::send_url_copied();
              return true;
            }
            system(("echo \"" + url + "\" | xclip -selection clipboard").c_str());
            notifications::send_url_copied();
            return true;
#endif
          }
        }
        if (event == Event::Character('L')) {
          player->toggle_subtitles();
          screen.PostEvent(Event::Custom); // Refresh UI to show/hide subtitle section
          return true;
        }

        if (event == Event::Character('a')) {
          if (selected >= 0 && selected < track_data.size()) {
            if (!isFavorite(track_data[selected].name)) {
              favorite_tracks.push_back(track_data[selected]);
            }
          }
        }

        if (event == Event::Character('d')) {
          if (selected >= 0 && selected < track_data.size()) {
            std::string current_song = track_data[selected].name + ".mp3";
            /* std::string current_song = player->get_current_track(); */
            std::replace(current_song.begin(), current_song.end(), '/', '_');
            std::replace(current_song.begin(), current_song.end(), '\\', '_');
            /* std::string final_path = "/home/dk/Music/" + current_song +
             * ".mp3"; */
            std::string path = config->get_download_path();

            // Start download
            if (player->download_track(track_data[selected].url, path,
                                       current_song)) {
              // system(("notify-send \"Started downloading: " +
              //         track_data[selected].name + "\"")
              //            .c_str());
                notifications::send_download_started("" + track_data[selected].name);
            } else {
              // system(("notify-send \"Failed to start download: " +
              //         track_data[selected].name + "\"")
              //            .c_str());
                notifications::send_download_failed("" + track_data[selected].name);
              
            }
          }
          return true;
        }
        if (event == Event::Character('p')) {
          std::string some = config->get_download_path();
          //system(("notify-send \"Download path: " + some + "\"").c_str());
          notifications::send("Download path: " + some);
        }

        if (event == Event::Character('r')) {
          player->toggle_repeat();
        }

        return false;
      });

  auto trending_menu =
      Menu(&trending_track_strings, &selected_trending) |
      CatchEvent([&](Event event) {
        if (event == Event::Return) {
          if (selected_trending >= 0 &&
              selected_trending < trending_tracks.size()) {
            current_source = PlaylistSource::Search;
            if (!track_data_forestfm.empty()) {
              player->stop();
            }
            player->play(trending_tracks[selected_trending].url);
            current_track = trending_tracks[selected_trending].name;
            current_artist = trending_tracks[selected_trending].artist;
            current_cover = trending_tracks[selected_trending].coverImage;
            button_text = "Pause";
            recently_played.push_back(trending_tracks[selected_trending]);
#ifdef PLATFORM_MACOS
            if (macos_tray) {
              macos_tray->update_state(true, current_track, current_artist,
                                       current_cover);
            }
#endif
#ifdef WITH_MPRIS
            if(!is_mpris_active){
                tui_mpris->setup(player);
                is_mpris_active = true;
            } else {
                tui_mpris->notifyTrackChange();
                tui_mpris->notifyPlaybackChange();
            }
#endif

#ifdef WITH_DISCORD
            if(!is_discord_active && config->get_discord_enabled()){
                tui_discord->setup(config->get_discord_client_id());
                is_discord_active = true;
            } else if(is_discord_active) {
                tui_discord->notifyTrackChange();
            }
#endif
            screen.PostEvent(Event::Custom);
          }
          return true;
        }
        return false;
      });

  Component volume_slider =
      Slider("", &volume, 0, 100, 1) | CatchEvent([&](Event event) {
        if (event == Event::Custom) {
          player->set_volume(volume);
          return true;
        }
        return false;
      });

  auto play_button = Button(
      &button_text,
      [&] {
        if (current_source == PlaylistSource::ForestFM) {
          if (player->is_playing_state()) {
            player->pause();
            button_text = "Play";
          } else {
            player->play(track_data_forestfm[current_track_index].url);
            button_text = "Pause";
          }
        } else if (current_source == PlaylistSource::Search ||
                   current_source == PlaylistSource::Local) {
          if (selected >= 0 && selected < track_data.size()) {
            current_source = track_data[selected].source == "local"
                                 ? PlaylistSource::Local
                                 : PlaylistSource::Search;
            // Stop any ongoing ForestFM playback
            if (!track_data_forestfm.empty()) {
              player->stop();
            }
            player->play(track_data[selected].url);
            current_artist = track_data[selected].artist;
            current_track = track_data[selected].name;
            current_cover = track_data[selected].coverImage;
            button_text = "Pause";
          }
        } else {
          if (selected >= 0 && selected < track_data.size()) {
            current_source = track_data[selected].source == "local"
                                 ? PlaylistSource::Local
                                 : PlaylistSource::Search;
            player->play(track_data[selected].url);
            current_track = track_data[selected].name;
            current_artist = track_data[selected].artist;
            current_cover = track_data[selected].coverImage;
            button_text = "Pause";
          }
        }
#ifdef PLATFORM_MACOS
        if (macos_tray) {
          macos_tray->update_state(player->is_playing_state(), current_track,
                                   current_artist, get_current_cover());
        }
#endif
        screen.PostEvent(Event::Custom);
      },
      ButtonOption::Animated(Color::Default, Color::GrayDark, Color::Default,
                             Color::White));

  std::string button_text_forestfm = "▶";
  auto play_forestfm = Button(
      &button_text_forestfm,
      [&] {
        reset_player_state();

        if (player->is_playing_state()) {
          if (current_source == PlaylistSource::ForestFM) {

            player->pause();
            std::cerr << "TRIGGER paused" << std::endl;
            button_text_forestfm = "▶";
            return;
          }
        }

        // Use a flag to prevent multiple simultaneous requests
        static std::atomic<bool> is_fetching{false};

        if (is_fetching) {
          return; // Prevent multiple simultaneous fetch attempts
        }

        // Reset track information
        current_track = "Fetching tracks...";
        screen.PostEvent(Event::Custom);

        // Consider using a separate thread for fetching
        std::thread fetch_thread([&]() {
          is_fetching = true;
          try {
            track_data_forestfm = justmusic.getMP3URL();

            // Assuming you have a way to queue events or update on the main
            // thread
            current_track = track_data_forestfm.empty() ? "No tracks found"
                                                        : "Tracks fetched";

            is_fetching = false;
            if (!track_data_forestfm.empty()) {
              // Create playlist of URLs
              std::vector<std::string> track_urls;
              for (const auto &track : track_data_forestfm) {
                track_urls.push_back(track.url);
              }
              current_album = track_data_forestfm[0].name;

              // Stop current playback if needed
              if (player->is_playing_state()) {
                player->stop(); // Complete stop instead of just pausing
              }

              // Create playlist and start playing
              player->create_playlist(track_urls);
              current_track_index = 0;
              button_text_forestfm = "❚❚";
              current_source = PlaylistSource::ForestFM;

              // Update current track info
              current_track = track_data_forestfm[0].name;
              current_artist = track_data_forestfm[0].artist;
              player->play(track_data_forestfm[0]);
              button_text = "Pause";
            }
            screen.PostEvent(Event::Custom);
          } catch (const std::exception &e) {
            current_track = "Error fetching tracks: " + std::string(e.what());
            screen.PostEvent(Event::Custom);
          }
        });
        fetch_thread.detach(); // Allow thread to run independently
      },
      ButtonOption::Animated(Color::Default, Color::GrayDark, Color::Default,
                             Color::White));

  std::string button_text_classic = "▶";
  auto play_classic = Button(
      &button_text_classic, [&] { reset_player_state(); },
      ButtonOption::Animated(Color::Default, Color::GrayDark, Color::Default,
                             Color::White));

  std::vector<std::string> playlist_items = {"Home", "Recently Played",
                                             "Favorites", "Local Music",
                                             "CustomPlaylist"};
  int selected_playlist = 0;
  auto playlist_menu =
      Menu(&playlist_items, &selected_playlist) | CatchEvent([&](Event event) {
        if (event == Event::Return) {
          if (selected_playlist == 0) {
            // current_source = PlaylistSource::Favorites;
            current_track = "Home";
            tracks.clear();
            track_data.clear();
            track_data = home_track_data;
            tracks = home_track_strings;
          } else if (selected_playlist == 1) {
            // current_source = PlaylistSource::Recent;
            current_track = "Recently Played";
            home_track_strings = tracks;
            tracks.clear();
            tracks = fetch_recent();
          } else if (selected_playlist == 2) {
            // current_source = PlaylistSource::Custom;
            if (!(home_track_strings.size() > 0)) {
              home_track_strings = tracks;
            }
            current_track = "Favorites";
            tracks.clear();
            tracks = fetch_favorites(track_data);
          } else if (selected_playlist == 3) {
            load_local_music(config->get_local_music_path());
            tracks = track_strings;
          } else if (selected_playlist == 4) {
            // current_source = PlaylistSource::Custom;
            current_track = "Custom Playlist";
          }
          screen.PostEvent(Event::Custom);
          return true;
        }
        return false;
      });

  // player callbacks
  player->set_state_callback([&] {
    button_text = player->is_playing_state() ? "Pause" : "Play";
    if (current_source == PlaylistSource::ForestFM) {
      button_text_forestfm = player->is_playing_state() ? "❚❚" : "▶";
    }
#ifdef PLATFORM_MACOS
    if (macos_tray) {
      macos_tray->update_state(player->is_playing_state(), current_track,
                               current_artist, get_current_cover());
    }
#endif
#ifdef WITH_MPRIS
    if (is_mpris_active && tui_mpris) {
      tui_mpris->notifyPlaybackChange();
    }
#endif

#ifdef WITH_DISCORD
    if (is_discord_active && tui_discord) {
      tui_discord->notifyPlaybackChange();
    }
#endif
    screen.PostEvent(Event::Custom);
  });
  double current_position = 0.0;
  double total_duration = 0.0;
  int progress_percentage = 0;

  // Update the time callback to correctly calculate progress
  player->set_time_callback([&](double pos, double dur) {
    current_position = pos;
    total_duration = dur;

#ifdef PLATFORM_MACOS
    if (macos_tray) {
      macos_tray->update_progress(pos, dur);
    }
#endif

    // Prevent division by zero and ensure valid percentage
    if (total_duration > 0) {
      progress_percentage = static_cast<int>((pos / dur) * 100.0);
      screen.PostEvent(Event::Custom);
    }
  });

  std::string current_subtitle_text = "No subtitle";
  player->set_subtitle_callback([&](const std::string &subtitle) {
    // Update your UI with the subtitle
    current_subtitle_text = subtitle;
    screen.PostEvent(Event::Custom); // Trigger screen update
  });

  Component progress_slider = Slider("", &progress_percentage, 0, 100, 1);
  progress_slider |= CatchEvent([&](Event event) {
    if (event == Event::Custom) {
      // Seek to the new position when slider is moved
      if (total_duration > 0) {
        double seek_position = (progress_percentage / 100.0) * total_duration;
        seek_position = std::min(seek_position, total_duration);
      }
      return true;
    }
    return false;
  });

  auto button_prev = Button("<-", [&] {
    if (current_source == PlaylistSource::ForestFM &&
        !track_data_forestfm.empty()) {
      current_track_index =
          (current_track_index - 1 + track_data_forestfm.size()) %
          track_data_forestfm.size();
      player->play(track_data_forestfm[current_track_index].url);

      current_track = track_data_forestfm[current_track_index].name;
      current_artist = track_data_forestfm[current_track_index].artist;
      current_cover = track_data_forestfm[current_track_index].coverImage;
      button_text = "Pause";
    } else if (current_source == PlaylistSource::Local &&
               !track_data.empty()) {
      selected = (selected - 1 + track_data.size()) % track_data.size();
      player->play(track_data[selected]);
      current_track = track_data[selected].name;
      current_artist = track_data[selected].artist;
      current_cover = track_data[selected].coverImage;
      button_text = "Pause";
    } else if (current_source == PlaylistSource::Search &&
               !track_data.empty()) {
      player->previous_track(track_data, selected);

      current_track = track_data[selected].name;
      current_artist = track_data[selected].artist;
      current_cover = track_data[selected].coverImage;
      button_text = "Pause";
    }

#ifdef PLATFORM_MACOS
    if (macos_tray) {
      macos_tray->update_state(player->is_playing_state(), current_track,
                               current_artist, get_current_cover());
    }
#endif

#ifdef WITH_MPRIS
    if (is_mpris_active && tui_mpris) {
      tui_mpris->notifyTrackChange();
      tui_mpris->notifyPlaybackChange();
    }
#endif

#ifdef WITH_DISCORD
    if (is_discord_active && tui_discord) {
      tui_discord->notifyTrackChange();
    }
#endif

    screen.PostEvent(Event::Custom);
  });

  auto button_next = Button("->", [&] {
    if (current_source == PlaylistSource::ForestFM &&
        !track_data_forestfm.empty()) {
      current_track_index =
           (current_track_index + 1) % track_data_forestfm.size();
      player->play(track_data_forestfm[current_track_index]);

      current_track = track_data_forestfm[current_track_index].name;
      current_artist = track_data_forestfm[current_track_index].artist;
      current_cover = track_data_forestfm[current_track_index].coverImage;
      button_text = "Pause";
    } else if (current_source == PlaylistSource::Local &&
               !track_data.empty()) {
      selected = (selected + 1) % track_data.size();
      player->play(track_data[selected]);
      current_track = track_data[selected].name;
      current_artist = track_data[selected].artist;
      current_cover = track_data[selected].coverImage;
      button_text = "Pause";
    } else if (current_source == PlaylistSource::Search &&
               !track_data.empty()) {
      player->next_track(track_data, selected);

      current_track = track_data[selected].name;
      current_artist = track_data[selected].artist;
      current_cover = track_data[selected].coverImage;
      button_text = "Pause";
    }

#ifdef PLATFORM_MACOS
    if (macos_tray) {
      macos_tray->update_state(player->is_playing_state(), current_track,
                               current_artist, get_current_cover());
    }
#endif

#ifdef WITH_MPRIS
    if (is_mpris_active && tui_mpris) {
      tui_mpris->notifyTrackChange();
      tui_mpris->notifyPlaybackChange();
    }
#endif

#ifdef WITH_DISCORD
    if (is_discord_active && tui_discord) {
      tui_discord->notifyTrackChange();
    }
#endif

    screen.PostEvent(Event::Custom);
  });

  player->set_end_of_track_callback([&] {
    // Automatically update track info when a track ends
    if (!next_tracks.empty()) {
      /* current_track_index = player->get_current_playlist_index(); */
      // std::cerr << next_tracks.size() << std::endl;
      current_track_index = (current_track_index + 1) % next_tracks.size();
      current_track = next_tracks[current_track_index].name;
      current_artist = next_tracks[current_track_index].artist;
      current_cover = next_tracks[current_track_index].coverImage;
      player->next_track(next_tracks, current_track_index);
    } else if (current_source == PlaylistSource::Local &&
               !track_data.empty()) {
      selected = (selected + 1) % track_data.size();
      current_track = track_data[selected].name;
      current_artist = track_data[selected].artist;
      current_cover = track_data[selected].coverImage;
      player->play(track_data[selected]);
    } else if (!track_data_forestfm.empty()) {
      current_track_index =
          (current_track_index + 1) % track_data_forestfm.size();
      current_track = track_data_forestfm[current_track_index].name;
      current_artist = track_data_forestfm[current_track_index].artist;
      current_cover = track_data_forestfm[current_track_index].coverImage;
    } else if (!track_data.empty()) {
      selected = (selected + 1) % track_data.size();
      current_track = track_data[selected].name;
      current_artist = track_data[selected].artist;
      current_cover = track_data[selected].coverImage;
    }

#ifdef WITH_MPRIS
    if (is_mpris_active && tui_mpris) {
      tui_mpris->notifyTrackChange();
      tui_mpris->notifyPlaybackChange();
    }
#endif

#ifdef WITH_DISCORD
    if (is_discord_active && tui_discord) {
      tui_discord->notifyTrackChange();
    }
#endif

#ifdef PLATFORM_MACOS
    if (macos_tray) {
      macos_tray->update_state(player->is_playing_state(), current_track,
                               current_artist, get_current_cover());
    }
#endif

    // Ensure UI updates
    screen.PostEvent(Event::Custom);

    // Continue playback
    /* player->next_track(track_data, selected); */
  });

  // Component tree
  auto component = Container::Vertical({
      // Top section
      Container::Horizontal({
          Container::Vertical({
              playlist_menu,
              play_forestfm,
              play_classic,
              // create_visualizer(),
              volume_slider,
          }),

          Container::Vertical({
              input_search,
              Container::Horizontal({
                  menu,
                  trending_menu,
              }) | flex,
              // menu,
              // trending_menu,
          }),

          Container::Vertical({
              // progress_slider,
              button_prev,
              play_button,
              button_next,
          }),

      }),
  });

  component =
      component | CatchEvent([&](Event event) {
        // Check if search input is focused
        bool is_search_focused = input_search->Focused();

        // Handle keyboard events with consideration of input focus
        if (is_search_focused) {
          // When search is focused, allow normal input behavior
          if (event == Event::Character('q')) {
            // Do nothing when 'q' is pressed in search input
            return false;
          }
          if (event == Event::Character(' ')) {
            // Allow space to be entered in search input
            return false;
          }

          if (event == Event::Escape) {
            menu->TakeFocus();
            return true;
          }
        } else {
          // Handle global keyboard shortcuts when search is not focused
          if (event == Event::Character(' ')) {
            // Space for play/pause
            if ((current_source == PlaylistSource::Search ||
                 current_source == PlaylistSource::Local) &&
                !track_data.empty()) {
              if (player->is_playing_state()) {
                player->pause();
                button_text = "Play";
              } else {
                /* player->play(track_data[selected].url); */
                /* current_track = track_data[selected].name; */
                /* current_artist = track_data[selected].artist; */
                player->resume();
                button_text = "Pause";
              }
            } else if (current_source == PlaylistSource::ForestFM &&
                       !track_data_forestfm.empty()) {
              if (player->is_playing_state()) {
                player->pause();
                button_text = "Play";
                button_text_forestfm = "▶";
              } else {
                player->play(track_data_forestfm[current_track_index].url);
                current_track = track_data_forestfm[current_track_index].name;
                current_artist =
                    track_data_forestfm[current_track_index].artist;
                button_text = "Pause";
                button_text_forestfm = "❚❚";
              }
            }
            screen.PostEvent(Event::Custom);
            return true;
          }

          if (event == Event::Character('.')) {
            player->skip_forward();
            return true;
          }

          if (event == Event::Character(',')) {
            player->skip_backward();
            return true;
          }

          if (event == Event::Character('>')) { // Next track
            if (!next_tracks.empty()) {
              /* current_track_index = player->get_current_playlist_index(); */
              // std::cerr << next_tracks.size() << std::endl;
              current_track_index =
                  (current_track_index + 1) % next_tracks.size();
              current_track = next_tracks[current_track_index].name;
              current_artist = next_tracks[current_track_index].artist;
              current_cover = next_tracks[current_track_index].coverImage;
              player->next_track(next_tracks, current_track_index);
            } else if (current_source == PlaylistSource::Local &&
                       !track_data.empty()) {
              selected = (selected + 1) % track_data.size();
              current_track = track_data[selected].name;
              current_artist = track_data[selected].artist;
              current_cover = track_data[selected].coverImage;
              player->play(track_data[selected]);
            } else if (!track_data_forestfm.empty()) {
              current_track_index =
                  (current_track_index + 1) % track_data_forestfm.size();
              current_track = track_data_forestfm[current_track_index].name;
              current_artist = track_data_forestfm[current_track_index].artist;
              current_cover =
                  track_data_forestfm[current_track_index].coverImage;
            } else if (!track_data.empty()) {
              selected = (selected + 1) % track_data.size();
              current_track = track_data[selected].name;
              current_artist = track_data[selected].artist;
              current_cover = track_data[selected].coverImage;
            }
#ifdef PLATFORM_MACOS
            if (macos_tray) {
              macos_tray->update_state(player->is_playing_state(),
                                       current_track, current_artist,
                                       get_current_cover());
            }
#endif

            // Ensure UI updates
            screen.PostEvent(Event::Custom);
          }
          if (event == Event::Character('<')) { // Previous track
            if (!next_tracks.empty()) {
              /* current_track_index = player->get_current_playlist_index(); */
              // std::cerr << next_tracks.size() << std::endl;
              current_track_index =
                  (current_track_index - 1 + next_tracks.size()) %
                  next_tracks.size();
              current_track = next_tracks[current_track_index].name;
              current_artist = next_tracks[current_track_index].artist;
              current_cover = next_tracks[current_track_index].coverImage;
              player->next_track(next_tracks, current_track_index);
            } else if (!track_data_forestfm.empty()) {
              current_track_index =
                  (current_track_index - 1 + track_data_forestfm.size()) %
                  track_data_forestfm.size();
              current_track = track_data_forestfm[current_track_index].name;
              current_artist = track_data_forestfm[current_track_index].artist;
              current_cover =
                  track_data_forestfm[current_track_index].coverImage;
            } else if (current_source == PlaylistSource::Local &&
                       !track_data.empty()) {
              selected = (selected - 1 + track_data.size()) % track_data.size();
              current_track = track_data[selected].name;
              current_artist = track_data[selected].artist;
              current_cover = track_data[selected].coverImage;
              player->play(track_data[selected]);
            } else if (!track_data.empty()) {
              selected = (selected - 1 + track_data.size()) % track_data.size();
              current_track = track_data[selected].name;
              current_artist = track_data[selected].artist;
              current_cover = track_data[selected].coverImage;
            }
#ifdef PLATFORM_MACOS
            if (macos_tray) {
              macos_tray->update_state(player->is_playing_state(),
                                       current_track, current_artist,
                                       get_current_cover());
            }
#endif
            screen.PostEvent(Event::Custom);
          }

          if (event == Event::Character('+') ||
              event == Event::Character('=')) {
            volume = std::min(100, volume + 5);
            player->set_volume(volume);
            screen.PostEvent(Event::Custom);
            return true;
          }
          if (event == Event::Character('-')) {
            volume = std::max(0, volume - 5);
            player->set_volume(volume);
            screen.PostEvent(Event::Custom);
            return true;
          }
          if (event == Event::Character('m')) { // Mute toggle
            static int previous_volume = config->get_volume();
            if (volume > 0) {
              previous_volume = volume;
              volume = 0;
            } else {
              volume = previous_volume > 0 ? previous_volume : 100;
            }
            player->set_volume(volume);
            screen.PostEvent(Event::Custom);
            return true;
          }

          if (event == Event::Character('w')) { // Daemon mode
            std::string url = player->get_current_track();
            std::string track_id = "";
            if (!next_tracks.empty() && current_track_index >= 0 &&
                current_track_index < static_cast<int>(next_tracks.size())) {
              track_id = next_tracks[current_track_index].id;
            } else if (!track_data.empty() && selected >= 0 &&
                       selected < static_cast<int>(track_data.size())) {
              track_id = track_data[selected].id;
            }

            if (url.empty()) {
              if (!track_data.empty()) {
                int idx = (selected >= 0 &&
                           selected < static_cast<int>(track_data.size()))
                              ? selected
                              : 0;
                url = track_data[idx].url;
                current_track = track_data[idx].name;
                current_artist = track_data[idx].artist;
                current_cover = track_data[idx].coverImage;
                track_id = track_data[idx].source == "local"
                               ? "--local"
                               : track_data[idx].id;
              } else if (!trending_tracks.empty()) {
                int idx = (selected_trending >= 0 &&
                           selected_trending <
                               static_cast<int>(trending_tracks.size()))
                              ? selected_trending
                              : 0;
                url = trending_tracks[idx].url;
                current_track = trending_tracks[idx].name;
                current_artist = trending_tracks[idx].artist;
                current_cover = trending_tracks[idx].coverImage;
                track_id = trending_tracks[idx].id;
              }
            }
            if (url.empty()) {
              notifications::send("No tracks available to start daemon mode");
              return true;
            }

            std::string cover = get_current_cover();
            daemon_mode_active = true;
            notifications::send("Starting daemon: " + current_track);
            saveData(recently_played, favorite_tracks);
            player->stop();

            // Stop any previous daemon worker before spawning a new one
            system("pkill -f 'tuisic --daemon-worker' >/dev/null 2>&1");

            pid_t pid = fork();
            if (pid == 0) {
              setsid();
              int devnull = open("/dev/null", O_RDWR);
              if (devnull >= 0) {
                dup2(devnull, STDIN_FILENO);
                dup2(devnull, STDOUT_FILENO);
                dup2(devnull, STDERR_FILENO);
                if (devnull > STDERR_FILENO) {
                  close(devnull);
                }
              }
              char *daemon_args[] = {
                  argv[0],
                  const_cast<char *>("--daemon-worker"),
                  const_cast<char *>(track_id.c_str()),
                  const_cast<char *>(current_track.c_str()),
                  const_cast<char *>(current_artist.c_str()),
                  const_cast<char *>(url.c_str()),
                  const_cast<char *>(cover.c_str()),
                  nullptr};
              execvp(argv[0], daemon_args);
              _exit(1);
            }
            screen.Exit();
            return true;
          }

          // endof else
        }

        // Global quit shortcut
        if (event == Event::Character('q')) {
          saveData(recently_played, favorite_tracks);
          screen.Exit();
          return true;
        }

        // Escape to unfocus search box
        if (event == Event::Escape) {
          screen.PostEvent(Event::Custom);
          return true;
        }

        return false;
      });

  // Data Persistence
  loadData(recently_played, favorite_tracks);
  std::vector<Element> smoe;

  // Layout
  auto renderer = Renderer(component, [&] {
    return vbox({
        hbox({text(" λ ") | bgcolor(Color::Blue) | color(Color::White),
              text(" 🎵" + current_track + " 🎵") | bold | center,
              text(" " + current_artist + " ") | dim | center, filler(),
              text(fmt::format(" {} | {} ", format_time(current_position),
                               format_time(total_duration))) |
                  border}) |
            bold,
        separator(),
        filler(),
        hbox({
            vbox({
                // text("Library") | bold,
                vbox({
                    text("Playlists: ") | bold, separator(),
                    playlist_menu->Render(),
                    // }) | border,
                }),
                separator(),
                hbox({
                    play_forestfm->Render() | size(WIDTH, EQUAL, 5) | bold |
                        center,
                    text("Forest FM") | bold | center,
                }) | center,
                separator(),
                hbox({
                    play_classic->Render() | size(WIDTH, EQUAL, 5) | bold |
                        center,
                    text("ClassicFM") | bold | center,
                }) | center,
                separator(),
                hbox({
                #ifdef WITH_CAVA
                    // separator(),
                    create_visualizer_bars() | flex,
                #else
                    [&]() -> Element {
                      // Fetch the ASCII art for testing
                      auto art = get_track_ascii_art({});
                      // Convert each line into an FTXUI Element
                      std::vector<Element> art_elements;
                      for (const auto &line : art) {
                        art_elements.push_back(text(line) | color(Color::Blue));
                      }
                      return vbox(std::move(art_elements)) | center;
                    }(),
                #endif
                }) | center,
                separator(),
                hbox({
                    text("♪ ") | color(Color::Blue),
                    volume_slider->Render(),
                }),
                //////// Volume slider with %
                ///////////////////////////////////////
                // hbox({
                //     text("🔊 ") | color(Color::Blue),
                //     volume_slider->Render() | flex,
                //     text(std::to_string(volume) + "%") | size(WIDTH, EQUAL,
                //     4),
                // }) | size(HEIGHT, EQUAL, 1),
                /////////////////////////////////////////////////////////////////
            }) | size(WIDTH, EQUAL, 34) |
                border,
            vbox({
                hbox({
                    text("Search: ") | bold,
                    input_search->Render(),
                }) | border,
                separator(),
                text("Available Tracks:") | bold,
                /* menu->Render() | frame | flex, */
                hbox(
                    {vbox({
                         menu->Render() | frame | size(HEIGHT, EQUAL, 22) |
                             size(WIDTH, EQUAL, 90),
                     }),
                     separator(),
                     /* vbox({ */
                     /*      menu2->Render(), */
                     /* }), */
                     vbox({hbox({
                               filler(),
                               text(" Trendings ") | bold | color(Color::White),
                               filler(),
                           }),
                           separator(), trending_menu->Render() | frame}) |
                         vscroll_indicator | yframe | flex |
                         size(HEIGHT, EQUAL, 22)}),

                // Conditionally render subtitle section based on toggle state
                (player->are_subtitles_enabled() && !current_subtitle_text.empty()) ?
                  vbox({
                    hbox({
                      text("Subtitle: ") | bold | color(Color::LightSkyBlue1),
                      text(current_subtitle_text),
                    }),
                    separator(),
                  }) : vbox({
                        separator(),
                      }),
            }) | flex,
        }),
        filler(),
        vbox({
            hbox({
                progress_slider->Render() | flex,
            }),
            hbox({
                filler(),
                button_prev->Render(),
                play_button->Render(),
                button_next->Render(),
                filler(),
            }) | center,
        }),
        separator(),
        hbox({text(" λ TUISIC ") | bgcolor(Color::Blue) |
                  color(Color::White),
              filler(),
              hbox({
                  text("⌨️ ") | dim,
                  text("w:Daemon ") | dim,
                  text("Space:Play ") | dim,
                  text("↑/↓:Navigate ") | dim,
                  text("./,:Skip ") | dim,
                  text(">/<:Next/Prev ") | dim,
                  text("m:Mute ") | dim,
              }) | center,
              text(fmt::format(" {} Tracks ",
                               current_source == PlaylistSource::ForestFM
                                   ? track_data_forestfm.size()
                                   : track_data.size())) |
                  dim}),
    });
  });

#ifdef PLATFORM_MACOS
  macos_tray = std::make_unique<MacOSTray>();
  macos_tray->initialize(
      [&] {
        if (player->is_playing_state() || player->is_paused_state()) {
          player->togglePlayPause();
        } else if (current_source == PlaylistSource::ForestFM &&
                   !track_data_forestfm.empty()) {
          player->play(track_data_forestfm[current_track_index]);
          current_track = track_data_forestfm[current_track_index].name;
          current_artist = track_data_forestfm[current_track_index].artist;
          current_cover = track_data_forestfm[current_track_index].coverImage;
          button_text = "Pause";
          button_text_forestfm = "❚❚";
        } else if (!track_data.empty() && selected >= 0 &&
                   selected < static_cast<int>(track_data.size())) {
          current_source = track_data[selected].source == "local"
                               ? PlaylistSource::Local
                               : PlaylistSource::Search;
          player->play(track_data[selected]);
          current_track = track_data[selected].name;
          current_artist = track_data[selected].artist;
          current_cover = track_data[selected].coverImage;
          button_text = "Pause";
        }
        if (macos_tray) {
          macos_tray->update_state(player->is_playing_state(), current_track,
                                   current_artist, get_current_cover());
        }
        screen.PostEvent(Event::Custom);
      },
      [&] {
        // Next track (triggered via right-click on menu bar or Control Center / Media Keys)
        if (!next_tracks.empty()) {
          current_track_index = (current_track_index + 1) % next_tracks.size();
          current_track = next_tracks[current_track_index].name;
          current_artist = next_tracks[current_track_index].artist;
          current_cover = next_tracks[current_track_index].coverImage;
          player->next_track(next_tracks, current_track_index);
          button_text = "Pause";
        } else if (current_source == PlaylistSource::ForestFM &&
                   !track_data_forestfm.empty()) {
          current_track_index =
              (current_track_index + 1) % track_data_forestfm.size();
          current_track = track_data_forestfm[current_track_index].name;
          current_artist = track_data_forestfm[current_track_index].artist;
          current_cover = track_data_forestfm[current_track_index].coverImage;
          player->play(track_data_forestfm[current_track_index]);
          button_text = "Pause";
          button_text_forestfm = "❚❚";
        } else if (!track_data.empty()) {
          selected = (selected + 1) % track_data.size();
          current_track = track_data[selected].name;
          current_artist = track_data[selected].artist;
          current_cover = track_data[selected].coverImage;
          player->play(track_data[selected]);
          button_text = "Pause";
        } else if (!trending_tracks.empty()) {
          selected_trending = (selected_trending + 1) % trending_tracks.size();
          current_track = trending_tracks[selected_trending].name;
          current_artist = trending_tracks[selected_trending].artist;
          current_cover = trending_tracks[selected_trending].coverImage;
          player->play(trending_tracks[selected_trending]);
          button_text = "Pause";
        }
#ifdef WITH_DISCORD
        if (is_discord_active && tui_discord) {
          tui_discord->notifyTrackChange();
        }
#endif
        if (macos_tray) {
          macos_tray->update_state(player->is_playing_state(), current_track,
                                   current_artist, get_current_cover());
        }
        screen.PostEvent(Event::Custom);
      },
      [&] {
        // Previous track (triggered via Control Center / Media Keys)
        if (!next_tracks.empty()) {
          current_track_index =
              (current_track_index - 1 + next_tracks.size()) %
              next_tracks.size();
          current_track = next_tracks[current_track_index].name;
          current_artist = next_tracks[current_track_index].artist;
          current_cover = next_tracks[current_track_index].coverImage;
          player->next_track(next_tracks, current_track_index);
          button_text = "Pause";
        } else if (current_source == PlaylistSource::ForestFM &&
                   !track_data_forestfm.empty()) {
          current_track_index =
              (current_track_index - 1 + track_data_forestfm.size()) %
              track_data_forestfm.size();
          current_track = track_data_forestfm[current_track_index].name;
          current_artist = track_data_forestfm[current_track_index].artist;
          current_cover = track_data_forestfm[current_track_index].coverImage;
          player->play(track_data_forestfm[current_track_index]);
          button_text = "Pause";
          button_text_forestfm = "❚❚";
        } else if (!track_data.empty()) {
          selected = (selected - 1 + track_data.size()) % track_data.size();
          current_track = track_data[selected].name;
          current_artist = track_data[selected].artist;
          current_cover = track_data[selected].coverImage;
          player->play(track_data[selected]);
          button_text = "Pause";
        } else if (!trending_tracks.empty()) {
          selected_trending =
              (selected_trending - 1 + trending_tracks.size()) %
              trending_tracks.size();
          current_track = trending_tracks[selected_trending].name;
          current_artist = trending_tracks[selected_trending].artist;
          current_cover = trending_tracks[selected_trending].coverImage;
          player->play(trending_tracks[selected_trending]);
          button_text = "Pause";
        }
#ifdef WITH_DISCORD
        if (is_discord_active && tui_discord) {
          tui_discord->notifyTrackChange();
        }
#endif
        if (macos_tray) {
          macos_tray->update_state(player->is_playing_state(), current_track,
                                   current_artist, get_current_cover());
        }
        screen.PostEvent(Event::Custom);
      },
      [&](double seek_pos) {
        player->seek(seek_pos);
        if (macos_tray) {
          macos_tray->update_progress(seek_pos, total_duration);
        }
        screen.PostEvent(Event::Custom);
      });
  {
    ftxui::Loop loop(&screen, renderer);
    while (!loop.HasQuitted()) {
      loop.RunOnce();
      if (macos_tray) {
        macos_tray->poll_events();
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
  }
  if (macos_tray) {
    macos_tray->shutdown();
    macos_tray.reset();
  }
#else
  screen.Loop(renderer);
#endif
#ifdef WITH_CAVA
  visualizer_animation_running = false;
  if (visualizer_animation_thread.joinable()) {
    visualizer_animation_thread.join();
  }
  // The global player outlives main(), while this callback captures main-local
  // UI state. Stop it before those references go out of scope.
  player->shutdown_audio_capture();
#endif
#ifdef WITH_MPRIS
  if (tui_mpris) {
    is_mpris_active = false;
    tui_mpris->shutdown();
    tui_mpris.reset();
  }
#endif
  return 0;
}
