#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

namespace videoprofile {

inline constexpr const char *kStrength = "youtube_relieve_fuerza";
inline constexpr const char *kUpscale = "youtube_reescalado";
inline constexpr const char *kFrames = "youtube_fg_video";
// The multiplier kept while YouTube's generation is off ("0" in kFrames), restored by the power button.
inline constexpr const char *kFramesLast = "youtube_fg_video_last";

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

enum class BrowserPlayback { Unavailable, Hidden, Visible };

inline BrowserPlayback browserPlayback(std::string_view windowTitle, std::string_view status,
                                       std::optional<std::string_view> mediaTitle) {
  if (status == "Stopped") return BrowserPlayback::Hidden;
  if ((status != "Playing" && status != "Paused") || !mediaTitle) return BrowserPlayback::Unavailable;
  return matchesBrowserPlayback(windowTitle, *mediaTitle, status) ? BrowserPlayback::Visible : BrowserPlayback::Hidden;
}

struct BrowserPlaybackSource {
  std::string window, app, title, sourceOutput, viewerOutput;
  uint32_t pid = 0;

  bool operator==(const BrowserPlaybackSource &other) const {
    return std::tie(window, app, title, sourceOutput, viewerOutput, pid) ==
           std::tie(other.window, other.app, other.title, other.sourceOutput, other.viewerOutput, other.pid);
  }
};

class BrowserPlaybackWatch {
public:
  bool follow(BrowserPlaybackSource source) {
    if (source_ == source) return false;
    source_ = std::move(source);
    lastVisibleAt_ = -1.0;
    ++generation_;
    return true;
  }

  uint64_t generation() const { return generation_; }

  void observe(uint64_t generation, BrowserPlayback result, double requestedAt) {
    if (generation != generation_) return;
    if (result == BrowserPlayback::Visible) lastVisibleAt_ = requestedAt;
    if (result == BrowserPlayback::Hidden) lastVisibleAt_ = -1.0;
  }

  bool visible(double now) const {
    // With one probe per second, three seconds allow retries without extending the last confirmation indefinitely.
    return lastVisibleAt_ >= 0.0 && now - lastVisibleAt_ < 3.0;
  }

private:
  BrowserPlaybackSource source_;
  uint64_t generation_ = 0;
  double lastVisibleAt_ = -1.0;
};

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
    if (value == "0") {
      config["fg_video_activo"] = "no";
      if (const auto last = config.find(kFramesLast); last != config.end()) {
        const std::string &kept = last->second;
        if (kept == "2" || kept == "3" || kept == "4" || kept == "5" || kept == "6") config["fg_video"] = kept;
      }
    }
    else if (value == "2" || value == "3" || value == "4" || value == "5" || value == "6") {   /* (2.7.5) x5 and x6 are Weft's */
      config["fg_video_activo"] = "si";
      config["fg_video"] = value;
    }
  }
}

}  // namespace videoprofile
