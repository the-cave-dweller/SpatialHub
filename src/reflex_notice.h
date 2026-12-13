#pragma once

#include <fcntl.h>
#include <unistd.h>

#include <charconv>
#include <filesystem>
#include <map>
#include <string>

#include "json_mini.h"
#include "util.h"

namespace reflexnotice {
inline constexpr char kGame[] = "1091500";
inline constexpr char kSettings[] = "/drive_c/users/steamuser/AppData/Local/CD Projekt Red/Cyberpunk 2077/UserSettings.json";

inline long sourcePid(const std::map<std::string, std::string> &state) {
  auto value = [&](const char *key) {
    const auto it = state.find(key);
    return it == state.end() ? std::string() : it->second;
  };
  const std::string mode = value("game_reflex");
  if ((mode != "on" && mode != "boost") || value("game_reflex_split") != "1" || strLower(value("fg_exe")) != "cyberpunk2077.exe") return 0;
  const std::string text = value("game_reflex_pid");
  long pid = 0;
  const auto result = std::from_chars(text.data(), text.data() + text.size(), pid);
  return result.ec == std::errc() && result.ptr == text.data() + text.size() && pid > 1 ? pid : 0;
}

// Read only the current values under their actual groups. Older or inconsistent settings leave the hint hidden.
inline bool compatibleSettings(const std::string &text) {
  json::Value doc;
  if (!json::parse(text, doc)) return false;
  const json::Value *groups = doc.get("data");
  if (!groups || !groups->isArray()) return false;
  bool reflex = false, frameGenerationOff = false, dlssOff = false;
  for (const auto &group : groups->items) {
    const std::string name = group.text("group_name");
    const auto *options = group.get("options");
    if (!options || !options->isArray()) continue;
    for (const auto &option : options->items) {
      const auto key = option.text("name");
      const auto *value = option.get("value");
      if (name == "/video/display" && key == "ReflexMode") {
        if (reflex || !value || value->kind != json::Value::String || (value->s != "Enabled" && value->s != "Enabled + Boost")) return false;
        reflex = true;
      }
      if (name != "/graphics/presets") continue;
      if (key == "FrameGeneration") {
        if (frameGenerationOff || !value || value->kind != json::Value::String || value->s != "Off") return false;
        frameGenerationOff = true;
      } else if (key == "DLSSFrameGen" || key == "FSR3_FrameGeneration" || key == "FSR4_FrameGeneration" || key == "XESS_FrameGeneration") {
        if (!value || value->kind != json::Value::Bool || value->b) return false;
        if (key == "DLSSFrameGen") {
          if (dlssOff) return false;
          dlssOff = true;
        }
      }
    }
  }
  return reflex && frameGenerationOff && dlssOff;
}

inline bool claim(const std::string &path) {
  std::error_code ignored;
  std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ignored);
  const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
  if (fd < 0) return false;
  ::close(fd);
  return true;
}
}  // namespace reflexnotice
