#pragma once

#include <chrono>
#include <cstdint>

namespace capture_cadence {
using Clock = std::chrono::steady_clock;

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
