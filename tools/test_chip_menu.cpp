// (3.2.4) a monitor chip's drop-down (src/chip_menu.h): hover never opens it, the chevron is the chip's right end, the drop stays inside the window.
//   c++ -std=c++20 -Isrc tools/test_chip_menu.cpp -o /tmp/t && /tmp/t
#include <cmath>
#include <cstdio>

#include "chip_menu.h"

static int failures = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failures++;
}
static bool near(float a, float b) { return std::fabs(a - b) < 0.01f; }

int main() {
  namespace C = chipmenu;
  const float s = 1.0f;
  const C::Box chip{300.0f, 12.0f, 200.0f, 30.0f}, bounds{0.0f, 0.0f, 1280.0f, 720.0f};

  // the hover zone is the chip's own rectangle: not the drop-down's, not the tab row under it
  check(C::onChip(chip, 400.0f, 20.0f), "on the chip");
  check(!C::onChip(chip, 400.0f, 60.0f), "just under the chip (where the drop-down used to be): no");
  check(!C::onChip(chip, 400.0f, 100.0f), "over the tab row below: no");
  check(!C::onChip(chip, 520.0f, 20.0f), "beside the chip: no");

  // the chevron: the chip's right end, its full height
  const C::Box cv = C::chevronOf(chip, s);
  check(near(cv.x + cv.w, chip.x + chip.w) && near(cv.h, chip.h) && near(cv.y, chip.y), "the chevron closes the chip's right end");
  check(cv.inside(495.0f, 20.0f) && !cv.inside(400.0f, 20.0f), "the chevron is a part of the chip, not all of it");
  check(C::chevronOf({0.0f, 0.0f, 10.0f, 30.0f}, s).w <= 10.0f, "never wider than a tiny chip");

  // the drop-down: under the chip, same left edge, inside the window
  C::Box d = C::dropFor(chip, 170.0f, 38.0f, 2, s, bounds);
  check(near(d.x, chip.x) && near(d.y, chip.y + chip.h - 1.0f) && near(d.h, 2 * 38.0f + 4.0f), "under the chip, two rows");
  d = C::dropFor({1200.0f, 12.0f, 70.0f, 30.0f}, 170.0f, 38.0f, 2, s, bounds);
  check(near(d.x + d.w, bounds.x + bounds.w), "a chip at the right edge: the drop-down moves left to stay inside");
  d = C::dropFor({-20.0f, 12.0f, 70.0f, 30.0f}, 170.0f, 38.0f, 2, s, {0.0f, 0.0f, 400.0f, 300.0f});
  check(d.x >= 0.0f, "a chip past the left edge: never outside");
  d = C::dropFor(chip, 900.0f, 38.0f, 2, s, {0.0f, 0.0f, 400.0f, 300.0f});
  check(d.w <= 400.0f && d.x >= 0.0f, "a window narrower than the drop-down: it is cut to the window");
  d = C::dropFor({300.0f, 250.0f, 200.0f, 30.0f}, 170.0f, 38.0f, 2, s, {0.0f, 0.0f, 800.0f, 300.0f});
  check(d.y + d.h <= 251.0f && d.y >= 0.0f, "no room below: it opens above the chip");
  d = C::dropFor(chip, 170.0f, 38.0f, 1, 1.5f, bounds);
  check(near(d.h, 38.0f + 6.0f), "the padding follows the scale");

  // the tooltip: after the wait, only with no drop-down open
  check(!C::tooltipDue(10.0, 10.2, false), "tooltip: not yet at 0.2 s");
  check(C::tooltipDue(10.0, 10.6, false), "tooltip: due at 0.6 s");
  check(!C::tooltipDue(10.0, 11.0, true), "tooltip: never over an open drop-down");
  check(!C::tooltipDue(-1.0, 11.0, false), "tooltip: no hover, no tooltip");

  std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
  return failures ? 1 : 0;
}
