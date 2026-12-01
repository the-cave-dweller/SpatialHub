/* prueba_pipes.cpp — (2.0) the pipes' screen saver (src/pipes.h).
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
  std::printf("%s\n", failures ? "THERE ARE FAILURES" : "all ok");
  return failures ? 1 : 0;
}
