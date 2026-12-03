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

inline std::string_view withoutNotificationCount(std::string_view windowTitle) {
  // Some sites put a notification count before the tab title.
  if (!windowTitle.empty() && windowTitle.front() == '(') {
    const auto end = windowTitle.find(") ");
    if (end != windowTitle.npos && end > 1 && windowTitle.substr(1, end - 1).find_first_not_of("0123456789") == windowTitle.npos)
      windowTitle.remove_prefix(end + 2);
  }
  return windowTitle;
}

inline bool matchesBrowserPlayback(std::string_view windowTitle, std::string_view mediaTitle, std::string_view status) {
  if (mediaTitle.empty() || (status != "Playing" && status != "Paused")) return false;
  windowTitle = withoutNotificationCount(windowTitle);
  if (windowTitle.rfind(mediaTitle, 0) != 0) return false;
  const auto suffix = windowTitle.substr(mediaTitle.size());
  return suffix.empty() || suffix.rfind(" - ", 0) == 0 || suffix.rfind(" — ", 0) == 0;
}

inline bool matchesYoutubePlayback(std::string_view windowTitle, std::string_view mediaTitle, std::string_view status) {
  if (!youtubeTitle(windowTitle) || !matchesBrowserPlayback(windowTitle, mediaTitle, status)) return false;
  windowTitle = withoutNotificationCount(windowTitle);
  return windowTitle.substr(0, windowTitle.rfind(" - YouTube")) == mediaTitle;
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
