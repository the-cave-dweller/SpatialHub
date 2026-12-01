/* prueba_penguins.cpp — (2.0) the penguins that go about on the windows (src/penguins.h), without windows or card.
   g++ -std=c++17 -O1 -Isrc tools/prueba_penguins.cpp -o /tmp/penguins && /tmp/penguins   */
#include "penguins.h"

#include <cstdio>
#include <set>

static int failures = 0;
#define CHECK(c, what)                                      \
  do {                                                      \
    const bool ok_ = (c);                                   \
    if (!ok_) ++failures;                                   \
    std::printf("%s  %s\n", ok_ ? "ok   " : "FAIL ", what); \
  } while (0)

using namespace penguins;

int main() {
  World w;
  w.w = 2560, w.h = 1440, w.floorY = 1396;
  w.ledges = {{"far", 300, 500, 900, 600, 0.44}, {"mid", 1000, 300, 700, 700, 0.60}, {"use", 1500, 700, 800, 696, 0.78}};
  Crowd c;
  std::set<int> did;
  std::set<std::string> on;
  bool good = true, inside = true, over = true;
  int climbs = 0, landings = 0;
  std::map<size_t, std::string> last;
  for (int f = 0; f < 60 * 240; f++) {
    c.step(w, 1.0 / 60.0, 20);
    for (size_t i = 0; i < c.all.size(); i++) {
      const One &p = c.all[i];
      did.insert(p.doing);
      if (!p.on.empty()) on.insert(p.on);
      good = good && std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.depth);
      inside = inside && p.x >= -1 && p.x <= w.w + 1 && p.y <= w.floorY + 0.5 && p.depth > 0.0 && p.depth <= kFront + 1e-9;
      if (p.doing == kClimb) climbs++;
      if (p.doing == kWalk && !p.on.empty() && last[i] != p.on) {
        landings++;
        const Ledge *l = Crowd::find(w, p.on);
        over = over && l && std::fabs(p.y - l->y) < 1.0 && p.x >= l->x - 5.0 && p.x <= l->x + l->w + 5.0;
      }
      last[i] = p.on;
    }
  }
  char t[160];
  std::snprintf(t, sizeof t, "four minutes of twenty: %zu things done, on %zu windows, %d landings", did.size(), on.size(), landings);
  CHECK(did.size() == 5 && on.size() == 3 && landings > 60 && climbs > 0, t);
  CHECK((int)c.all.size() == 20 && good && inside, "they are as many as they should be, and never off the screen");
  CHECK(over, "they land on the top of the windows");
  bool behind = true;
  for (int f = 0; f < 600; f++) {
    c.step(w, 1.0 / 60.0, 20);
    for (const One &p : c.all)
      if (p.doing == kWalk && p.on == "far" && c.time > p.until - 1.0) behind = behind && std::fabs(p.depth - (0.44 + kOver)) < 0.25;
  }
  CHECK(behind, "each one as far as what it walks on");
  World covered = w;
  covered.ledges = {{"under", 500, 600, 600, 400, 0.6}, {"top", 400, 400, 900, 700, 0.78}};
  CHECK(!Crowd::seen(covered, 0, 800) && Crowd::seen(covered, 1, 800), "the top that another window covers is not one");
  Crowd d;
  World gone = w;
  One p;
  p.x = 1600, p.y = 300, p.doing = kWalk, p.on = "mid", p.until = 99;
  d.all = {p};
  gone.ledges.erase(gone.ledges.begin() + 1);
  d.step(gone, 0.016, 1);
  CHECK(d.all[0].doing == kFall && d.all[0].on.empty(), "its window is closed: it falls");
  d.all = {p};
  World moved = w;
  moved.ledges[1].y += 12;
  d.step(moved, 0.016, 1);
  CHECK(d.all[0].doing == kWalk && std::fabs(d.all[0].y - 312) < 1.0, "it moves a little: it goes along");
  moved.ledges[1].y += 400;
  d.step(moved, 0.016, 1);
  CHECK(d.all[0].doing == kFall, "it is taken from under its feet: it falls");
  World empty;
  d.step(empty, 0.016, 5);
  World bare = w;
  bare.ledges.clear();
  Crowd e;
  for (int f = 0; f < 60 * 20; f++) e.step(bare, 1.0 / 60.0, 6);
  int floor = 0;
  for (const One &q : e.all) floor += q.floor;
  CHECK(e.all.size() == 6 && floor >= 3, "without windows, on the floor");
  e.step(bare, 0.016, 2);
  CHECK(e.all.size() == 2, "fewer of them");
  Crowd m;
  m.march = true;
  bool file = true, slow = true;
  int walking = 0, sideways = 0, marched = 0;
  for (int f = 0; f < 60 * 60; f++) {
    m.step(w, 1.0 / 60.0, 14);
    for (const One &q : m.all) {
      file = file && q.doing != kClimb && q.doing != kDance && q.doing != kStand;
      slow = slow && q.vy <= kLeafFall + 1e-9;
      if (q.doing == kWalk) walking++, sideways += q.way == m.gateWay;
      marched += q.doing == kWalk && !q.on.empty();
    }
  }
  CHECK(file && slow && m.all.size() == 14, "a troop only marches and falls, and slowly");
  CHECK(walking > 0 && marched > 0 && sideways * 2 > walking, "almost all to the same side");
  const std::vector<float> pk = packed(m, 0, 0, w.w);
  bool ok = pk.size() == 14 * 4;
  for (size_t i = 0; i + 3 < pk.size(); i += 4) ok = ok && (((int)pk[i + 3]) & 128) && pk[i + 2] >= 0.0f && (i == 0 || pk[i + 2] >= pk[i - 2]);
  CHECK(ok, "for the weave, the far ones first");
  std::printf("%s\n", failures ? "THERE ARE FAILURES" : "all ok");
  return failures ? 1 : 0;
}
