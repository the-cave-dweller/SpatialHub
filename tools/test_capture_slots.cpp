/* test_capture_slots.cpp — the Windows Graphics Capture source's bookkeeping (src/windows/capture_slots.h) without Windows:
   the producer never overwrites the newest frame or one the viewer holds, the viewer gets each newest frame once, a new
   generation clears the ring, and the stamp statistics. tools/test_capture_slots.sh builds and runs it; the Windows CI runs
   it too. */
#include "../src/windows/capture_slots.h"

#include <cstdio>
#include <random>

static int g_failed = 0, g_checks = 0;
#define CHECK(x)                                                                    \
  do {                                                                              \
    g_checks++;                                                                     \
    if (!(x)) g_failed++, std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); \
  } while (0)

using namespace wgc;

namespace {

constexpr uint64_t kMs = 1000000ull;

uint64_t produce(SlotRing &r, uint64_t fence) {
  const int s = r.pickFree();
  if (s < 0) return 0;
  SlotInfo i;
  i.fenceValue = fence, i.width = 64, i.height = 32;
  return r.publish((uint32_t)s, i);
}

void basics() {
  SlotRing r;
  SlotInfo f;
  uint32_t slot = 9;
  CHECK(!r.take(0, f, slot));                 /* nothing yet */
  CHECK(r.pickFree() == 0);
  CHECK(produce(r, 1) == 1);
  CHECK(r.take(0, f, slot) && f.seq == 1 && f.fenceValue == 1 && slot == 0);
  CHECK(r.held(0) == 1 && r.anyHeld());
  CHECK(!r.take(1, f, slot));                 /* the same frame is not given twice */
  /* while slot 0 is held and newest, the producer writes 1 then 2, then 1 again: never 0 */
  for (uint64_t k = 0; k < 10; k++) {
    const int s = r.pickFree();
    CHECK(s == 1 || s == 2);
    SlotInfo i;
    r.publish((uint32_t)s, i);
  }
  CHECK(r.release(1) && !r.anyHeld());
  CHECK(!r.release(1));                       /* a second release changes nothing */
  CHECK(r.take(1, f, slot) && f.seq == 11);
  CHECK(r.release(f.seq));
}

void heldTwice() {
  /* a viewer that holds two frames: the third slot is the newest, so the producer has to skip */
  SlotRing r;
  SlotInfo a, b;
  uint32_t sa = 0, sb = 0;
  produce(r, 1);
  CHECK(r.take(0, a, sa));
  produce(r, 2);
  CHECK(r.take(a.seq, b, sb) && sb != sa);
  CHECK(produce(r, 3) != 0);                  /* the third slot is free */
  CHECK(r.pickFree() < 0);                    /* now: two held, one newest */
  CHECK(r.release(a.seq));
  CHECK(r.pickFree() == (int)sa);
}

void clearing() {
  SlotRing r;
  produce(r, 1);
  produce(r, 2);
  r.clear();
  SlotInfo f;
  uint32_t s = 0;
  CHECK(!r.take(0, f, s));                    /* the old generation's frames are gone */
  CHECK(produce(r, 3) == 3);                  /* seqs keep rising */
  CHECK(r.take(2, f, s) && f.seq == 3);
}

void racing() {
  /* a random interleaving of producer and viewer: the producer never writes a held slot, the viewer's seqs rise */
  std::mt19937 rng(7);
  SlotRing r;
  bool holding = false;
  SlotInfo held;
  uint32_t heldSlot = 0;
  uint64_t lastSeen = 0, written = 0, skipped = 0;
  bool overwroteHeld = false, wentBack = false;
  for (int k = 0; k < 200000; k++) {
    switch (rng() % 3) {
      case 0: {
        const int s = r.pickFree();
        if (s < 0) {
          skipped++;
          break;
        }
        if (holding && (uint32_t)s == heldSlot) overwroteHeld = true;
        SlotInfo i;
        r.publish((uint32_t)s, i);
        written++;
        break;
      }
      case 1:
        if (!holding && r.take(lastSeen, held, heldSlot)) {
          if (held.seq <= lastSeen) wentBack = true;
          lastSeen = held.seq, holding = true;
        }
        break;
      default:
        if (holding) r.release(held.seq), holding = false;
    }
  }
  CHECK(!overwroteHeld && !wentBack);
  CHECK(written > 50000 && skipped == 0);     /* one hold never starves the producer */
}

void stamps() {
  /* 165 Hz with ±0.2 ms of noise and one frame missed */
  std::vector<uint64_t> t;
  std::mt19937 rng(3);
  std::uniform_int_distribution<int> noise(-200, 200);
  const double period = 1e9 / 165.0;
  for (int i = 0; i < 1000; i++) {
    if (i == 500) continue;
    t.push_back((uint64_t)(1e9 + i * period) + (uint64_t)(int64_t)(noise(rng) * 1000));
  }
  const StampStats s = stampStats(t);
  CHECK(s.interval.count == 998);
  CHECK(std::fabs(s.interval.median - 6.0606) < 0.1);
  CHECK(s.interval.max > 11.5 && s.interval.max < 12.7);   /* the missed frame */
  CHECK(s.jitter.median < 0.3 && s.jitter.p99 < 0.5);
  CHECK(std::fabs(s.fps - 165.0 * 998.0 / 999.0) < 0.5);    /* 998 intervals over 999 periods */
  const Summary e = summarize({});
  CHECK(e.count == 0 && e.max == 0.0);
  const Summary one = summarize({2.5});
  CHECK(one.median == 2.5 && one.p99 == 2.5 && one.mean == 2.5);
  CHECK(stampStats({5 * kMs}).fps == 0.0);
}

}  // namespace

int main() {
  basics();
  heldTwice();
  clearing();
  racing();
  stamps();
  std::printf("%s: %d checks, %d failed\n", g_failed ? "FAIL" : "ok", g_checks, g_failed);
  return g_failed ? 1 : 0;
}
