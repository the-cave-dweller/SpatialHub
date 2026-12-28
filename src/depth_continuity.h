#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace depth_continuity {

// The layer keeps watching the current source, including its slow menu
// probes. Ask for a different buffer only after an image cut while missing.
// Changing buffers while a working scene is present can disturb the game.
class GameProbe {
  double since_ = -1, started_ = -1, next_ = 0;
  bool pending_ = false;

public:
  enum Action { None, TryDlss, KeepDlss, RestoreNative };
  Action step(double now, bool enabled, int source, bool valid, bool missing, bool sceneChanged) {
    if (!enabled || (started_ >= 0 && source != 1)) {
      const bool restore = started_ >= 0 && source == 1;
      *this = {};
      return restore ? RestoreNative : None;
    }
    if (started_ >= 0) {
      if (valid) {
        started_ = -1;
        return KeepDlss;
      }
      if (now - started_ >= 2.0) {
        started_ = -1;
        next_ = now + 10.0;
        return RestoreNative;
      }
      return None;
    }
    if (source != 2 || valid || !missing) {
      since_ = -1;
      pending_ = false;
    } else {
      // Let the native producer publish first (its flat probe rate is 4 Hz).
      if (sceneChanged && now >= next_ && !pending_) {
        since_ = now;
        pending_ = true;
      }
      if (pending_ && now - since_ >= 0.4) {
        pending_ = false;
        started_ = now;
        return TryDlss;
      }
    }
    return None;
  }
};

// The thumbnail ignores the controls and subtitle strip. Only global
// settings can be restored. Never mix pixels from two different shots.
class VideoTransition {
  using Thumbnail = std::array<float, 16 * 12>;
  Thumbnail saved_{};
  double age_ = 1.0, ramp_ = 1.0;
  float start_ = 0;
  static Thumbnail thumbnail(const std::vector<float> &guide, int side) {
    Thumbnail result{};
    for (int y = 0; y < 48; ++y) {
      const int row = int(side * (0.1 + 0.7 * (y + 0.5) / 48));
      for (int x = 0; x < 64; ++x)
        result[(y / 4) * 16 + x / 4] += guide[row * side + (2 * x + 1) * side / 128] / 16.0f;
    }
    return result;
  }
  static float difference(const Thumbnail &a, const Thumbnail &b) {
    float sum = 0;
    for (size_t i = 0; i < a.size(); ++i) sum += std::abs(a[i] - b[i]);
    return sum / a.size();
  }

public:
  void reset() { age_ = ramp_ = 1.0; }
  bool returned(const std::vector<float> &guide, int side, double dt) {
    age_ += dt;
    if (age_ > 0.25 || difference(thumbnail(guide, side), saved_) > 0.06f) return false;
    age_ = 1.0;
    return true;
  }
  bool remember(const std::vector<float> &previous, const std::vector<float> &current, int side, bool mapCut) {
    const auto before = thumbnail(previous, side);
    // A strong image cut can precede a depth cut, especially on text cards.
    // Keep the older reference through intermediate frames of the same flash.
    if (!mapCut && age_ <= 0.25) return false;
    if (difference(before, thumbnail(current, side)) < (mapCut ? 0.12f : 0.24f)) return false;
    saved_ = before;
    age_ = 0.0;
    return true;
  }
  void start(float previousPlane) {
    start_ = previousPlane;
    ramp_ = 0;
  }
  float ease(float target, double dt) {
    if (ramp_ >= 1.0) return target;
    // A long interval before a cut belongs to the old shot.
    ramp_ = std::min(1.0, ramp_ + (ramp_ == 0 ? std::min(dt, 1.0 / 30) : dt) / 0.16);
    return start_ + (target - start_) * float(ramp_);
  }
};

} // namespace depth_continuity
