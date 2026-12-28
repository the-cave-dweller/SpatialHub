// g++ -std=c++17 -O2 -Isrc tools/test_video_fps.cpp -o /tmp/test_video_fps
#include "video_fps.h"
#include "fg_pacing.h"
#include <cassert>
#include <cstdio>

int main() {
  using videofps::count;
  auto p = count(true,54.7f,152.3f,141.9f,40.f,97.f);
  assert(p.confirmed && p.original == 40 && p.generated == 97 && p.total() == 137);
  p = count(true,54.7f,152.3f,141.9f,0.f,137.f);
  assert(p.confirmed && p.original == 0 && p.generated == 137 && p.total() == 137);
  p = count(false,60,132,112,24,0);
  assert(p.confirmed && p.total() == 24 && p.generated == 0);
  p = count(true,48,140,135,0,0);
  assert(p.confirmed && p.total() == 0);
  p = count(true,54,132,102);
  assert(!p.confirmed && p.original == 30 && p.generated == 102 && p.total() == 132);
  p = count(true,54,30,64);
  assert(!p.confirmed && p.original == 0 && p.generated == 30);
  p = count(false,30,132,102);
  assert(!p.confirmed && p.original == 30 && p.generated == 0);
  for (int a = 0; a <= 1650; ++a)
    for (int b = 0; b <= 1650-a; ++b) {
      float original = a/10.f, generated = b/10.f, total = original + generated;
      assert(std::lround(original) + videofps::roundedGenerated(total, original) == std::lround(total));
    }
  // Ring views can be copies of the two endpoints, not just interpolations.
  fgpacing::ShownCount counter;
  fgpacing::ShownCount ids;
  assert(ids.selected(1,0,0,false));
  assert(ids.selected(1,0,0,false));
  assert(ids.selected(2,0,0,false));
  assert(ids.selected(2,1,0,true));
  assert(ids.selected(2,1,0,true));
  assert(ids.selected(2,1,1,true));
  assert(!ids.selected(0,0,0,false));
  assert(ids.shown==4 && ids.generated==2);
  int slots[4]{};
  counter.turn(&slots[0],true,false,true);
  counter.turn(&slots[0],false,false,true);
  counter.turn(&slots[1],false,false,false);
  counter.turn(&slots[1],false,false,false);
  counter.turn(&slots[2],false,false,true);
  assert(counter.shown == 3 && counter.generated == 1);
  for (double fps : {23.976, 25., 30., 50., 59.94, 60.}) {
    fgpacing::Filler fill;
    double due = 0, previous = -1;
    int interpolated = 0, endpoint = 0, repeats = 0;
    for (int k = 0; k < 165 * 6; ++k) {
      const double now = k / 165.;
      if (now < 5 && now >= due) {
        fill.arrived(now);
        due += 1/fps;
      }
      if (!fill.fills(165)) continue;
      const auto t = fill.turn(now,165);
      if (!t.fresh) continue;
      const auto id = fgpacing::fillPicture(t, fill.held);
      assert(id >= 0 && id <= fill.newest);
      if (id == previous) ++repeats;
      else if (t.kind == fgpacing::Filler::Between) ++interpolated;
      else ++endpoint;
      previous = id;
    }
    assert(interpolated > 200 && endpoint > 0 && repeats > 120);
    assert(previous == fill.newest);
  }
  std::puts("ok - confirmed originals, interpolations, pauses, fallback and rounding");
}
