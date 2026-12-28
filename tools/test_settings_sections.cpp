// (3.0.30) Ajustes by sections (src/settings_sections.h): the keys, the stepping LB and RB do, and the tiles' grid by width.
//   c++ -std=c++20 -Isrc tools/test_settings_sections.cpp -o /tmp/t && /tmp/t
#include <cmath>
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
  // the grid: 11 compact tiles (3.2.4: short horizontal cards, one row of text per tile)
  const G::Grid wide = G::layout(1724.0f, 780.0f, 11);   // 2560x1440 at scale 1, or 3840x2160 at 1.5
  check(wide.columns == G::kMostColumns && wide.h == G::kMostHeight && wide.rows == 2 && !wide.tall, "a wide card: six columns, as tall as they may be");
  const G::Grid small = G::layout(1124.0f, 450.0f, 11);  // 1366x768
  check(small.columns >= 3 && small.w >= G::kLeastWidth && small.h >= G::kLeastHeight && small.h <= G::kMostHeight, "1366x768: tiles never narrower than the least, in the height range");
  check(G::layout(1124.0f, 200.0f, 11).h == G::kLeastHeight, "little room: the least height (the list scrolls)");
  const G::Grid fill = G::layout(1124.0f, 330.0f, 11);
  check(fill.rows == 3 && std::fabs(fill.h * 3.0f + G::kGap * 2.0f - 330.0f) < 1.5f, "the rows fill the height there is");
  const G::Grid narrow = G::layout(700.0f, 900.0f, 11);  // a narrow window, or a high scale
  check(narrow.columns == 2 && narrow.w >= G::kLeastWidth, "a narrow card: two columns, never narrower than the least");
  const G::Grid tiny = G::layout(240.0f, 900.0f, 11);
  check(tiny.columns == 1, "narrower than two tiles: one column");
  check(G::layout(1724.0f, 780.0f, 3).columns == 3, "never more columns than tiles");
  check(G::widest(10000.0f) == G::kMostColumns, "never more than six columns");
  // (3.2.4) «Páginas propias» opposite the tab bar
  check(G::ownColumnSide(3, 1000.0f) == 0 && G::ownColumnSide(2, 1000.0f) == 1, "tabs on the right: the column on the left, and the reverse");
  check(G::ownColumnSide(0, 1000.0f) == -1 && G::ownColumnSide(1, 1000.0f) == -1, "a row of tabs: the group stays under the categories");
  check(G::ownColumnSide(3, 600.0f) == -1 && G::ownColumnSide(3, 1000.0f, 1.5f) == -1, "too narrow a body (or a high scale): the group stays under");
  // Eight categories and a shortcut fit the same three rows on a desktop.
  const auto desktop = G::home(1134, 800, 8, 1, 1, 3, 150);
  check(desktop.joined && desktop.main.columns == 3 && desktop.height <= 800, "use the last cell without reserving an empty column");
  const auto window = G::home(664, 386, 8, 1, 1, 3, 150);
  check(window.main.columns == 2 && window.height <= 386 && window.main.h >= 72, "window: all categories plus the shortcut in the space left");
  check(G::move(9, 3, 5, 0, 1, 8) == 9 && G::move(9, 3, 9, 0, -1, 8) == 5, "the pad moves vertically past the non-interactive heading");
  check(G::move(9, 3, 7, 1, 0, 8) == 9 && G::move(9, 3, 9, -1, 0, 8) == 7, "the pad can cross the heading in either direction");
  const auto scaled = G::home(1134, 830, 8, 1, 1.5f, 3, 140);
  check(scaled.main.columns == 2 && scaled.pages.h >= G::kShortHeight && scaled.height <= 830, "large text: use spare room for the page state");
  check(G::home(664, 386, 8, 2, 1, 3, 132).height <= 386, "fit two shortcuts under four rows when Games is unpinned");
  bool bounds = true, sized = true;
  for (int w : {230, 404, 551, 552, 664, 779, 780, 835, 900, 1116, 1134, 1440, 1724, 2500})
    for (int h : {-50, 208, 386, 532, 800, 1050})
      for (float scale : {1.0f, 1.25f, 1.5f, 2.0f})
        for (int main = 1; main <= 12; main++)
          for (int links = 0; links <= 3; links++)
            for (int side = 0; side < 4; side++) {
              auto plan = G::home((float)w, (float)h, main, links, scale, side, 156);
              sized &= plan.main.h >= 72 && plan.main.h <= 192 && plan.main.columns <= G::widest((float)w, scale);
              std::vector<panellayout::Cell> placed;
              auto add = [&](panellayout::Cell a) {
                bounds &= a.x >= -0.01f && a.y >= -0.01f && a.w > 0 && a.h > 0 &&
                          a.x + a.w <= (float)w + 0.01f && a.y + a.h <= plan.height + 0.01f;
                for (const auto &b : placed)
                  bounds &= a.x + a.w <= b.x + 0.01f || b.x + b.w <= a.x + 0.01f ||
                            a.y + a.h <= b.y + 0.01f || b.y + b.h <= a.y + 0.01f;
                placed.push_back(a);
              };
              for (int i = 0; i < main; i++) add(plan.category(i));
              if (links) add(plan.heading);
              for (int i = 0; i < links; i++) add(plan.page(i));
            }
  check(bounds, "category tiles, heading and page hit areas stay in bounds without overlap");
  check(sized, "keep scale, room for the second line and the state on short screens");
  // (3.0.56) Ajustes' one list and its index: anchors, where the reader is, and the way back from the strip
  namespace I = settingsindex;
  const std::vector<float> starts = {120.0f, 900.0f, 1500.0f, 2600.0f, 2900.0f, 3050.0f};   // the last three never reach the top
  const float most = 2500.0f;
  const std::vector<float> a = I::anchors(starts, most);
  bool rising = true;
  for (size_t k = 1; k < a.size(); k++) rising = rising && a[k] > a[k - 1];
  check(rising && a.back() == most, "anchors grow and the last one is the end of the list");
  check(a[0] == 120.0f && a[2] == 1500.0f, "a section that reaches the top: its heading at the top");
  bool back = true;
  for (int k = 0; k < (int)starts.size(); k++) back = back && I::here(I::focus(starts, I::scrollFor(starts, (float)k, most), most)) == k;
  check(back, "clicking a section's icon shows that one, in the title and the index (the short ones at the end too)");
  check(I::focus(starts, 0.0f, most) == 0.0f, "above the first heading: the first section");
  check(I::focus(starts, 1200.0f, most) == 1.0f, "half way through a section: that one, the light on its icon");
  check(I::scrollFor(starts, 1.5f, most) > I::scrollFor(starts, 1.0f, most) && I::scrollFor(starts, 1.5f, most) < I::scrollFor(starts, 2.0f, most),
        "dragging between two icons scrolls between their sections");
  check(I::focus({}, 10.0f, most) == -1.0f, "no sections: no index");
  check(I::here(I::focus(starts, most, most)) == (int)starts.size() - 1, "at the end of the list: the last section");
  // (3.0.56) the section in focus: whole while its rows are read, crossing over only near the next one
  check(I::focus(starts, 400.0f, most) == 0.0f, "reading a section: it alone in focus");
  check(I::focus(starts, 900.0f - 70.0f, most) > 0.4f && I::focus(starts, 900.0f - 70.0f, most) < 0.6f, "half way through the crossing: half and half");
  check(I::focus(starts, 900.0f, most) == 1.0f, "at the next heading: the next one");
  bool focusBack = true;
  for (int k = 0; k < (int)starts.size(); k++) focusBack = focusBack && I::focus(starts, I::scrollFor(starts, (float)k, most), most) == (float)k;
  check(focusBack, "a click on an icon puts that section in focus, the short ones at the end too");
  check(I::seen(0.0f, 0) == 1.0f && I::seen(0.0f, 2) == I::kFaint && I::seen(0.0f, 2, true) == I::kFaintNotice, "the others almost vanish; their notices a bit less");
  check(I::seen(0.5f, 0) == I::seen(0.5f, 1), "crossing over: both the same");
  // (3.1) centred: a section that fits comes to the middle of the view, a taller one with its heading a little under the top
  {
    const std::vector<float> c = {300.0f, 600.0f, 1000.0f, 2600.0f, 2800.0f};   // with the list's room above (300) and under
    const float view = 800.0f, end = 3300.0f, cMost = end - view;
    const std::vector<float> ca = I::anchors(c, cMost, view, end);
    check(std::fabs(ca[0] - (300.0f + 150.0f - 400.0f)) < 0.5f, "a short first section, centred thanks to the room above");
    check(std::fabs(ca[2] - (1000.0f - I::kTallMargin)) < 0.5f, "one taller than the view: its heading a little under the top");
    bool up = true;
    for (size_t k = 1; k < ca.size(); k++) up = up && ca[k] > ca[k - 1];
    check(up && ca.back() <= cMost, "centred anchors still grow and stay in the list");
    check(I::fits(c, 1, view, end) && !I::fits(c, 2, view, end), "the snap only for one that fits");
    bool centredBack = true;
    for (int k = 0; k < (int)c.size(); k++)
      centredBack = centredBack && I::here(I::focus(c, I::scrollFor(c, (float)k, cMost, view, end), cMost, view, end)) == k;
    check(centredBack, "a jump to a section, centred, puts it in focus");
    const float midway = 0.5f * (ca[0] + ca[1]);
    check(std::fabs(I::focus(c, midway, cMost, view, end) - 0.5f) < 0.01f, "focus crosses over half way: the section nearest the middle");
  }
  // the strip's place, not rounded (games_order.h)
  const float h = 600.0f;
  check(games::stripPlace(games::stripY(3, 6, h, I::kStep), 6, h, I::kStep) == 3.0f, "an icon's middle is its place on the strip");
  check(games::stripPlace(-100.0f, 6, h, I::kStep) == 0.0f && games::stripPlace(5000.0f, 6, h, I::kStep) == 5.0f, "past the ends: the first and the last");
  check(games::stripAt(games::stripY(2, 6, h), 6, h) == 2, "Juegos' letters keep their step");
  std::printf("%s\n", failures ? "FAILED" : "all right");
  return failures ? 1 : 0;
}
