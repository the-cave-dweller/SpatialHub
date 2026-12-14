/* present_pacing.h — the arithmetic of presenting through our own DXGI swapchain (src/windows/present_dxgi.h, W2 in
   docs/PORT-WINDOWS.md), kept apart from Windows so that it is tested on any machine (tools/test_present_pacing.cpp):
   - callFor: how each way of presenting (FIFO, just in time, Mailbox, the flat tearing experiment) maps onto
     IDXGISwapChain::Present;
   - Ring: the textures Vulkan draws into and D3D11 copies from, and the fence values between the two;
   - Ledger: which of our presents is on screen and since when, from GetLastPresentCount and GetFrameStatistics. It answers
     what vkWaitForPresentKHR answers on Linux, so JustInTime and LockWatch (fg_pacing.h) learn the refresh the same way;
   - RefreshClock: the panel's real rate from the statistics' vblank count and time (a variable refresh shows there);
   - SleepPlan: how much of a wait goes to the high-resolution timer and how much is spun on the clock;
   - exactHz and overlayStyle: the monitor's exact rate, and the overlay window's styles.
   Nothing here calls the system. */
#ifndef SPATIALHUB_PRESENT_PACING_H
#define SPATIALHUB_PRESENT_PACING_H

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace presentpacing {

/* ---- the present call ---- */

enum class Mode { Fifo, Mailbox, Tearing };

struct PresentCall {
  unsigned syncInterval = 1;
  bool allowTearing = false;
  bool blockOnTurn = true;   /* wait on the swapchain's frame-latency object before drawing */
};

/* FIFO (and just in time, whose sleep is the loop's) is Present(1) behind the waitable object: one picture per refresh, one
   refresh of latency. Mailbox is Present(0) without tearing: for the flip model it cancels the rest of the previous picture's
   time and drops it if a newer one is queued (Microsoft's Present documentation), so the newest wins and the pace is not
   capped to the refresh; the loop paces itself (fg_pacing.h). Tearing (Present(0) with ALLOW_TEARING) is the flat VRR
   experiment only: a torn picture is two weaves, so while weaving it stays FIFO, and without the flag on the swapchain it is
   Mailbox */
inline PresentCall callFor(Mode mode, bool weaving, bool tearingAvailable) {
  PresentCall c;
  if (mode == Mode::Tearing && weaving) mode = Mode::Fifo;
  if (mode == Mode::Tearing && !tearingAvailable) mode = Mode::Mailbox;
  if (mode == Mode::Mailbox) c.syncInterval = 0, c.blockOnTurn = false;
  if (mode == Mode::Tearing) c.syncInterval = 0, c.allowTearing = true, c.blockOnTurn = false;
  return c;
}

/* ---- the ring ---- */

/* `count` textures shared by the two APIs and one fence value per frame. Vulkan draws a frame into a slot and signals the
   shared fence with the frame's value; D3D11 waits for that value on the card, copies the slot into the back buffer, signals
   its own copy fence with the same value and presents. Before Vulkan draws into a slot again, the copy that last read it
   (`reuse`) has to be done. Values only grow, so neither fence ever goes back; a new fence (after a lost device) starts again
   with restart() */
class Ring {
public:
  static constexpr uint32_t kMost = 4;
  explicit Ring(uint32_t count = 3) { reset(count); }
  /* new textures (a resize): what was copied from the old ones no longer matters; the value goes on, the fences are the same */
  void reset(uint32_t count) {
    n = std::max(1u, std::min(kMost, count));
    for (uint64_t &u : used) u = 0;
  }
  void restart() {
    reset(n);
    value = 0;
  }
  uint32_t count() const { return n; }
  struct Turn {
    uint64_t reuse = 0;    /* the copy fence's value to wait for before drawing into the slot (0: none) */
    uint64_t signal = 0;   /* the value this frame signals */
  };
  Turn turn(uint32_t slot) const { return {used[slot % n], value + 1}; }
  /* Vulkan signalled `v` for `slot`; `copied`: D3D11's wait, copy and signal of it were queued */
  void signalled(uint32_t slot, uint64_t v, bool copied) {
    value = std::max(value, v);
    if (copied) used[slot % n] = v;
  }
  uint64_t last() const { return value; }
  /* the newest copy queued: what the textures wait for before they go */
  uint64_t lastCopy() const {
    uint64_t m = 0;
    for (uint32_t i = 0; i < n; i++) m = std::max(m, used[i]);
    return m;
  }

private:
  uint32_t n = 3;
  uint64_t used[kMost] = {};
  uint64_t value = 0;
};

/* ---- what reached the screen ---- */

/* GetFrameStatistics' answer (DXGI_FRAME_STATISTICS without its reserved field) */
struct Stats {
  uint32_t presentCount = 0;          /* the newest present on screen, in GetLastPresentCount's numbering */
  uint32_t presentRefreshCount = 0;   /* the vblank it reached the screen at */
  uint32_t syncRefreshCount = 0;      /* a vblank the system timed... */
  int64_t syncQpc = 0;                /* ...and its QueryPerformanceCounter time */
};

/* the counters are 32 bits and wrap: `a` is `b` or later */
inline bool atOrAfter(uint32_t a, uint32_t b) { return (int32_t)(a - b) >= 0; }

/* Our presents by their number (VkWeave's present id), against GetLastPresentCount's numbering, and when each reached the
   screen. A statistics answer says the newest present on screen and its vblank's time: every present up to it is done (shown,
   or replaced by a later one in Mailbox); the one it names was shown at that vblank (`exact`), the ones before it that no answer
   named were shown earlier or dropped, and get the time of the answer that covered them (not exact, later than the truth).
   Looked at often enough (every half millisecond while waiting, every turn otherwise), each picture of FIFO is named by its
   own answer */
class Ledger {
public:
  static constexpr int kKept = 256;

  /* everything up to now counts as done (a new swapchain, whose counters start again): the caller may still ask about ids
     it gave before */
  void restart() {
    const uint64_t keep = newest;
    *this = Ledger();
    floor = newest = open = keep;
  }
  /* present `id` was handed over and GetLastPresentCount said `count` */
  void presented(uint64_t id, uint32_t count) {
    if (id <= newest) return;   /* ids only grow */
    Entry &e = slot(id);
    e = Entry{id, count, 0, false, false};
    for (uint64_t skipped = newest + 1; skipped < id && id - skipped < (uint64_t)kKept; skipped++) slot(skipped) = Entry{};
    newest = id;
    if (open < floor) open = floor;
  }
  /* a statistics answer; `periodQpc` is one refresh in QPC ticks (0: unknown). False: nothing new in it */
  bool observe(const Stats &s, int64_t periodQpc) {
    if (s.presentCount == 0 && s.syncQpc == 0) return false;   /* nothing on screen yet */
    if (seen && !atOrAfter(s.presentCount, last.presentCount)) return false;
    if (seen && s.presentCount == last.presentCount && s.syncQpc == last.syncQpc) return false;
    const int64_t at = s.syncQpc + (int64_t)(int32_t)(s.presentRefreshCount - s.syncRefreshCount) * std::max<int64_t>(0, periodQpc);
    if (seen && s.presentCount != last.presentCount) {
      shownPresents += (uint32_t)(s.presentCount - last.presentCount);
      refreshes += (uint32_t)(s.presentRefreshCount - last.presentRefreshCount);
    }
    last = s, seen = true;
    for (uint64_t id = std::max(open, floor) + 1; id <= newest && newest - id < (uint64_t)kKept; id++) {
      Entry &e = slot(id);
      if (e.id != id || e.settled) continue;
      if (!atOrAfter(s.presentCount, e.count)) break;   /* this one and the later ones are not on screen yet */
      e.settled = true, e.when = at, e.exact = e.count == s.presentCount;
    }
    advance();
    return true;
  }
  /* the statistics broke (a mode change: DXGI_ERROR_FRAME_STATISTICS_DISJOINT): what was waiting counts as done at `nowQpc`,
     not exact, and the next answer starts a new run */
  void disjoint(int64_t nowQpc) {
    for (uint64_t id = std::max(open, floor) + 1; id <= newest && newest - id < (uint64_t)kKept; id++) {
      Entry &e = slot(id);
      if (e.id == id && !e.settled) e.settled = true, e.when = nowQpc, e.exact = false;
    }
    advance();
    seen = false;
  }
  bool done(uint64_t id) const {
    if (id == 0 || id > newest) return false;
    if (id <= floor || id <= open || newest - id >= (uint64_t)kKept) return true;
    const Entry &e = slot(id);
    return e.id != id || e.settled;   /* an id never handed over (its present failed) counts as done */
  }
  /* when `id` reached the screen, in QPC ticks; 0 = not yet, or not known (forgotten, or before a restart) */
  int64_t shownAt(uint64_t id, bool *exact = nullptr) const {
    if (exact) *exact = false;
    if (id == 0 || id > newest || id <= floor || newest - id >= (uint64_t)kKept) return 0;
    const Entry &e = slot(id);
    if (e.id != id || !e.settled) return 0;
    if (exact) *exact = e.exact;
    return e.when;
  }
  uint64_t newestId() const { return newest; }
  bool answered() const { return seen; }
  const Stats &lastStats() const { return last; }
  /* since the start: the presents the answers counted as shown, and the vblanks they spanned */
  uint64_t shownPresents = 0, refreshes = 0;

private:
  struct Entry {
    uint64_t id = 0;
    uint32_t count = 0;
    int64_t when = 0;
    bool exact = false, settled = false;
  };
  Entry &slot(uint64_t id) { return ring[id % kKept]; }
  const Entry &slot(uint64_t id) const { return ring[id % kKept]; }
  /* `open`: every id up to it is settled */
  void advance() {
    while (open < newest) {
      const Entry &e = slot(open + 1);
      if (e.id == open + 1 && !e.settled && newest - (open + 1) < (uint64_t)kKept) break;
      open++;
    }
  }
  Entry ring[kKept] = {};
  uint64_t newest = 0, open = 0, floor = 0;
  Stats last;
  bool seen = false;
};

/* ---- the panel's real rate ---- */

/* From the statistics' (vblank count, QPC time) pairs: the slope between samples at least half a second apart, smoothed. With a
   fixed refresh it is the mode's rate (QueryDisplayConfig); a variable refresh (G-SYNC in a window) follows our presents
   instead, and `variable` says so */
class RefreshClock {
public:
  void reset() { *this = RefreshClock(); }
  void sample(uint32_t vblank, int64_t qpc, int64_t qpcPerSecond) {
    if (qpc <= 0 || qpcPerSecond <= 0) return;
    if (!anchored) {
      anchorVblank = vblank, anchorQpc = qpc, anchored = true;
      return;
    }
    const int32_t dv = (int32_t)(vblank - anchorVblank);
    const int64_t dq = qpc - anchorQpc;
    if (dv < 0 || dq < 0) {   /* the counters went back: a new run */
      anchorVblank = vblank, anchorQpc = qpc;
      return;
    }
    if (dq < qpcPerSecond / 2 || dv == 0) return;
    const double hz = (double)dv * (double)qpcPerSecond / (double)dq;
    measured = measured > 0.0 ? measured + 0.25 * (hz - measured) : hz;
    anchorVblank = vblank, anchorQpc = qpc;
  }
  double hz() const { return measured; }
  /* off the mode's rate by more than one per cent */
  bool variable(double modeHz) const { return measured > 0.0 && modeHz > 0.0 && std::fabs(measured - modeHz) > 0.01 * modeHz; }

private:
  uint32_t anchorVblank = 0;
  int64_t anchorQpc = 0;
  bool anchored = false;
  double measured = 0.0;
};

/* ---- sleeping ---- */

/* The high-resolution waitable timer (Windows 10 1803) wakes within a fraction of a millisecond, where the default tick is
   15.6 ms; the end of a wait is spun on the clock so that it ends on time. What is spun follows how late the timer woke lately
   (the 95th percentile of the last 64 wakes, plus 50 µs), between kLeast and kMost: a timer that wakes on time costs a tenth of
   a millisecond of spinning, a poor one two at most */
class SleepPlan {
public:
  static constexpr double kLeast = 0.0001, kMost = 0.002, kStart = 0.0005;
  double guard() const { return spin; }
  /* the part of a wait of `seconds` that goes to the timer (the rest is spun) */
  double timerPart(double seconds) const { return seconds > spin ? seconds - spin : 0.0; }
  /* the timer was asked for `asked` seconds and woke after `took` */
  void woke(double asked, double took) {
    lates[head] = std::max(0.0, took - asked), head = (head + 1) % kSeen, count = std::min(count + 1, kSeen);
    spin = std::max(kLeast, std::min(kMost, lateAt(95) + 0.00005));
  }
  /* that percentile of the last wakes' lateness, in seconds */
  double lateAt(int percent) const {
    if (count == 0) return 0.0;
    double sorted[kSeen];
    std::copy(lates, lates + count, sorted);
    std::sort(sorted, sorted + count);
    return sorted[std::min(count - 1, (count * std::max(0, std::min(100, percent))) / 100)];
  }
  int wakes() const { return count; }

private:
  static constexpr int kSeen = 64;
  double lates[kSeen] = {};
  int head = 0, count = 0;
  double spin = kStart;
};

/* ---- the monitor's rate ---- */

/* QueryDisplayConfig gives the rate as a fraction (164999/1000, 60000/1001), GLFW in whole hertz. The exact one when it is
   within a hertz of the whole one the viewer was told (or nothing was told), the whole one otherwise. A rate outside 20 to
   1000 Hz is not a monitor's (the CI runner's virtual display says 1/1) and counts as unknown */
inline double exactHz(uint32_t numerator, uint32_t denominator, double rounded) {
  if (numerator == 0 || denominator == 0) return rounded;
  const double exact = (double)numerator / (double)denominator;
  if (exact < 20.0 || exact > 1000.0) return rounded;
  return rounded <= 0.0 || std::fabs(exact - rounded) < 1.0 ? exact : rounded;
}

/* ---- the overlay window ---- */

/* Win32's style bits, by value so that this compiles anywhere (present_dxgi.cpp checks them against the SDK) */
namespace winstyle {
constexpr uint32_t kPopup = 0x80000000u, kCaption = 0x00C00000u, kThickFrame = 0x00040000u, kSysMenu = 0x00080000u,
                   kMinimizeBox = 0x00020000u, kMaximizeBox = 0x00010000u;
constexpr uint32_t kExDlgModalFrame = 0x00000001u, kExTopmost = 0x00000008u, kExTransparent = 0x00000020u,
                   kExToolWindow = 0x00000080u, kExWindowEdge = 0x00000100u, kExClientEdge = 0x00000200u,
                   kExStaticEdge = 0x00020000u, kExAppWindow = 0x00040000u, kExLayered = 0x00080000u,
                   kExNoActivate = 0x08000000u;
}  // namespace winstyle

struct WindowStyle {
  uint32_t style = 0, exStyle = 0;
};

/* The viewer's window over a monitor: a borderless popup, always on top, out of the taskbar and Alt+Tab. `layered`: a layered
   window (made opaque by the caller) does not count as covering, so the game or the browser under it keeps painting.
   `clickThrough`: the clicks and the focus go to what is under it (it needs the layered style for that). Without click-through
   the window can still take the focus, as the viewer's input and its panel need today */
inline WindowStyle overlayStyle(WindowStyle now, bool layered, bool clickThrough) {
  using namespace winstyle;
  WindowStyle s = now;
  s.style &= ~(kCaption | kThickFrame | kSysMenu | kMinimizeBox | kMaximizeBox);
  s.style |= kPopup;
  s.exStyle &= ~(kExAppWindow | kExWindowEdge | kExClientEdge | kExDlgModalFrame | kExStaticEdge | kExTransparent | kExNoActivate |
                 kExLayered);
  s.exStyle |= kExTopmost | kExToolWindow;
  if (layered || clickThrough) s.exStyle |= kExLayered;
  if (clickThrough) s.exStyle |= kExTransparent | kExNoActivate;
  return s;
}

}  // namespace presentpacing

#endif
