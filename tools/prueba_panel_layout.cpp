/* prueba_panel_layout.cpp — how the framed panel shares its room (src/panel_layout.h)

     g++ -std=c++17 -O2 -Isrc tools/prueba_panel_layout.cpp -o /tmp/prueba_panel_layout && /tmp/prueba_panel_layout */
#include "hub_visibility.h"
#include "panel_layout.h"

#include <cstdio>

using namespace panellayout;

static int bad = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "BAD ", what);
  bad += !ok;
}

int main() {
  check(width(0, 1280) == kWidth && width(0, 1366) == kWidth && width(0, 1440) == kWidth, "with nothing chosen: on a small screen or a 4:3 one, the usual width");
  check(width(0, 1920) == 1421.0f && width(0, 1728) == 1279.0f, "on a 16:9 one, three quarters of it, with the sections in two columns");
  check(width(0, 2520) == kMostFirst && width(0, 3840) == kMostFirst && width(0, 1920) >= kTwoColumns, "on a very wide one, no more than it can be read");
  bool fits = true;
  for (float c = 300.0f; c < 4000.0f; c += 7.0f) fits = fits && initial(c) <= widest(c) && width(0, c) == initial(c);
  check(fits, "and it always fits");
  check(width(5000, 1920) == 1752.0f && width(5000, 1280) == kWidth && width(10, 1920) == kNarrowest, "never over the margins, nor under the narrowest");
  check(width(1500, 1280) == kWidth && width(1500, 1920) == 1500.0f, "a width chosen on a wide screen, on a narrow one, is cut and not lost");
  check(width(0, 600) == 576.0f && width(900, 600) == 576.0f, "and on one narrower than the narrowest, it still fits");
  check(dragged(1160, 1, 50, 1920) == 1260.0f && dragged(1160, -1, 50, 1920) == 1060.0f && dragged(1160, -1, -50, 1920) == 1260.0f, "the edge follows the mouse and the other one goes as much");
  check(dragged(1160, 1, -5000, 1920) == kNarrowest && dragged(1160, 1, 5000, 1920) == 1752.0f, "and stops at the ends");

  check(tabs(1160, 6) == Tabs::Names && tabs(1000, 6) == Tabs::Icons && tabs(1752, 6) == Tabs::Names, "six tabs: icons, or with their names");
  check(tabs(1080, 6) == Tabs::Names && tabs(1070, 6) == Tabs::Icons && tabs(900, 4) == Tabs::Names, "where it changes; with fewer tabs there is more room for each");

  bool whole = true, inside = true, holds = true;
  for (float w : {760.0f, 900.0f, 1160.0f, 1500.0f, 1752.0f})
    for (int n = 1; n <= 6; n++)
      for (int chosen = -1; chosen < n; chosen++) {
        const Tabs how = tabs(w, n);
        for (int u = -1; u < n; u++) {
          const auto at = spread(w, n, how, chosen, u);
          float x = 0.0f;
          for (const Span &s : at) inside = inside && std::fabs(s.x - x) < 0.01f && s.w > 0.0f, x = s.x + s.w + kBetween;
          whole = whole && std::fabs(x - kBetween - w) < 0.05f;
        }
        for (float m = 0.0f; m <= w; m += 1.0f) {
          const int u = under(m, w, n, how, chosen);
          const Span s = spread(w, n, how, chosen, u)[(size_t)std::max(0, u)];
          holds = holds && u >= 0 && m >= s.x - 0.05f && m <= s.x + s.w + kBetween + 0.05f;
        }
      }
  check(whole && inside, "the tabs fill the width, one after the other, whichever is open");
  check(holds, "the tab that opens under the mouse holds it: nothing flickers");
  check(under(-1, 1160, 6, Tabs::Names, 0) == -1 && under(1161, 1160, 6, Tabs::Names, 0) == -1, "outside them, none");

  check(covers(1160) == 5 && covers(760) == 3 && covers(1500) == 6 && covers(1752) == 7 && covers(3000) == 12, "covers in a row");
  check(place(0, 1160, 6) == 0 && place(1160, 1160, 6) == 5 && place(-40, 1160, 6) == 0 && place(9999, 1160, 6) == 5 && place(300, 1160, 6) == 1 && place(10, 1160, 0) == 0, "where a dragged option falls");

  const std::vector<std::string> all = {"perf", "depth", "hud", "head", "fps", "version", "language"};
  const std::vector<std::string> in3d = {"depth", "hud", "head", "fps", "version", "language"}, in2d = {"perf", "fps", "version", "language"};
  check(ordered(in3d, {}) == in3d, "with no order kept, their own");
  check(ordered(in3d, {"language", "gone", "depth", "language"}) == std::vector<std::string>({"language", "depth", "hud", "head", "fps", "version"}), "the order kept; the unknown behind, what no longer exists left out");
  const auto a = moved(all, in3d, 5, 0);
  check(a == std::vector<std::string>({"perf", "language", "depth", "hud", "head", "fps", "version"}) && ordered(in3d, a)[0] == "language", "the last one to the front");
  const auto b = moved(a, ordered(in2d, a), 0, 3);
  check(ordered(in2d, b).back() == "perf" && ordered(in3d, b) == ordered(in3d, a), "moving those of a 2D screen does not touch the order of the 3D ones");
  check(moved(all, in3d, 2, 2) == all && moved(all, in3d, -1, 2) == all && moved(all, in3d, 1, 9) == all, "what is not a move changes nothing");
  check(!ultrawide(3840, 2160) && !ultrawide(2048, 1536) && !ultrawide(1920, 1080) && ultrawide(2560, 1080) && ultrawide(3440, 1440) && ultrawide(5120, 1440) && !ultrawide(10, 0), "which screens are wide");
  bool halvesOk = true;
  for (float canvas : {1706.0f, 1720.0f, 2560.0f, 2580.0f, 3840.0f})
    for (float chosen : {0.0f, 1.0f, 1400.0f, 1800.0f, 9000.0f}) {
      const float w = halvesWidth(chosen, canvas), h = half(w);
      halvesOk = halvesOk && w <= widestHalves(canvas) + 0.01f && h >= kHalfLeast - 0.01f && std::fabs(2.0f * h + kHalfGap - w) < 0.01f && (canvas < 1392.0f || w <= canvas - 2.0f * kHalfSide + 0.01f);
    }
  check(halvesOk && halvesWidth(0, 2580) == 2452.0f && halvesWidth(0, 3840) == 3302.0f && halvesWidth(1800, 2580) == 1800.0f, "the halves fit, are as wide as each other and keep the width that was chosen");
  check(coversHalf(764) == 4 && coversHalf(1194) == 6 && coversHalf(1619) == 8 && coversHalf(100) == 3, "covers in a row of Juegos' half");
  check(tabOrder({}) == std::vector<int>({0, 6, 1, 5, 2, 3, 4, kGamepadTab}), "the default tab order ends with Gamepad");
  check(tabOrder({"fg", "juegos", "gone"}) == std::vector<int>({4, 1, 0, 6, 5, 2, 3, kGamepadTab}), "saved tab ordering is preserved when Gamepad is added");
  check(tabName(0) == std::string("3d") && tabName(5) == std::string("efectos") && tabName(6) == std::string("fondos") &&
        tabName(kGamepadTab) == std::string("gamepad") && std::string(tabName(kTabsThereAre)).empty(), "each tab's name");
  check(moved({}, in3d, 0, 1) == std::vector<std::string>({"hud", "depth", "head", "fps", "version", "language"}), "and with nothing kept, it starts from what is seen");
  bool same = true;
  for (int f = 0; f < 6; f++)
    for (int t = 0; t < 6; t++) {
      const auto there = moved(all, in3d, f, t);
      same = same && moved(there, ordered(in3d, there), t, f) == all;
    }
  check(same, "there and back, the same order");

  check(onTheLeft({100, 100, 100, 100}) == 2 && onTheLeft({300, 100, 100, 100}) == 1 && onTheLeft({100}) == 1 && onTheLeft({}) == 0 && onTheLeft({50, 50, 300}) == 2, "two columns, as even as they can be");

  char runtimePath[] = "/tmp/odysseyvk-hub-test.XXXXXX";
  if (mkdtemp(runtimePath)) {
    ::setenv("XDG_RUNTIME_DIR", runtimePath, 1);
    using hubvisibility::gameDestinationNotice;
    check(gameDestinationNotice(true, "DP-1", "DP-11") == "DP-11" &&
          gameDestinationNotice(true, "DP-1", "HDMI-A-2") == "HDMI-A-2", "the notice follows the selected destination");
    check(gameDestinationNotice(false, "DP-1", "DP-11").empty() &&
          gameDestinationNotice(true, "DP-1", "DP-1").empty() &&
          gameDestinationNotice(true, "DP-1", {}).empty() &&
          gameDestinationNotice(true, {}, "DP-11").empty(), "the notice needs an open hub and a different, known display");
    {
      hubvisibility::Presence hubAtDestination;
      hubAtDestination.moveTo("DP-11");
      check(gameDestinationNotice(true, "DP-1", "DP-11").empty(), "a hub on the destination suppresses the notice");
    }
    check(gameDestinationNotice(true, "DP-1", "DP-11") == "DP-11", "the notice returns if only the other hub remains open");
    ::unlink(hubvisibility::lockPath("DP-11").c_str());
    ::rmdir(runtimePath);
  } else {
    check(false, "create a temporary runtime directory for hub presence");
  }
  /* (3.0.34) a grid of cards */
  check(cardColumns(860) == 2 && cardColumns(850) == 1 && cardColumns(1130) == 2 && cardColumns(1300) == 3 && cardColumns(1700) == 3 && cardColumns(3000) == kCardColumnsMost && cardColumns(10) == 1,
        "cards per row follow the width, one at least, four at most");
  check(cardColumns(1700, 1.5f) == 2 && cardColumns(1300, 2.0f) == 1 && cardColumns(1700, 9.0f) == 2 && cardColumns(1700, 0.2f) == 3, "and a bigger monitor scale asks the cards more room");
  {
    float total = 0.0f;
    const auto g = cardGrid(10.0f, 20.0f, 1000.0f, 3, {90, 96, 90, 100, 90}, &total);
    check(g.size() == 5 && g[0].x == 10.0f && std::fabs(g[0].w - (1000.0f - 2 * kCardGap) / 3.0f) < 0.01f && g[0].h == 96.0f && g[2].h == 96.0f, "a row's cards are as tall as its tallest");
    check(g[3].y == 20.0f + 96.0f + kCardGap && g[3].x == 10.0f && g[4].x > g[3].x && g[4].h == 100.0f && std::fabs(total - (96.0f + kCardGap + 100.0f)) < 0.01f, "the next row goes below, and the total counts the gaps once");
    check(std::fabs(g[2].x + g[2].w - 1010.0f) < 0.01f && cardGrid(0, 0, 500, 2, {}).empty(), "the row ends at the right edge; no cards, no grid");
  }
  check(gridMove(5, 3, 0, 1, 0) == 1 && gridMove(5, 3, 2, 1, 0) == -1 && gridMove(5, 3, 3, -1, 0) == -1 && gridMove(5, 3, 4, 1, 0) == -1, "left and right stay in the row");
  check(gridMove(5, 3, 0, 0, 1) == 3 && gridMove(5, 3, 2, 0, 1) == 4 && gridMove(5, 3, 4, 0, -1) == 1 && gridMove(5, 3, 0, 0, -1) == -1 && gridMove(5, 3, 4, 0, 1) == -1,
        "up and down keep the column; under a missing card, the row's last one");
  check(gridMove(0, 3, 0, 1, 0) == -1 && gridMove(4, 1, 1, 0, 1) == 2 && gridMove(4, 1, 3, 0, 1) == -1 && gridMove(4, 3, 9, 0, 1) == -1, "one column is a list; nothing is out of range");
  std::printf("%s\n", bad ? "THERE ARE FAILURES" : "all right");
  return bad != 0;
}
