#pragma once

#include "media_volume.h"

#include <string>
#include <string_view>

namespace lockscreen {

inline constexpr char kPackage[] = "org.spatialhub.lockscreen";

enum class Source { Video, Screensaver };

struct Settings {
  bool enabled = false;
  Source source = Source::Video;
  std::string videoPath;
  bool sound = false;
  int volume = media_volume::initial;
  std::string screensaver;
};

// The locker has one wallpaper configuration for the whole Plasma session.
bool available();
bool supportsScreensaver(std::string_view id);
Settings read();
bool apply(const Settings &settings, std::string *error = nullptr);
// Restore the previous wallpaper only while SpatialHub still owns the selection.
bool restore(std::string *error = nullptr);

}  // namespace lockscreen
