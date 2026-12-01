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

/* the map, `mw` x `mh`, of a screen at `ox`,`oy` of `sw` x `sh`: 255 = the nearest. From the bottom to the top, so that each one covers what it has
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
                          std::vector<uint8_t> &map) {
  if (sw <= 0 || sh <= 0 || (int)map.size() != mw * mh) return;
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
    if (level == 0) continue;
    const int px0 = std::max(0, (int)std::ceil((c.x0 - ox) * mw / sw - 0.5)), px1 = std::min(mw, (int)std::ceil((c.x1 - ox) * mw / sw - 0.5));
    const int py0 = std::max(0, (int)std::ceil((c.y0 - oy) * mh / sh - 0.5)), py1 = std::min(mh, (int)std::ceil((c.y1 - oy) * mh / sh - 0.5));
    for (int y = py0; y < py1; y++)
      for (int x = px0; x < px1; x++) {
        const double sx = ox + (x + 0.5) * sw / mw, sy = oy + (y + 0.5) * sh / mh;
        bool covered = false;
        for (size_t i = level; i < stack.size() && !covered; i++)
          covered = sx >= stack[i].x && sx < stack[i].x + stack[i].w && sy >= stack[i].y && sy < stack[i].y + stack[i].h;
        if (covered) continue;
        const double u = (sx - c.x0) / (c.x1 - c.x0), v = (sy - c.y0) / (c.y1 - c.y0);
        const double fx = std::max(0.0, std::min(c.mw - 1.001, u * c.mw - 0.5)), fy = std::max(0.0, std::min(c.mh - 1.001, v * c.mh - 0.5));
        const int ix = (int)fx, iy = (int)fy;
        const double tx = fx - ix, ty = fy - iy;
        auto at = [&](int a, int b) { return (double)c.map[(size_t)(iy + b) * c.mw + ix + a]; };
        const double near = (at(0, 0) * (1 - tx) + at(1, 0) * tx) * (1 - ty) + (at(0, 1) * (1 - tx) + at(1, 1) * tx) * ty;
        const double edge = std::min(std::min(u, 1.0 - u), std::min(v, 1.0 - v)), soft = std::max(0.0, std::min(1.0, edge / kFeather));
        const double out = own->second + kRelief * ((near - middle) / 255.0) * c.amount * soft * soft * (3.0 - 2.0 * soft);
        map[(size_t)y * mw + x] = (uint8_t)std::lround(255.0 * std::max(0.0, std::min(1.0, out)));
      }
  }
}

}  // namespace desk3d
