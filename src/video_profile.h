#pragma once

#include <map>
#include <string>
#include <string_view>

namespace videoprofile {

inline constexpr const char *kStrength = "youtube_relieve_fuerza";
inline constexpr const char *kUpscale = "youtube_reescalado";
inline constexpr const char *kFrames = "youtube_fg_video";

// Browser titles put the site after the page title and, optionally, before the browser name.
inline bool youtubeTitle(std::string_view title) {
  const auto site = title.rfind(" - YouTube");
  if (site == title.npos || site == 0) return false;
  const auto suffix = title.substr(site + std::string_view(" - YouTube").size());
  return suffix.empty() || suffix.rfind(" — ", 0) == 0 || suffix.rfind(" - ", 0) == 0;
}

inline void applyYoutube(std::map<std::string, std::string> &config) {
  if (const auto upscale = config.find(kUpscale); upscale != config.end()) {
    if (upscale->second == "si" || upscale->second == "no") config["reescalado"] = upscale->second;
  }
  if (const auto frames = config.find(kFrames); frames != config.end()) {
    const std::string &value = frames->second;
    if (value == "0") config["fg_video_activo"] = "no";
    else if (value == "2" || value == "3" || value == "4") {
      config["fg_video_activo"] = "si";
      config["fg_video"] = value;
    }
  }
}

}  // namespace videoprofile
