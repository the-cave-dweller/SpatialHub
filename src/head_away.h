/* head_away.h — (4.0) what the lens aims at while nobody is in front of the camera.

   The lattice and the parallax are aimed at the eyes the camera measures. When the face went out of sight the last pose
   stayed for as long as nobody came back: whoever sat down again elsewhere, or a second person, found the picture aimed at
   an empty seat until the tracker locked again.

   Now a pose that stopped coming is kept for kAfter seconds (a look down, a hand over the face, a short step aside: the head
   is most likely where it was), then the nominal pose of the screen comes back over kEase seconds, the one the picture
   starts with: the middle of the screen at the distance the lens is made for. When a face is seen again the measured pose
   returns within kBack seconds, eased, whatever the tracker did meanwhile. These are the times of the monitor's own
   Windows software, measured there: three seconds held, two and a half to the middle, one at most to come back.

   step() gives how much of the nominal pose to show: 0 the measured one, 1 the nominal one. */
#pragma once

#include <algorithm>

namespace headaway {

class Centring {
 public:
  static constexpr double kAfter = 3.0, kEase = 2.5, kBack = 1.0;

  /* `seen`: a pose of the head was measured for this frame (held ones included). `now`: seconds on a steady clock */
  double step(bool seen, double now) {
    if (at_ < 0.0) at_ = seenAt_ = now;
    const double dt = std::clamp(now - at_, 0.0, 0.25);
    at_ = now;
    if (seen) seenAt_ = now;
    if (!seen && now - seenAt_ >= kAfter) w_ = std::min(1.0, w_ + dt / kEase);
    else if (seen) w_ = std::max(0.0, w_ - dt / kBack);
    return weight();
  }
  /* eased at both ends: the picture neither starts nor stops moving at once */
  double weight() const { return w_ * w_ * (3.0 - 2.0 * w_); }
  bool away() const { return w_ > 0.0; }
  void reset() { *this = Centring(); }

 private:
  double at_ = -1.0, seenAt_ = 0.0, w_ = 0.0;
};

/* a value between the measured one and the nominal one */
inline double mix(double measured, double nominal, double weight) { return measured + (nominal - measured) * weight; }

}  // namespace headaway
