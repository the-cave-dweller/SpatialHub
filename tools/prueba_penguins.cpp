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
  m.march = true, m.kind = 1;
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
  Crowd cats;
  cats.kind = 2, cats.visits = true;
  size_t most = 0, least = 99, sum = 0, n = 0;
  int landed = 0, fell = 0, left = 0, below = 0;
  for (int f = 0; f < 60 * 600; f++) {
    const std::vector<One> before = cats.all;
    cats.step(w, 1.0 / 60.0, 12);
    if (f > 60 * 60) most = std::max(most, cats.all.size()), least = std::min(least, cats.all.size()), sum += cats.all.size(), n++;
    for (const One &p : cats.all) {
      for (const One &q : before)
        if (q.look == p.look && std::fabs(q.phase + 1.0 / 60.0 - p.phase) < 1e-9 && std::fabs(q.x - p.x) < 40) landed += q.doing == kFall && p.doing == kWalk && !p.on.empty(), fell += !q.on.empty() && p.doing == kFall;
      if (p.leaving) left++;
      if (p.y > w.h) below++;
    }
  }
  CHECK(landed > 30 && fell > 30, "kittens land on the windows from above, and fall from them");
  CHECK(left > 0 && below > 0, "they leave, some of them by the bottom of the screen");
  CHECK(most <= 12 && least < 9 && (double)sum / (double)n > 3.0, "and there are not always as many");
  for (int kind = 0; kind < 2; kind++) {
    Hider h;
    h.kind = kind;
    int looks = 0, sides = 0, gazes = 0;
    std::set<std::string> whose;
    bool onEdge = true, behind = true, all = false, starts = true;
    std::string was;
    for (int f = 0; f < 60 * 400; f++) {
      h.step(w, 1.0 / 60.0, 60);
      const Ledge *l = h.behind.empty() ? nullptr : Crowd::find(w, h.behind);
      if (l) {
        if (was != h.behind) looks++, whose.insert(h.behind), sides |= h.side > 0 ? 1 : h.side < 0 ? 2 : 4, starts = starts && h.out < 0.1;
        onEdge = onEdge && (h.side == 0 ? h.y == l->y && h.x >= l->x && h.x <= l->x + l->w : h.x == (h.side > 0 ? l->x + l->w : l->x) && h.y >= l->y && h.y <= l->y + l->h);
        behind = behind && h.depth < l->depth;
        all = all || h.out > 0.95;
        gazes |= 1 << h.gaze;
      }
      was = h.behind;
    }
    CHECK(looks > 20 && whose.size() >= 2 && sides == 7, "they peek from the windows, by the sides and over the top");
    CHECK(onEdge && behind && starts, "from an edge, from behind, and they start hidden");
    CHECK(all && gazes == 7, "the whole head comes out at times, and it looks to both sides");
    h.step(World{}, 0.016, 60);
    std::vector<float> one;
    addHider(h, 0, 0, 100, one);
    CHECK(one.empty(), "without its window there is none");
  }
  Hider two[2];
  two[1].seed += 7919u;
  int both = 0;
  bool apart = true;
  for (int f = 0; f < 60 * 400; f++) {
    for (int k = 0; k < 2; k++) two[k].step(w, 1.0 / 60.0, 60, &two[1 - k]);
    if (two[0].behind.empty() || two[1].behind.empty()) continue;
    both++;
    apart = apart && two[0].behind != two[1].behind && two[0].side != two[1].side;
  }
  CHECK(both > 60 && apart, "two of them, never at the same window nor at the same side");
  std::vector<float> some = {1, 1, 0.8f, 1, 2, 2, 0.3f, 2, 3, 3, 0.5f, 3};
  sortFolk(some);
  CHECK(some[0] == 2 && some[4] == 3 && some[8] == 1 && some[11] == 1, "the far ones are drawn first");
  std::printf("%s\n", failures ? "THERE ARE FAILURES" : "all ok");
  return failures ? 1 : 0;
}
