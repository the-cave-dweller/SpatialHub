// (3.0.58) the pinned tabs (src/pinned_tabs.h): keys and tab numbers, the factory row, pinning, unpinning and moving.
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
  for (const char *k : {"ajustes:display", "juegos", "integraciones", "ajustes", "efectos", "fondos", "ajustes:offload", "ajustes:smoke"})
    check(P::keyOf(P::tabOf(k)) == k, k);
  check(P::tabOf("ajustes:offload") == P::kSectionTab + S::Offload, "a section's tab number");
  // (3.0.58) the old 3D page is «Pantalla y 3D»: its saved key is that section's, and the old tab 0 too
  check(P::tabOf("3d") == P::kSectionTab + S::Display && P::keyOf(0) == "ajustes:display", "3D is «Pantalla y 3D»");
  check(P::normal({"3d", "juegos", "ajustes:display"}) == std::vector<std::string>{"ajustes:display", "juegos", "ajustes"}, "a row saved with 3D: that section, once");
  check(P::tabOf("ajustes:effects") < 0 && P::tabOf("fg") < 0 && P::tabOf("nope") < 0, "no tab for a page of its own, the old FG or a stranger");
  using V = std::vector<std::string>;
  check(P::defaults(true) == V{"ajustes:display", "juegos", "integraciones", "fondos", "efectos", "ajustes"}, "factory: 3D, Juegos, Integraciones, Fondos, Efectos, Ajustes");
  check(P::defaults(false) == V{"juegos", "integraciones", "fondos", "efectos", "ajustes"}, "without a lens monitor, no 3D");
  check(P::defaults(true, {"juegos", "efectos", "3d", "ajustes", "integraciones"}) == V{"juegos", "efectos", "ajustes:display", "integraciones", "fondos", "ajustes"},
        "factory, in the order the old tabs were left, Ajustes last");
  check(P::alwaysInSight("fondos") && P::alwaysInSight("efectos") && !P::alwaysInSight("juegos"), "Fondos and Efectos always in sight");
  check(P::normal({"juegos", "juegos", "fg", "fondos"}) == V{"juegos", "fondos", "ajustes"}, "a saved list: once each, known, Ajustes always");
  V v = P::defaults(true);
  check(P::toggle(v, "ajustes:offload") && v[v.size() - 2] == "ajustes:offload" && v.back() == "ajustes", "pinning goes at the end, Ajustes still last");
  check(P::toggle(v, "juegos") && !P::pinned(v, "juegos"), "unpinning");
  check(!P::toggle(v, "ajustes") && P::pinned(v, "ajustes"), "Ajustes is never taken out");
  check(!P::toggle(v, "ajustes:effects"), "nothing for a key with no tab");
  P::move(v, 0, 2);
  check(v == V{"integraciones", "fondos", "ajustes:display", "efectos", "ajustes:offload", "ajustes"}, "moving within the row");
  V many = P::defaults(true);
  for (const char *k : {"ajustes:camera", "ajustes:smoothness", "ajustes:offload"}) P::toggle(many, k);
  check(P::full(many) && (int)many.size() == P::kMost && !P::toggle(many, "ajustes:smoke"), "the row full: no more");
  std::printf("%s\n", failures ? "FAILED" : "all right");
  return failures ? 1 : 0;
}
