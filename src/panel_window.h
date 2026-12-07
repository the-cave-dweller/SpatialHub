/* panel_window.h — (3.0.58) the hub in a window of its own: where it is, how it is resized and moved, what each monitor remembers,
   and when it is a window at all. Rodolfo: «que sea una ventana libre», «no lo puedo arrastrar a la izquierda de la pantalla», «ni
   arriba»; and over a game or a video too, but never with the controller in the hand: the controller always gets the full card.

   All in the screen's logical points (what the layer's margins are in), with (0, 0) the monitor's top left corner. Header-only and
   pure; tools/test_panel_window.cpp */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <sstream>
#include <string>

namespace panelwindow {

struct Box {
  float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
};

/* the smallest window: the tabs still fit with their icons, and a row of Ajustes with its control */
constexpr float kLeastW = 640.0f, kLeastH = 440.0f;
/* the one it comes with: this part of the screen, centred */
constexpr float kFirstW = 0.62f, kFirstH = 0.78f;
/* what has to stay on the screen while it is moved: this much of the title bar, so it can always be taken back */
constexpr float kKeepW = 160.0f, kKeepH = 48.0f;
/* the band along each edge that resizes, inside the window, and the corner's square. (3.0.58) A little wider than a border, so the edge
   is easy to take (Rodolfo: «que haya ícono al borde para la redimensión en todas las direcciones») */
constexpr float kGrip = 9.0f, kCorner = 22.0f;

inline Box least(float screenW, float screenH) { return {0.0f, 0.0f, std::min(kLeastW, screenW), std::min(kLeastH, screenH)}; }

/* never smaller than the least (or the screen) nor bigger than the screen */
inline Box sized(Box b, float screenW, float screenH) {
  const Box l = least(screenW, screenH);
  b.w = std::clamp(std::isfinite(b.w) ? b.w : 0.0f, l.w, std::max(l.w, screenW));
  b.h = std::clamp(std::isfinite(b.h) ? b.h : 0.0f, l.h, std::max(l.h, screenH));
  return b;
}

/* moved anywhere on the screen, left and right even partly out of it, as long as `kKeepW` of its title bar stays in; never above the
   top edge (its bar would be lost) and its bar never below the bottom one */
inline Box placed(Box b, float screenW, float screenH) {
  if (!std::isfinite(b.x)) b.x = 0.0f;
  if (!std::isfinite(b.y)) b.y = 0.0f;
  const float keep = std::min(kKeepW, b.w);
  b.x = std::clamp(b.x, keep - b.w, std::max(keep - b.w, screenW - keep));
  b.y = std::clamp(b.y, 0.0f, std::max(0.0f, screenH - kKeepH));
  return b;
}

inline Box first(float screenW, float screenH) {
  Box b = sized({0.0f, 0.0f, std::round(screenW * kFirstW), std::round(screenH * kFirstH)}, screenW, screenH);
  b.x = std::round((screenW - b.w) * 0.5f), b.y = std::round((screenH - b.h) * 0.5f);
  return b;
}

/* ---- resizing by its edges ---- */
enum Edge { None = 0, Left = 1, Right = 2, Top = 4, Bottom = 8 };

/* the edges under the point (px, py) of a window `b` (its own points, the same as `b`'s): the corners first, wider than the edges */
inline int edgesAt(const Box &b, float px, float py, float grip = kGrip, float corner = kCorner) {
  if (px < b.x - grip || px > b.x + b.w + grip || py < b.y - grip || py > b.y + b.h + grip) return None;
  const bool l = px < b.x + grip, r = px > b.x + b.w - grip, t = py < b.y + grip, bo = py > b.y + b.h - grip;
  const bool lc = px < b.x + corner, rc = px > b.x + b.w - corner, tc = py < b.y + corner, bc = py > b.y + b.h - corner;
  int e = None;
  if ((l || r) && (tc || bc)) e |= (tc ? Top : Bottom) | (l ? Left : Right);
  else if ((t || bo) && (lc || rc)) e |= (t ? Top : Bottom) | (lc ? Left : Right);
  else e |= (l ? Left : 0) | (r ? Right : 0) | (t ? Top : 0) | (bo ? Bottom : 0);
  return e;
}

/* the cursor's name (the CSS / XCursor one) for those edges; nullptr = the usual arrow */
inline const char *cursorFor(int e) {
  switch (e) {
    case Left: return "w-resize";
    case Right: return "e-resize";
    case Top: return "n-resize";
    case Bottom: return "s-resize";
    case Top | Left: return "nw-resize";
    case Top | Right: return "ne-resize";
    case Bottom | Left: return "sw-resize";
    case Bottom | Right: return "se-resize";
    default: return nullptr;
  }
}

/* the same arrows for the pointer SpatialHub draws itself (the controller's, `cursor_3d = mando` or the controller leading the desktop):
   the axis of the double arrow cursor3d::drawResize paints. The mouse's theme cursor (cursorFor) and this one always agree */
enum Arrow { NoArrow = 0, ArrowWE, ArrowNS, ArrowNWSE, ArrowNESW };
inline Arrow arrowFor(int e) {
  switch (e) {
    case Left:
    case Right: return ArrowWE;
    case Top:
    case Bottom: return ArrowNS;
    case Top | Left:
    case Bottom | Right: return ArrowNWSE;
    case Top | Right:
    case Bottom | Left: return ArrowNESW;
    default: return NoArrow;
  }
}
/* and the arrow of a theme cursor's name (the ones the panel uses: its edges, the scroll bar's, the interface's width) */
inline Arrow arrowForName(const char *name) {
  if (!name) return NoArrow;
  static const struct {
    const char *name;
    Arrow arrow;
  } kNames[] = {{"w-resize", ArrowWE},     {"e-resize", ArrowWE},     {"ew-resize", ArrowWE},    {"n-resize", ArrowNS},   {"s-resize", ArrowNS},
                {"ns-resize", ArrowNS},    {"nw-resize", ArrowNWSE},  {"se-resize", ArrowNWSE},  {"ne-resize", ArrowNESW}, {"sw-resize", ArrowNESW}};
  for (const auto &n : kNames)
    if (!std::strcmp(n.name, name)) return n.arrow;
  return NoArrow;
}

/* `from` taken by edges `e` and pulled (dx, dy): the opposite edges stay where they were, the size never under the least, and the window
   never past the screen's edges on the sides being pulled */
inline Box resized(const Box &from, int e, float dx, float dy, float screenW, float screenH) {
  const Box l = least(screenW, screenH);
  float x0 = from.x, y0 = from.y, x1 = from.x + from.w, y1 = from.y + from.h;
  if (e & Left) x0 = std::clamp(x0 + dx, std::min(0.0f, x0), x1 - l.w);
  if (e & Right) x1 = std::clamp(x1 + dx, x0 + l.w, std::max(screenW, x1));
  if (e & Top) y0 = std::clamp(y0 + dy, std::min(0.0f, y0), y1 - l.h);
  if (e & Bottom) y1 = std::clamp(y1 + dy, y0 + l.h, std::max(screenH, y1));
  return {x0, y0, x1 - x0, y1 - y0};
}

/* ---- what each monitor remembers ----
   A line per monitor (its EDID key, as the controller wheel's place): where it was and its size, as fractions of that screen, so a change
   of resolution or scale keeps it in the same part of the screen. Before 3.0.58 the file held one line of four points: it is ignored */
struct Kept {
  float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;   /* fractions of the screen */
};
inline Kept keep(const Box &b, float screenW, float screenH) {
  if (screenW <= 0.0f || screenH <= 0.0f) return {};
  return {b.x / screenW, b.y / screenH, b.w / screenW, b.h / screenH};
}
inline Box from(const Kept &k, float screenW, float screenH) {
  return placed(sized({k.x * screenW, k.y * screenH, k.w * screenW, k.h * screenH}, screenW, screenH), screenW, screenH);
}
inline bool sane(const Kept &k) {
  return std::isfinite(k.x) && std::isfinite(k.y) && std::isfinite(k.w) && std::isfinite(k.h) && k.w > 0.05f && k.h > 0.05f && k.w <= 1.5f &&
         k.h <= 1.5f && k.x > -2.0f && k.x < 2.0f && k.y > -2.0f && k.y < 2.0f;
}
inline std::map<std::string, Kept> parse(const std::string &text) {
  std::map<std::string, Kept> out;
  std::stringstream lines(text);
  for (std::string line; std::getline(lines, line);) {
    std::stringstream fields(line);
    std::string key;
    Kept k;
    if (!(fields >> key >> k.x >> k.y >> k.w >> k.h)) continue;
    if (key.find_first_not_of("-+.0123456789") == std::string::npos) continue;   /* the old line of four numbers */
    if (sane(k)) out[key] = k;
  }
  return out;
}
inline std::string format(const std::map<std::string, Kept> &all) {
  std::string out;
  char line[96];
  for (const auto &one : all) {
    if (one.first.empty() || one.first.find_first_of(" \t\n") != std::string::npos || !sane(one.second)) continue;
    std::snprintf(line, sizeof line, " %.4f %.4f %.4f %.4f\n", (double)one.second.x, (double)one.second.y, (double)one.second.w, (double)one.second.h);
    out += one.first + line;
  }
  return out;
}

/* ---- (3.0.58) the mode each monitor remembers ----
   Rodolfo: the window or the full card, chosen with the pill, is remembered per monitor (its EDID key), as the window's place and size. A
   line per monitor, «KEY ventana» or «KEY pantalla». The file before held one word for all («ventana»): it is read as «*», what a monitor
   with no line of its own gets, and kept when a monitor's line is written */
constexpr const char *kAnyMonitor = "*";
inline std::map<std::string, bool> parseModes(const std::string &text) {
  std::map<std::string, bool> out;
  std::stringstream lines(text);
  for (std::string line; std::getline(lines, line);) {
    std::stringstream fields(line);
    std::string a, b;
    if (!(fields >> a)) continue;
    if (!(fields >> b)) {   /* the old file: one word for every monitor */
      if (a == "ventana" || a == "pantalla") out[kAnyMonitor] = a == "ventana";
      continue;
    }
    if (b == "ventana" || b == "pantalla") out[a] = b == "ventana";
  }
  return out;
}
inline std::string formatModes(const std::map<std::string, bool> &all) {
  std::string out;
  for (const auto &one : all)
    if (!one.first.empty() && one.first.find_first_of(" \t\n") == std::string::npos) out += one.first + (one.second ? " ventana\n" : " pantalla\n");
  return out;
}
/* a monitor's: its own line, else what was chosen for all before, else the full card */
inline bool modeFor(const std::map<std::string, bool> &all, const std::string &monitor) {
  auto it = all.find(monitor);
  if (it == all.end()) it = all.find(kAnyMonitor);
  return it != all.end() && it->second;
}

/* ---- when it is a window ----
   Rodolfo: the window is allowed over games and videos too, «pero no cuando se use con el mando». The user's choice (the title bar's pill)
   is honoured with the mouse and the keyboard anywhere the framed panel goes; opened by the controller, or as soon as the controller takes
   over, it is the full card. Once the controller had it, this opening stays the full card when the mouse comes back: the panel does not
   jump into a window under the pointer that has just been taken (what the hand reaches for would move away). The pill comes back with the
   mouse, so one click gives the window again, and the next opening with the mouse is the window. */
struct Mode {
  bool allowed = false;      /* the framed panel, not a column page (Efectos' or Fondos' preview) */
  bool chosen = false;       /* the user's pill: the window */
  bool controller = false;   /* the controller drives the panel now */
  bool padHad = false;       /* the controller opened it or took it during this opening */
};
inline Mode withController(Mode m, bool now) {
  m.controller = now;
  m.padHad = m.padHad || now;
  return m;
}
/* the pill pressed: what the user chose, and the controller's hold on this opening is let go */
inline Mode choose(Mode m, bool window) {
  m.chosen = window;
  if (!m.controller) m.padHad = false;
  return m;
}
inline bool inWindow(const Mode &m) { return m.allowed && m.chosen && !m.controller && !m.padHad; }
/* the pill: only where a window can be, and never while the controller drives */
inline bool pillShown(const Mode &m) { return m.allowed && !m.controller; }

}  // namespace panelwindow
