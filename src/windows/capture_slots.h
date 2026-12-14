#pragma once
/* capture_slots.h — the bookkeeping of the Windows Graphics Capture source (capture.h) that needs no Windows: the three
   shared textures the captured frames are copied into, which one the viewer holds and which one is the newest, and the
   statistics of a run of frame stamps (wgc_probe and the source's describe()).

   SlotRing follows the hook's rule (capa/dx_share.h): the producer never writes the newest slot (the viewer may be about to
   take it) nor a slot the viewer holds; with three slots and one hold there is always one free. The viewer takes the newest
   slot after a seq, holds it until its own copy is done on its card, and gives it back by seq. A change of size or format
   (a new generation of textures) waits until nothing is held, then clears the ring.

   Pure C++. tools/test_capture_slots.cpp checks it on Linux and in the Windows CI. */
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace wgc {

constexpr uint32_t kSlots = 3;

struct SlotInfo {
  uint64_t seq = 0;          /* the ring's frame number, rising from 1 */
  uint64_t fenceValue = 0;   /* the shared fence's value once the copy into this slot is done on the card */
  uint64_t stampNs = 0;      /* when the desktop composed the frame (WGC's SystemRelativeTime, or DXGI's LastPresentTime) */
  uint64_t arrivalNs = 0;    /* when the capture thread got it */
  uint64_t generation = 0;   /* the textures it lives in */
  uint32_t width = 0, height = 0;
};

class SlotRing {
public:
  /* producer: the slot to copy the next frame into (the oldest that is neither the newest nor held), or -1 */
  int pickFree() const {
    int best = -1;
    for (uint32_t i = 0; i < kSlots; i++) {
      if ((hasNewest_ && i == newest_) || held_[i]) continue;
      if (best < 0 || slots_[i].seq < slots_[(uint32_t)best].seq) best = (int)i;
    }
    return best;
  }
  /* producer: `slot` now holds this frame (its copy is queued and the fence will reach info.fenceValue). Returns its seq */
  uint64_t publish(uint32_t slot, SlotInfo info) {
    if (slot >= kSlots) return 0;
    info.seq = ++seq_;
    slots_[slot] = info;
    newest_ = slot, hasNewest_ = true;
    return info.seq;
  }
  /* viewer: the newest frame after `after`, held until release(seq) */
  bool take(uint64_t after, SlotInfo &out, uint32_t &slot) {
    if (!hasNewest_ || slots_[newest_].seq <= after) return false;
    held_[newest_]++;
    out = slots_[newest_], slot = newest_;
    return true;
  }
  /* viewer: its copy of frame `seq` is done */
  bool release(uint64_t seq) {
    for (uint32_t i = 0; i < kSlots; i++)
      if (held_[i] && slots_[i].seq == seq) {
        held_[i]--;
        return true;
      }
    return false;
  }
  bool anyHeld() const { return held_[0] || held_[1] || held_[2]; }
  uint32_t held(uint32_t slot) const { return slot < kSlots ? held_[slot] : 0; }
  /* new textures: the old frames are gone (call only when nothing is held); seqs keep rising */
  void clear() {
    for (auto &s : slots_) s = SlotInfo{};
    hasNewest_ = false, newest_ = 0;
  }
  uint64_t lastSeq() const { return seq_; }

private:
  std::array<SlotInfo, kSlots> slots_{};
  std::array<uint32_t, kSlots> held_{};
  uint32_t newest_ = 0;
  bool hasNewest_ = false;
  uint64_t seq_ = 0;
};

/* a run of values (milliseconds) summarised: mean, median, 99th percentile, max */
struct Summary {
  size_t count = 0;
  double mean = 0.0, median = 0.0, p99 = 0.0, max = 0.0;
};

inline Summary summarize(std::vector<double> v) {
  Summary s;
  s.count = v.size();
  if (v.empty()) return s;
  std::sort(v.begin(), v.end());
  double sum = 0.0;
  for (double x : v) sum += x;
  s.mean = sum / (double)v.size();
  s.median = v[v.size() / 2];
  s.p99 = v[std::min(v.size() - 1, (size_t)std::ceil(0.99 * (double)v.size()) - 1)];
  s.max = v.back();
  return s;
}

/* frame stamps (ns, rising): the interval between them and how far each interval strays from the median one (jitter) */
struct StampStats {
  Summary interval;   /* ms */
  Summary jitter;     /* |interval - median interval|, ms */
  double fps = 0.0;   /* from the first to the last stamp */
};

inline StampStats stampStats(const std::vector<uint64_t> &stampsNs) {
  StampStats r;
  std::vector<double> iv;
  for (size_t i = 1; i < stampsNs.size(); i++)
    if (stampsNs[i] > stampsNs[i - 1]) iv.push_back((double)(stampsNs[i] - stampsNs[i - 1]) * 1e-6);
  r.interval = summarize(iv);
  std::vector<double> dev;
  for (double x : iv) dev.push_back(std::fabs(x - r.interval.median));
  r.jitter = summarize(dev);
  if (stampsNs.size() > 1 && stampsNs.back() > stampsNs.front())
    r.fps = (double)(stampsNs.size() - 1) / ((double)(stampsNs.back() - stampsNs.front()) * 1e-9);
  return r;
}

}  // namespace wgc
