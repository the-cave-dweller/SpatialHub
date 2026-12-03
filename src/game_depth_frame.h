// Metadata travels with the exact RGB small copy submitted to the depth worker.
#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <vector>

namespace game_depth {
struct CaptureSize {
  int width = 0, height = 0;
  bool valid() const { return width > 0 && height > 0; }
  bool operator==(CaptureSize other) const { return width == other.width && height == other.height; }
};

struct GuideCapture {
  using Clock = std::chrono::steady_clock;
  CaptureSize size;
  int source = 0;
  uint64_t profile = 0;
  Clock::time_point received{};

  bool sameView(const GuideCapture &other) const {
    return size == other.size && source == other.source && profile == other.profile;
  }
  bool fresh() const {
    const auto age = Clock::now() - received;
    return received != Clock::time_point{} && age >= Clock::duration::zero() && age <= std::chrono::milliseconds(120);
  }
  bool currentFor(const GuideCapture &view) const { return sameView(view) && fresh(); }

  // Called with the texture and local receipt time actually bound for the
  // small-copy draw. Other consumers of the shared readback carry no game tag.
  void record(CaptureSize actual, Clock::time_point stamp, bool fullImage) {
    if (fullImage && size.valid() && size == actual && stamp != Clock::time_point{})
      received = stamp;
    else
      *this = {};
  }
};

struct MotionSoftness {
  float map, shader;
};

inline MotionSoftness motionSoftness(float motion, bool localized) {
  if (!localized) return {motion, motion};
  const float map = std::min(motion, 0.25f);
  return {map, map * map};
}

void softenMotion(std::vector<float> &map, int side, float motion);
} // namespace game_depth
