/* desk3d.h — (2.0, in the making) Full 3D mode: the whole desktop in 3D, each window at its depth. Rodolfo: «añade un 3d desktop mode que traiga
   a foco cada ventana dependiendo su foco, aprovecha el tilt de cabeza para poder ofrecer profundidad entre ventanas, asi te mantienes como un
   servicio permanente y no cambias focos en todo momento».

   Here, only where each window goes. The one with the focus is on the plane of the screen, where what is seen and where it is clicked are the
   same place; the others go behind, in the order they are stacked, and the wallpaper behind them all. The panels and what is always on top stay
   on the plane. A change of focus is not a jump: each window travels to its new depth. With that, a map of depth (near = 1) painted with their
   rectangles, which the viewer's converter takes as it takes a game's; and the head moves what is behind against what is on the plane.
   The picture is the capture of the whole screen without our own window (WindowCapture::startOutput, exclude_from_capture): MEASURED on
   1 Dec in a separate KWin 6.8, with a window excluded what is under it comes out, menus and panels included.
   Alone: tools/prueba_desk3d.cpp */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace desk3d {

struct Window {
  std::string uuid;
  int x = 0, y = 0, w = 0, h = 0;
  bool active = false, above = false;   /* it has the focus; it is always on top (it stays on the plane) */
};

/* depth, from 0 (the farthest, the wallpaper) to 1 (the plane of the screen). The first one behind is already clearly behind; the next ones,
   closer and closer to each other, so that ten windows fit as well as two */
constexpr double kPlane = 1.0, kWallpaper = 0.0, kFirstBehind = 0.66, kLast = 0.18, kTravel = 0.22;
inline double behind(int k) { return k <= 0 ? kPlane : kLast + (kFirstBehind - kLast) * std::pow(0.62, (double)(k - 1)); }

/* where each window should be. `stack`: from the bottom to the top, as the compositor gives it. What has the focus counts as the top one even if
   another was raised without it */
inline std::map<std::string, double> places(const std::vector<Window> &stack) {
  std::map<std::string, double> out;
  std::string focus;
  for (const Window &w : stack)
    if (w.active) focus = w.uuid;
  int k = 0;
  if (focus.empty())   /* nothing has it (the desktop): the top one stays on the plane */
    for (size_t i = stack.size(); i-- > 0 && focus.empty();)
      if (!stack[i].above) focus = stack[i].uuid;
  for (size_t i = stack.size(); i-- > 0;) {
    const Window &w = stack[i];
    out[w.uuid] = w.uuid == focus || w.above ? kPlane : behind(++k);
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

/* the map, `mw` x `mh`, of a screen at `ox`,`oy` of `sw` x `sh`: 255 = the plane. From the bottom to the top, so that each one covers what it has
   under; where there is none, the wallpaper. A menu that leaves its window takes the depth of what it is over: it is on the plane with it
   while it is over its own */
inline void paint(const std::vector<Window> &stack, const Depths &d, int ox, int oy, int sw, int sh, int mw, int mh, std::vector<uint8_t> &map) {
  map.assign((size_t)std::max(0, mw) * (size_t)std::max(0, mh), (uint8_t)std::lround(255.0 * kWallpaper));
  if (sw <= 0 || sh <= 0) return;
  for (const Window &w : stack) {
    const auto it = d.now.find(w.uuid);
    if (it == d.now.end() || w.w <= 0 || w.h <= 0) continue;
    auto at = [](double v, int size) { return std::max(0, std::min(size, (int)std::lround(v))); };
    const int x0 = at((double)(w.x - ox) * mw / sw, mw), x1 = at((double)(w.x + w.w - ox) * mw / sw, mw);
    const int y0 = at((double)(w.y - oy) * mh / sh, mh), y1 = at((double)(w.y + w.h - oy) * mh / sh, mh);
    const uint8_t v = (uint8_t)std::lround(255.0 * std::max(0.0, std::min(1.0, it->second)));
    for (int y = y0; y < y1; y++) std::fill(map.begin() + (long)y * mw + x0, map.begin() + (long)y * mw + x1, v);
  }
}

}  // namespace desk3d
