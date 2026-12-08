// (3.1.2) where Fondos and Efectos dock when their chip opens them (src/chip_page.h): the edge, the sheet or column, the head and the way back.
//   c++ -std=c++20 -Isrc tools/test_chip_page.cpp -o /tmp/t && /tmp/t
#include <cmath>
#include <cstdio>

#include "chip_page.h"

static int failures = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failures++;
}
static bool near(float a, float b) { return std::fabs(a - b) < 0.01f; }

int main() {
  namespace C = chippage;
  using S = pinnedtabs::Side;
  // the edge: the row's when the chip opened it; the classic left column otherwise; in halves the row is on top
  check(C::dockSide(true, false, (int)S::Bottom) == S::Bottom, "from the chip, row at the bottom: the bottom");
  check(C::dockSide(true, false, (int)S::Right) == S::Right && C::dockSide(true, false, (int)S::Top) == S::Top, "row on the right or the top: there");
  check(C::dockSide(false, false, (int)S::Bottom) == S::Left, "opened another way: the left column");
  check(C::dockSide(true, true, (int)S::Bottom) == S::Top, "in halves the row is on top");
  check(C::dockSide(true, false, 9) == S::Right, "an odd side saved: clamped");

  const C::Box screen{0.0f, 0.0f, 1920.0f, 1080.0f};
  const float m = 16.0f, cw = 500.0f, s = 1.0f;
  // bottom: a sheet against the bottom edge, as wide as the hub up to its cap, at the hub's right end (under the chips), at most 55 % tall
  {
    const C::Sheet sh = C::place(S::Bottom, screen, m, cw, 210.0f, 1500.0f, -1.0f, s, 1180.0f);
    check(near(sh.most, 594.0f), "a sheet: at most 55 % of the height");
    check(near(sh.box.y + sh.box.h, 1080.0f - m), "the sheet rests on the bottom edge");
    check(near(sh.box.w, 1180.0f) && near(sh.box.x + sh.box.w, 1710.0f), "as wide as its cap, against the hub's right end");
    const C::Sheet low = C::place(S::Bottom, screen, m, cw, 210.0f, 1500.0f, 300.0f, s, 1180.0f);
    check(near(low.box.h, 300.0f) && near(low.box.y, 1080.0f - m - 300.0f), "with few rows, as tall as they are, still on the edge");
    const C::Sheet tall = C::place(S::Bottom, screen, m, cw, 210.0f, 1500.0f, 5000.0f, s, 1180.0f);
    check(near(tall.box.h, tall.most), "with many rows, its cap (it scrolls)");
    const C::Sheet small = C::place(S::Bottom, {0.0f, 0.0f, 800.0f, 500.0f}, m, cw, 0.0f, 800.0f, -1.0f, s, 1180.0f);
    check(small.box.x >= m && small.box.x + small.box.w <= 800.0f - m + 0.01f, "on a small screen, inside its margins");
    check(near(small.most, 340.0f), "never under 340 points tall (when the screen has them)");
  }
  // top: the same from the top edge
  {
    const C::Sheet sh = C::place(S::Top, screen, m, cw, 210.0f, 1500.0f, 400.0f, s, 1180.0f);
    check(near(sh.box.y, m) && near(sh.box.h, 400.0f), "top: against the top edge");
  }
  // columns: the left as before, the right mirrored
  {
    const C::Sheet l = C::place(S::Left, screen, m, cw, 210.0f, 1500.0f, -1.0f, s, 1180.0f);
    check(near(l.box.x, m) && near(l.box.y, m) && near(l.box.w, cw) && near(l.box.h, 1080.0f - 2.0f * m), "left: the classic column, whole height");
    const C::Sheet r = C::place(S::Right, screen, m, cw, 210.0f, 1500.0f, 700.0f, s, 1180.0f);
    check(near(r.box.x + r.box.w, 1920.0f - m) && near(r.box.h, 700.0f), "right: against the right edge");
    const C::Sheet lc = C::place(S::Left, screen, m, cw, 210.0f, 1500.0f, 500.0f, s, 1180.0f, true);
    check(near(lc.box.y + lc.box.h, 1080.0f - m) && near(lc.box.x, m), "left from its chip: on the bottom edge, by the chips at the column's foot");
  }
  // the slide: from past its edge to its place
  {
    const C::Box b{370.0f, 600.0f, 1180.0f, 464.0f};
    float dx = 0.0f, dy = 0.0f;
    C::slide(S::Bottom, b, screen, 0.0f, &dx, &dy);
    check(dx == 0.0f && b.y + dy >= 1080.0f, "bottom, just opened: under the screen's edge");
    C::slide(S::Bottom, b, screen, 1.0f, &dx, &dy);
    check(dx == 0.0f && dy == 0.0f, "bottom, settled: in place");
    C::slide(S::Bottom, b, screen, 0.5f, &dx, &dy);
    check(dy > 0.0f && b.y + dy < 1080.0f, "half way: coming up");
    const C::Box t{370.0f, 16.0f, 1180.0f, 464.0f};
    C::slide(S::Top, t, screen, 0.0f, &dx, &dy);
    check(t.y + t.h + dy <= 0.0f, "top, just opened: over the screen's edge");
    const C::Box l{16.0f, 16.0f, 500.0f, 1048.0f};
    C::slide(S::Left, l, screen, 0.0f, &dx, &dy);
    check(l.x + l.w + dx <= 0.0f && dy == 0.0f, "left, just opened: past the left edge");
    const C::Box r{1404.0f, 16.0f, 500.0f, 1048.0f};
    C::slide(S::Right, r, screen, 0.0f, &dx, &dy);
    check(r.x + dx >= 1920.0f, "right, just opened: past the right edge");
  }
  // the head and the way back on the dock's edge, the chips' end
  {
    const C::Box p{370.0f, 600.0f, 1180.0f, 464.0f};
    const C::Bands b = C::bands(S::Bottom, true, p, 54.0f, 44.0f, 6.0f, 10.0f);
    check(near(b.head.y + b.head.h, p.y + p.h), "bottom: the head along the bottom edge");
    check(near(b.foot.y + b.foot.h, b.head.y) && near(b.body.y + b.body.h, b.foot.y), "rows, then the footer, then the head");
    check(near(b.body.y, p.y + 10.0f) && near(b.body.x, p.x + 6.0f) && near(b.body.w, p.w - 12.0f), "the rows from the top, inset");
    const C::Box back = C::backButton(S::Bottom, b.head, 120.0f, 34.0f, 14.0f, 12.0f);
    check(near(back.x + back.w, p.x + p.w - 14.0f) && back.y > b.foot.y, "bottom: the way back at the head's right end, by the chips");
    const C::Bands l = C::bands(S::Left, false, p, 54.0f, 44.0f, 6.0f, 10.0f);
    check(near(l.head.y, p.y) && near(l.body.y, p.y + 54.0f) && near(l.body.h, p.h - 54.0f - 44.0f) && near(l.foot.y, p.y + p.h - 44.0f),
          "left, not from the chip: as before, head on top, footer at the bottom");
    const C::Bands lc = C::bands(S::Left, true, p, 54.0f, 44.0f, 6.0f, 10.0f);
    check(near(lc.head.y + lc.head.h, p.y + p.h) && near(C::backButton(S::Left, lc.head, 120.0f, 34.0f, 14.0f, 12.0f).x, p.x + 14.0f),
          "left column from its chip: head along the bottom (the chips are at the column's foot), the way back on the left");
    const C::Bands rc = C::bands(S::Right, true, p, 54.0f, 44.0f, 6.0f, 10.0f);
    check(near(rc.head.y + rc.head.h, p.y + p.h) && near(C::backButton(S::Right, rc.head, 120.0f, 34.0f, 14.0f, 12.0f).x + 120.0f, p.x + p.w - 14.0f),
          "right column from its chip: head along the bottom, the way back on the right");
    check(near(C::backButton(S::Left, l.head, 120.0f, 34.0f, 14.0f, 12.0f).x, p.x + 14.0f), "left: the way back at the head's left end");
    const C::Bands t = C::bands(S::Top, true, p, 54.0f, 44.0f, 6.0f, 10.0f);
    check(near(t.head.y, p.y) && near(C::backButton(S::Top, t.head, 120.0f, 34.0f, 14.0f, 12.0f).x + 120.0f, p.x + p.w - 14.0f),
          "top: head on top, the way back at its right end (the chips' end of the row)");
    check(C::backAtRight(S::Right) && !C::headBelow(S::Top, true) && !C::headBelow(S::Left, false), "top and the classic column: head on top");
  }
  {   /* (3.2.4) the card's way back follows the tab column */
    check(C::cardBackSide((int)S::Right, false) == S::Right && C::cardBackSide((int)S::Left, false) == S::Left, "the way back goes to the tab column's side");
    check(C::cardBackSide((int)S::Top, false) == S::Left && C::cardBackSide((int)S::Bottom, false) == S::Left && C::cardBackSide((int)S::Right, true) == S::Left,
          "with a row (or halves) it stays at the left");
    check(C::backArrowForward(S::Right) && !C::backArrowForward(S::Left), "its arrow points toward a column on the right");
  }
  std::printf("%s\n", failures ? "FAILED" : "all right");
  return failures ? 1 : 0;
}
