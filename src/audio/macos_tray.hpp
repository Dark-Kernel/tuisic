#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#ifdef PLATFORM_MACOS

class MacOSTray {
public:
  MacOSTray();
  ~MacOSTray();

  void initialize(std::function<void()> on_toggle_play_pause,
                  std::function<void()> on_next_track = nullptr,
                  std::function<void()> on_previous_track = nullptr,
                  std::function<void(double)> on_seek = nullptr);

  void update_state(bool is_playing, const std::string &track_name = "",
                    const std::string &artist_name = "",
                    const std::string &cover_url = "");
  void update_progress(double position_seconds, double duration_seconds);
  void poll_events();
  void shutdown();

  // Internal helpers invoked by Objective-C target & MPRemoteCommandCenter
  void handle_click();
  void handle_play();
  void handle_pause();
  void handle_next();
  void handle_previous();
  void handle_seek(double position_seconds);

  // Called by MPMediaItemArtwork requestHandler on mediaremoted's queue
  std::vector<uint8_t> get_or_wait_for_artwork_bytes(uint64_t track_token);

private:
  void apply_pending_state();
  void start_artwork_fetch(uint64_t token, const std::string &track_name,
                           const std::string &artist_name,
                           const std::string &cover_url);

  std::function<void()> toggle_callback;
  std::function<void()> next_callback;
  std::function<void()> previous_callback;
  std::function<void(double)> seek_callback;

  std::mutex state_mutex;
  std::condition_variable artwork_cv;
  bool playing_state{false};
  bool has_active_track{false};
  std::string current_track;
  std::string current_artist;
  std::string current_cover_url;
  std::string current_track_key;
  uint64_t artwork_token{0};
  bool artwork_fetch_done{false};
  std::vector<uint8_t> artwork_bytes;
  double current_position{0.0};
  double total_duration{0.0};

  std::atomic<bool> state_dirty{false};
  std::atomic<bool> initialized{false};

  void *status_item{nullptr};        // NSStatusItem*
  void *target_delegate{nullptr};    // TuisicTrayTarget*
  void *current_mp_artwork{nullptr}; // MPMediaItemArtwork*
};

#endif // PLATFORM_MACOS
