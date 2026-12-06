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

// How near the stick is to a button, from 0 to 1: full when it points straight at it and pushed out, nothing from the next
// button's direction (45 degrees away) or with the stick at rest.
inline float proximity(const Entry &entry, float x, float y) {
  const float length = std::hypot(x, y);
  if (length < 1e-4f) return 0.0f;
  const float cosine = std::fmin(1.0f, std::fmax(-1.0f, (entry.x * x + entry.y * y) / length));
  const float aligned = std::fmax(0.0f, 1.0f - std::acos(cosine) / 0.78539816f);
  const float push = std::fmin(1.0f, std::fmax(0.0f, (length - 0.12f) / 0.58f));
  return aligned * push * push * (3.0f - 2.0f * push);
}

struct State {
  bool visible = false, media = false, steam = false;
  Action selected = Action::None;
  bool exclusionAvailable = false, excluded = false, videoFormatAvailable = false;
  bool frameGenAvailable = false, fpsOn = false, placementAvailable = false;
  // The left stick as read, for the dot that follows it and the glow of the buttons it nears.
  float stickX = 0.0f, stickY = 0.0f;
  // The launcher is fading out before its surface goes.
  bool closing = false;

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
