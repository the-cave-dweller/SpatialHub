#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>

namespace capture_cadence {
using Clock = std::chrono::steady_clock;

// Avoid a PipeWire restart when a background video window still
// delivers normal 60 fps playback. Recheck every sample period; a slow
// window can still trigger the existing, visibility-checked recovery.
inline bool keepVideoWindow(bool weft, bool forceMonitor, double panelHz, double windowFps,
                            double sixAcceptedFps = 0.0) {
  if (!weft || forceMonitor || !(panelHz > 1.0)) return false;
  if (windowFps >= 0.97 * std::min(60.0, panelHz)) return true;
  // Restarting a healthy 53 fps window for 165 Hz can freeze the
  // picture for hundreds of milliseconds. Use accepted pairs, not
  // raw buffers, and retain normal recovery if the source slows.
  return std::min(windowFps, sixAcceptedFps) >= 0.97 * panelHz / 6.0;
}

struct Sample {
  Clock::time_point arrival{};
  int64_t pts = -1;
  uint64_t sequence = 0;
  bool hasHeader = false;
};

struct Interval {
  Sample first, last;
  double arrivalMs() const {
    return std::chrono::duration<double, std::milli>(last.arrival - first.arrival).count();
  }
  double sourceMs() const {
    return first.hasHeader && last.hasHeader && first.pts >= 0 && last.pts > first.pts
        ? static_cast<double>(last.pts - first.pts) / 1e6 : -1.0;
  }
};

// Keep the source and delivery times for the same pair, even across reporting intervals.
struct Tracker {
  Sample previous;
  Interval longest;
  Clock::time_point start{};
  bool initialized = false;

  bool observe(Sample sample, bool discontinuity) {
    if (!initialized || discontinuity) {
      start = sample.arrival;
      initialized = true;
      longest = {};
    } else {
      Interval pair{previous, sample};
      if (pair.arrivalMs() >= longest.arrivalMs()) longest = pair;
    }
    previous = sample;
    return sample.arrival - start >= std::chrono::seconds(5);
  }

  void reported() {
    start = previous.arrival;
    longest = {};
  }
};
}
