#pragma once

#include "gamepad.h"
#include <cmath>
#include <cstdio>
#include <map>
#include <sstream>
#include <string>

namespace padlauncher {

/* (3.0.42) Overview, Screenshot and PlayPause fill the slots the desktop and a 2D video left empty (KDE's own global shortcuts) */
enum class Action { None, Hub, Pill, Effects, Desktop, Debug, Steam, Exclude3D, VideoFormat, FrameGen, Fps, WindowPlacement, Overview, Screenshot,
                    PlayPause, RecenterFace, VmGuide,
                    Resume, Play, Library, Display, Settings, Controller, Integrations, Background, Plugins, Smooth,
                    Offload, Neural, Camera, Interface, Program, Smoke, Upscaling, Console, ExitConsole, SteamStore, BigPicture, SteamFriends, Stores, Filter, Accounts, Account, MoveHub, Count };

// The desktop and games start on the wheel. Explicit Console requests
// and video playback keep their own direct entry points.
inline bool wheelFirst(bool game, bool media, bool console) {
  return !console && (game || !media);
}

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
    {Action::WindowPlacement, -1, 0}, {Action::Overview, diagonal, -diagonal}, {Action::Screenshot, diagonal, diagonal},
    {Action::PlayPause, -1, 0}, {Action::RecenterFace, -1, 0}, {Action::VmGuide, -1, 0}};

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

// Where the launcher sits on its screen, as a fraction of the room it has to move in: 0,0 is the top left corner and 1,1 the
// bottom right one, where it has always been. A fraction survives a change of resolution or scale.
struct Position {
  float x = 1.0f, y = 1.0f;
};

inline Position clampPosition(Position p) {
  const auto one = [](float v) { return std::isfinite(v) ? std::fmin(1.0f, std::fmax(0.0f, v)) : 1.0f; };
  return {one(p.x), one(p.y)};
}

// The right stick carries the launcher: nothing inside the dead zone, then faster the further it is pushed (up to
// kMoveSpeed points per second). `travelW` and `travelH` are the room it has, in points.
inline constexpr float kMoveDeadZone = 0.20f, kMoveSpeed = 1100.0f;
inline bool moving(float stickX, float stickY) { return std::hypot(stickX, stickY) > kMoveDeadZone; }
inline Position movePosition(Position p, float stickX, float stickY, float seconds, float travelW, float travelH) {
  const float length = std::hypot(stickX, stickY);
  if (length <= kMoveDeadZone || seconds <= 0.0f) return clampPosition(p);
  const float push = std::fmin(1.0f, (length - kMoveDeadZone) / (1.0f - kMoveDeadZone));
  const float step = kMoveSpeed * push * (0.25f + 0.75f * push) * std::fmin(seconds, 0.1f) / length;
  if (travelW > 1.0f) p.x += stickX * step / travelW;
  if (travelH > 1.0f) p.y += stickY * step / travelH;
  return clampPosition(p);
}

// The positions kept for each monitor: a line with its key and the two fractions.
inline std::map<std::string, Position> parsePositions(const std::string &text) {
  std::map<std::string, Position> out;
  std::stringstream lines(text);
  for (std::string line; std::getline(lines, line);) {
    std::stringstream fields(line);
    std::string key;
    Position p;
    if (fields >> key >> p.x >> p.y && std::isfinite(p.x) && std::isfinite(p.y)) out[key] = clampPosition(p);
  }
  return out;
}

inline std::string formatPositions(const std::map<std::string, Position> &all) {
  std::string out;
  char line[64];
  for (const auto &one : all) {
    if (one.first.empty() || one.first.find_first_of(" \t\n") != std::string::npos) continue;
    std::snprintf(line, sizeof line, " %.4f %.4f\n", (double)one.second.x, (double)one.second.y);
    out += one.first + line;
  }
  return out;
}

// What the open launcher covers, told to the other surfaces so they step aside: its screen, its centre and its radius as
// fractions of the screen's width (x) and height (y and the radius), and the process that wrote it.
struct Area {
  std::string output;
  float x = 0.0f, y = 0.0f, radius = 0.0f;
  long pid = 0;
};

inline std::string formatArea(const Area &area) {
  char numbers[96];
  std::snprintf(numbers, sizeof numbers, " %.4f %.4f %.4f %ld\n", (double)area.x, (double)area.y, (double)area.radius, area.pid);
  return (area.output.empty() ? std::string("-") : area.output) + numbers;
}

inline bool parseArea(const std::string &text, Area *area) {
  std::stringstream fields(text);
  Area read;
  if (!(fields >> read.output >> read.x >> read.y >> read.radius >> read.pid)) return false;
  if (!std::isfinite(read.x) || !std::isfinite(read.y) || !(read.radius > 0.0f) || read.radius > 2.0f || read.pid <= 1) return false;
  if (read.output == "-") read.output.clear();
  *area = read;
  return true;
}

// How much of a box the launcher's disc covers, for fading that box: 0 while the disc is `soft` points or more away from it,
// 1 once it touches it. Everything in the same points.
inline float cover(float cx, float cy, float radius, float x, float y, float w, float h, float soft = 36.0f) {
  if (w <= 0.0f || h <= 0.0f || radius <= 0.0f) return 0.0f;
  const float dx = std::fmax(std::fmax(x - cx, 0.0f), cx - (x + w)), dy = std::fmax(std::fmax(y - cy, 0.0f), cy - (y + h));
  const float gap = std::hypot(dx, dy) - radius;
  const float k = std::fmin(1.0f, std::fmax(0.0f, 1.0f - gap / std::fmax(1.0f, soft)));
  return k * k * (3.0f - 2.0f * k);
}

struct State {
  bool visible = false, media = false, steam = false;
  Action selected = Action::None;
  bool exclusionAvailable = false, excluded = false, videoFormatAvailable = false;
  bool frameGenAvailable = false, fpsOn = false, placementAvailable = false;
  bool game = false, recenterDot = false, recenterDone = false;
  bool kdeShortcuts = false;   /* (3.0.42) KDE's global shortcuts can be run (kde_shortcuts.h) */
  bool vmGuide = false;        /* (3.6.2) the game in front is a Windows VM whose pads go through vm-device-bridge: Windows' Xbox button */
  // The stick that aims (the left one) as read, for the dot that follows it and the glow of the buttons it nears.
  float stickX = 0.0f, stickY = 0.0f;
  // Where it sits (see Position), and whether the arrows that say it can be moved are up.
  float posX = 1.0f, posY = 1.0f;
  bool moveHint = false;
  // The launcher is fading out before its surface goes.
  bool closing = false;
  // (3.0.14) Not the launcher: the pulse that points at where it opens, when a game starts (wheel_pulse.h), `pulseT` seconds in.
  bool pulse = false;
  float pulseT = 0.0f;

  bool shows(Action a) const {
    if (a == Action::Exclude3D) return !media && exclusionAvailable;
    if (a == Action::VideoFormat) return media && videoFormatAvailable && !steam;
    if (a == Action::FrameGen) return media && frameGenAvailable;
    if (a == Action::Fps) return media;
    if (a == Action::WindowPlacement) return !media && !steam && placementAvailable;
    if (a == Action::Overview || a == Action::Screenshot) return !media && kdeShortcuts;
    if (a == Action::RecenterFace) return game;
    if (a == Action::VmGuide) return game && vmGuide && !steam;
    if (a == Action::PlayPause) return !game && media && kdeShortcuts && !steam && !videoFormatAvailable;
    return a == Action::Steam ? steam : a == Action::Pill ? media : true;
  }

  Entry positionOf(Entry entry) const {
    // Steam (or Windows' Xbox button over a VM) and recenter share the left sector when both shortcuts are available.
    const bool shared = steam || vmGuide;
    if (game && shared && (entry.action == Action::Steam || entry.action == Action::VmGuide || entry.action == Action::RecenterFace)) {
      entry.x = -0.965926f;
      entry.y = entry.action == Action::RecenterFace ? 0.258819f : -0.258819f;
    }
    return entry;
  }

  Action aim(float x, float y) const {
    const float length = std::hypot(x, y);
    if (length < 0.34f) return selected;
    Action best = Action::None;
    float nearest = 0.88f;
    for (const auto &base : entries) {
      const auto entry = positionOf(base);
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
