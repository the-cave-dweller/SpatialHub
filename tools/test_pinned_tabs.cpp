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
  std::printf("%s\n", failures ? "FAILED" : "all right");
  return failures ? 1 : 0;
}
