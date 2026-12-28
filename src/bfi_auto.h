#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace haz {
// Time the run of consecutive surface commits that actually reached the screen.
// A discarded/replaced commit also breaks alternation, even at 165 presents/s.
class BfiRun {
 public:
  void observe(uint64_t ns, uint64_t order) {
    if (ns <= last_ || order != order_ + 1 || !last_ || double(ns - last_) * panel_ > 1.45e9 ||
        double(ns - last_) * panel_ < 0.55e9) first_ = ns;
    last_ = ns;
    order_ = order;
  }
  double seconds(double panel) {
    if (std::abs(panel - panel_) > 0.1) {
      panel_ = panel;
      first_ = last_;
    }
    return double(last_ - first_) * 1e-9;
  }
 private:
  double panel_ = 0;
  uint64_t first_ = 0, last_ = 0, order_ = 0;
};

// Probe at full rate with *all* refreshes lit. Only fixed 1:1 image/black
// is eligible. Slower divisors make flicker worse when the GPU is behind.
class AutoBfi {
 public:
  static constexpr double minPanel = 140.0;
  void configure(double now, double panel, int source, double incoming, bool eligible) {
    if (!eligible || source <= 0 || !(panel >= minPanel && panel <= 1000.0) ||
        !(incoming >= 9 && incoming <= panel * 0.5 + 0.5)) source = 0;
    if (source != source_ || std::abs(panel - panel_) > 0.1) {
      source_ = source;
      panel_ = panel;
      active_ = probing_ = false;
      retry_ = now;
    }
    checked_ = now;
  }

  // Called before taking the next picture, independently of the FPS HUD.
  int update(double now, double cleanSeconds, double presented, bool playing) {
    const double dt = now - last_;
    last_ = now;
    const bool ready = source_ && playing && now >= checked_ && now - checked_ < 1.25;
    if (!ready || dt < 0.0 || dt > 0.12) {
      active_ = probing_ = false;
    } else if (now >= retry_) {
      if (!probing_) {
        probing_ = true;
        start_ = now;
      }
      const bool full = presented >= panel_ * 0.99 && presented <= panel_ * 1.01;
      // Gaps and feedback loss release the gate on the next turn. Wait
      // before another probe to avoid pulsing under sustained overload.
      if ((active_ && (!full || cleanSeconds < 2.5)) ||
          (!active_ && now - start_ > 1.6 && cleanSeconds < 1.0) || (!active_ && now - start_ > 4.0 && !full)) {
        active_ = probing_ = false;
        retry_ = now + 6.0;
      } else if (now - start_ >= 2.5 && full && cleanSeconds >= 2.5) {
        active_ = true;
      }
    }
    // Reduce average light gradually on entry. On exit immediately stop
    // blanking, then return from the cycle average to full brightness.
    const float step = float(std::clamp(dt, 0.0, 0.05) / 0.4);
    depth_ = active_ ? std::min(1.0f, depth_ + step) : std::max(0.0f, depth_ - step);
    return active_ ? 2 : 1;
  }
  float depth() const { return depth_; }
  bool repaint() const { return probing_ || depth_ > 0; }
 private:
  int source_ = 0;
  bool active_ = false, probing_ = false;
  float depth_ = 0;
  double panel_ = 0, checked_ = -1, last_ = -1, retry_ = 0, start_ = 0;
};
} // namespace haz
