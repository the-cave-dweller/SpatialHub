// (3.1) the hub's window (src/panel_window.h): its size and place on the screen, the edges that resize it, what each monitor
// remembers, when it is a window at all; and the tab row's drops (src/pinned_tabs.h).
//   c++ -std=c++20 -Isrc tools/test_panel_window.cpp -o /tmp/t && /tmp/t
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "cursor3d.h"
#include "panel_window.h"
#include "pinned_tabs.h"

static int failures = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failures++;
}
static bool near(float a, float b) { return std::fabs(a - b) < 0.51f; }

int main() {
  namespace W = panelwindow;
  const float sw = 2560.0f, sh = 1440.0f;

  // ---- where it may go (Rodolfo: «no lo puedo arrastrar a la izquierda de la pantalla», «ni arriba») ----
  const W::Box f = W::first(sw, sh);
  check(f.w < sw * 0.7f && f.h < sh * 0.85f && near(f.x, (sw - f.w) * 0.5f) && near(f.y, (sh - f.h) * 0.5f), "first: a part of the screen, centred");
  W::Box b = W::placed({-5000.0f, -300.0f, f.w, f.h}, sw, sh);
  check(near(b.x, W::kKeepW - f.w), "to the far left: past the edge, with its bar's end still on the screen");
  check(near(b.y, 0.0f), "to the top: up to the edge, never above it");
  b = W::placed({0.0f, 0.0f, f.w, f.h}, sw, sh);
  check(near(b.x, 0.0f) && near(b.y, 0.0f), "the top left corner is reachable");
  b = W::placed({9000.0f, 9000.0f, f.w, f.h}, sw, sh);
  check(near(b.x, sw - W::kKeepW) && near(b.y, sh - W::kKeepH), "far right and down: its bar stays in reach");
  b = W::placed({100.0f, 80.0f, f.w, f.h}, sw, sh);
  check(near(b.x, 100.0f) && near(b.y, 80.0f), "anywhere in between, as it was let go");
  b = W::placed({-200.0f, 10.0f, sw, sh}, sw, sh);
  check(near(b.x, -200.0f) && near(b.y, 10.0f), "a window as big as the screen still moves");
  b = W::placed({NAN, NAN, f.w, f.h}, sw, sh);
  check(std::isfinite(b.x) && std::isfinite(b.y), "nonsense numbers: a place on the screen");

  // ---- its size ----
  W::Box s = W::sized({0.0f, 0.0f, 100.0f, 100.0f}, sw, sh);
  check(near(s.w, W::kLeastW) && near(s.h, W::kLeastH), "never under the least");
  s = W::sized({0.0f, 0.0f, 9000.0f, 9000.0f}, sw, sh);
  check(near(s.w, sw) && near(s.h, sh), "never bigger than the screen");
  s = W::sized({0.0f, 0.0f, 100.0f, 100.0f}, 500.0f, 300.0f);
  check(near(s.w, 500.0f) && near(s.h, 300.0f), "on a screen smaller than the least: the screen");

  // ---- the edges ----
  const W::Box w{100.0f, 100.0f, 800.0f, 600.0f};
  check(W::edgesAt(w, 102.0f, 400.0f) == W::Left, "the left edge");
  check(W::edgesAt(w, 898.0f, 400.0f) == W::Right, "the right edge");
  check(W::edgesAt(w, 500.0f, 102.0f) == W::Top, "the top edge");
  check(W::edgesAt(w, 500.0f, 698.0f) == W::Bottom, "the bottom edge");
  check(W::edgesAt(w, 102.0f, 110.0f) == (W::Top | W::Left), "the top left corner, wider than the edge");
  check(W::edgesAt(w, 890.0f, 698.0f) == (W::Bottom | W::Right), "the bottom right corner");
  check(W::edgesAt(w, 898.0f, 112.0f) == (W::Top | W::Right), "the top right corner from its side");
  check(W::edgesAt(w, 104.0f, 690.0f) == (W::Bottom | W::Left), "the bottom left corner");
  check(W::edgesAt(w, 500.0f, 400.0f) == W::None && W::edgesAt(w, 20.0f, 400.0f) == W::None, "inside or far outside: none");
  check(!std::strcmp(W::cursorFor(W::Left), "w-resize") && !std::strcmp(W::cursorFor(W::Top | W::Right), "ne-resize") &&
            !std::strcmp(W::cursorFor(W::Bottom | W::Right), "se-resize") && W::cursorFor(W::None) == nullptr,
        "each edge its cursor");
  // (3.1) the same zones for both pointers: the mouse's theme cursor and the arrow SpatialHub draws for the controller's
  {
    struct Zone {
      float x, y;
      int edges;
      const char *cursor;
      W::Arrow arrow;
    } zones[] = {{102, 400, W::Left, "w-resize", W::ArrowWE},           {898, 400, W::Right, "e-resize", W::ArrowWE},
                 {500, 102, W::Top, "n-resize", W::ArrowNS},            {500, 698, W::Bottom, "s-resize", W::ArrowNS},
                 {102, 110, W::Top | W::Left, "nw-resize", W::ArrowNWSE}, {890, 698, W::Bottom | W::Right, "se-resize", W::ArrowNWSE},
                 {898, 112, W::Top | W::Right, "ne-resize", W::ArrowNESW}, {104, 690, W::Bottom | W::Left, "sw-resize", W::ArrowNESW}};
    bool all = true;
    for (const Zone &z : zones) {
      const int e = W::edgesAt(w, z.x, z.y);
      const char *c = W::cursorFor(e);
      const bool ok = e == z.edges && c && !std::strcmp(c, z.cursor) && W::arrowFor(e) == z.arrow && W::arrowForName(c) == z.arrow;
      if (!ok) std::printf("     zone %.0f,%.0f: edges %d, cursor %s, arrow %d\n", (double)z.x, (double)z.y, e, c ? c : "-", (int)W::arrowFor(e));
      all = all && ok;
    }
    check(all, "the 8 zones: the mouse's cursor and the controller's drawn arrow agree");
    check(W::arrowFor(W::None) == W::NoArrow && W::arrowForName(nullptr) == W::NoArrow && W::arrowForName("grabbing") == W::NoArrow,
          "no zone: the usual pointer for both");
    check(W::arrowForName("ew-resize") == W::ArrowWE && W::arrowForName("ns-resize") == W::ArrowNS, "the width's and the scroll bar's cursors too");
    check(W::edgesAt(w, 100.0f + W::kGrip - 1.0f, 400.0f) == W::Left && W::edgesAt(w, 100.0f + W::kGrip + 1.0f, 400.0f) == W::None,
          "the grab band: kGrip wide inside the edge");
    check(W::edgesAt(w, 100.0f - W::kGrip + 1.0f, 400.0f) == W::Left, "and as far just outside it");
    // the drawn arrows: one image per axis, the point in the middle, each one the shape of its axis
    const float rgb[3] = {0.3f, 0.6f, 1.0f};
    auto alphaAt = [](const cursor3d::Image &im, int dx, int dy) { return im.bgra[((size_t)(im.hotY + dy) * (size_t)im.w + (size_t)(im.hotX + dx)) * 4 + 3]; };
    bool shapes = true;
    for (int a = W::ArrowWE; a <= W::ArrowNESW; a++) {
      const cursor3d::Image im = cursor3d::drawResize(72, rgb, a);
      const int r = (int)(72 * 0.30f) - 3;   /* just inside a tip */
      const int ux = a == W::ArrowNS ? 0 : 1, uy = a == W::ArrowWE ? 0 : a == W::ArrowNESW ? -1 : 1;
      const int fx = a == W::ArrowWE || a == W::ArrowNS ? r : (int)(r * 0.7071f), fy = fx;
      const bool along = alphaAt(im, ux * fx, uy * fy) > 200 && alphaAt(im, -ux * fx, -uy * fy) > 200;
      const bool across = alphaAt(im, -uy * fx, ux * fy) < 140;   /* across the axis, as far: shadow at most */
      const bool middle = im.w > 0 && im.hotX == im.w / 2 && im.hotY == im.h / 2 && alphaAt(im, 0, 0) > 240;
      if (!(along && across && middle)) std::printf("     arrow %d: along %d across %d middle %d\n", a, along, across, middle);
      shapes = shapes && along && across && middle;
    }
    check(shapes, "the controller's arrows: both tips along their axis, nothing across it, the point in the middle");
  }

  // ---- resizing ----
  W::Box r = W::resized(w, W::Left, -50.0f, 0.0f, sw, sh);
  check(near(r.x, 50.0f) && near(r.w, 850.0f) && near(r.x + r.w, 900.0f), "the left edge out: the right one stays");
  r = W::resized(w, W::Left, 500.0f, 0.0f, sw, sh);
  check(near(r.w, W::kLeastW) && near(r.x + r.w, 900.0f), "the left edge in: no smaller than the least, the right edge still");
  r = W::resized(w, W::Top | W::Left, -500.0f, -500.0f, sw, sh);
  check(near(r.x, 0.0f) && near(r.y, 0.0f) && near(r.x + r.w, 900.0f) && near(r.y + r.h, 700.0f), "the top left corner: up to the screen's corner");
  r = W::resized(w, W::Bottom | W::Right, 40.0f, 30.0f, sw, sh);
  check(near(r.x, 100.0f) && near(r.y, 100.0f) && near(r.w, 840.0f) && near(r.h, 630.0f), "the bottom right corner");
  r = W::resized(w, W::Right, 9000.0f, 0.0f, sw, sh);
  check(near(r.x + r.w, sw), "the right edge: up to the screen's");
  r = W::resized(w, W::Top, 0.0f, 400.0f, sw, sh);
  check(near(r.h, W::kLeastH) && near(r.y + r.h, 700.0f), "the top edge down: the bottom stays");

  // ---- each monitor's ----
  const W::Box kept{300.0f, 200.0f, 1200.0f, 900.0f};
  std::map<std::string, W::Kept> all;
  all["SAM-7419-HNTX"] = W::keep(kept, sw, sh);
  all["GSM-5B7F-0"] = W::keep({0.0f, 0.0f, 640.0f, 480.0f}, 1280.0f, 1024.0f);
  const std::string text = W::format(all);
  const auto back = W::parse(text);
  check(back.size() == 2, "both monitors written and read");
  const W::Box same = W::from(back.at("SAM-7419-HNTX"), sw, sh);
  check(near(same.x, 300.0f) && near(same.y, 200.0f) && near(same.w, 1200.0f) && near(same.h, 900.0f), "the same screen: the same window");
  const W::Box bigger = W::from(back.at("SAM-7419-HNTX"), 3840.0f, 2160.0f);
  check(near(bigger.x, 450.0f) && near(bigger.w, 1800.0f), "another resolution: the same part of the screen");
  check(W::parse("400 120 1197 672\n").empty(), "the old line of four numbers: ignored");
  check(W::parse("KEY nan 0 0.5 0.5\nKEY2 0.1 0.1 0 0.5\n").empty(), "nonsense: ignored");

  // ---- (3.1) the mode, per monitor (Rodolfo: as the window's place and size) ----
  {
    auto modes = W::parseModes("ventana\n");   // the old file: one word for every monitor
    check(W::modeFor(modes, "SAM-G90XF") && W::modeFor(modes, "CRT-75"), "the old global window: every monitor's default");
    modes["CRT-75"] = false;   // the pill on the CRT: the full card there
    const auto again = W::parseModes(W::formatModes(modes));
    check(!W::modeFor(again, "CRT-75") && W::modeFor(again, "SAM-G90XF") && again.count(W::kAnyMonitor) == 1,
          "one monitor's choice kept; the others keep the old default, written and read back");
    auto fresh = W::parseModes("");
    check(!W::modeFor(fresh, "SAM-G90XF"), "nothing saved: the full card");
    fresh["SAM-G90XF"] = true;
    const auto f2 = W::parseModes(W::formatModes(fresh));
    check(W::modeFor(f2, "SAM-G90XF") && !W::modeFor(f2, "CRT-75"), "a window on one monitor only");
    check(W::parseModes("bad line here\nX\nSAM ventana extra\n").size() == 1, "lines that are not a monitor and its mode are skipped");
    // the controller wins on opening, and does not change what is saved: the mode is chosen only by the pill
    W::Mode pad{true, W::modeFor(f2, "SAM-G90XF"), false, true};
    check(!W::inWindow(pad) && pad.chosen, "opened by the controller on a window monitor: the full card, the saved window untouched");
  }

  // ---- when it is a window (Rodolfo: over games and videos too, never with the controller) ----
  W::Mode m{true, true, false, false};
  check(W::inWindow(m) && W::pillShown(m), "the mouse, the window chosen: a window, with its pill");
  W::Mode game = m;   // over a game or a video the rule is the same
  check(W::inWindow(game), "over a game with the mouse: the window too");
  W::Mode full{true, false, false, false};
  check(!W::inWindow(full) && W::pillShown(full), "the full card chosen: the full card, with its pill");
  W::Mode opened = W::withController(m, true);
  check(!W::inWindow(opened) && !W::pillShown(opened), "opened by the controller: the full card and no pill");
  W::Mode taken = W::withController(m, true);
  taken = W::withController(taken, false);
  check(!W::inWindow(taken) && W::pillShown(taken), "the mouse back after the controller: still the full card, the pill back");
  taken = W::choose(taken, true);
  check(W::inWindow(taken), "the pill pressed then: the window again");
  W::Mode column{false, true, false, false};
  check(!W::inWindow(column) && !W::pillShown(column), "a column page (Efectos' preview): never a window");
  W::Mode stuck = W::choose(W::withController(m, true), true);
  check(!W::inWindow(stuck), "the pill cannot give a window while the controller drives");

  // ---- the tab row, by dragging (Rodolfo: «que para las pestañas sea todo de arrastrar, no de un botón») ----
  namespace P = pinnedtabs;
  using V = std::vector<std::string>;
  const V row = P::defaults(true);
  // a frame of 1600 x 1000 with the row at the top: 52 high over the content's width
  P::DragPlace top{0.0f, 0.0f, 200.0f, 100.0f, 1200.0f, 52.0f, 0.0f, 0.0f, 1600.0f, 1000.0f, P::Side::Top};
  top.x = 600.0f, top.y = 120.0f;
  check(P::drop(P::Drag::Tab, top, "juegos", row) == P::Drop::Reorder, "a tab along its row: reorder");
  top.y = 400.0f;
  check(P::drop(P::Drag::Tab, top, "juegos", row) == P::Drop::Unpin, "a tab pulled into the content: out of the row");
  check(P::drop(P::Drag::Tab, top, "ajustes", row) == P::Drop::KeepSettings, "Ajustes pulled out: it stays, and says so");
  top.y = 980.0f;
  check(P::drop(P::Drag::Tab, top, "juegos", row) == P::Drop::ToBottom, "a tab to the bottom edge: the row goes down");
  check(P::drop(P::Drag::Row, top, "", row) == P::Drop::ToBottom, "the row's ground to the bottom edge: the row goes down");
  top.x = 20.0f, top.y = 500.0f;
  check(P::drop(P::Drag::Tab, top, "juegos", row) == P::Drop::ToLeft, "to the left edge: a column on the left");
  top.x = 1590.0f;
  check(P::drop(P::Drag::Row, top, "", row) == P::Drop::ToRight, "to the right edge: a column on the right");
  top.x = 10.0f, top.y = 990.0f;
  check(P::drop(P::Drag::Tab, top, "juegos", row) == P::Drop::ToBottom, "a corner: the nearer edge");
  top.x = 800.0f, top.y = 500.0f;
  check(P::drop(P::Drag::Row, top, "", row) == P::Drop::None, "the row's ground let go in the middle: nothing");
  // the factory column on the left: 64 wide, from 120 to 900
  P::DragPlace left{0.0f, 0.0f, 200.0f, 120.0f, 64.0f, 780.0f, 0.0f, 0.0f, 1600.0f, 1000.0f, P::Side::Left};
  check(P::kFactorySide == P::Side::Right, "the factory row: a column on the right");
  left.x = 230.0f, left.y = 400.0f;
  check(P::drop(P::Drag::Tab, left, "juegos", row) == P::Drop::Reorder, "a tab along its column: reorder");
  left.x = 700.0f;
  check(P::drop(P::Drag::Tab, left, "juegos", row) == P::Drop::Unpin, "a tab pulled out of its column: out");
  left.x = 20.0f, left.y = 500.0f;
  check(P::drop(P::Drag::Tab, left, "juegos", row) == P::Drop::Unpin, "its own edge: not a move (the content's side of the column is out)");
  left.x = 800.0f, left.y = 20.0f;
  check(P::drop(P::Drag::Tab, left, "juegos", row) == P::Drop::ToTop, "from the column to the top edge: a row on top");
  left.x = 260.0f, left.y = 400.0f;
  check(P::drop(P::Drag::Tile, left, "ajustes:offload", row) == P::Drop::Pin, "a tile onto the column: pinned");
  check(P::sideOf(P::Drop::ToRight, P::Side::Left) == P::Side::Right && P::sideOf(P::Drop::Reorder, P::Side::Top) == P::Side::Top, "the side a drop leaves");
  check(P::sideNamed(P::sideWord(P::Side::Bottom)) == P::Side::Bottom && P::sideNamed(P::sideWord(P::Side::Right)) == P::Side::Right &&
            P::sideNamed("") == P::Side::Right && P::sideNamed("abajo") == P::Side::Bottom,
        "the saved word, and nothing saved is the factory column");
  top.x = 600.0f, top.y = 110.0f;
  check(P::drop(P::Drag::Tile, top, "ajustes:offload", row) == P::Drop::Pin, "a tile onto the row: pinned");
  check(P::drop(P::Drag::Tile, top, "juegos", row) == P::Drop::None, "a tile already in the row: nothing");
  V many = row;
  for (const char *k : {"ajustes:smoke", "ajustes:smoothness", "ajustes:offload", "ajustes:plugins", "ajustes:interface"}) P::toggle(many, k);
  check(P::drop(P::Drag::Tile, top, "ajustes:camera", many) == P::Drop::Full, "a tile onto a full row: refused, with the reason");
  top.y = 600.0f;
  check(P::drop(P::Drag::Tile, top, "ajustes:offload", row) == P::Drop::None, "a tile let go away from the row: nothing");
  top.y = 990.0f;
  check(P::drop(P::Drag::Tile, top, "ajustes:offload", row) == P::Drop::None, "a tile at an edge does not move the row");
  check(P::slotAt(50.0f, {100.0f, 200.0f, 300.0f}) == 0 && P::slotAt(250.0f, {100.0f, 200.0f, 300.0f}) == 2 &&
            P::slotAt(400.0f, {100.0f, 200.0f, 300.0f}) == 3,
        "where it falls among the tabs");
  V v = row;
  check(P::pinAt(v, "ajustes:offload", 1) && v[1] == "ajustes:offload", "pinned where it fell");
  V w2 = row;
  check(P::pinAt(w2, "ajustes:camera", 99) && w2.back() == "ajustes", "let go after Ajustes: Ajustes stays the last");
  check(!P::pinAt(v, "ajustes:offload", 0) && !P::pinAt(v, "ajustes", 0), "not twice, and Ajustes is always there");

  // LB / RB: one press, one tab, in the row's order (Rodolfo: «de Integraciones, RB necesita dos pulsaciones»)
  {
    const std::vector<int> seen{0, 1, 2, 6, 5, 3};          // 3D, Juegos, Integraciones, Fondos, Efectos, Ajustes
    const std::vector<bool> opens{true, true, true, true, false, true};   // Efectos grey here
    bool all = true;
    for (size_t k = 0; k < seen.size(); k++) {
      if (!opens[k]) continue;
      const int next = P::cycle(seen, opens, seen[k], 1), back = P::cycle(seen, opens, next, -1);
      all = all && next != seen[k] && back == seen[k];
    }
    check(all, "from every tab RB goes one on and LB back");
    check(P::cycle(seen, opens, 2, 1) == 6, "from Integraciones RB: Fondos at once");
    check(P::cycle(seen, opens, 6, 1) == 3, "a grey tab is passed over in the same press");
    check(P::cycle(seen, opens, 3, 1) == 0 && P::cycle(seen, opens, 0, -1) == 3, "round past the ends");
    check(P::cycle(seen, opens, 4, 1) == 0 && P::cycle(seen, opens, 70, -1) == 3, "from a page out of the row: the first, or the last");
    check(P::cycle({}, {}, 2, 1) == -1, "no row: nothing");
  }
  std::printf("%s\n", failures ? "FAILED" : "all right");
  return failures ? 1 : 0;
}
