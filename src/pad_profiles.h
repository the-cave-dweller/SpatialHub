#pragma once

#include "ajuste.h"
#include "gamepad.h"

#include <array>
#include <sstream>
#include <string>

namespace padprofiles {

enum View { Desktop, Video, Game, kViews };

constexpr std::array<pad::Button, 16> kRemappable = {pad::A, pad::B, pad::X, pad::Y, pad::LB, pad::RB, pad::LT, pad::RT,
    pad::View, pad::Menu, pad::L3, pad::R3, pad::Up, pad::Down, pad::Left, pad::Right};

inline const char *key(View view) {
  constexpr const char *keys[] = {"mando_mapa_escritorio", "mando_mapa_video", "mando_mapa_juego"};
  return keys[view];
}

inline pad::Bindings parse(const std::string &text) {
  pad::Bindings bindings;
  std::array<bool, pad::kButtons> seen{};
  std::istringstream in(text);
  for (int action = 0; action < pad::kButtons; ++action) {
    std::string token;
    if (!(in >> token)) return {};
    const int button = pad::fromName(token);
    if (button < 0 || seen[button] || (pad::Bindings::reserved(action) != pad::Bindings::reserved(button)) ||
        (pad::Bindings::reserved(action) && action != button)) return {};
    bindings.input[action] = static_cast<pad::Button>(button);
    seen[button] = true;
  }
  std::string extra;
  if (in >> extra) return {};
  return bindings;
}

inline std::string encode(const pad::Bindings &mapping) {
  std::string result;
  for (pad::Button button : mapping.input) {
    if (!result.empty()) result += ' ';
    result += pad::name(button);
  }
  return result;
}

using Profiles = std::array<pad::Bindings, kViews>;

inline Profiles fromSettings(const std::map<std::string, std::string> &settings) {
  Profiles profiles;
  for (int i = 0; i < kViews; ++i) {
    const auto it = settings.find(key(static_cast<View>(i)));
    if (it != settings.end()) profiles[i] = parse(it->second);
  }
  return profiles;
}

inline Profiles load() { return fromSettings(ajuste::leerServeConf()); }

inline bool save(View view, const pad::Bindings &mapping, std::string *error) {
  return ajuste::fijarEnServeConf(key(view), encode(mapping), error);
}

}  // namespace padprofiles
