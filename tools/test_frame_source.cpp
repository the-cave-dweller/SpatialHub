/* test_frame_source.cpp — the viewer's frame sources (src/frame_source.h) without a card: which source for a game, and
   PresentClock on made-up presents (jitter, a hitch, a change of rate, a pause, repeats). tools/test_frame_source.sh
   builds and runs it; the Windows CI runs it too. */
#include "../src/frame_source.h"

#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

static int g_failed = 0, g_checks = 0;
#define CHECK(x)                                                                    \
  do {                                                                              \
    g_checks++;                                                                     \
    if (!(x)) g_failed++, std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); \
  } while (0)

using namespace framesrc;

namespace {

constexpr uint64_t kMs = 1000000ull;

double spread(const std::vector<double> &d) {
  double m = 0.0, v = 0.0;
  for (double x : d) m += x;
  m /= (double)d.size();
  for (double x : d) v += (x - m) * (x - m);
  return std::sqrt(v / (double)d.size());
}

void choice() {
  CHECK(choose(false, true, true, true) == Kind::Capture);
  CHECK(choose(true, true, true, true) == Kind::Hook);
  CHECK(choose(true, true, false, true) == Kind::Wgc);    /* anticheat: never the hook */
  CHECK(choose(true, false, true, true) == Kind::Wgc);
  CHECK(choose(true, false, true, false) == Kind::None);
  CHECK(wgcTimeNs(123) == 12300 && wgcTimeNs(-1) == 0);
  CHECK(std::string(kindText(Kind::Hook)) == "hook");
}

void jitter() {
  PresentClock c;
  std::mt19937 rng(7);
  std::uniform_real_distribution<double> j(-2.0, 2.0);
  const double period = 1000.0 / 60.0;
  std::vector<double> raw, smooth;
  double lastRaw = 0.0, lastSmooth = 0.0;
  for (int i = 0; i < 300; i++) {
    const double t = 1000.0 + i * period + j(rng);   /* ms */
    const double s = c.add((uint64_t)(t * kMs)) * 1000.0;
    if (i > 40) raw.push_back(t - lastRaw), smooth.push_back(s - lastSmooth);
    lastRaw = t, lastSmooth = s;
  }
  CHECK(std::fabs(c.interval() * 1000.0 - period) < 0.6);
  CHECK(std::fabs(c.fps() - 60.0) < 2.5);
  std::printf("  jitter: raw spread %.2f ms, on the grid %.2f ms\n", spread(raw), spread(smooth));
  CHECK(spread(smooth) < spread(raw) / 3.0);
  CHECK(c.frames() == 300);
}

void hitchAndRate() {
  PresentClock c;
  uint64_t t = 5000 * kMs;
  for (int i = 0; i < 60; i++) c.add(t += 16667000ull);
  /* a hitch: one frame 50 ms late is taken where it is, not pulled onto the grid */
  const double before = c.add(t += 16667000ull);
  const double hitch = c.add(t += 50 * kMs);
  CHECK(std::fabs((hitch - before) * 1000.0 - 50.0) < 0.5);
  CHECK(std::fabs(c.interval() * 1000.0 - 16.667) < 0.5);   /* the median does not move */
  /* the game drops to 30: the interval follows within half a window */
  for (int i = 0; i < 20; i++) c.add(t += 33333000ull);
  CHECK(std::fabs(c.interval() * 1000.0 - 33.333) < 0.5);
  /* a pause of three seconds is not an interval, and the next frame is taken where it is */
  const double resumed = c.add(t += 3000 * kMs);
  CHECK(std::fabs(resumed - (double)t * 1e-9) < 1e-6);
  CHECK(std::fabs(c.interval() * 1000.0 - 33.333) < 0.5);
  /* the same present twice, or the clock going back, changes nothing */
  CHECK(c.add(t) == resumed);
  CHECK(c.add(t - kMs) == resumed);
  CHECK(!c.stalled(t + 50 * kMs));
  CHECK(c.stalled(t + 120 * kMs));
  c.reset();
  CHECK(c.interval() == 0.0 && !c.stalled(t));
  c.add(t);
  CHECK(!c.stalled(t + 200 * kMs) && c.stalled(t + 300 * kMs));   /* a quarter of a second before an interval is known */
}

}  // namespace

int main() {
  choice();
  jitter();
  hitchAndRate();
  std::printf("test_frame_source: %d checks, %d failed\n", g_checks, g_failed);
  return g_failed ? 1 : 0;
}
