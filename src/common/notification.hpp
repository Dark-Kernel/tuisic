#pragma once

#include <string>
#include <cstdlib>
#include "../core/config/config.hpp"

namespace notifications {

// Global config pointer - to be set by main()
inline Config* g_config = nullptr;

inline void init(Config* cfg) {
    g_config = cfg;
}

inline std::string escape_for_quotes(const std::string& input) {
    std::string out;
    out.reserve(input.size());
    for (char c : input) {
        if (c == '"' || c == '\\') {
            out.push_back('\\');
        } else if (c == '\n' || c == '\r') {
            out.push_back(' ');
            continue;
        }
        out.push_back(c);
    }
    return out;
}

inline void dispatch_os_notification(const std::string& message) {
    std::string escaped = escape_for_quotes(message);
#ifdef __APPLE__
    std::string cmd = "osascript -e 'display notification \"" + escaped +
                      "\" with title \"tuisic\"' >/dev/null 2>&1 &";
    system(cmd.c_str());
#else
    std::string cmd = "notify-send \"tuisic\" \"" + escaped + "\" >/dev/null 2>&1 &";
    system(cmd.c_str());
#endif
}

inline void send(const std::string& message) {
    // Check if config is initialized
    if (g_config == nullptr) {
        dispatch_os_notification(message);
        return;
    }

    // Check config setting
    if (g_config->get_notifications_enabled()) {
        dispatch_os_notification(message);
    }
}

inline void send_download_complete(const std::string& track_name) {
    send("Download completed: " + track_name);
}

inline void send_download_failed(const std::string& error) {
    send("Download failed: " + error);
}

inline void send_download_started(const std::string& track_name) {
    send("Started downloading: " + track_name);
}

inline void send_url_copied() {
    send("URL copied to clipboard");
}

inline void send_daemon_started() {
    send("tuisic daemon started");
}

} // namespace notifications
