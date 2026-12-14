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

/* a source that gives frames by hand, and counts what is asked of it */
class FakeSource : public FrameSource {
public:
  explicit FakeSource(Kind k) : kind_(k) {}
  Kind kind() const override { return kind_; }
  bool latest(uint64_t after, Frame &out) override {
    if (!newest.timing.seq || newest.timing.seq <= after) return false;
    out = newest;
    holds++;
    return true;
  }
  void release(const Frame &f) override { released.push_back(f.timing.seq); }
  void beat(bool w, double) override { wants = w, beats++; }
  bool alive() const override { return live; }
  std::string describe() const override { return "fake"; }
  void present(uint64_t seq, uint64_t presentNs, uint64_t arrivalNs, uint64_t index) {
    newest = Frame{};
    newest.kind = kind_;
    newest.timing.seq = seq, newest.timing.presentNs = presentNs, newest.timing.arrivalNs = arrivalNs, newest.timing.presentIndex = index;
  }
  Kind kind_;
  Frame newest;
  bool live = true, wants = false;
  int holds = 0, beats = 0;
  std::vector<uint64_t> released;
};

void intakeChoiceAndHolding() {
  FakeSource hook(Kind::Hook), wgc(Kind::Wgc);
  Intake in;
  CHECK(!in.turn(true, true, true, 165.0) && in.kind() == Kind::None);   /* nothing attached: idle, as on Linux */
  in.attach(&hook, &wgc);
  CHECK(in.turn(true, true, true, 165.0) && in.kind() == Kind::Hook && in.source() == &hook);
  CHECK(hook.wants && !wgc.wants);                                         /* WGC is not asked while the hook gives */
  hook.present(1, 100 * kMs, 103 * kMs, 1);
  Frame f;
  std::shared_ptr<const void> lease;
  CHECK(in.take(f, lease) && f.timing.seq == 1 && in.holding());
  hook.present(2, 117 * kMs, 120 * kMs, 2);
  Frame g;
  std::shared_ptr<const void> lease2;
  CHECK(!in.take(g, lease2));                                              /* held: no other frame until the copy is done */
  in.accepted(f);
  lease.reset();                                                           /* the copy's fence passed */
  CHECK(hook.released.size() == 1 && hook.released[0] == 1 && !in.holding());
  CHECK(in.take(g, lease2) && g.timing.seq == 2);
  lease2.reset();                                                          /* not queued (the weaver was busy): back at once */
  CHECK(hook.released.size() == 2 && !in.holding());
  CHECK(in.take(g, lease2) && g.timing.seq == 2);                          /* and the same frame is taken again */
  in.accepted(g);
  lease2.reset();
  hook.present(5, 167 * kMs, 170 * kMs, 5);                                /* the game presented 3 and 4 without a free slot */
  CHECK(in.take(g, lease2));
  in.accepted(g);
  CHECK(in.skipped() == 2 && in.taken() == 3);
  CHECK(std::fabs(in.takeLagMs() - 3.0) < 1e-6 && in.takeLagMs() < 0.0);
  /* the hook goes quiet (a stale beat): WGC takes over, and a lease of the hook still out releases the hook's frame */
  hook.live = false;
  CHECK(in.turn(true, true, true, 165.0) && in.kind() == Kind::Wgc && wgc.wants);
  lease2.reset();
  CHECK(hook.released.back() == 5);
  /* the game is on the anticheat list: never the hook, even alive, and the hook is not asked */
  hook.live = true;
  CHECK(!in.turn(true, true, false, 165.0) && in.kind() == Kind::Wgc && !hook.wants);
  /* a lease that outlives the intake's sources does not call them */
  wgc.present(1, 10 * kMs, 12 * kMs, 0);
  CHECK(in.take(g, lease));
  in.attach(nullptr, nullptr);
  lease.reset();
  CHECK(wgc.released.empty() && in.kind() == Kind::None);
  /* another game (the sources opened again): its frame numbers start over, and the first one is taken */
  FakeSource next(Kind::Hook);
  in.attach(&next, nullptr);
  CHECK(in.turn(true, true, true, 165.0) && in.kind() == Kind::Hook);
  next.present(1, 20 * kMs, 22 * kMs, 1);
  CHECK(in.take(g, lease) && g.timing.seq == 1);
}

/* the kind goes Hook -> Wgc -> Hook while the hook's first frame is still being copied: the hook is not asked for another
   frame (its one held slot would be overwritten), a WGC lease dropped unqueued does not free the hook, and each lease
   gives back only its own source's frame */
void intakeLeasesPerSource() {
  FakeSource hook(Kind::Hook), wgc(Kind::Wgc);
  Intake in;
  in.attach(&hook, &wgc);
  CHECK(in.turn(true, true, true, 165.0) && in.kind() == Kind::Hook);
  hook.present(1, 100 * kMs, 101 * kMs, 1);
  Frame f;
  std::shared_ptr<const void> hookLease;
  CHECK(in.take(f, hookLease) && f.kind == Kind::Hook);
  in.accepted(f);
  hook.live = false;
  CHECK(in.turn(true, true, true, 165.0) && in.kind() == Kind::Wgc);
  wgc.present(1, 110 * kMs, 111 * kMs, 0);
  Frame g;
  std::shared_ptr<const void> wgcLease;
  CHECK(in.take(g, wgcLease) && g.kind == Kind::Wgc);
  wgcLease.reset();                                     /* WGC's frame not queued (Busy): back at once */
  CHECK(wgc.released.size() == 1 && hook.released.empty());
  hook.live = true;
  CHECK(in.turn(true, true, true, 165.0) && in.kind() == Kind::Hook);
  hook.present(2, 117 * kMs, 118 * kMs, 2);
  const int asked = hook.holds;
  Frame h;
  std::shared_ptr<const void> second;
  CHECK(!in.take(h, second) && hook.holds == asked);   /* the first hook frame is still on the queue */
  CHECK(in.holding());
  hookLease.reset();                                    /* its copy is done */
  CHECK(hook.released.size() == 1 && hook.released[0] == 1 && !in.holding());
  CHECK(in.take(h, second) && h.timing.seq == 2);
  second.reset();
  CHECK(hook.released.size() == 2 && wgc.released.size() == 1);
}

void intakeMoments() {
  FakeSource hook(Kind::Hook);
  Intake in;
  in.attach(&hook, nullptr);
  in.turn(true, true, true, 165.0);
  /* the game presents every 16.667 ms; its frames are picked up 2 to 8 ms later, as the viewer's turns fall. The viewer's
     clock is the shared one minus 1000 s (glfwGetTime starts near 0) */
  std::mt19937 rng(11);
  std::uniform_real_distribution<double> pick(2.0, 8.0);
  const double period = 1000.0 / 60.0;
  std::vector<double> steps, arrivals;
  double last = -1.0, lastArrival = 0.0, worstAhead = -1.0;
  for (int i = 1; i <= 200; i++) {
    const double present = 1000000.0 + i * period, arrival = present + pick(rng);   /* ms on the shared clock */
    hook.present((uint64_t)i, (uint64_t)(present * kMs), (uint64_t)(arrival * kMs), (uint64_t)i);
    Frame f;
    std::shared_ptr<const void> lease;
    if (!in.take(f, lease)) continue;
    in.accepted(f);
    const double viewerNow = arrival / 1000.0 - 1000.0 + 0.0005;   /* the turn reads its clocks a little after the arrival */
    const double m = in.moment(f, viewerNow, (uint64_t)((arrival + 0.0004) * kMs));
    CHECK(m <= viewerNow);
    if (i > 40) {
      steps.push_back((m - last) * 1000.0), arrivals.push_back(arrival - lastArrival);
      worstAhead = std::max(worstAhead, (viewerNow - m) * 1000.0);
    }
    last = m, lastArrival = arrival;
  }
  std::printf("  moments: arrival spread %.2f ms, moment spread %.2f ms, at most %.2f ms before the turn\n", spread(arrivals), spread(steps), worstAhead);
  CHECK(spread(steps) < spread(arrivals) / 3.0);
  double mean = 0.0;
  for (double s : steps) mean += s;
  CHECK(std::fabs(mean / (double)steps.size() - period) < 0.2);
  CHECK(worstAhead < 9.0);   /* about as late as the frames arrive: not planned into the past */
  /* the viewer's clock is set (glfwSetTime): after eight frames the moments follow it */
  double m = 0.0;
  for (int i = 201; i <= 215; i++) {
    const double present = 1000000.0 + i * period, arrival = present + 3.0;
    hook.present((uint64_t)i, (uint64_t)(present * kMs), (uint64_t)(arrival * kMs), (uint64_t)i);
    Frame f;
    std::shared_ptr<const void> lease;
    CHECK(in.take(f, lease));
    in.accepted(f);
    m = in.moment(f, arrival / 1000.0 - 500.0, (uint64_t)(arrival * kMs));
  }
  CHECK(std::fabs(m - ((1000000.0 + 215 * period + 3.0) / 1000.0 - 500.0)) < 0.01);
}

}  // namespace

int main() {
  choice();
  jitter();
  hitchAndRate();
  intakeChoiceAndHolding();
  intakeLeasesPerSource();
  intakeMoments();
  std::printf("test_frame_source: %d checks, %d failed\n", g_checks, g_failed);
  return g_failed ? 1 : 0;
}
