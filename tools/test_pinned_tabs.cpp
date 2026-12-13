// (3.1) the pinned tabs (src/pinned_tabs.h): keys and tab numbers, the factory row, pinning, unpinning and moving.
//   c++ -std=c++20 -Isrc tools/test_pinned_tabs.cpp -o /tmp/t && /tmp/t
#include <cstdio>
#include <vector>

#include "pinned_tabs.h"

static int failures = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failures++;
}

static void checkBands() {
  namespace P = pinnedtabs;
  using S = P::Side;
  using Ids = std::vector<int>;
  const int display = P::tabOf("3d");
  const std::vector<P::Tab> tabs = {{display, P::kDisplayKey}, {1, "juegos"}, {2, "integraciones"},
                                    {3, "ajustes"}, {81, "plugin:test:lights"}, {7, "gamepad"}};
  const auto factory = P::defaults(true);
  P::Layout layout = P::parseLayout("3d juegos\tintegraciones ajustes\n");
  Ids all, top, bottom, left;
  auto project = [&](S primary) { layout.project(tabs, primary, all, top, bottom, left); };
  project(S::Right);
  check(!layout.split() && P::normal(layout.pins) == factory && all == Ids{display, 1, 2, 3, 81, 7} && top.empty() && bottom.empty(),
        "old pin files leave the original row intact");
  check(!layout.moveTab(tabs, 1, int(S::Right), -1, S::Right) && !layout.moveTab(tabs, -2, int(S::Bottom), -1, S::Right) && !layout.split(),
        "reordering the original column does not create a split");
  for (S primary : {S::Left, S::Right, S::Top, S::Bottom}) {
    layout.order.clear();
    check(layout.moveTab(tabs, 1, int(S::Bottom), -1, primary), "first drop onto the bottom");
    project(primary);
    check(top.empty() && bottom == Ids{1} && all == Ids{display, 2, 3, 81, 7, 1} && layout.bandOf("integraciones") == P::Band::Primary,
          "untouched tabs inherit each of the four original edges");
  }
  layout.moveTab(tabs, 3, int(S::Top), -1, S::Right);
  layout.moveTab(tabs, 7, int(S::Bottom), 1, S::Right);
  layout.moveTab(tabs, 81, int(S::Top), 3, S::Right);
  project(S::Right);
  check(all == Ids{81, 3, display, 2, 7, 1} && top == Ids{81, 3} && bottom == Ids{7, 1},
        "plugins and the controller can be inserted before another tab on either band");
  P::Layout leftOnly;
  check(P::sideNamed("") == S::Right && leftOnly.moveTab(tabs, 1, int(S::Left), -1, S::Right),
        "a new profile starts on the right and a single tab can move left");
  leftOnly = P::parseLayout(P::formatLayout(leftOnly, factory));
  leftOnly.project(tabs, S::Right, all, top, bottom, left);
  check(left == Ids{1} && leftOnly.bandOf("integraciones") == P::Band::Primary && leftOnly.pins.empty(),
        "reopening keeps only the explicitly moved tab on the left");
  check(leftOnly.moveTab(tabs, 1, int(S::Right), 2, S::Right) && leftOnly.bandOf("juegos") == P::Band::Primary,
        "returning a left tab to the right restores its original placement");
  check(!layout.moveTab(tabs, 3, 99, -1, S::Right), "invalid edge is rejected");
  layout.moveTab(tabs, 7, int(S::Right), 2, S::Right);
  project(S::Right);
  check(all == Ids{81, 3, display, 7, 2, 1} && bottom == Ids{1}, "returning to the current column restores inheritance at the anchor");
  layout.moveTab(tabs, display, int(S::Right), -1, S::Right);
  project(S::Right);
  check(all == Ids{81, 3, 7, 2, display, 1}, "reordering within the inherited column");
  project(S::Top);
  layout.moveTab(tabs, 81, int(S::Top), 2, S::Top);
  project(S::Top);
  check(all == Ids{7, 81, 2, 3, display, 1} && top == Ids{81, 3} && bottom == Ids{1},
        "moving the primary row to the top interleaves inherited and explicit tabs");
  layout.moveTab(tabs, 1, int(S::Bottom), 2, S::Bottom);
  project(S::Bottom);
  check(all == Ids{81, 3, 7, 1, 2, display} && top == Ids{81, 3} && bottom == Ids{1},
        "moving the primary row to the bottom keeps explicit top tabs docked and accepts inherited anchors");

  const auto saved = P::formatLayout(layout, factory);
  layout = P::parseLayout(saved);
  check(P::formatLayout(layout, factory) == saved && P::normal(layout.pins) == factory, "reload preserves both band order and the legacy pin list");
  const std::vector<P::Tab> other = {{1, "juegos"}, {2, "integraciones"}, {3, "ajustes"}, {81, "plugin:new:page"}};
  layout.moveTab(other, 2, int(S::Top), 3, S::Right);
  layout.project(other, S::Right, all, top, bottom, left);
  check(all == Ids{2, 3, 81, 1} && top == Ids{2, 3} && bottom == Ids{1},
        "an unavailable section, controller and plugin are omitted; a reused plugin number inherits its own placement");
  auto back = tabs;
  back[4].id = 95;
  layout.project(back, S::Right, all, top, bottom, left);
  check(all == Ids{95, 2, 3, 7, display, 1} && top == Ids{95, 2, 3},
        "returning tabs keep their order after edits on another screen, even if a plugin changed number");

  layout.remove("juegos");
  layout.place("juegos", P::Band::Top, "ajustes", S::Right);
  layout.place("juegos", P::Band::Top, "juegos", S::Right);
  layout.project(back, S::Right, all, top, bottom, left);
  check(std::count(all.begin(), all.end(), 1) == 1 && top == Ids{95, 2, 1, 3} && bottom.empty(),
        "repinning and dropping on oneself keep a single entry");
  auto implicit = P::parseLayout("juegos ajustes\n[tab-bands] factory\ntop \"3d\"\nbottom \"ajustes:display\"\n"
                                 "primary \"ajustes\"\nbottom \"plugin:my:two words\"\n");
  check(implicit.split() && implicit.pins.empty() && implicit.order.size() == 3 && implicit.bandOf(P::kDisplayKey) == P::Band::Top,
        "factory membership stays dynamic and duplicate legacy aliases have a single placement");
  check(P::parseLayout(P::formatLayout(implicit, factory)).bandOf("plugin:my:two words") == P::Band::Bottom,
        "a stable plugin key can contain spaces");
  check(P::formatLayout({}, factory).empty(), "reset removes both stored pins and placements");
}

int main() {
  namespace P = pinnedtabs;
  namespace S = settingssections;
  for (const char *k : {"ajustes:display", "juegos", "integraciones", "ajustes", "efectos", "fondos", "ajustes:offload", "ajustes:smoke", "ajustes:neural"})
    check(P::keyOf(P::tabOf(k)) == k, k);
  check(P::tabOf("ajustes:offload") == P::kSectionTab + S::Offload, "a section's tab number");
  // (3.1) the old 3D page is «Pantalla y 3D»: its saved key is that section's, and the old tab 0 too
  check(P::tabOf("3d") == P::kSectionTab + S::Display && P::keyOf(0) == "ajustes:display", "3D is «Pantalla y 3D»");
  check(P::normal({"3d", "juegos", "ajustes:display"}) == std::vector<std::string>{"ajustes:display", "juegos", "ajustes"}, "a row saved with 3D: that section, once");
  check(P::tabOf("ajustes:effects") < 0 && P::tabOf("fg") < 0 && P::tabOf("nope") < 0, "no tab for a page of its own, the old FG or a stranger");
  using V = std::vector<std::string>;
  check(P::defaults(true) == V{"ajustes:display", "juegos", "integraciones", "ajustes"}, "factory: 3D, Juegos, Integraciones, Ajustes");
  check(P::defaults(false) == V{"juegos", "integraciones", "ajustes"}, "without a lens monitor, no 3D");
  check(P::defaults(true, {"juegos", "efectos", "3d", "ajustes", "integraciones"}) == V{"juegos", "ajustes:display", "integraciones", "ajustes"},
        "factory, in the order the old tabs were left, Ajustes last");
  // (3.2.10) Fondos, Efectos and neural rendering are pinned like any other (Rodolfo: «que se puedan arrastrar»)
  check(P::pinnable("efectos") && P::pinnable("fondos") && P::pinnable("ajustes:neural") && P::pinnable("juegos"), "Fondos, Efectos and neural pinnable");
  check(P::tabOf("ajustes:neural") == P::kSectionTab + S::Neural, "neural rendering has a tab of its own");
  check(P::normal({"efectos", "juegos", "fondos", "ajustes:camera"}) == V{"efectos", "juegos", "fondos", "ajustes:camera", "ajustes"}, "a row saved with them keeps them");
  {
    V r = P::defaults(true);
    {
      V t = r;
      check(P::toggle(t, "efectos") && P::pinAt(t, "fondos", 0) && P::pinned(t, "efectos") && t.front() == "fondos" && t.back() == "ajustes", "they are pinned");
    }
    P::DragPlace onIt{50.0f, 50.0f, 0.0f, 0.0f, 100.0f, 100.0f, 0.0f, 0.0f, 1000.0f, 800.0f, P::Side::Top};
    check(P::drop(P::Drag::Tile, onIt, "efectos", r) == P::Drop::Pin && P::drop(P::Drag::Tile, onIt, "ajustes:neural", r) == P::Drop::Pin,
          "Efectos' and neural rendering's tiles on the row: pinned");
    // every tab but Ajustes leaves the row when pulled out of it, wherever it is in it
    P::DragPlace away{500.0f, 600.0f, 0.0f, 0.0f, 600.0f, 60.0f, 0.0f, 0.0f, 1000.0f, 800.0f, P::Side::Top};
    bool out = true;
    for (const std::string &k : r) out = out && P::drop(P::Drag::Tab, away, k, r) == (k == "ajustes" ? P::Drop::KeepSettings : P::Drop::Unpin);
    P::DragPlace awayCol{500.0f, 400.0f, 0.0f, 0.0f, 200.0f, 800.0f, 0.0f, 0.0f, 1000.0f, 800.0f, P::Side::Left};
    for (const std::string &k : r) out = out && P::drop(P::Drag::Tab, awayCol, k, r) == (k == "ajustes" ? P::Drop::KeepSettings : P::Drop::Unpin);
    V left = r;
    for (const std::string &k : r) P::toggle(left, k);
    check(out && left == V{"ajustes"}, "each tab pulled out of a row or a column leaves it, whatever its place; Ajustes stays");
  }
  check(P::alwaysInSight("fondos") && P::alwaysInSight("efectos") && !P::alwaysInSight("juegos"), "Fondos and Efectos: a chip while unpinned");
  check(P::normal({"juegos", "juegos", "fg", "ajustes:smoke"}) == V{"juegos", "ajustes:smoke", "ajustes"}, "a saved list: once each, known, Ajustes always");
  V v = P::defaults(true);
  check(P::toggle(v, "ajustes:offload") && v[v.size() - 2] == "ajustes:offload" && v.back() == "ajustes", "pinning goes at the end, Ajustes still last");
  check(P::toggle(v, "juegos") && !P::pinned(v, "juegos"), "unpinning");
  check(!P::toggle(v, "ajustes") && P::pinned(v, "ajustes"), "Ajustes is never taken out");
  check(!P::toggle(v, "ajustes:effects"), "nothing for a key with no tab");
  P::move(v, 0, 2);
  check(v == V{"integraciones", "ajustes:offload", "ajustes:display", "ajustes"}, "moving within the row");
  V many = P::defaults(true);
  for (const char *k : {"ajustes:camera", "ajustes:smoothness", "ajustes:offload", "ajustes:plugins", "ajustes:smoke"}) P::toggle(many, k);
  check(P::full(many) && (int)many.size() == P::kMost && !P::toggle(many, "ajustes:interface"), "the row full: no more");
  checkBands();
  std::printf("%s\n", failures ? "FAILED" : "all right");
  return failures ? 1 : 0;
}
