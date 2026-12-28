#pragma once

#include "ajuste.h"
#include "mako.h"
#include "video_profile.h"

namespace fgmenu {

inline bool missingVideoHost(const std::map<std::string, std::string> &settings) {
  const auto model = settings.find("fg_video_modelo");
  return model != settings.end() && model->second == "mako" && !mako::generadorInstalado();
}

// Opening the menu never replaces an unavailable provider. Only powering
// Weft on or choosing its multiplier saves the new model, in the same write.
inline bool editVideoPower(bool youtube, bool on, int multiplier, std::string *error) {
  std::map<std::string, std::string> values;
  if (on && missingVideoHost(ajuste::leerServeConf())) values["fg_video_modelo"] = "weft";
  if (youtube) {
    values[videoprofile::kFrames] = on ? std::to_string(multiplier) : "0";
    values[videoprofile::kFramesLast] = std::to_string(multiplier);
  } else {
    values["fg_video_activo"] = on ? "si" : "no";
    if (multiplier > 0) values["fg_video"] = std::to_string(multiplier);
  }
  return ajuste::fijarEnServeConf(values, error);
}

}  // namespace fgmenu
