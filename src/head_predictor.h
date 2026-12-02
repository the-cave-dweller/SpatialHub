/* head_predictor.h — where the head will be when the frame reaches the panel, for ONE coordinate.
   Before, the velocity was taken on every drawn frame (165 Hz) from a pose that changes 60 times a second: zero on two
   frames out of three and 2.75 times too much on the other, so the weave shook while the head moved. In simulation
   (from the Windows session, 30 Nov), swaying at 20 cm/s: p95 jump between frames 0.110 cycles, with 0.019 for no
   anticipation at all, against a margin of 0.04.
   Here: one sample per camera frame. In motion, a straight line through the last raw samples, carried to the moment asked
   for; at rest, the filtered pose (One-Euro) as it comes; in between, by the speed. It touches nothing of the system. */
#pragma once

#include <algorithm>
#include <cmath>

class HeadPredictor {
public:
  enum class Origin { Regression, Measured };

  static constexpr int kMaxSamples = 6;     /* samples in the line: 0.1 s at 60 fps */
  static constexpr double kMaxGap = 0.15;   /* s without samples: the older ones are no use any more */
  static constexpr double kMaxLead = 3.0;   /* cm it may be carried forward, at most */
  static constexpr double kStill = 1.0, kMoving = 3.0;   /* cm/s: filtered below, line above */
  static constexpr double kMaxMedianDeviation = 2.0;  /* cm: keep fast motion, reject isolated tracking jumps */

  void reset() { n_ = 0; }

  /* a camera frame: `t` in seconds (the same clock as `at`), `raw` before any filter */
  void addSample(double t, double raw) {
    if (!std::isfinite(t) || !std::isfinite(raw)) return;
    if (n_ > 0 && (t <= t_[n_ - 1] || t - t_[n_ - 1] > kMaxGap)) n_ = 0;
    if (n_ == kMaxSamples) {
      for (int i = 1; i < kMaxSamples; i++) t_[i - 1] = t_[i], x_[i - 1] = x_[i];
      n_--;
    }
    t_[n_] = t, x_[n_] = raw;
    n_++;
  }

  // The tracker can accept the frame because its median is valid even when the raw position is a spike.
  void addSample(double t, double raw, double median) {
    if (std::fabs(raw - median) <= kMaxMedianDeviation) addSample(t, raw);
  }

  /* the coordinate `lead` seconds after `now`; `filtered` is the pose as the tracking gives it */
  double at(double now, double filtered, double lead, Origin origin = Origin::Regression) const {
    if (n_ < 3 || lead <= 0.0 || now - t_[n_ - 1] > kMaxGap) return filtered;
    double meanT = 0.0, meanX = 0.0;
    for (int i = 0; i < n_; i++) meanT += t_[i], meanX += x_[i];
    meanT /= n_, meanX /= n_;
    double a = 0.0, b = 0.0;
    for (int i = 0; i < n_; i++) a += (t_[i] - meanT) * (x_[i] - meanX), b += (t_[i] - meanT) * (t_[i] - meanT);
    if (b <= 0.0) return filtered;
    const double speed = a / b;   /* cm/s */
    double w = (std::fabs(speed) - kStill) / (kMoving - kStill);
    w = std::max(0.0, std::min(1.0, w));
    w = w * w * (3.0 - 2.0 * w);
    // A short lead on the desktop must converge to the measured pose as the lead approaches zero.
    const double here = origin == Origin::Measured ? filtered : meanX + speed * (now - meanT);
    const double line = here + std::clamp(speed * lead, -kMaxLead, kMaxLead);
    return filtered + w * (line - filtered);
  }

private:
  double t_[kMaxSamples] = {0}, x_[kMaxSamples] = {0};
  int n_ = 0;
};

inline double headRecoveryBlend(double elapsed) {
  constexpr double duration = 0.10;  // seconds to ease between a held pose and its replacement
  const double t = std::clamp(elapsed / duration, 0.0, 1.0);
  return t * t * (3.0 - 2.0 * t);
}
