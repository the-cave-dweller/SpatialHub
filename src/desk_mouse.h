/* desk_mouse.h — (2.0) the controller as the desktop's mouse: how far the pointer goes and how much the list scrolls each turn, from the
   right stick and the triggers. Pure, so tools/prueba_desk_mouse.cpp tests it; the service drives virtual_input.h with it.

   The buttons (in the service): the right stick the pointer, A the left button (held, it drags), B the right one, the triggers scroll (the
   harder, the faster), the d-pad (and the left stick) the arrow keys, Menu (≡) Enter, View Escape, Y the on-screen keyboard (teclado.h)
   and X the column of these buttons again. Only on the desktop: with a game, or a
   window at full screen, the controller is theirs and nothing of this happens */
#pragma once

#include <cmath>

namespace deskmouse {

constexpr float kDead = 0.12f;      /* a stick at rest wanders past 0.1 (Heronite measures 0.18 for worn ones) */
constexpr double kSpeed = 1400.0;   /* the pointer's points per second at full tilt (libinput's acceleration goes on top) */
constexpr double kSlow = 40.0;      /* and just past the dead zone: aiming at a small button */
constexpr double kScroll = 14.0;    /* notches per second with a trigger pulled all the way */
constexpr float kPull = 0.06f;      /* a trigger at rest */

/* how fast for a lean from 0 to 1: slow and precise near the middle, quick at the edge */
inline double speedFor(float lean) {
  if (lean <= kDead) return 0.0;
  const double t = std::fmin(1.0, (lean - kDead) / (1.0 - kDead));
  return kSlow + (kSpeed - kSlow) * std::pow(t, 2.2);
}

class Driver {
public:
  /* the right stick (x to the right, y down, -1..1) and the triggers (0..1) during `dt` seconds: the whole points to move and the 120ths of
     a notch to scroll (positive = up); what is left over is kept for the next turn, so that slow means slow and not still */
  void step(float rx, float ry, float lt, float rt, double dt, int *dx, int *dy, int *wheel) {
    *dx = *dy = *wheel = 0;
    if (dt <= 0.0) return;
    const float lean = std::sqrt(rx * rx + ry * ry);
    const double v = speedFor(lean);
    if (v > 0.0) {
      fx_ += rx / lean * v * dt, fy_ += ry / lean * v * dt;
      *dx = (int)std::trunc(fx_), *dy = (int)std::trunc(fy_);
      fx_ -= *dx, fy_ -= *dy;
    } else {
      fx_ = fy_ = 0.0;
    }
    const float up = lt > kPull ? (lt - kPull) / (1.0f - kPull) : 0.0f, down = rt > kPull ? (rt - kPull) / (1.0f - kPull) : 0.0f;
    const double pull = (double)up * up - (double)down * down;   /* squared: a light pull scrolls slowly */
    if (pull != 0.0) {
      fw_ += pull * kScroll * 120.0 * dt;
      *wheel = (int)std::trunc(fw_);
      fw_ -= *wheel;
    } else {
      fw_ = 0.0;
    }
  }

private:
  double fx_ = 0.0, fy_ = 0.0, fw_ = 0.0;
};

}  // namespace deskmouse
