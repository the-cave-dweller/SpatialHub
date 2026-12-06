/* headlook.h — (2.7.9) where on the panel the head points, for the foveated neural rendering (the neural plugin's
   src/fovea.h reads it through headshare.h).

   Rodolfo: «sí, hazlo, y en usuarios con ultrawide que se use su cámara». The plugin runs the network at its full size
   around this point and lighter towards the sides. It is the HEAD's direction, not the eyes': the zones around it are
   generous, and the point moves only on a clear turn (the plugin's hysteresis).

   The angles come from the tracker (track.cpp: the stereo camera's face model in the panel's frame, or a webcam's on a
   pinhole camera), with yaw growing to the right and pitch growing DOWNWARDS (forwardY there is origin minus normal, y
   up). A face model's angles carry a bias of their own (the face's proportions, how the head rests), so they count from
   a NEUTRAL: the median of the first 31 samples, taken as the head looking at the panel's middle. Without angles the
   point is the head's place, straight ahead. */
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace headlook {

class Look {
 public:
  /* `head`: centimetres from the panel's middle (x right, y up, z the distance). Returns 2 when the point came from the
     head's direction, 1 when it is the head's place */
  int point(const double head[3], bool anglesValid, double yawDegrees, double pitchDegrees, double out[2]) {
    out[0] = head[0], out[1] = head[1];
    if (!(head[2] > 20.0)) return 1;
    /* a frame without angles (a held pose, a face model that did not fit) keeps the last direction, so the point does not
       jump between the head's place and where it points */
    if (!anglesValid) {
      if (!direction_) return 1;
      out[0] = head[0] + offset_[0], out[1] = head[1] + offset_[1];
      return 2;
    }
    if (count_ < kNeutral) {
      yaw_[count_] = yawDegrees, pitch_[count_] = pitchDegrees, count_++;
      if (count_ == kNeutral) {
        std::array<double, kNeutral> a = yaw_, b = pitch_;
        std::nth_element(a.begin(), a.begin() + kNeutral / 2, a.end());
        std::nth_element(b.begin(), b.begin() + kNeutral / 2, b.end());
        yaw0_ = a[kNeutral / 2], pitch0_ = b[kNeutral / 2];
      }
      return 1;
    }
    constexpr double toRad = M_PI / 180.0;
    /* the neutral looks at the middle: from the head, that direction, then turned by what the head turned since */
    const double yaw = std::atan2(-head[0], head[2]) + (yawDegrees - yaw0_) * toRad;
    const double up = std::atan2(-head[1], head[2]) - (pitchDegrees - pitch0_) * toRad;
    const double limit = 70.0 * toRad;
    out[0] = head[0] + head[2] * std::tan(std::clamp(yaw, -limit, limit));
    out[1] = head[1] + head[2] * std::tan(std::clamp(up, -limit, limit));
    direction_ = true, offset_[0] = out[0] - head[0], offset_[1] = out[1] - head[1];
    return 2;
  }
  void forget() { count_ = 0, direction_ = false; }

 private:
  static constexpr int kNeutral = 31;
  std::array<double, kNeutral> yaw_{}, pitch_{};
  int count_ = 0;
  double yaw0_ = 0.0, pitch0_ = 0.0;
  bool direction_ = false;
  double offset_[2] = {0.0, 0.0};
};

}  // namespace headlook
