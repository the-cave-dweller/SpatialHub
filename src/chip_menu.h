/* chip_menu.h — where a monitor chip's drop-down (Full 3D, 2D mode) is, and when it shows. The chip in the title bar carries a small
   chevron at its right end; a click on the chip (or the chevron) opens the drop-down under it, a click outside, Esc or B closes it.
   Hovering opens nothing: the only hover effect is a tooltip with the monitor's full name after a short wait, over the chip's own
   rectangle (Rodolfo, 3.2.3: «el menú sale cuando el ratón aún está lejos, hasta sobre la pestaña de Juegos»; the old trigger was
   the drop-down's own rectangle, which sat over the tab row even while it was not drawn). All in points of the design.
   Alone: tools/test_chip_menu.cpp */
#pragma once

#include <algorithm>

namespace chipmenu {

struct Box {
  float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
  bool inside(float px, float py) const { return w > 0.0f && h > 0.0f && px >= x && px < x + w && py >= y && py < y + h; }
};

constexpr double kTooltipDelay = 0.5;   /* seconds on the chip before its full name shows */

/* the chevron's width at the chip's right end (the chip makes room for it only when it has a drop-down) */
inline float chevronWidth(float s) { return 22.0f * s; }

/* the chevron's own rectangle: the chip's right end, its full height */
inline Box chevronOf(const Box &chip, float s) {
  const float w = std::min(chevronWidth(s), chip.w);
  return {chip.x + chip.w - w, chip.y, w, chip.h};
}

/* what a click or a hover on a chip counts: its own rectangle and nothing else (the closed drop-down takes no room) */
inline bool onChip(const Box &chip, float px, float py) { return chip.inside(px, py); }

/* the drop-down: `width` x `rows` rows (+ 4 s of padding) under the chip, starting where the chip starts, moved left so it stays inside
   `bounds` (the window or the full card); too tall for the room below, it opens above the chip when that fits, otherwise it is cut
   to the room below. `overlap` is how much it tucks under the chip's edge */
inline Box dropFor(const Box &chip, float width, float rowH, int rows, float s, const Box &bounds) {
  const float h = (float)rows * rowH + 4.0f * s, overlap = 1.0f;
  const float w = std::min(width, bounds.w);
  float x = chip.x;
  x = std::min(x, bounds.x + bounds.w - w);
  x = std::max(x, bounds.x);
  float y = chip.y + chip.h - overlap;
  const float below = bounds.y + bounds.h - y, above = chip.y + overlap - bounds.y;
  if (h > below && above >= h) y = chip.y + overlap - h;
  return {x, y, w, h};
}

/* the tooltip is due once the pointer has stayed on the same chip for `kTooltipDelay` and no drop-down is open */
inline bool tooltipDue(double hoverSince, double now, bool menuOpen) { return !menuOpen && hoverSince >= 0.0 && now - hoverSince >= kTooltipDelay; }

}   // namespace chipmenu
