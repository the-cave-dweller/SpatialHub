/* test_present_pacing.cpp — the DXGI presenter's arithmetic (src/present_pacing.h) without Windows or a card: the present
   call per way of presenting, the ring's fence values, the ledger of what reached the screen (FIFO, Mailbox, counters that
   wrap, broken statistics, a new swapchain), the refresh clock, the sleep plan, the exact rate and the overlay's styles; then
   a made-up DXGI screen at 165 Hz whose statistics feed JustInTime and LockWatch (fg_pacing.h) through the ledger, as
   VkWeave::waitPresented and presentDone do. tools/test_present_pacing.sh builds and runs it; the Windows CI runs it too. */
#include "../src/fg_pacing.h"
#include "../src/present_pacing.h"

#include <cmath>
#include <cstdio>
#include <random>
#include <set>
#include <vector>

static int g_failed = 0, g_checks = 0;
#define CHECK(x)                                                                    \
  do {                                                                              \
    g_checks++;                                                                     \
    if (!(x)) g_failed++, std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); \
  } while (0)

using namespace presentpacing;

namespace {

constexpr int64_t kQpc = 10000000;   /* QueryPerformanceFrequency on most machines: 10 MHz */

int64_t ticks(double seconds) { return (int64_t)std::llround(seconds * (double)kQpc); }
double seconds(int64_t t) { return (double)t / (double)kQpc; }

void presentCalls() {
  const PresentCall fifo = callFor(Mode::Fifo, true, true);
  CHECK(fifo.syncInterval == 1 && !fifo.allowTearing && fifo.blockOnTurn);
  const PresentCall mailbox = callFor(Mode::Mailbox, true, true);
  CHECK(mailbox.syncInterval == 0 && !mailbox.allowTearing && !mailbox.blockOnTurn);
  const PresentCall woven = callFor(Mode::Tearing, true, true);   /* a torn picture is two weaves: never while weaving */
  CHECK(woven.syncInterval == 1 && !woven.allowTearing && woven.blockOnTurn);
  const PresentCall flat = callFor(Mode::Tearing, false, true);
  CHECK(flat.syncInterval == 0 && flat.allowTearing && !flat.blockOnTurn);
  const PresentCall offered = callFor(Mode::Tearing, false, false);   /* no tearing on the swapchain: Mailbox */
  CHECK(offered.syncInterval == 0 && !offered.allowTearing);
}

void ring() {
  Ring r(3);
  CHECK(r.count() == 3);
  uint64_t lastSignal = 0;
  for (uint32_t frame = 0; frame < 30; frame++) {
    const uint32_t slot = frame % r.count();
    const Ring::Turn t = r.turn(slot);
    CHECK(t.signal > lastSignal);                                      /* the fence only grows */
    CHECK(t.reuse == (frame >= 3 ? t.signal - 3 : 0));                 /* the copy that read this slot three frames ago */
    lastSignal = t.signal;
    r.signalled(slot, t.signal, true);
  }
  CHECK(r.last() == 30 && r.lastCopy() == 30);
  CHECK(r.turn(1).reuse == 29);   /* slot 1's last frame was 28, with value 29 */
  /* the slot whose copy failed keeps the copy before it: frame 10 (slot 1) waits for frame 4's, not frame 7's */
  Ring s(3);
  for (uint32_t frame = 0; frame < 10; frame++) {
    const uint32_t slot = frame % 3;
    s.signalled(slot, s.turn(slot).signal, frame != 7);
  }
  CHECK(s.turn(1).reuse == 5);   /* frame 4 had value 5, frame 7 (value 8) was not copied */
  s.reset(2);                    /* a resize: new textures, the same fences */
  CHECK(s.count() == 2 && s.turn(0).reuse == 0 && s.turn(0).signal == 11);
  s.restart();                   /* a new device: new fences */
  CHECK(s.turn(0).signal == 1 && s.lastCopy() == 0);
  Ring big(9);
  CHECK(big.count() == Ring::kMost);
}

void ledgerFifo() {
  Ledger l;
  const int64_t period = ticks(1.0 / 165.0);
  /* ten presents, GetLastPresentCount 101..110, each shown at its own vblank 5001.. */
  for (uint64_t id = 1; id <= 10; id++) l.presented(id, (uint32_t)(100 + id));
  CHECK(!l.done(1) && !l.done(10) && !l.done(11));
  for (uint64_t id = 1; id <= 10; id++) {
    const uint32_t vblank = (uint32_t)(5000 + id);
    Stats s{(uint32_t)(100 + id), vblank, vblank, ticks(1.0) + (int64_t)vblank * period};
    CHECK(l.observe(s, period));
    CHECK(!l.observe(s, period));   /* the same answer again: nothing new */
    bool exact = false;
    CHECK(l.done(id) && !l.done(id + 1));
    CHECK(l.shownAt(id, &exact) == s.syncQpc && exact);
  }
  CHECK(l.shownPresents == 9 && l.refreshes == 9);
  /* the present reached the screen a vblank after the one the system timed */
  Ledger m;
  m.presented(1, 7);
  m.observe(Stats{7, 1001, 1000, ticks(2.0)}, period);
  CHECK(m.shownAt(1) == ticks(2.0) + period);
  /* an older answer after a newer one is ignored */
  Ledger o;
  o.presented(1, 5), o.presented(2, 6);
  CHECK(o.observe(Stats{6, 20, 20, ticks(1.0)}, period));
  CHECK(!o.observe(Stats{5, 19, 19, ticks(0.99)}, period));
  CHECK(o.done(1) && o.done(2));
}

void ledgerMailbox() {
  Ledger l;
  const int64_t period = ticks(1.0 / 165.0);
  /* three presents in one refresh: only the newest is shown; the others are done (replaced), their time not exact */
  l.presented(1, 11), l.presented(2, 12), l.presented(3, 13);
  CHECK(l.observe(Stats{13, 300, 300, ticks(3.0)}, period));
  bool exact = true;
  CHECK(l.done(1) && l.done(2) && l.done(3));
  CHECK(l.shownAt(3, &exact) == ticks(3.0) && exact);
  CHECK(l.shownAt(1, &exact) == ticks(3.0) && !exact);
  CHECK(l.shownPresents == 0);   /* the first answer counts nothing */
  l.presented(4, 14), l.presented(5, 15);
  CHECK(l.observe(Stats{15, 301, 301, ticks(3.0) + period}, period));
  CHECK(l.shownPresents == 2 && l.refreshes == 1);
}

void ledgerEdges() {
  const int64_t period = ticks(1.0 / 75.0);
  /* GetLastPresentCount wraps past 2^32 */
  Ledger w;
  w.presented(1, 0xFFFFFFFEu), w.presented(2, 0xFFFFFFFFu), w.presented(3, 0u), w.presented(4, 1u);
  CHECK(w.observe(Stats{0u, 77, 77, ticks(5.0)}, period));
  CHECK(w.done(1) && w.done(2) && w.done(3) && !w.done(4));
  bool exact = false;
  CHECK(w.shownAt(3, &exact) == ticks(5.0) && exact);
  /* an id whose present failed (never handed over) does not hold the ones after it */
  Ledger g;
  g.presented(1, 50), g.presented(3, 51);
  CHECK(g.done(2));
  CHECK(!g.done(3));
  g.observe(Stats{51, 9, 9, ticks(1.0)}, period);
  CHECK(g.done(3));
  /* nothing on screen yet: an all-zero answer says nothing */
  Ledger z;
  z.presented(1, 1);
  CHECK(!z.observe(Stats{}, period) && !z.answered() && !z.done(1));
  /* the statistics broke (a mode change): what waited is done, not exact, and the next answer may count from anywhere */
  Ledger d;
  d.presented(1, 40), d.presented(2, 41);
  d.observe(Stats{40, 10, 10, ticks(1.0)}, period);
  d.disjoint(ticks(1.5));
  CHECK(d.done(2) && d.shownAt(2, &exact) == ticks(1.5) && !exact);
  d.presented(3, 3);   /* counters from elsewhere after the break */
  CHECK(d.observe(Stats{3, 2, 2, ticks(2.0)}, period) && d.done(3));
  /* a new swapchain: its counters start again, and every id given before counts as done */
  Ledger r;
  r.presented(1, 900), r.presented(2, 901);
  r.restart();
  CHECK(r.done(1) && r.done(2) && !r.done(3) && r.shownAt(2) == 0);
  r.presented(3, 1);
  CHECK(!r.done(3));
  r.observe(Stats{1, 4, 4, ticks(9.0)}, period);
  CHECK(r.done(3) && r.shownAt(3) == ticks(9.0));
  /* forgotten: more than kKept presents back counts as done */
  Ledger f;
  for (uint64_t id = 1; id <= (uint64_t)Ledger::kKept + 10; id++) f.presented(id, (uint32_t)id);
  CHECK(f.done(5) && !f.done(Ledger::kKept + 10));
}

void refreshClock() {
  std::mt19937 rng(7);
  std::normal_distribution<double> jitter(0.0, 0.00005);
  RefreshClock c;
  for (uint32_t v = 0; v < 2000; v += 3) c.sample(1000 + v, ticks(10.0 + v / 164.999 + jitter(rng)), kQpc);
  CHECK(std::fabs(c.hz() - 164.999) < 0.05);
  CHECK(!c.variable(164.999));
  /* G-SYNC in a window: the vblanks follow our presents at 100 a second */
  RefreshClock v;
  for (uint32_t k = 0; k < 400; k++) v.sample(k, ticks(1.0 + k / 100.0), kQpc);
  CHECK(std::fabs(v.hz() - 100.0) < 0.5 && v.variable(165.0));
  /* counters that go back start a new run without a wild figure */
  RefreshClock b;
  b.sample(500, ticks(1.0), kQpc), b.sample(500 + 75, ticks(2.0), kQpc), b.sample(3, ticks(2.5), kQpc), b.sample(3 + 75, ticks(3.5), kQpc);
  CHECK(std::fabs(b.hz() - 75.0) < 0.01);
}

void sleepPlan() {
  SleepPlan p;
  CHECK(p.guard() == SleepPlan::kStart);
  CHECK(p.timerPart(0.0001) == 0.0 && std::fabs(p.timerPart(0.003) - 0.0025) < 1e-12);
  for (int i = 0; i < 64; i++) p.woke(0.002, 0.002 + 0.00003);   /* a timer that wakes 30 µs late */
  CHECK(p.guard() >= SleepPlan::kLeast && p.guard() < 0.0002);
  for (int i = 0; i < 64; i++) p.woke(0.002, 0.002 + 0.0012);    /* a poor one: 1.2 ms late */
  CHECK(std::fabs(p.guard() - 0.00125) < 1e-9);
  for (int i = 0; i < 64; i++) p.woke(0.002, 0.002 + 0.015);     /* the 15.6 ms tick: the spin stops at kMost */
  CHECK(p.guard() == SleepPlan::kMost && p.lateAt(50) > 0.014);
  p.woke(0.002, 0.001);   /* early is not late */
  CHECK(p.wakes() == 64);
}

void rates() {
  CHECK(std::fabs(exactHz(164999, 1000, 165.0) - 164.999) < 1e-9);
  CHECK(std::fabs(exactHz(60000, 1001, 60.0) - 59.94006) < 1e-4);
  CHECK(exactHz(60000, 1001, 75.0) == 75.0);   /* another monitor's rate: the one told stays */
  CHECK(exactHz(0, 0, 165.0) == 165.0 && std::fabs(exactHz(75025, 1000, 0.0) - 75.025) < 1e-9);
  CHECK(exactHz(1, 1, 0.0) == 0.0 && exactHz(1, 1, 60.0) == 60.0);   /* a virtual display's 1/1 is no rate */
}

void styles() {
  using namespace winstyle;
  const uint32_t overlapped = kCaption | kThickFrame | kSysMenu | kMinimizeBox | kMaximizeBox;
  const WindowStyle glfw{overlapped | 0x10000000u /* WS_VISIBLE */, kExAppWindow | kExWindowEdge};
  const WindowStyle o = overlayStyle(glfw, true, false);
  CHECK((o.style & kPopup) && !(o.style & overlapped) && (o.style & 0x10000000u));
  CHECK((o.exStyle & kExTopmost) && (o.exStyle & kExToolWindow) && (o.exStyle & kExLayered));
  CHECK(!(o.exStyle & (kExAppWindow | kExWindowEdge | kExTransparent | kExNoActivate)));
  const WindowStyle opaque = overlayStyle(glfw, false, false);
  CHECK(!(opaque.exStyle & kExLayered));
  const WindowStyle through = overlayStyle(glfw, false, true);   /* click-through needs the layered style */
  CHECK((through.exStyle & kExLayered) && (through.exStyle & kExTransparent) && (through.exStyle & kExNoActivate));
  CHECK(!(overlayStyle(through, true, false).exStyle & (kExTransparent | kExNoActivate)));   /* and it goes again */
}

/* ---- a made-up DXGI screen ---- */

/* FIFO behind a flip queue: a present whose copy ends by a vblank is shown at it, one present per vblank; the statistics name
   the newest shown with its vblank's time */
struct FakeScreen {
  double period = 1.0 / 165.0, origin = 0.0123;
  struct Shown {
    uint32_t count;
    long vblank;
  };
  std::vector<Shown> queue;   /* in present order */
  uint32_t nextCount = 1000;
  long lastVblank = -1;
  long vblankAtOrAfter(double t) const { return (long)std::ceil((t - origin) / period - 1e-9); }
  double timeOf(long vblank) const { return origin + (double)vblank * period; }
  /* a present at `t` whose card work ends `gpu` later; Mailbox: a later present in the same refresh replaces it */
  uint32_t present(double t, double gpu, bool mailbox) {
    long v = vblankAtOrAfter(t + gpu);
    if (!mailbox) v = std::max(v, lastVblank + 1);
    if (mailbox && !queue.empty() && queue.back().vblank == v) queue.pop_back();
    lastVblank = std::max(lastVblank, v);
    queue.push_back({nextCount, v});
    return nextCount++;
  }
  /* GetFrameStatistics at `t` */
  bool stats(double t, Stats *out) const {
    const Shown *newest = nullptr;
    for (const Shown &s : queue)
      if (timeOf(s.vblank) <= t) newest = &s;
    if (!newest) return false;
    out->presentCount = newest->count;
    out->presentRefreshCount = out->syncRefreshCount = (uint32_t)newest->vblank;
    out->syncQpc = ticks(timeOf(newest->vblank));
    return true;
  }
};

/* the viewer's loop with just in time on that screen: wait for the last picture to be shown (by the statistics, polled every
   half millisecond), learn from it, sleep, work, present; as vkview.cpp does with VkWeave::waitPresented and presentedAgo */
struct JitRun {
  long turns = 0, missesFrom = 0, repeats = 0;
  std::set<long> vblanks;
};

JitRun runJit(fgpacing::JustInTime &jit, FakeScreen &screen, Ledger &ledger, double &now, uint64_t &id, int turns, double work, double gpu) {
  JitRun r;
  const int64_t period = ticks(screen.period);
  const long missesBefore = jit.misses;
  long lastShownVblank = -1;
  for (int k = 0; k < turns; k++) {
    if (id > 0 && !jit.standingDown()) {
      const uint64_t waited = id - (uint64_t)std::min<uint64_t>(id - 1, (uint64_t)jit.behind());
      Stats s;
      for (int polls = 0; polls < 200 && !ledger.done(waited); polls++) {
        if (screen.stats(now, &s)) ledger.observe(s, period);
        if (!ledger.done(waited)) now += 0.0005;
      }
      if (ledger.done(waited)) {
        const int64_t at = ledger.shownAt(waited);
        const double ago = at > 0 ? std::max(0.0, now - seconds(at)) : 0.0;
        jit.shown(now - ago, screen.period, waited);
      } else {
        jit.unknown();
      }
    }
    now += jit.wait(now, screen.period);
    jit.begin(now);
    now += work;
    const uint32_t count = screen.present(now, gpu, false);
    ledger.presented(++id, count);
    jit.end(now, id);
    const long v = screen.queue.back().vblank;
    if (lastShownVblank >= 0 && v > lastShownVblank + 1) r.repeats += v - lastShownVblank - 1;
    lastShownVblank = v;
    r.vblanks.insert(v);
    r.turns++;
  }
  r.missesFrom = jit.misses - missesBefore;
  return r;
}

void justInTime() {
  FakeScreen screen;
  Ledger ledger;
  fgpacing::JustInTime jit;
  double now = 0.0;
  uint64_t id = 0;
  /* a light turn (2 ms of a 6.06 ms refresh, the copy 0.3 ms on the card): it learns the beat, holds each turn back and
     misses nothing once settled; the screen adds no delay of its own (lag 0) */
  runJit(jit, screen, ledger, now, id, 400, 0.002, 0.0003);
  const JitRun settled = runJit(jit, screen, ledger, now, id, 600, 0.002, 0.0003);
  CHECK(jit.behind() == 0);
  CHECK(settled.missesFrom == 0);
  CHECK(settled.repeats == 0);
  CHECK((long)settled.vblanks.size() == settled.turns);   /* one new picture at every refresh */
  CHECK(jit.lastWait > 0.0 && !jit.standingDown());       /* it holds the turn back: the late start */
  CHECK(jit.marginNow() < 0.0025);                        /* the margin came down from its start */
  /* the card's copy sometimes takes longer than the margin: those refreshes are missed, and the margin grows */
  const double before = jit.marginNow();
  const JitRun slow = runJit(jit, screen, ledger, now, id, 50, 0.002, 0.0035);
  CHECK(slow.missesFrom > 0 && jit.marginNow() > before);
  /* the work no longer fits a refresh: it stands down to plain FIFO */
  runJit(jit, screen, ledger, now, id, 120, 0.0075, 0.0003);
  CHECK(jit.standingDown());
}

/* Mailbox locked to the refresh: two grid points a refresh, the later one (class 1) is the newest before each vblank and is
   the one shown. LockWatch, fed by the ledger's done() as vkview.cpp's look does with presentDone, learns that class */
void lockWatch() {
  FakeScreen screen;
  screen.period = 1.0 / 165.0;
  Ledger ledger;
  fgpacing::LockWatch lw;
  const int64_t period = ticks(screen.period);
  uint64_t id = 0, looked = 0;
  double lookedAt = -1.0;
  const auto look = [&](double t) {
    Stats s;
    if (screen.stats(t, &s)) ledger.observe(s, period);
    uint64_t done = 0;
    for (uint64_t i = looked + 1; i <= id && ledger.done(i); i++) done = i;
    if (done > looked) lw.done(done, lookedAt >= 0.0 ? t - lookedAt : 0.0, screen.period, 2), looked = done;
    lookedAt = t;
  };
  for (long refresh = 10; refresh < 400; refresh++) {
    const double vblank = screen.timeOf(refresh);
    for (int point = 0; point < 2; point++) {
      const double at = vblank - screen.period * (point == 0 ? 0.8 : 0.3);
      look(at);
      const uint32_t count = screen.present(at, 0.0002, true);
      ledger.presented(++id, count);
      lw.presented(id, 2 * refresh + point);
    }
    look(vblank + 0.0002);
  }
  CHECK(lw.known() && lw.keep() == 1);
  CHECK(lw.share(1) > 0.95 && lw.share(0) < 0.05);
}

}  // namespace

int main() {
  presentCalls();
  ring();
  ledgerFifo();
  ledgerMailbox();
  ledgerEdges();
  refreshClock();
  sleepPlan();
  rates();
  styles();
  justInTime();
  lockWatch();
  std::printf("%d checks, %d failed\n", g_checks, g_failed);
  if (g_failed == 0) std::printf("all ok\n");
  return g_failed ? 1 : 0;
}
