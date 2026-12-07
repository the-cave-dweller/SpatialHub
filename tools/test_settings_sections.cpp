// (3.0.30) Ajustes by sections (src/settings_sections.h): the keys, the stepping LB and RB do, and the tiles' grid by width.
//   c++ -std=c++20 -Isrc tools/test_settings_sections.cpp -o /tmp/t && /tmp/t
#include <cstdio>
#include <vector>

#include "games_order.h"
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
  // (3.0.5x) Ajustes' one list and its index: anchors, where the reader is, and the way back from the strip
  namespace I = settingsindex;
  const std::vector<float> starts = {120.0f, 900.0f, 1500.0f, 2600.0f, 2900.0f, 3050.0f};   // the last three never reach the top
  const float most = 2500.0f;
  const std::vector<float> a = I::anchors(starts, most);
  bool rising = true;
  for (size_t k = 1; k < a.size(); k++) rising = rising && a[k] > a[k - 1];
  check(rising && a.back() == most, "anchors grow and the last one is the end of the list");
  check(a[0] == 120.0f && a[2] == 1500.0f, "a section that reaches the top: its heading at the top");
  bool back = true;
  for (int k = 0; k < (int)starts.size(); k++) back = back && I::here(I::at(starts, I::scrollFor(starts, (float)k, most), most)) == k;
  check(back, "clicking a section's icon shows that one, in the title and the index (the short ones at the end too)");
  check(I::at(starts, 0.0f, most) == 0.0f, "above the first heading (notices, first steps): the first section");
  check(I::here(I::at(starts, 1200.0f, most)) == 1 && I::at(starts, 1200.0f, most) > 1.4f, "half way through a section, the light half way to the next");
  check(I::scrollFor(starts, 1.5f, most) > I::scrollFor(starts, 1.0f, most) && I::scrollFor(starts, 1.5f, most) < I::scrollFor(starts, 2.0f, most),
        "dragging between two icons scrolls between their sections");
  check(I::at({}, 10.0f, most) == -1.0f, "no sections: no index");
  check(I::here(I::at(starts, most, most)) == (int)starts.size() - 1, "at the end of the list: the last section");
  // the strip's place, not rounded (games_order.h)
  const float h = 600.0f;
  check(games::stripPlace(games::stripY(3, 6, h, I::kStep), 6, h, I::kStep) == 3.0f, "an icon's middle is its place on the strip");
  check(games::stripPlace(-100.0f, 6, h, I::kStep) == 0.0f && games::stripPlace(5000.0f, 6, h, I::kStep) == 5.0f, "past the ends: the first and the last");
  check(games::stripAt(games::stripY(2, 6, h), 6, h) == 2, "Juegos' letters keep their step");
  std::printf("%s\n", failures ? "FAILED" : "all right");
  return failures ? 1 : 0;
}
