// (3.0.30) Ajustes by sections (src/settings_sections.h): the keys, the stepping LB and RB do, and the tiles' grid by width.
//   c++ -std=c++20 -Isrc tools/test_settings_sections.cpp -o /tmp/t && /tmp/t
#include <cstdio>
#include <vector>

#include "settings_sections.h"

static int failures = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failures++;
}

int main() {
  namespace S = settingssections;
  namespace G = settingsgrid;
  for (int s = 0; s < S::kCount; s++) check(S::byKey(S::info(s).key) == s, S::info(s).key);
  check(S::byKey("") == -1 && S::byKey("nope") == -1, "an unknown key is the home");
  check(!S::ownPage(S::Effects) && !S::ownPage(S::Neural) && !S::ownPage(S::Games), "Efectos, neural and Juegos open their own pages");
  const std::vector<int> shown = {S::Display, S::Smoothness, S::Effects, S::Offload, S::Program};
  check(S::step(shown, S::Smoothness, 1) == S::Offload, "RB skips a tile that opens another page");
  check(S::step(shown, S::Program, 1) == S::Display, "RB goes round");
  check(S::step(shown, S::Display, -1) == S::Program, "LB goes round");
  // the grid: 11 tiles
  const G::Grid wide = G::layout(1724.0f, 780.0f, 11);   // 2560x1440 at scale 1, or 3840x2160 at 1.5
  check(wide.columns == 4 && wide.rows == 3 && wide.tall, "a wide card: four columns of tall tiles");
  const G::Grid small = G::layout(1124.0f, 450.0f, 11);  // 1366x768
  check(small.columns == 4 && small.rows * small.h + (small.rows - 1) * G::kGap <= 450.5f, "1366x768: four columns that fit");
  const G::Grid narrow = G::layout(700.0f, 900.0f, 11);  // a narrow window, or a high scale
  check(narrow.columns == 2 && narrow.w >= G::kLeastWidth, "a narrow card: two columns, never narrower than the least");
  const G::Grid tiny = G::layout(240.0f, 900.0f, 11);
  check(tiny.columns == 1, "narrower than two tiles: one column");
  check(G::widest(10000.0f) == G::kMostColumns, "never more than six columns");
  std::printf("%s\n", failures ? "FAILED" : "all right");
  return failures ? 1 : 0;
}
