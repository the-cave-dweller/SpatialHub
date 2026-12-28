/* desk3d.h — (2.0, in the making) Full 3D mode: the whole desktop in 3D, each window at its depth. Rodolfo: «añade un 3d desktop mode que traiga
   a foco cada ventana dependiendo su foco, aprovecha el tilt de cabeza para poder ofrecer profundidad entre ventanas, asi te mantienes como un
   servicio permanente y no cambias focos en todo momento».

   Here, only where each window goes. The one with the focus is on the plane of the screen, where what is seen and where it is clicked are the
   same place; the others go behind, in the order they are stacked, and the wallpaper behind them all. The panels and what is always on top stay
   on the plane. A change of focus is not a jump: each window travels to its new depth. With that, a map of depth (near = 1) painted with their
   rectangles, which the viewer's converter takes as it takes a game's; and the head moves what is behind against what is on the plane.
   The picture is the capture of the whole screen without our own window (WindowCapture::startOutput, exclude_from_capture): MEASURED on
   1 Dec in a separate KWin 6.8, with a window excluded what is under it comes out, menus and panels included.

   What a window shows may have a depth of its own. «considera que debe percibir la profundidad de los videos en las ventanas que los tengan»:
   the videos (video_regions.h), with the network run on them alone. And «que al lanzar un juego debe pasar el plano de profundidad al que se
   elija ahi»: a game goes with what is chosen for it (its 2D | 3D and its depth: native, DLSS, neural, OEM or performance); in a window, inside
   it; at full screen it is no longer the desktop but that game, as without this mode, and on leaving it the desktop comes back.

   Only on the 3D monitor: «recuerda que los monitores 2d deben excluirse del modo, si hay dos monitores puede seguir activo pero solo en el 3d».
   What is on another monitor is neither captured nor counted, and working there (the focus, a video, a game at full screen) moves nothing on
   this one: it stays as it was left. Without a 3D monitor connected the mode waits, and comes back with it.
   Alone: tools/prueba_desk3d.cpp */
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace desk3d {

struct Window {
  std::string uuid;
  int x = 0, y = 0, w = 0, h = 0;
  bool active = false, above = false;   /* it has the focus; it is always on top (it stays on the plane) */
  bool dodges = false;   /* a Plasma panel configured to hide when a window overlaps it */
  bool flat = false;     /* this application is set to 2D */

  bool operator==(const Window &other) const {
    return uuid == other.uuid && x == other.x && y == other.y && w == other.w && h == other.h &&
           active == other.active && above == other.above && dodges == other.dodges && flat == other.flat;
  }
};

/* ---- the screens ---- */
struct Display {
  std::string connector;
  bool is3D = false;   /* as pantallas.h says: the confirmed ones, the one whose 3D was asked to be tried, and none with «sin 3D» */
  int x = 0, y = 0, w = 0, h = 0;
};
/* the only one it works on (its place in the list); -1: there is none, it waits */
inline int only3D(const std::vector<Display> &all) {
  for (size_t i = 0; i < all.size(); i++)
    if (all[i].is3D && all[i].w > 0 && all[i].h > 0) return (int)i;
  return -1;
}
inline int select3DDisplay(const std::vector<Display> &displays, const std::string &requested, bool recoverConnector) {
  if (requested.empty()) return only3D(displays);
  int fallback = -1;
  bool several = false;
  for (size_t i = 0; i < displays.size(); ++i) {
    const Display &display = displays[i];
    if (!display.is3D || display.w <= 0 || display.h <= 0) continue;
    if (display.connector == requested) return static_cast<int>(i);
    several = several || fallback >= 0;
    fallback = static_cast<int>(i);
  }
  return recoverConnector && !several ? fallback : -1;
}
inline double areaOn(const Window &w, const Display &d) {
  const double a = std::min(w.x + w.w, d.x + d.w) - std::max(w.x, d.x), b = std::min(w.y + w.h, d.y + d.h) - std::max(w.y, d.y);
  return a > 0.0 && b > 0.0 ? a * b : 0.0;
}
/* the windows that are seen on that display, and which of them counts as the focused one there */
struct Focus {
  std::string last;

  std::vector<Window> on(const std::vector<Window> &all, const Display &d) {
    std::vector<Window> out;
    bool lastThere = false;
    std::string now;
    for (const Window &w : all) {
      const double here = areaOn(w, d);
      if (here <= 0.0) continue;
      out.push_back(w);
      const bool mine = here * 2.0 > (double)w.w * w.h;   /* most of it: one half way between two is of the one with more */
      if (w.active && mine) now = w.uuid;
      lastThere = lastThere || (w.uuid == last && mine);
    }
    /* the focus is on another monitor, or on nothing: what had it here keeps its place */
    if (!now.empty()) last = now;
    else if (!lastThere) last.clear();
    for (Window &w : out) w.active = !last.empty() && w.uuid == last;
    return out;
  }
};

/* depth, from 0 (the farthest, the wallpaper) to 1 (the nearest), with the plane of the screen at kPlane. The first one behind is already clearly behind; the next ones,
   closer and closer to each other, so that ten windows fit as well as two */
constexpr double kPlane = 0.78, kWallpaper = 0.0, kFirstBehind = 0.50, kLast = 0.14, kTravel = 0.22;   /* the plane is not the end: what comes out of a video has where to go */
constexpr double kFirstAhead = 0.86, kSecondAhead = (kFirstAhead + kPlane) / 2.0;
/* with a wallpaper in 3D the windows leave it room behind them: from kBackdropNear on they do not go farther */
constexpr double kBackdropNear = 0.36, kFirstOver = 0.60, kLastOver = 0.44;
inline double behind(int k, bool backdrop = false) {
  const double first = backdrop ? kFirstOver : kFirstBehind, last = backdrop ? kLastOver : kLast;
  return k <= 0 ? kPlane : last + (first - last) * std::pow(0.62, (double)(k - 1));
}

/* Full 3D settings in the hub's 3D tab. The viewer also receives them live in `full3d_vista`. */
constexpr int kMost = 200;
constexpr int kMostHead = 250;
constexpr int kHeadLevels[] = {0, 50, 100, 200};
constexpr int kHeadLeadDefault = 16, kHeadLeadMax = 60;  // milliseconds
inline int headLevel(int percent) {
  if (percent <= 0) return 0;
  if (percent < (kHeadLevels[1] + kHeadLevels[2]) / 2) return 1;
  return percent < (kHeadLevels[2] + kHeadLevels[3]) / 2 ? 2 : 3;
}
inline double headLimit(int percent) {
  return 1.5 + 0.3 * std::clamp((double)(percent) - kMost, 0.0, (double)(kMostHead - kMost)) / (kMostHead - kMost);
}
// Position has already passed through the head filter. Rotation is an additional
// cue, never a replacement for translation. Pose, pitch and image Y all point down here.
struct WindowMotion {
  double x, y, tiltX, tiltY;
};

inline WindowMotion windowMotion(double x, double y, double limitX, double limitY, double yaw, double pitch) {
  const auto mix = [](double position, double rotation, double limit) {
    const double room = std::max(0.0, 1.0 - std::abs(position) / limit);
    return std::clamp(position + 0.45 * rotation * room, -limit, limit);
  };
  const auto direction = [](double position, double rotation, double limit) {
    return std::clamp(0.65 * position / limit + rotation, -1.0, 1.0);
  };
  if (limitX <= 0.0 || limitY <= 0.0) return {};
  const double tx = direction(x, yaw, limitX), ty = direction(y, pitch, limitY);
  // Bound the nearest corner without clipping the ends of the plane.
  const double scale = 1.0 / std::max(1.0, std::abs(tx) + std::abs(ty));
  return {mix(x, yaw, limitX), mix(y, pitch, limitY), tx * scale, ty * scale};
}

// Owner 0 is the background, 255 is reserved for protected regions. Map the
// visible owner to a pivot in the existing mask byte. 255 means exact focus
// bounds, 1..240 encode the other centres on a 16 by 15 grid (see weave.frag).
struct WindowTilt {
  std::array<uint8_t, 256> pivot{};
  std::array<float, 4> front{};
};
inline WindowTilt windowTilt(const std::vector<Window> &stack, const Display &screen) {
  WindowTilt tilt;
  if (screen.w <= 0 || screen.h <= 0) return tilt;
  for (size_t i = 0; i < stack.size() && i < 254; ++i) {
    const Window &a = stack[i];
    if (a.above || a.flat || a.dodges || a.w < 80 || a.h < 80 || areaOn(a, screen) <= 0) continue;
    if (a.active) {
      tilt.pivot[i + 1] = 255;
      tilt.front = {(float)(a.x - screen.x) / screen.w, (float)(a.y - screen.y) / screen.h,
                    (float)a.w / screen.w, (float)a.h / screen.h};
    } else {
      const int x = std::clamp(int(16 * (a.x - screen.x + a.w * 0.5) / screen.w), 0, 15);
      const int y = std::clamp(int(15 * (a.y - screen.y + a.h * 0.5) / screen.h), 0, 14);
      tilt.pivot[i + 1] = uint8_t(1 + x + 16 * y);
      if (tilt.front[2] == 0.0f) tilt.front = {0.0f, 0.0f, 1.0f, 1.0f};
    }
  }
  return tilt;
}

/* the wallpaper: the system's as it is, or with its own relief (by the network); a video, with the relief of what it shows now; or a video of two
   images, which the weave draws. What moves besides is a screen saver (screensavers.h) */
enum Backdrop { kPlain, kRelief3d, kMoving, kStereo };
inline bool videoBackdrop(int mode) { return mode == kMoving || mode == kStereo; }
/* what it is, out of the monitor's wallpaper (wallpaper.h): the same one the desktop has in 2D without this mode */
inline int backdropOf(bool on, const std::string &mode) { return !on ? kPlain : mode == "relief" ? kRelief3d : mode == "video" ? kMoving : kPlain; }
struct Options {
  int depth = 100, head = kHeadLevels[3];
  bool videos = true, bothSides = true;
  int headLeadMs = kHeadLeadDefault;
  bool angularMotion = false;
};
inline int percent(const std::string &t, int otherwise, int maxPercent = kMost) {
  char *end = nullptr;
  const long v = std::strtol(t.c_str(), &end, 10);
  return end == t.c_str() ? otherwise : (int)std::clamp(v, 0L, (long)maxPercent);
}
inline Options options(const std::map<std::string, std::string> &conf) {
  Options o;
  auto of = [&](const char *k) {
    const auto it = conf.find(k);
    return it == conf.end() ? std::string() : it->second;
  };
  o.depth = percent(of("full3d_profundidad"), o.depth), o.head = percent(of("full3d_cabeza"), o.head, kMostHead);
  const std::string v = of("full3d_videos");
  o.videos = !(v == "no" || v == "0");
  const std::string planes = of("full3d_capas_ambos_lados");
  o.bothSides = planes.empty() ? o.bothSides : planes == "si" || planes == "1";
  o.headLeadMs = percent(of("full3d_anticipacion"), o.headLeadMs, kHeadLeadMax);
  const std::string angular = of("full3d_inclinacion");
  o.angularMotion = angular == "si" || angular == "1";
  return o;
}
inline std::string order(const Options &o) {
  return std::to_string(o.depth) + "," + std::to_string(o.head) + "," + (o.videos ? "1" : "0") + "," +
         (o.bothSides ? "1" : "0") + "," + std::to_string(o.headLeadMs) + "," + (o.angularMotion ? "1" : "0");
}
inline bool readOrder(const std::string &t, Options &o) {
  int d = 0, h = 0, v = 0, both = 0, lead = 0, angular = 0;
  const int n = std::sscanf(t.c_str(), "%d,%d,%d,%d,%d,%d", &d, &h, &v, &both, &lead, &angular);
  if (n < 3) return false;
  o = {std::clamp(d, 0, kMost), std::clamp(h, 0, kMostHead), v != 0,
       n >= 4 ? both != 0 : o.bothSides, n >= 5 ? std::clamp(lead, 0, kHeadLeadMax) : o.headLeadMs,
       n >= 6 ? angular != 0 : o.angularMotion};
  return true;
}

/* how much each eye shifts per unit of depth, as a part of the screen's width: as it comes the wallpaper goes to the panel's
   own limit inwards (9.98 of 3840 points), and from there on the weave squashes it. `depth`, «Profundidad entre ventanas», 1 = as it comes */
constexpr double kInwards = 9.98 / 3840.0;
inline float gain(double depth) { return (float)(kInwards / (kPlane - kWallpaper) * std::max(0.0, depth)); }

// The balanced layout uses the composited order. In the original layout the focused window occupies the screen plane.
inline std::map<std::string, double> places(const std::vector<Window> &stack, bool backdrop = false, bool bothSides = false) {
  std::map<std::string, double> out;
  std::string focus;
  for (const Window &w : stack)
    if (w.active) focus = w.uuid;
  if (focus.empty())   /* nothing has it (the desktop): the top one stays on the plane */
    for (size_t i = stack.size(); i-- > 0 && focus.empty();)
      if (!stack[i].above) focus = stack[i].uuid;
  const size_t count = bothSides ? std::count_if(stack.begin(), stack.end(), [](const Window &w) { return !w.above && !w.flat; }) : 0;
  const bool balanced = count >= 2 && std::any_of(stack.begin(), stack.end(),
      [&](const Window &w) { return w.uuid == focus && !w.above && !w.flat; });
  const int frontCount = count >= 4 ? 2 : 1;
  int rank = 0;
  for (size_t i = stack.size(); i-- > 0;) {
    const Window &w = stack[i];
    if (w.above || w.flat) out[w.uuid] = kPlane;
    else if (balanced) {
      out[w.uuid] = rank < frontCount ? (rank == 0 ? kFirstAhead : kSecondAhead) : behind(rank - frontCount, backdrop);
      ++rank;
    } else if (w.uuid == focus) out[w.uuid] = kPlane;
    else out[w.uuid] = behind(++rank, backdrop);
  }
  return out;
}

/* each window's depth now, travelling to its place; one that has just come out comes from the wallpaper's side of its place, not from afar */
struct Depths {
  std::map<std::string, double> now;
  /* true while something is moving */
  bool step(const std::map<std::string, double> &to, double dt) {
    const double k = 1.0 - std::exp(-std::max(0.0, dt) / (kTravel / 3.0));
    bool moving = false;
    for (auto it = now.begin(); it != now.end();) it = to.count(it->first) ? std::next(it) : now.erase(it);
    for (const auto &t : to) {
      auto it = now.find(t.first);
      if (it == now.end()) it = now.emplace(t.first, std::max(kLast, t.second - 0.15)).first;
      it->second += k * (t.second - it->second);
      if (std::fabs(t.second - it->second) < 0.002) it->second = t.second;
      else moving = true;
    }
    return moving;
  }
};

constexpr double kOutline = 1.0;
/* Ordinary drags only need a small margin for capture and geometry arriving on different frames.
   A larger margin covers KWin's wobbly windows and size animations that can draw outside the frame. */
constexpr double kDragHold = 0.025, kDragOut = 0.085, kDragReach = 20.0;
constexpr double kLooseHold = 0.75, kLooseOut = 0.35, kLooseReach = 110.0;
struct Moves {
  struct Seen { int x, y, w, h, resizeW, resizeH; double at, resizedAt; };
  std::map<std::string, Seen> seen;
  std::map<std::string, double> loose;   /* each edge's margin, in logical desktop pixels */
  bool draggingFocus(const std::vector<Window> &stack, double now, bool wobbly) const {
    if (wobbly || loose.size() != 1) return false;
    const auto &id = loose.begin()->first;
    const auto it = seen.find(id);
    return it != seen.end() && now - it->second.resizedAt >= kLooseHold + kLooseOut &&
           std::any_of(stack.begin(), stack.end(), [&](const Window &v) {
             return v.uuid == id && v.active && !v.above && !v.flat && !v.dodges;
           });
  }
  /* True when an edge margin changes and the map needs painting. */
  bool step(const std::vector<Window> &stack, double now, bool wobbly = false) {
    for (auto it = seen.begin(); it != seen.end();)
      it = std::any_of(stack.begin(), stack.end(), [&](const Window &w) { return w.uuid == it->first; }) ? std::next(it) : seen.erase(it);
    std::map<std::string, double> next;
    for (const Window &w : stack) {
      if (w.above) continue;
      Seen &last = seen.try_emplace(w.uuid, Seen{w.x, w.y, w.w, w.h, w.w, w.h, -10.0, -10.0}).first->second;
      /* Fractional scaling can change a reported size by one pixel during a move. Keep the resize reference until
         the size moves beyond that rounding error so a resize in one-pixel steps still registers. */
      if (std::abs(w.w - last.resizeW) > 1 || std::abs(w.h - last.resizeH) > 1) {
        last.resizeW = w.w;
        last.resizeH = w.h;
        last.resizedAt = now;
      }
      if (last.x != w.x || last.y != w.y || last.w != w.w || last.h != w.h) {
        last.x = w.x;
        last.y = w.y;
        last.w = w.w;
        last.h = w.h;
        last.at = now;
      }
      const bool animated = wobbly || now - last.resizedAt < kLooseHold + kLooseOut;
      const double hold = animated ? kLooseHold : kDragHold, fade = animated ? kLooseOut : kDragOut;
      const double l = std::clamp(1.0 - (now - last.at - hold) / fade, 0.0, 1.0);
      if (l > 0.0) next[w.uuid] = (animated ? kLooseReach : kDragReach) * l;
    }
    const bool changed = loose != next;
    loose.swap(next);
    return changed;
  }
};
/* When KWin transforms the captured windows away from their reported bounds, use one surface until the effect ends. */
inline bool flattens(const std::string &effect) {
  static const char *kThose[] = {"overview", "windowview", "desktopgrid", "cube", "slide", "fadedesktop", "zoom", "screentransform", "magnifier", "magiclamp"};
  for (const char *k : kThose)
    if (effect == k) return true;
  return false;
}
/* (2.0) in those effects, instead of flat: the whole picture as one card that turns towards the head, like the covers at rest (attract.h).
   Rodolfo, with the overview open: «also try to make his special views do things like tilt the windows with the head», «on 3d one». `head`: where
   it is, -1 (left) to 1 (right); its side of the card goes back and the other comes forward, up to kTurn at the edges */
constexpr double kTurn = 0.22;
inline void turnTowards(std::vector<uint8_t> &map, int mw, int mh, double flat, double head) {
  if (flat <= 0.0 || mw <= 0 || mh <= 0 || (int)map.size() < mw * mh) return;
  const int f = (int)std::lround(256.0 * std::min(1.0, flat));
  const double h = std::max(-1.0, std::min(1.0, head));
  std::vector<uint8_t> row((size_t)mw);
  for (int x = 0; x < mw; x++) {
    const double xn = (x + 0.5) / mw * 2.0 - 1.0, t = std::max(0.0, std::min(1.0, kPlane - kTurn * h * xn));
    row[(size_t)x] = (uint8_t)std::lround(255.0 * t);
  }
  for (int y = 0; y < mh; y++)
    for (int x = 0; x < mw; x++) {
      uint8_t &v = map[(size_t)y * mw + x];
      v = (uint8_t)((v * (256 - f) + row[(size_t)x] * f) >> 8);
    }
}
/* the map taken towards the plane, as much as `flat` (0..1) */
inline void flatten(std::vector<uint8_t> &map, double flat) {
  if (flat <= 0.0) return;
  const int f = (int)std::lround(256.0 * std::min(1.0, flat)), plane = (int)std::lround(255.0 * kPlane);
  for (uint8_t &v : map) v = (uint8_t)((v * (256 - f) + plane * f) >> 8);
}
/* the map, `mw` x `mh`, of a screen at `ox`,`oy` of `sw` x `sh`: 255 = the nearest. From the bottom to the top, so that each one covers what it has
   under; where there is none, the wallpaper. A menu that leaves its window takes the depth of what it is over: it is on the plane with it
   while it is over its own */
// Transient compositor surfaces cross the regular window stack. Stamp the
// visible part on the interaction plane after all video and window content.
inline void paintOverlays(const std::map<std::string, Window> &overlays, const Display &screen,
                          int mw, int mh, std::vector<uint8_t> &depth, std::vector<uint8_t> &top) {
  if (screen.w <= 0 || screen.h <= 0 || mw <= 0 || mh <= 0 || depth.size() != size_t(mw) * mh || top.size() != depth.size()) return;
  const double sx = double(mw) / screen.w, sy = double(mh) / screen.h;
  for (const auto &pair : overlays) {
    const Window &w = pair.second;
    if (areaOn(w, screen) <= 0) continue;
    const int x0 = std::max(0, int(std::floor((w.x - screen.x) * sx)));
    const int x1 = std::min(mw, int(std::ceil((w.x + w.w - screen.x) * sx)));
    const int y0 = std::max(0, int(std::floor((w.y - screen.y) * sy)));
    const int y1 = std::min(mh, int(std::ceil((w.y + w.h - screen.y) * sy)));
    for (int y = y0; y < y1; ++y) {
      std::fill_n(depth.begin() + y * mw + x0, x1 - x0, uint8_t(std::lround(255.0 * kPlane)));
      std::fill_n(top.begin() + y * mw + x0, x1 - x0, uint8_t(255));
    }
  }
}

/* `top`: which window is seen at each point, 1 + its place in the stack (0 = none), for paintContents */
inline void paint(const std::vector<Window> &stack, const Depths &d, int ox, int oy, int sw, int sh, int mw, int mh, std::vector<uint8_t> &map,
                  std::vector<uint8_t> *top = nullptr, const std::map<std::string, double> *loose = nullptr, const std::vector<uint8_t> *ground = nullptr) {
  if (ground && (int)ground->size() == std::max(0, mw) * std::max(0, mh)) map = *ground;   /* the wallpaper's own relief */
  else map.assign((size_t)std::max(0, mw) * (size_t)std::max(0, mh), (uint8_t)std::lround(255.0 * kWallpaper));
  if (top) top->assign(map.size(), 0);
  if (sw <= 0 || sh <= 0) return;
  for (size_t i = 0; i < stack.size(); i++) {
    const Window &w = stack[i];
    const auto it = d.now.find(w.uuid);
    if (it == d.now.end() || w.w <= 0 || w.h <= 0) continue;
    // Ordinary windows stop at KWin's frame. Keep the conservative outline for panels and motion,
    // where geometry and capture can be a frame apart. The native mask trims partial depth cells.
    const double pad = w.above || w.dodges || (loose && loose->count(w.uuid)) ? kOutline : 0.0;
    auto at = [](double v, int size) { return std::clamp((int)v, 0, size); };
    const int x0 = at(std::floor((w.x - pad - ox) * mw / sw + 1e-6), mw), x1 = at(std::ceil((w.x + w.w + pad - ox) * mw / sw - 1e-6), mw);
    const int y0 = at(std::floor((w.y - pad - oy) * mh / sh + 1e-6), mh), y1 = at(std::ceil((w.y + w.h + pad - oy) * mh / sh - 1e-6), mh);
    const uint8_t v = (uint8_t)std::lround(255.0 * std::max(0.0, std::min(1.0, it->second)));
    if (const auto l = loose ? loose->find(w.uuid) : std::map<std::string, double>::const_iterator(); loose && l != loose->end()) {   /* the ramp around it */
      const double rx = l->second * mw / sw, ry = l->second * mh / sh;
      const double invX = 1.0 / std::max(1e-6, rx), invY = 1.0 / std::max(1e-6, ry);
      const int ix = (int)std::ceil(rx), iy = (int)std::ceil(ry);
      for (int y = std::max(0, y0 - iy); y < std::min(mh, y1 + iy); y++) {
        const double dy = y < y0 ? (y0 - y) * invY : y >= y1 ? (y - y1 + 1) * invY : 0.0;
        for (int x = std::max(0, x0 - ix); x < std::min(mw, x1 + ix); x++) {
          if (y >= y0 && y < y1 && x == x0) x = std::max(x, x1);   /* inside it there is no ramp */
          if (x >= std::min(mw, x1 + ix)) break;
          const double dx = x < x0 ? (x0 - x) * invX : x >= x1 ? (x - x1 + 1) * invX : 0.0;
          const double distance2 = dx * dx + dy * dy;
          if (distance2 >= 1.0) continue;
          uint8_t &under = map[(size_t)y * mw + x];
          if (v <= under) continue;
          const double s = 1.0 - distance2 * (3.0 - 2.0 * std::sqrt(distance2));
          under = (uint8_t)std::lround(under + (v - under) * s);
        }
      }
    }
    for (int y = y0; y < y1; y++) {
      std::fill(map.begin() + (long)y * mw + x0, map.begin() + (long)y * mw + x1, v);
      if (top) std::fill(top->begin() + (long)y * mw + x0, top->begin() + (long)y * mw + x1, (uint8_t)std::min<size_t>(255, i + 1));
    }
  }
}

/* Plasma can still draw a dodge panel over a window. Pin its footprint after the window and video depth passes,
   and ease back to their depth around it so a hidden panel leaves no sharp cut through the underlying window. */
inline void stabilizeDodgePanels(const std::vector<Window> &panels, const Display &screen, int mw, int mh, std::vector<uint8_t> &map,
                                 std::vector<uint8_t> *owners = nullptr) {
  if (screen.w <= 0 || screen.h <= 0 || mw <= 0 || mh <= 0 || map.size() != (size_t)mw * mh) return;
  /* Keep the panel itself fixed, but confine the transition so it does not bend a nearby window edge as far up the desktop. */
  constexpr double reach = 24.0;   /* in logical desktop pixels */
  const double sx = (double)screen.w / mw, sy = (double)screen.h / mh;
  const int plane = (int)std::lround(255.0 * kPlane);
  for (const Window &p : panels) {
    if (!p.dodges || p.w <= 0 || p.h <= 0 || areaOn(p, screen) <= 0.0) continue;
    /* Use the same outward rounding as paint() so the footprint also covers its outermost depth texels. */
    const double left = sx * std::floor((p.x - screen.x - kOutline) / sx + 1e-6);
    const double right = sx * std::ceil((p.x + p.w - screen.x + kOutline) / sx - 1e-6);
    const double top = sy * std::floor((p.y - screen.y - kOutline) / sy + 1e-6);
    const double bottom = sy * std::ceil((p.y + p.h - screen.y + kOutline) / sy - 1e-6);
    const int x0 = std::max(0, (int)std::floor((left - reach) / sx)), x1 = std::min(mw, (int)std::ceil((right + reach) / sx));
    const int y0 = std::max(0, (int)std::floor((top - reach) / sy)), y1 = std::min(mh, (int)std::ceil((bottom + reach) / sy));
    for (int y = y0; y < y1; y++) {
      const double py = (y + 0.5) * sy, dy = std::max(top - py, py - bottom);
      for (int x = x0; x < x1; x++) {
        const double px = (x + 0.5) * sx, dx = std::max(left - px, px - right);
        const double t = 1.0 - std::clamp(std::max(dx, dy) / reach, 0.0, 1.0);
        const double blend = t * t * (3.0 - 2.0 * t);
        const size_t point = (size_t)y * mw + x;
        uint8_t &depth = map[point];
        depth = (uint8_t)std::lround(depth + (plane - depth) * blend);
        // Gaze selects owners 1..254. Keep covered texels occupied for the next wallpaper sample.
        if (owners && blend > 0.0 && (*owners)[point] != 0) (*owners)[point] = 255;
      }
    }
  }
}

struct WallpaperReference {
  std::vector<uint8_t> rgba;
  int width = 0, height = 0;

  std::vector<uint8_t> cover(int side, int screenWidth, int screenHeight) const {
    if (rgba.empty() || width < 2 || height < 2 || side < 2 || screenWidth <= 0 || screenHeight <= 0) return {};
    const double scale = std::max((double)screenWidth / width, (double)screenHeight / height);
    const double cropWidth = screenWidth / scale, cropHeight = screenHeight / scale;
    const double left = (width - cropWidth) * 0.5, top = (height - cropHeight) * 0.5;
    std::vector<uint8_t> out((size_t)side * side * 4);
    for (int y = 0; y < side; ++y) {
      const int sy = std::clamp((int)(top + (y + 0.5) * cropHeight / side), 0, height - 1);
      for (int x = 0; x < side; ++x) {
        const int sx = std::clamp((int)(left + (x + 0.5) * cropWidth / side), 0, width - 1);
        const size_t in = ((size_t)sy * width + sx) * 4, at = ((size_t)y * side + x) * 4;
        std::copy_n(rgba.data() + in, 4, out.data() + at);
      }
    }
    return out;
  }
};

/* the wallpaper as it is seen little by little, between the windows: a small copy of it, from the screen's. What has never been seen is
   filled with what is around, so that the network sees a picture and not holes */
struct Wallpaper {
  int side = 0;
  std::vector<uint8_t> px;      /* side x side, RGBA */
  std::vector<uint8_t> known;   /* 1 = seen */
  std::vector<uint8_t> done;    /* as it was in the last map */
  std::vector<uint8_t> knownDone;   /* (2.0) and what had been seen by then */
  int seen = 0, seenDone = 0;
  double doneAt = -100.0;
  double part() const { return side > 0 ? (double)seen / (side * side) : 0.0; }
  /* `small`: the screen's copy. `isWallpaper(x, y)`, in points of it */
  template <class F> void look(const std::vector<uint8_t> &small, int s, F isWallpaper) {
    if (s <= 0 || (int)small.size() < s * s * 4) return;
    if (s != side) side = s, px.assign((size_t)s * s * 4, 0), known.assign((size_t)s * s, 0), done.clear(), knownDone.clear(), seen = seenDone = 0;
    for (int y = 0; y < s; y++)
      for (int x = 0; x < s; x++) {
        const size_t k = (size_t)y * s + x;
        if (!isWallpaper(x, y)) continue;
        for (int c = 0; c < 4; c++) px[k * 4 + c] = small[k * 4 + c];
        if (!known[k]) known[k] = 1, seen++;
      }
  }
  /* is another map due? When enough is seen, a good part more than last time, or it is another picture; not more than one every four seconds.
     `moving`: it is a video, and what counts is what it shows now.
     (2.0) Once the map was made with half of it or more in sight, only another picture asks for one, or a quarter more of it seen after a while:
     each new map moved the icons and the wallpaper in depth, also with the user still («los iconos del escritorio se mueven mucho de lado a
     lado», «por segundos estando quieto»), and what is seen grows each time a window moves */
  bool due(double now, bool moving = false) const {
    if (moving) return side > 0 && part() >= 0.25 && now - doneAt >= 0.1;
    if (side == 0 || part() < 0.25 || now - doneAt < 4.0) return false;
    if (done.size() != px.size()) return true;
    const bool good = seenDone * 2 >= side * side;
    if (!good && seen - seenDone > side * side / 8) return true;
    if (good && seen - seenDone > side * side / 4 && now - doneAt >= 30.0) return true;
    long diff = 0, n = 0;
    for (size_t k = 0; k < known.size(); k += 7)   /* (2.0) of what was already seen then: what has just come into sight is not a change */
      if (known[k] && k < knownDone.size() && knownDone[k]) n++, diff += std::abs((int)px[k * 4] - done[k * 4]) + std::abs((int)px[k * 4 + 1] - done[k * 4 + 1]) + std::abs((int)px[k * 4 + 2] - done[k * 4 + 2]);
    return n > 0 && (double)diff / (double)n > 24.0;
  }
  bool matches(const std::vector<uint8_t> &reference) const {
    if (reference.size() != px.size() || reference.empty()) return false;
    int seenSamples = 0, matching = 0;
    for (size_t k = 0; k < known.size(); k += 7) {
      if (!known[k]) continue;
      int difference = 0;
      for (int c = 0; c < 3; ++c) difference += std::abs((int)reference[k * 4 + c] - px[k * 4 + c]);
      ++seenSamples;
      if (difference <= 54) ++matching;
    }
    return seenSamples >= 32 && 5 * matching >= 4 * seenSamples;
  }

  /* Prefer a verified clean picture so that desktop icons stay out of the depth estimate. */
  std::vector<uint8_t> whole(double now, std::vector<uint8_t> reference = {}) {
    done = px, knownDone = known, seenDone = seen, doneAt = now;
    if (matches(reference)) return reference;
    std::vector<uint8_t> out = px, ok = known;
    for (int pass = 0; pass < side; pass = pass ? pass * 2 : 1) {   /* from each known point outwards, farther each time */
      const int step = std::max(1, pass);
      const std::vector<uint8_t> from = out, was = ok;
      bool hole = false;
      for (int y = 0; y < side; y++)
        for (int x = 0; x < side; x++) {
          const size_t k = (size_t)y * side + x;
          if (was[k]) continue;
          hole = true;
          int sum[3] = {0, 0, 0}, n = 0;
          for (const auto &d : {std::pair<int, int>{-step, 0}, {step, 0}, {0, -step}, {0, step}}) {
            const int nx = x + d.first, ny = y + d.second;
            if (nx < 0 || ny < 0 || nx >= side || ny >= side || !was[(size_t)ny * side + nx]) continue;
            for (int c = 0; c < 3; c++) sum[c] += from[((size_t)ny * side + nx) * 4 + c];
            n++;
          }
          if (!n) continue;
          for (int c = 0; c < 3; c++) out[k * 4 + c] = (uint8_t)(sum[c] / n);
          out[k * 4 + 3] = 255, ok[k] = 1;
        }
      if (!hole) break;
      if (pass >= side / 2 && hole) break;
    }
    return out;
  }
};
/* (2.0) how long a new map of the wallpaper takes to come in, instead of at once (desk_session.cpp) */
constexpr double kReliefFade = 1.2;
/* (2.6.17) a video wallpaper gets a map about ten times per second: with the still picture's fade each new map started over
   from the previous target, so the relief stayed one map behind what the video showed. Each map blends in over about one map's time */
constexpr double kVideoReliefFade = 0.15;
inline double reliefFadeFor(int backdrop) { return backdrop == kMoving ? kVideoReliefFade : kReliefFade; }
/* with videos in windows sharing the network, the video wallpaper goes first once it has waited this long for a map */
constexpr double kVideoWallpaperWait = 0.25;
/* (2.6.17) a mono video screen saver over the whole screen: its frames go to the network as a square of this side, about ten times per second, and
   while it is out (said within the hold) the network is its own: the wallpaper and the videos in windows are under it */
constexpr int kSaverPart = -2, kSaverVideoSide = 518;
constexpr double kSaverVideoEvery = 0.1, kSaverVideoHold = 0.5;
/* `rgbx` (w x h, four bytes per point) as a square of `side`, RGBA, the nearest point of each */
inline void sampleSquare(const uint8_t *rgbx, int w, int h, int side, std::vector<uint8_t> &out) {
  out.assign((size_t)side * side * 4, 255);
  if (!rgbx || w < 1 || h < 1 || side < 1) return;
  for (int y = 0; y < side; ++y) {
    const uint8_t *row = rgbx + (size_t)std::min(h - 1, (int)(((long long)y * 2 + 1) * h / (2LL * side))) * w * 4;
    uint8_t *to = out.data() + (size_t)y * side * 4;
    for (int x = 0; x < side; ++x) {
      const uint8_t *p = row + (size_t)std::min(w - 1, (int)(((long long)x * 2 + 1) * w / (2LL * side))) * 4;
      to[x * 4] = p[0], to[x * 4 + 1] = p[1], to[x * 4 + 2] = p[2];
    }
  }
}
/* the depth mode chosen in the settings (`exp_sin_red` in serve.conf): performance mode estimates depth from the image,
   every other mode uses the depth network, also for the wallpaper of Full 3D mode */
inline bool performanceDepth(const std::string &noNetwork) { return noNetwork == "si" || noNetwork == "suelo" || noNetwork == "imagen"; }
/* the wallpaper's map as it is drawn: a new one comes in little by little from what is drawn now, not from the last target */
struct ReliefFade {
  std::vector<uint8_t> was, now, mix;
  double fade = 1.0;
  int step = -1;
  /* a new map: `map` is left with the old one's bytes */
  void arrive(std::vector<uint8_t> &map) {
    if (!now.empty() && map.size() == now.size()) {
      if (fade < 1.0 && mix.size() == now.size()) was.swap(mix);
      else was.swap(now);
      mix = was;   /* what is drawn until the first step */
      fade = 0.0;
    } else {
      was.clear(), fade = 1.0;
    }
    now.swap(map);
    step = -1;
  }
  /* true if what is drawn changed */
  bool advance(double dt, double seconds) {
    if (fade >= 1.0) return false;
    fade = seconds > 0.0 ? std::min(1.0, fade + dt / seconds) : 1.0;
    const int f = (int)std::lround(256.0 * fade);
    if (f == step) return false;
    // A repeated step has the same bytes. Step 256 already equals the new map.
    mix.resize(now.size());
    for (size_t k = 0; k < now.size() && k < was.size(); ++k) mix[k] = (uint8_t)((was[k] * (256 - f) + now[k] * f) >> 8);
    step = f;
    return true;
  }
  const std::vector<uint8_t> &shown() const { return fade < 1.0 && mix.size() == now.size() ? mix : now; }
};
/* the network's map of the wallpaper (mapSide x mapSide), as the ground of the map of depth: from the wallpaper's depth to where the windows begin */
inline void groundOf(const std::vector<uint8_t> &map, int mapSide, int mw, int mh, double amount, std::vector<uint8_t> &ground) {
  ground.assign((size_t)mw * mh, 0);
  if (mw < 2 || mh < 2 || mapSide < 2 || static_cast<uint64_t>(mapSide) * mapSide > map.size()) return;

  const auto coordinate = [mapSide](int position, int extent) {
    return std::max(0.0f, std::min(mapSide - 1.001f, (position + 0.5f) * mapSide / extent - 0.5f));
  };
  const float gain = (float)(kBackdropNear * amount);
  // Work in strips so the column weights and both interpolated rows fit in 4 KiB.
  constexpr int stripWidth = 256;
  struct Column { int index; float fraction; };
  Column columns[stripWidth];
  float rows[2][stripWidth];
  for (int first = 0; first < mw;) {
    const int count = std::min(stripWidth, mw - first);
    for (int x = 0; x < count; ++x) {
      const float fx = coordinate(first + x, mw);
      const int ix = (int)fx;
      columns[x] = {ix, fx - ix};
    }
    // Keep the horizontal result in float before the vertical blend and final rounding.
    auto sampleRow = [&](int y, float *row) {
      const uint8_t *src = map.data() + (size_t)y * mapSide;
      for (int x = 0; x < count; ++x) {
        const auto [ix, fraction] = columns[x];
        row[x] = src[ix] + (src[ix + 1] - src[ix]) * fraction;
      }
    };
    float *upper = rows[0], *lower = rows[1];
    int previous = -2;  // Neither cached row is valid for the first sample.
    for (int y = 0; y < mh; ++y) {
      const float fy = coordinate(y, mh);
      const int iy = (int)fy;
      if (iy != previous) {
        if (iy == previous + 1) std::swap(upper, lower);
        else sampleRow(iy, upper);
        sampleRow(iy + 1, lower);
        previous = iy;
      }
      const float fraction = fy - iy;
      uint8_t *out = ground.data() + (size_t)y * mw + first;
      for (int x = 0; x < count; ++x)
        out[x] = (uint8_t)((upper[x] + (lower[x] - upper[x]) * fraction) * gain + 0.5f);
    }
    first += count;
  }
}

/* ---- what has a depth of its own ---- */
enum class Source { Flat, Neural, Native, Dlss, Oem, Performance };
/* a game's, by what is chosen for it: `in3D`, its switch in Juegos; `mode`, the one it was left in (depth_memory.h: nativa, dlss, neural, oem or
   rendimiento); `layer`, its depth is arriving. What needs the game's own depth and does not have it goes with the network, as without this mode */
inline Source ofGame(bool in3D, const std::string &mode, bool layer) {
  if (!in3D) return Source::Flat;
  if (mode == "rendimiento") return Source::Performance;
  if (mode == "neural") return Source::Neural;
  if (!layer) return mode == "oem" ? Source::Flat : Source::Neural;   /* the OEM one never goes with the network: it is over the game's depth */
  return mode == "dlss" ? Source::Dlss : mode == "oem" ? Source::Oem : Source::Native;
}
/* what the whole screen is: the desktop, or a game at full screen with the focus, which takes it over with its own */
struct Screen {
  bool game = false;
  std::string window;
  Source source = Source::Flat;
};
struct GameWindow {
  std::string uuid;
  bool fullscreen = false;
  Source source = Source::Flat;
};
inline Screen screenOf(const std::vector<Window> &stack, const std::vector<GameWindow> &games) {
  for (const Window &w : stack)
    if (w.active)
      for (const GameWindow &g : games)
        if (g.uuid == w.uuid && g.fullscreen) return {true, g.uuid, g.source};
  return {};
}

/* a part of a window with its own depth: its box on the screen, in pixels, and its map (0 = far, 255 = near), any size. Nothing without a map */
struct Content {
  std::string window;
  double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  const uint8_t *map = nullptr;
  int mw = 0, mh = 0;
  double amount = 1.0;   /* how much of it there is now: it comes and goes little by little */
};
constexpr double kRelief = 0.34, kFeather = 0.045;   /* how much depth it takes around its window's, and the edge where it goes back to it */
/* over the map of paint(), in each content's place, where its window is the one that is seen. Its middle distance (the median) goes on its
   window's depth: what is nearer than that comes out of it and the rest goes in, without going over what there is, and at its edge it is
   back at the window's, or the frame would cut what comes out */
inline void paintContents(const std::vector<Window> &stack, const Depths &d, const std::vector<Content> &contents, int ox, int oy, int sw, int sh, int mw, int mh,
                          std::vector<uint8_t> &map, const std::vector<uint8_t> &top) {
  if (sw <= 0 || sh <= 0 || (int)map.size() != mw * mh || top.size() != map.size()) return;
  for (const Content &c : contents) {
    const auto own = d.now.find(c.window);
    if (!c.map || c.mw < 2 || c.mh < 2 || c.x1 <= c.x0 || c.y1 <= c.y0 || own == d.now.end() || c.amount <= 0.0) continue;
    size_t hist[256] = {0}, n = 0, seen = 0;
    for (int i = 0; i < c.mw * c.mh; i++) hist[c.map[i]]++, n++;
    int middle = 0;
    while (middle < 255 && (seen += hist[middle]) * 2 < n) middle++;
    size_t level = 0;
    for (size_t i = 0; i < stack.size(); i++)
      if (stack[i].uuid == c.window) level = i + 1;
    if (level == 0 || level > 254 || stack[level - 1].flat) continue;
    const int px0 = std::max(0, (int)std::ceil((c.x0 - ox) * mw / sw - 0.5)), px1 = std::min(mw, (int)std::ceil((c.x1 - ox) * mw / sw - 0.5));
    const int py0 = std::max(0, (int)std::ceil((c.y0 - oy) * mh / sh - 0.5)), py1 = std::min(mh, (int)std::ceil((c.y1 - oy) * mh / sh - 0.5));
    /* the columns' part once: a video that fills the screen is two million points, fifteen times per second */
    struct Column { int i; float t, soft; };
    std::vector<Column> cols((size_t)std::max(0, px1 - px0));
    auto step = [](double a, int size, double box) {
      const double f = std::max(0.0, std::min(size - 1.001, a * size - 0.5));
      return Column{(int)f, (float)(f - (int)f), (float)std::max(0.0, std::min(1.0, box / kFeather))};
    };
    for (int x = px0; x < px1; x++) {
      const double u = (ox + (x + 0.5) * sw / mw - c.x0) / (c.x1 - c.x0);
      cols[(size_t)(x - px0)] = step(u, c.mw, std::min(u, 1.0 - u));
    }
    const float base = (float)(255.0 * own->second), amount = (float)(kRelief * c.amount);
    for (int y = py0; y < py1; y++) {
      const double v = (oy + (y + 0.5) * sh / mh - c.y0) / (c.y1 - c.y0);
      const Column r = step(v, c.mh, std::min(v, 1.0 - v));
      const uint8_t *m0 = c.map + (size_t)r.i * c.mw, *m1 = m0 + c.mw;
      for (int x = px0; x < px1; x++) {
        const size_t k = (size_t)y * mw + x;
        if (top[k] != level) continue;   /* another one covers it */
        const Column &l = cols[(size_t)(x - px0)];
        const float a = m0[l.i] + (m0[l.i + 1] - m0[l.i]) * l.t, b = m1[l.i] + (m1[l.i + 1] - m1[l.i]) * l.t;
        const float soft = std::min(l.soft, r.soft);
        const float out = base + amount * (a + (b - a) * r.t - (float)middle) * soft * soft * (3.0f - 2.0f * soft);
        map[k] = (uint8_t)(std::max(0.0f, std::min(255.0f, out)) + 0.5f);
      }
    }
  }
}

}  // namespace desk3d
