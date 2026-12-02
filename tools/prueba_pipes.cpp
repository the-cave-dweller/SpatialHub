/* prueba_pipes.cpp — (2.0) the pipes' screen saver (src/pipes.h); (2.2) going around the windows.
   g++ -std=c++17 -O1 -Isrc tools/prueba_pipes.cpp -o /tmp/pipes && /tmp/pipes   */
#include "pipes.h"

#include <cstdio>
#include <set>

static int failures = 0;
#define CHECK(c, what)                                      \
  do {                                                      \
    const bool ok_ = (c);                                   \
    if (!ok_) ++failures;                                   \
    std::printf("%s  %s\n", ok_ ? "ok   " : "FAIL ", what); \
  } while (0)

using namespace pipes;

int main() {
  Field f;
  bool whole = true, apart = true, few = true, limit = true;
  std::set<int> planes;
  int through = 0, left = 0;
  size_t most = 0;
  for (int t = 0; t < 60 * 180; t++) {
    const size_t pipesWere = f.all.size();
    f.step(1.0 / 60.0, 7.0, 4, 420);
    left += f.all.size() < pipesWere;
    int growing = 0;
    std::set<int> mine;
    for (const Pipe &p : f.all) {
      growing += p.growing;
      for (size_t k = 0; k < p.cells.size(); k++) {
        const Cell &c = f.cells[(size_t)p.cells[k]];
        apart = apart && mine.insert(p.cells[k]).second && c.owner == p.id;
        planes.insert(p.cells[k] / kW / kH);
        if (k + 1 < p.cells.size()) {
          whole = whole && Field::next(p.cells[k], c.out) == p.cells[k + 1] && f.cells[(size_t)p.cells[k + 1]].in == opposite(c.out) && c.done >= 1.0f;
          through += c.out >= kNear && c.out < kNone;
        }
      }
    }
    few = few && growing <= 4;
    most = std::max(most, f.used());
    limit = limit && f.used() < 420 + 4 * 92 + 8;
  }
  CHECK(whole, "each pipe is of one piece: where it goes out of a cell it comes into the next");
  CHECK(apart, "and no two are in the same cell");
  CHECK(planes.size() == (size_t)kPlanes && through > 0, "in all the planes, and from one to another");
  CHECK(few && limit && most > 200, "so many at once, and so much in all");
  CHECK(left > 3, "the old ones go away");
  std::vector<uint8_t> px;
  f.picture(px);
  size_t there = 0;
  for (size_t k = 0; k < px.size(); k += 4) there += px[k] != 7;
  CHECK(px.size() == (size_t)(kW * kH * kPlanes * 4) && there == f.used(), "its picture says where they are");
  {   /* (2.2) a window in the middle, a quarter of a 16:9 screen, behind the active one (0.78) and the plane at 0.68 */
    const float ratio = 9.0f / 16.0f;
    const std::vector<Hole> holes = {{0.25f, 0.25f * ratio, 0.5f, 0.5f * ratio, 0.72f}};
    Field g;
    for (int k = 0; k < 60 * 30; k++) g.step(1.0 / 60, 7.0, 4, 420);   /* full, before the window is there */
    auto over = [&](int l) {   /* cells of that plane in front of the window, by where the drawing puts them */
      int n = 0;
      for (int y = 0; y < kH; y++)
        for (int x = 0; x < kW; x++) {
          const float size = cellSize(l), cx = 0.5f + ((float)x + 0.5f - kW * 0.5f) * size, cy = 0.5f * ratio + ((float)y + 0.5f - kH * 0.5f) * size;
          const Hole &h = holes[0];
          n += g.cells[(size_t)((l * kH + y) * kW + x)].owner >= 0 && cx > h.x && cx < h.x + h.w && cy > h.y && cy < h.y + h.h;
        }
      return n;
    };
    const int before = over(4);
    int worst = 0, behind = 0;
    for (int k = 0; k < 60 * 60; k++) {
      g.around(holes, ratio, true);
      g.step(1.0 / 60, 7.0, 4, 420);
      if (k > 60 * 3) worst = std::max(worst, over(4)), behind += over(3);   /* 0.68: behind the window (0.72) */
    }
    CHECK(before > 0 && worst == 0, "in front of a window there are none: the ones there were go away, and no new one comes");
    CHECK(behind > 0 && g.used() > 150, "behind it they go on, and the rest of the screen is as full");
    g.around({}, ratio, true);
    int back = 0;
    for (int k = 0; k < 60 * 30; k++) g.step(1.0 / 60, 7.0, 4, 420), back = std::max(back, over(4));
    CHECK(back > 0, "without the window, they come there again");
    Field n;
    n.around({{0.6f, 0.1f, 0.3f, 0.2f, 0.95f}}, ratio, true);   /* nearer than every plane: it hides them all */
    CHECK(std::none_of(n.blocked.begin(), n.blocked.end(), [](uint8_t b) { return b != 0; }), "a window nearer than all of them takes nothing");
  }
  std::printf("%s\n", failures ? "THERE ARE FAILURES" : "all ok");
  return failures ? 1 : 0;
}
