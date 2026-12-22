#pragma once

#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <rapidjson/document.h>
#include <rapidjson/prettywriter.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>
#include "../../common/paths.hpp"

class Config {
private:
  rapidjson::Document config;
  std::string config_path;
  mutable std::mutex config_mutex;

  void create_default_config() {
    config.SetObject();
    auto &allocator = config.GetAllocator();

    rapidjson::Value downloads(rapidjson::kObjectType);
    std::string default_music_path = paths::get_music_dir();
    downloads.AddMember("path",
                        rapidjson::Value(default_music_path.c_str(), allocator),
                        allocator);
    downloads.AddMember("format", "mp3", allocator);
    downloads.AddMember("quality", "best", allocator);
    config.AddMember("downloads", downloads, allocator);

    rapidjson::Value local_music(rapidjson::kObjectType);
    local_music.AddMember(
        "path", rapidjson::Value(default_music_path.c_str(), allocator),
        allocator);
    config.AddMember("local_music", local_music, allocator);

    /* // Downloads section */
    /* rapidjson::Value downloads(rapidjson::kObjectType); */
    /* downloads.AddMember("path", rapidjson::Value((std::string(getenv("HOME"))
     * + "/Music").c_str(), allocator), allocator); */
    /* downloads.AddMember("format", "mp3", allocator); */
    /* downloads.AddMember("quality", "best", allocator); */
    /* config.AddMember("downloads", downloads, allocator); */

    // Player section
    rapidjson::Value player(rapidjson::kObjectType);
    player.AddMember("volume", 100, allocator);
    player.AddMember("subtitle_enabled", true, allocator);
    player.AddMember("repeat_enabled", false, allocator);
    
    // MPV-specific settings
    rapidjson::Value mpv_options(rapidjson::kObjectType);
    mpv_options.AddMember("video", "no", allocator);
    mpv_options.AddMember("audio-display", "no", allocator);
    mpv_options.AddMember("terminal", "no", allocator);
    mpv_options.AddMember("quiet", "yes", allocator);
    mpv_options.AddMember("sub-auto", "fuzzy", allocator);
    mpv_options.AddMember("sub-codepage", "UTF-8", allocator);
    
    // Platform-specific audio output defaults
#ifdef _WIN32
    mpv_options.AddMember("ao", "wasapi", allocator);
#elif defined(__APPLE__)
    mpv_options.AddMember("ao", "coreaudio", allocator);
#else
    mpv_options.AddMember("ao", "pulse", allocator);
#endif
    
    player.AddMember("mpv_options", mpv_options, allocator);
    config.AddMember("player", player, allocator);

    // UI section
    rapidjson::Value ui(rapidjson::kObjectType);
    ui.AddMember("theme", "dark", allocator);
    ui.AddMember("show_notifications", true, allocator);
    ui.AddMember("notification_timeout", 3000, allocator);
    config.AddMember("ui", ui, allocator);

    // Cache section
    rapidjson::Value cache(rapidjson::kObjectType);
    cache.AddMember("enabled", true, allocator);
    cache.AddMember("max_size_mb", 100, allocator);
    std::string cache_path = paths::get_cache_dir();
    cache.AddMember("path", rapidjson::Value(cache_path.c_str(), allocator), allocator);
    config.AddMember("cache", cache, allocator);

    // Discord RPC section
    rapidjson::Value discord(rapidjson::kObjectType);
    discord.AddMember("enabled", true, allocator);
    discord.AddMember("client_id", "1439898170594299914", allocator);
    config.AddMember("discord_rpc", discord, allocator);

    // Create directories if they don't exist
    /* std::filesystem::create_directories( */
    /*     std::filesystem::path(get_download_path()).parent_path() */
    /* ); */
    // Create necessary directories
    paths::ensure_directory_exists(default_music_path);
    paths::ensure_directory_exists(cache_path);

    save_config();
  }

  void save_config() {
    rapidjson::StringBuffer buffer;
    rapidjson::PrettyWriter<rapidjson::StringBuffer> writer(buffer);
    config.Accept(writer);

    std::ofstream file(config_path);
    file << buffer.GetString() << std::endl;
  }

  std::string get_string_value(const char *section, const char *key,
                               const std::string &default_value = "") const {
    if (config.HasMember(section) && config[section].HasMember(key) &&
        config[section][key].IsString()) {
      return config[section][key].GetString();
    }
    return default_value;
  }

  bool get_bool_value(const char *section, const char *key,
                      bool default_value = false) const {
    if (config.HasMember(section) && config[section].HasMember(key) &&
        config[section][key].IsBool()) {
      return config[section][key].GetBool();
    }
    return default_value;
  }

  int get_int_value(const char *section, const char *key,
                    int default_value = 0) const {
    if (config.HasMember(section) && config[section].HasMember(key) &&
        config[section][key].IsInt()) {
      return config[section][key].GetInt();
    }
    return default_value;
  }

  bool ensure_default_sections() {
    bool modified = false;
    auto &allocator = config.GetAllocator();
    std::string default_music_path = paths::get_music_dir();
    std::string cache_path = paths::get_cache_dir();

    if (!config.HasMember("downloads") || !config["downloads"].IsObject()) {
      rapidjson::Value downloads(rapidjson::kObjectType);
      downloads.AddMember(
          "path", rapidjson::Value(default_music_path.c_str(), allocator),
          allocator);
      downloads.AddMember("format", "mp3", allocator);
      downloads.AddMember("quality", "best", allocator);
      config.AddMember("downloads", downloads, allocator);
      modified = true;
    }

    if (!config.HasMember("local_music") || !config["local_music"].IsObject()) {
      rapidjson::Value local_music(rapidjson::kObjectType);
      local_music.AddMember(
          "path", rapidjson::Value(default_music_path.c_str(), allocator),
          allocator);
      config.AddMember("local_music", local_music, allocator);
      modified = true;
    }

    if (!config.HasMember("player") || !config["player"].IsObject()) {
      rapidjson::Value player(rapidjson::kObjectType);
      player.AddMember("volume", 100, allocator);
      player.AddMember("subtitle_enabled", true, allocator);
      player.AddMember("repeat_enabled", false, allocator);

      rapidjson::Value mpv_options(rapidjson::kObjectType);
      mpv_options.AddMember("video", "no", allocator);
      mpv_options.AddMember("audio-display", "no", allocator);
      mpv_options.AddMember("terminal", "no", allocator);
      mpv_options.AddMember("quiet", "yes", allocator);
      mpv_options.AddMember("sub-auto", "fuzzy", allocator);
      mpv_options.AddMember("sub-codepage", "UTF-8", allocator);
#ifdef _WIN32
      mpv_options.AddMember("ao", "wasapi", allocator);
#elif defined(__APPLE__)
      mpv_options.AddMember("ao", "coreaudio", allocator);
#else
      mpv_options.AddMember("ao", "pulse", allocator);
#endif
      player.AddMember("mpv_options", mpv_options, allocator);
      config.AddMember("player", player, allocator);
      modified = true;
    }

    if (!config.HasMember("ui") || !config["ui"].IsObject()) {
      rapidjson::Value ui(rapidjson::kObjectType);
      ui.AddMember("theme", "dark", allocator);
      ui.AddMember("show_notifications", true, allocator);
      ui.AddMember("notification_timeout", 3000, allocator);
      config.AddMember("ui", ui, allocator);
      modified = true;
    }

    if (!config.HasMember("cache") || !config["cache"].IsObject()) {
      rapidjson::Value cache(rapidjson::kObjectType);
      cache.AddMember("enabled", true, allocator);
      cache.AddMember("max_size_mb", 100, allocator);
      cache.AddMember("path", rapidjson::Value(cache_path.c_str(), allocator),
                      allocator);
      config.AddMember("cache", cache, allocator);
      modified = true;
    }

    if (!config.HasMember("discord_rpc") || !config["discord_rpc"].IsObject()) {
      rapidjson::Value discord(rapidjson::kObjectType);
      discord.AddMember("enabled", true, allocator);
      discord.AddMember("client_id", "1439898170594299914", allocator);
      config.AddMember("discord_rpc", discord, allocator);
      modified = true;
    }

    return modified;
  }

public:
  Config(const std::string &path = "")
      : config_path(path.empty() ? (paths::get_config_dir() + "/config.json") : path) {
    try {
      // Create config directory if it doesn't exist
      paths::ensure_directory_exists(
          std::filesystem::path(config_path).parent_path().string());

#ifdef __APPLE__
      // Migrate legacy macOS config from ~/Library/Application Support/tuisic/config.json if needed
      if (!std::filesystem::exists(config_path)) {
        const char *home = getenv("HOME");
        if (home) {
          std::string legacy_path = std::string(home) +
                                    "/Library/Application Support/tuisic/config.json";
          if (std::filesystem::exists(legacy_path)) {
            std::error_code ec;
            std::filesystem::copy_file(legacy_path, config_path, ec);
          }
        }
      }
#endif

      // Try to read existing config
      std::ifstream file(config_path);
      if (file.good()) {
        std::string json_str((std::istreambuf_iterator<char>(file)),
                             std::istreambuf_iterator<char>());

        if (config.Parse(json_str.c_str()).HasParseError() ||
            !config.IsObject()) {
          throw std::runtime_error("Invalid config file format");
        }
        if (ensure_default_sections()) {
          save_config();
        }
      } else {
        create_default_config();
      }
    } catch (const std::exception &e) {
      std::cerr << "Config error: " << e.what() << std::endl;
      create_default_config();
    }
  }


  std::string get_download_path() const {
    return get_string_value("downloads", "path", std::string(getenv("HOME"))
    + "/Music"); 
    /* return get_string_value("downloads", "path"); */
          /* std::lock_guard<std::mutex> lock(config_mutex); */
        
        /* try { */
          /*   if (config.HasMember("downloads") && */ 
          /*       config["downloads"].HasMember("path") && */ 
          /*       config["downloads"]["path"].IsString()) { */
                
          /*       std::string path = config["downloads"]["path"].GetString(); */
                
          /*       // Ensure the directory exists */
          /*       if (!fs::exists(path)) { */
          /*           fs::create_directories(path); */
          /*       } */
          /*       return path; */
          /*   } */
            
          /*   // Fallback to default path if config value is invalid */
          /*   std::string default_path = std::string(getenv("HOME") ? getenv("HOME") : "/tmp") + "/Music"; */
          /*   fs::create_directories(default_path); */
          /*   return default_path; */
            
        /* } catch (const std::exception& e) { */
          /*   std::cerr << "Error in get_download_path: " << e.what() << std::endl; */
          /*   // Return a safe fallback path */
          /*   return "/tmp"; */
        /* } */
  }

  std::string get_download_format() const {
    return get_string_value("downloads", "format", "mp3");
  }

  std::string get_local_music_path() const {
    return get_string_value("local_music", "path", paths::get_music_dir());
  }

  bool get_subtitle_enabled() const {
    return get_bool_value("player", "subtitle_enabled", true);
  }

  bool get_repeat_enabled() const {
    return get_bool_value("player", "repeat_enabled", false);
  }

  int get_volume() const { return get_int_value("player", "volume", 100); }

  bool get_notifications_enabled() const {
    return get_bool_value("ui", "show_notifications", true);
  }

  // MPV settings getters
  std::string get_mpv_option(const std::string& option, const std::string& default_value = "") const {
    std::lock_guard<std::mutex> lock(config_mutex);
    if (config.HasMember("player") && config["player"].HasMember("mpv_options") &&
        config["player"]["mpv_options"].HasMember(option.c_str()) &&
        config["player"]["mpv_options"][option.c_str()].IsString()) {
      return config["player"]["mpv_options"][option.c_str()].GetString();
    }
    return default_value;
  }

  std::string get_audio_output() const {
#ifdef _WIN32
    return get_mpv_option("ao", "wasapi");
#elif defined(__APPLE__)
    return get_mpv_option("ao", "coreaudio");
#else
    return get_mpv_option("ao", "pulse");
#endif
  }

  std::string get_data_dir() const {
    return paths::get_data_dir();
  }

  // Discord RPC settings getters
  bool get_discord_enabled() const {
    return get_bool_value("discord_rpc", "enabled", true);
  }

  std::string get_discord_client_id() const {
    return get_string_value("discord_rpc", "client_id", "1439898170594299914");
  }

  void set_download_path(const std::string &path) {
    if (config.HasMember("downloads")) {
      config["downloads"]["path"].SetString(path.c_str(),
                                            config.GetAllocator());
      save_config();
    }
  }
};
