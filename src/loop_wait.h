/* (3.5.14) The viewer's loop: what a turn that draws nothing sleeps on, how late a source's frame is picked up, and how often
   the loop goes round (said in the [capture path] line).
   A capture turn with nothing new skipped the loop's nap and went straight round: MEASURED on 14 Dec 2026 in the private KWin
   bench (RTX 4090 and RTX 5080, a window or Neural Forge's frames as the source), 60 000 to 350 000 turns a second and 0.35 to
   1.4 CPU cores while it waited for the next frame. Such a turn now sleeps on the source's own wakeup (the capture writes an
   eventfd when it publishes a frame, so a new frame ends the sleep at once) and otherwise until the next thing that is due:
   the floor of 30 pictures a second, Weft's next slot, Movie Mode's tick, the desktop's scene. A source nothing signals (the
   direct frames the game's card writes, generated frames due at every refresh) or a frame offered but not ready yet (its
   upload slots still on the card, the compositor still drawing into it) is looked at again after kOffered; everything else
   (the pads, the panel's orders, the windows) after kMost, the same 1.5 ms as the nap of a turn that draws nothing. */
#pragma once

#include <poll.h>
#include <time.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace loopwait {

constexpr double kMost = 0.0015;
constexpr double kOffered = 0.00025;

/* What this turn knows about the moments it must not sleep past */
struct Turn {
  double due = -1.0;         /* the earliest moment something is due without a signal; -1 = nothing */
  bool offered = false;      /* a frame is there that this turn could not take yet */
  bool unsignalled = false;  /* a live source that has no descriptor to wake on */
  uint64_t seen = 0;         /* the capture's frame count this turn looked at */
  void by(double at) {
    if (at >= 0.0 && (due < 0.0 || at < due)) due = at;
  }
};

/* How long a turn that draws nothing at `now` may sleep, at most `most` (0 = go round at once) */
inline double seconds(double now, const Turn &t, double most = kMost) {
  double s = t.offered || t.unsignalled ? std::min(most, kOffered) : most;
  if (t.due >= 0.0) s = std::min(s, t.due - now);
  return s > 0.0 ? s : 0.0;
}

/* Sleeps up to `s` seconds or until one of `fds` turns readable (negative descriptors are left out). True when a descriptor
   ended it; a signal ends it too, and the loop then looks at it */
inline bool sleep(pollfd *fds, nfds_t n, double s) {
  if (!(s > 0.0)) return false;
  timespec ts;
  ts.tv_sec = (time_t)s;
  ts.tv_nsec = (long)((s - (double)ts.tv_sec) * 1e9);
  if (ts.tv_nsec >= 1000000000L) ts.tv_sec++, ts.tv_nsec -= 1000000000L;
  return ::ppoll(fds, n, &ts, nullptr) > 0;
}

/* How late frames were picked up, in milliseconds: the mean, a percentile and the largest of a window of them */
class Delays {
public:
  void add(double ms) {
    if (!(ms >= 0.0)) return;
    samples_[(size_t)(count_ % kKept)] = (float)ms;
    n_ = std::min(n_ + 1, kKept);
    count_++, sum_ += ms, most_ = std::max(most_, ms);
  }
  uint64_t count() const { return count_; }
  double mean() const { return count_ ? sum_ / (double)count_ : 0.0; }
  double most() const { return most_; }
  /* p in 0..1, over the last kKept samples */
  double percentile(double p) const {
    if (!n_) return 0.0;
    std::array<float, kKept> sorted;
    std::copy(samples_.begin(), samples_.begin() + (std::ptrdiff_t)n_, sorted.begin());
    const size_t k = std::min(n_ - 1, (size_t)(p * (double)(n_ - 1) + 0.5));
    std::nth_element(sorted.begin(), sorted.begin() + (std::ptrdiff_t)k, sorted.begin() + (std::ptrdiff_t)n_);
    return sorted[k];
  }
  void reset() { n_ = 0, count_ = 0, sum_ = 0.0, most_ = 0.0; }

private:
  static constexpr size_t kKept = 2048;
  std::array<float, kKept> samples_{};
  size_t n_ = 0;
  uint64_t count_ = 0;
  double sum_ = 0.0, most_ = 0.0;
};

}  // namespace loopwait
