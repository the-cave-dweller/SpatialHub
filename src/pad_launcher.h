#pragma once

#include "gamepad.h"
#include <cmath>

namespace padlauncher {

enum class Action { None, Hub, Pill, Effects, Desktop, Debug, Steam, Exclude3D, VideoFormat, FrameGen, Fps, WindowPlacement };

enum class SteamExit { Wait, Leave, Toggle };

inline SteamExit steamExit(pad::GuideTap &tap, const pad::Event &event, bool hubGuide) {
  if (!tap.step(event, true)) return SteamExit::Wait;
  return event.button == pad::B || hubGuide ? SteamExit::Toggle : SteamExit::Leave;
}

// The service reads this result only from the desktop launcher it started.
inline constexpr int kWindowPlacementExit = 73;

struct Entry {
  Action action;
  float x, y;
};

inline constexpr float diagonal = 0.70710678f;
inline constexpr Entry entries[] = {{Action::Hub, 0, -1}, {Action::Pill, diagonal, -diagonal}, {Action::Effects, 1, 0},
    {Action::Exclude3D, -diagonal, -diagonal}, {Action::Fps, -diagonal, -diagonal}, {Action::FrameGen, diagonal, diagonal},
    {Action::Desktop, 0, 1}, {Action::Debug, -diagonal, diagonal}, {Action::Steam, -1, 0}, {Action::VideoFormat, -1, 0},
    {Action::WindowPlacement, -1, 0}};

struct State {
  bool visible = false, media = false, steam = false;
  Action selected = Action::None;
  bool exclusionAvailable = false, excluded = false, videoFormatAvailable = false;
  bool frameGenAvailable = false, fpsOn = false, placementAvailable = false;

  bool shows(Action a) const {
    if (a == Action::Exclude3D) return !media && exclusionAvailable;
    if (a == Action::VideoFormat) return media && videoFormatAvailable && !steam;
    if (a == Action::FrameGen) return media && frameGenAvailable;
    if (a == Action::Fps) return media;
    if (a == Action::WindowPlacement) return !media && !steam && placementAvailable;
    return a == Action::Steam ? steam : a == Action::Pill ? media : true;
  }

  Action aim(float x, float y) const {
    const float length = std::hypot(x, y);
    if (length < 0.34f) return selected;
    Action best = Action::None;
    float nearest = 0.88f;
    for (const auto &entry : entries) {
      if (!shows(entry.action)) continue;
      const float score = (entry.x * x + entry.y * y) / length;
      if (score <= nearest) continue;
      nearest = score;
      best = entry.action;
    }
    return best;
  }
};

}  // namespace padlauncher
