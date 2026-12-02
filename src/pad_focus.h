/* pad_focus.h — where the controller's focus goes (1.98, gamepad.h).

   The interface keeps no list of «what comes after what»: each control is a box on the screen (the same ones the mouse hits).
   Pressing a direction, the focus goes to the nearest box that way, as TV and console interfaces do (Android TV's FocusFinder,
   Xbox's XY focus): the distance along the direction counts squared and thirteen times, the sideways one only squared, a box of
   the same part goes before one of another (the list's next cover before the tiles under it), and a box that overlaps the current
   one sideways (in its «beam») before one that does not. Pure, so tools/prueba_gamepad.cpp tests it
   on the pill's and the menus' shapes. */
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace padfocus {

struct Box {
  float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
  int group = 0;   /* the part it belongs to: the pill, a menu, the frame generation one, a panel's tabs or its list */
};

/* the box the focus goes to from `from` with (dx, dy) (one of them ±1); -1 if there is none that way */
inline int next(const std::vector<Box> &boxes, int from, int dx, int dy) {
  if (from < 0 || from >= (int)boxes.size()) return -1;
  const Box &c = boxes[(size_t)from];
  const float cx = c.x + c.w * 0.5f, cy = c.y + c.h * 0.5f;
  int best = -1;
  double bestScore = 0.0;
  for (int i = 0; i < (int)boxes.size(); i++) {
    if (i == from) continue;
    const Box &b = boxes[(size_t)i];
    const float bx = b.x + b.w * 0.5f, by = b.y + b.h * 0.5f;
    /* that way: its middle beyond ours, and not a box that holds ours */
    float major, minor;
    bool beam;
    if (dx != 0) {
      if ((bx - cx) * (float)dx <= 1.0f) continue;
      if (dx > 0 ? b.x + b.w <= c.x + c.w : b.x >= c.x) continue;
      major = dx > 0 ? b.x - (c.x + c.w) : c.x - (b.x + b.w);
      minor = std::fabs(by - cy);
      beam = b.y < c.y + c.h && b.y + b.h > c.y;
    } else {
      if ((by - cy) * (float)dy <= 1.0f) continue;
      if (dy > 0 ? b.y + b.h <= c.y + c.h : b.y >= c.y) continue;
      major = dy > 0 ? b.y - (c.y + c.h) : c.y - (b.y + b.h);
      minor = std::fabs(bx - cx);
      beam = b.x < c.x + c.w && b.x + b.w > c.x;
    }
    major = std::max(0.0f, major);
    double score = 13.0 * (double)major * (double)major + (double)minor * (double)minor;
    /* its own part first (the next cover of the list, not the tiles under it), and in the beam before out of it */
    score += (b.group == c.group ? 0.0 : 2.0e9) + (beam ? 0.0 : 1.0e9);
    if (best < 0 || score < bestScore) best = i, bestScore = score;
  }
  return best;
}

/* the first box of `group` reading as a page is read (top to bottom, left to right, by rows of the same height); -1 if none */
inline int first(const std::vector<Box> &boxes, int group) {
  int best = -1;
  for (int i = 0; i < (int)boxes.size(); i++) {
    const Box &b = boxes[(size_t)i];
    if (b.group != group) continue;
    if (best < 0) {
      best = i;
      continue;
    }
    const Box &o = boxes[(size_t)best];
    const bool sameRow = b.y < o.y + o.h * 0.5f && b.y + b.h > o.y + o.h * 0.5f;
    if (sameRow ? b.x < o.x : b.y < o.y) best = i;
  }
  return best;
}

/* the box nearest to a point (where the focus was, when what it was on went away) */
inline int nearest(const std::vector<Box> &boxes, float x, float y) {
  int best = -1;
  float bestD = 0.0f;
  for (int i = 0; i < (int)boxes.size(); i++) {
    const Box &b = boxes[(size_t)i];
    const float dx = std::max(0.0f, std::max(b.x - x, x - (b.x + b.w))), dy = std::max(0.0f, std::max(b.y - y, y - (b.y + b.h)));
    const float d = dx * dx + dy * dy;
    if (best < 0 || d < bestD) best = i, bestD = d;
  }
  return best;
}

}  // namespace padfocus
