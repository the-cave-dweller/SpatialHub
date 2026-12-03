/* Controller pointer and scroll motion for the desktop and video playback.
   The service maps buttons and sends the resulting motion through VirtualInput. */
#pragma once

#include <cmath>

namespace deskmouse {

// KWin's seat notifications include our own virtual mouse and keyboard.
class PointerOwner {
public:
  static constexpr int quietMs = 250;
  bool controller() const { return controller_; }

  void afterController(bool enabled, bool used, bool emitted, double now) {
    if (!enabled) {
      *this = {};
    } else if (used || emitted) {
      controller_ = controller_ || used;
      lastAction_ = now;
      sawOwnWake_ = false;
      quietArmed_ = false;
      firstResume_ = -1.0;
    }
  }

  bool handOff(double now, bool resumed, bool quietResumed, bool quietIdle) {
    if (!controller_) return false;
    const double sinceAction = now - lastAction_;
    if (sinceAction < quietMs / 1000.0) {
      sawOwnWake_ = sawOwnWake_ || resumed || quietResumed;
      return false;
    }
    // Within the observed 400 ms of theme churn, a first wake can still belong
    // to uinput. An earlier wake followed by compositor-confirmed quiet
    // distinguishes the next interaction even inside that window.
    const bool pastEchoWindow = sinceAction > 0.400;
    const bool wokeFromQuiet = quietArmed_ && quietResumed && (sawOwnWake_ || pastEchoWindow);
    quietArmed_ = quietIdle;
    // Continuous mouse motion can start before the quiet watch ever idles.
    // Require separate fast wakes spread over time to exclude a single queued echo.
    bool sustained = false;
    if (resumed) {
      if (firstResume_ < 0.0 || now - firstResume_ > quietMs / 1000.0) firstResume_ = now;
      sustained = pastEchoWindow && now - firstResume_ >= 0.060;
    }
    if (!wokeFromQuiet && !sustained) return false;
    *this = {};
    return true;
  }

private:
  bool controller_ = false, quietArmed_ = false, sawOwnWake_ = false;
  double lastAction_ = 0.0, firstResume_ = -1.0;
};

constexpr float kDead = 0.12f;      /* a stick at rest wanders past 0.1 (Heronite measures 0.18 for worn ones) */
constexpr double kSpeed = 1400.0;   /* the pointer's points per second at full tilt (libinput's acceleration goes on top) */
constexpr double kSlow = 40.0;      /* and just past the dead zone: aiming at a small button */
constexpr double kScroll = 14.0;    /* notches per second with a trigger pulled all the way */
constexpr float kPull = 0.06f;      /* a trigger at rest */
constexpr double kStickScroll = 16.0;   /* notches per second with the right stick at full tilt */

class MediaTriggers {
public:
  // Wait for release after a menu or playback source gives the controller back.
  void reset() { ready_ = false; direction_ = 0; }

  int step(float lt, float rt, double now, bool repeat) {
    constexpr float release = 0.30f, press = 0.65f;
    if (lt < release && rt < release) {
      ready_ = true;
      direction_ = 0;
      return 0;
    }
    if (!ready_) return 0;
    if (lt >= press && rt >= press) {
      reset();
      return 0;
    }
    if (direction_) {
      if ((direction_ < 0 ? lt : rt) < release) reset();
      else if (repeat && now >= next_) {
        next_ = now + 0.25;
        return direction_;
      }
      return 0;
    }
    if (lt < press && rt < press) return 0;
    direction_ = rt >= press ? 1 : -1;
    next_ = now + 0.40;
    return direction_;
  }

private:
  bool ready_ = false;
  int direction_ = 0;
  double next_ = 0.0;
};

/* how fast for a lean from 0 to 1: slow and precise near the middle, quick at the edge */
inline double speedFor(float lean) {
  if (lean <= kDead) return 0.0;
  const double t = std::fmin(1.0, (lean - kDead) / (1.0 - kDead));
  return kSlow + (kSpeed - kSlow) * std::pow(t, 2.2);
}

class Driver {
public:
  /* the pointer's stick (px, py: x to the right, y down, -1..1), the scrolling stick (sx, sy) and the triggers (0..1) during `dt` seconds: the
     whole points to move and the 120ths of a notch to scroll (`wheel` positive = up, `hwheel` positive = right); what is left over is kept
     for the next turn, so that slow means slow and not still */
  void step(float px, float py, float sx, float sy, float lt, float rt, double dt, int *dx, int *dy, int *wheel, int *hwheel) {
    *dx = *dy = *wheel = *hwheel = 0;
    if (dt <= 0.0) return;
    const float lean = std::sqrt(px * px + py * py);
    const double v = speedFor(lean);
    if (v > 0.0) {
      fx_ += px / lean * v * dt, fy_ += py / lean * v * dt;
      *dx = (int)std::trunc(fx_), *dy = (int)std::trunc(fy_);
      fx_ -= *dx, fy_ -= *dy;
    } else {
      fx_ = fy_ = 0.0;
    }
    const float up = lt > kPull ? (lt - kPull) / (1.0f - kPull) : 0.0f, down = rt > kPull ? (rt - kPull) / (1.0f - kPull) : 0.0f;
    /* squared: a light pull (or a light lean) scrolls slowly; the stick up is up */
    const double pull = ((double)up * up - (double)down * down) * kScroll - lean2(sy) * kStickScroll;
    if (pull != 0.0) {
      fw_ += pull * 120.0 * dt;
      *wheel = (int)std::trunc(fw_);
      fw_ -= *wheel;
    } else {
      fw_ = 0.0;
    }
    const double side = lean2(sx) * kStickScroll;
    if (side != 0.0) {
      fh_ += side * 120.0 * dt;
      *hwheel = (int)std::trunc(fh_);
      fh_ -= *hwheel;
    } else {
      fh_ = 0.0;
    }
  }

private:
  /* a scrolling stick's axis past the dead zone, squared and with its sign */
  static double lean2(float a) {
    const float m = std::fabs(a);
    if (m <= kDead) return 0.0;
    const double t = std::fmin(1.0, (m - kDead) / (1.0 - kDead));
    return (a < 0.0f ? -1.0 : 1.0) * t * t;
  }
  double fx_ = 0.0, fy_ = 0.0, fw_ = 0.0, fh_ = 0.0;
};

}  // namespace deskmouse
