#pragma once

#include <cmath>

namespace padlauncher {

enum class Action { None, Hub, Pill, Effects, Desktop, Debug, Steam };

struct Entry {
  Action action;
  float x, y;
};

inline constexpr float diagonal = 0.70710678f;
inline constexpr Entry entries[] = {{Action::Hub, 0, -1}, {Action::Pill, diagonal, -diagonal}, {Action::Effects, 1, 0},
    {Action::Desktop, 0, 1}, {Action::Debug, -diagonal, diagonal}, {Action::Steam, -1, 0}};

struct State {
  bool visible = false, media = false, steam = false;
  Action selected = Action::None;

  bool shows(Action a) const { return a == Action::Steam ? steam : a == Action::Pill ? media : true; }

  Action aim(float x, float y) const {
    const float length = std::hypot(x, y);
    if (length < 0.34f) return selected;
    Action best = Action::None;
    float nearest = 0.88f;
    for (const auto &entry : entries) {
      const float score = (entry.x * x + entry.y * y) / length;
      if (score <= nearest) continue;
      nearest = score;
      best = entry.action;
    }
    return shows(best) ? best : Action::None;
  }
};

}  // namespace padlauncher
