// The VM supplies a picture, never camera coordinates. Use the pose measured
// at the Linux display and let the existing weave displace each depth sample.
#pragma once
#include "attract.h"
#include <algorithm>
#include <cmath>

namespace guestwin {
struct Parallax {
  attract::UpDown vertical;
  double rest = 0, horizontal = 0, last = -1;
  bool ready = false;

  void step(double now, bool tracked, double x, double y, double z, double gain, double limit) {
    if (!std::isfinite(now) || !std::isfinite(gain) || gain == 0 || !(limit > 0)) {
      *this = {};
      return;
    }
    const double dt = last < 0 ? 0 : std::clamp(now - last, 0.0, 0.25);
    last = now;
    const bool valid = tracked && std::isfinite(x) && std::isfinite(y) && std::isfinite(z) && z > 0;
    double target = 0;
    if (valid) {
      if (!ready) rest = x;
      ready = true;
      rest += (x - rest) * (1 - std::exp(-dt / 45.0));
      // One view per half interocular distance at 100%. No dead zone.
      target = limit * std::tanh((x - rest) * gain / (3.25 * limit));
    }
    horizontal += (target - horizontal) * (1 - std::exp(-dt / 0.12));
    vertical.step(valid, y, z, attract::kDesktopVerticalGain * std::abs(gain),
                  attract::kDesktopVerticalLimit * limit, dt);
    if (!valid && std::abs(horizontal) < 0.002 && std::abs(vertical.now) < 0.002) *this = {};
  }
};
} // namespace guestwin
