/* headlook.h — (2.7.9) where on the panel the head points, for the foveated neural rendering (the neural plugin's
   src/fovea.h reads it through headshare.h).

   Rodolfo: «sí, hazlo, y en usuarios con ultrawide que se use su cámara». The plugin runs the network at its full size
   around this point and lighter towards the sides. It is the HEAD's direction, not the eyes': the zones around it are
   generous, and the point moves only on a clear turn (the plugin's hysteresis).

   The angles come from the tracker (track.cpp: the stereo camera's face model in the panel's frame, or a webcam's on a
   pinhole camera), with yaw growing to the right and pitch growing DOWNWARDS (forwardY there is origin minus normal, y
   up). A face model's angles carry a bias of their own (the face's proportions, how the head rests), so they count from
   a NEUTRAL: the median of the first 7 samples (3.0.56; 31 before), taken as the head looking at the panel's middle from where it was. Without angles the
   point is the head's place, straight ahead.

   (3.0.22) Rodolfo: «se debe arreglar lo arreglable, especialmente seguir la cabeza». Measured on a webcam (HP 320 FHD, 30
   fps, some 14 poses a second), the point jittered 1.5 cm at rest and jumped between samples. Now:
   - a new pose is told from a repeated one (the viewer asks every frame at 165 Hz, the camera answers 14 to 60 times a
     second), so the filters run once per pose;
   - the point goes through a One Euro filter: still at rest, quick on a real turn;
   - the neutral keeps following the head very slowly (half a minute) while the point is on the panel: a neutral taken while
     the user looked away at the start no longer stays wrong for the whole session;
   - the face model's angles are taken as the head's own direction, less their bias: leaning to one side while looking at
     the same place no longer moves the point (before, it swung the other way: 16 cm for a 15 cm lean);
   - the point is held within the panel and a little margin: a glance at another screen puts the area at the edge that way,
     not somewhere the plugin cannot reach. */
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <ctime>

namespace headlook {

/* the One Euro filter (Casiez, Roussel and Vogel, 2012): a low pass whose cut-off grows with the speed */
class OneEuro {
 public:
  OneEuro(double minCutoff, double beta, double derivativeCutoff = 1.0) : min_(minCutoff), beta_(beta), dcut_(derivativeCutoff) {}
  double operator()(double value, double t) {
    if (!ready_) {
      ready_ = true, x_ = value, dx_ = 0.0, t_ = t;
      return x_;
    }
    const double dt = std::max(1e-3, t - t_);
    t_ = t;
    const double d = (value - x_) / dt;
    dx_ += (d - dx_) * alpha(dcut_, dt);
    x_ += (value - x_) * alpha(min_ + beta_ * std::fabs(dx_), dt);
    return x_;
  }
  void reset() { ready_ = false; }
  double value() const { return x_; }

 private:
  static double alpha(double cutoff, double dt) { return 1.0 / (1.0 + 1.0 / (2.0 * M_PI * cutoff * dt)); }
  double min_, beta_, dcut_;
  bool ready_ = false;
  double x_ = 0.0, dx_ = 0.0, t_ = 0.0;
};

inline double monotonicSeconds() {
  timespec t{};
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec;
}

class Look {
 public:
  /* `head`: centimetres from the panel's middle (x right, y up, z the distance). `panel`: its width and height in
     centimetres, null or zero when not known (then nothing is held to it). `now`: seconds on CLOCK_MONOTONIC (< 0: read
     it here). Returns 2 when the point came from the head's direction, 1 when it is the head's place */
  int point(const double head[3], bool anglesValid, double yawDegrees, double pitchDegrees, double out[2],
            const double panel[2] = nullptr, double now = -1.0) {
    if (now < 0.0) now = monotonicSeconds();
    if (forgotAt_ == -2.0) forgotAt_ = now;
    out[0] = head[0], out[1] = head[1];
    if (!(head[2] > 20.0)) return 1;
    /* the same pose again (the caller asks more often than the camera measures): the last answer */
    const bool same = anglesValid == lastValid_ && yawDegrees == lastYaw_ && pitchDegrees == lastPitch_ && head[0] == lastHead_[0] &&
                      head[1] == lastHead_[1] && head[2] == lastHead_[2];
    if (same && answered_) {
      out[0] = lastOut_[0], out[1] = lastOut_[1];
      return lastKind_;
    }
    lastValid_ = anglesValid, lastYaw_ = yawDegrees, lastPitch_ = pitchDegrees;
    lastHead_[0] = head[0], lastHead_[1] = head[1], lastHead_[2] = head[2];
    const int kind = measure(head, anglesValid, yawDegrees, pitchDegrees, out, panel, now);
    answered_ = true, lastKind_ = kind, lastOut_[0] = out[0], lastOut_[1] = out[1];
    return kind;
  }
  void forget() {
    count_ = 0, neutralDone_ = false, direction_ = false, answered_ = false, neutralAt_ = -1.0, forgotAt_ = -2.0, lastAngles_ = -1.0;   /* -2: stamped by the next point() */
    fx_.reset(), fy_.reset(), hn_ = 0;
  }
  /* (3.0.56) the neutral is complete: the point counts from it (before, it is the head's place) */
  bool ready() const { return neutralDone_; }
  /* (3.0.56) seconds since the face model last gave angles (since the neutral was forgotten, if none came since); the panel says
     «no veo bien tu cara» when it is long. `now` on the clock point() was given */
  double withoutAngles(double now) const { return lastAngles_ >= 0.0 ? now - lastAngles_ : forgotAt_ >= 0.0 ? now - forgotAt_ : 0.0; }
  /* (3.0.56) whether the neutral follows the head slowly (below); off while the panel calibrates, so holding a look at an edge does
     not pull the neutral that way */
  void drift(bool on) { drift_ = on; }
  /* the face model's bias now (degrees), for the tests and the log */
  double neutralYaw() const { return yaw0_; }
  double neutralPitch() const { return pitch0_; }

  static constexpr int kNeutral = 7, kNeutralFew = 3;
  /* (3.1.2) and they span at least this long: the stereo camera gives some 60 poses a second, and seven of them were 0.12 s, the
     head still settling. MEASURED on Rodolfo's probe of 7 Dec: the neutral read +29° of yaw while looking at the middle gave
     +18.8°, and the point sat 11 cm left of the middle; the tracker's first second had read 23–27° and then settled. Seven
     poses at a webcam's 15 a second span 0.4 s, as before; with many poses (kNeutralMany or more in the window) the stretch is
     kNeutralSpanMany, so that their medians tell a head still turning from the noise of a single pose (some 2.5°) */
  static constexpr double kNeutralSpan = 0.35, kNeutralSpanMany = 0.6;
  static constexpr int kNeutralMany = 20;
  static constexpr int kNeutralMost = 64;   /* poses kept for it (a second at 60 a second) */
  static constexpr double kNeutralWait = 1.0, kNeutralGiveUp = 4.0;   /* seconds */
  static constexpr double kNeutralSpread = 2.0;   /* degrees */
  static constexpr double kNeutralSeconds = 30.0;   /* how slowly the neutral follows the head */
  /* (3.1.2) and only from poses this close to it (degrees). Rodolfo's probe of 7 Dec at 18:31 began with the neutral at +48.9°
     of yaw and the point 32 cm left of the middle while he looked at it: for the ten minutes before, the tracker had read
     40–60° most of the time (he was looking at another screen to his right), and each glance that put the point back on the
     panel pulled the neutral that way a little, until the other screen was «the middle»; then looking at the real middle put
     the point off the panel, where the neutral no longer moves, and it stayed there. Following the head only near the neutral
     still corrects a slow bias of a few degrees, and a look elsewhere does not carry it off step by step */
  static constexpr double kDriftWithin = 12.0;

 private:
  int measure(const double head[3], bool anglesValid, double yawDegrees, double pitchDegrees, double out[2], const double panel[2], double now) {
    /* a frame without angles (a held pose, a face model that did not fit) keeps the last direction, so the point does not
       jump between the head's place and where it points */
    if (!anglesValid) {
      if (!direction_) return 1;
      out[0] = head[0] + offset_[0], out[1] = head[1] + offset_[1];
      hold(out, panel);
      return 2;
    }
    constexpr double toRad = M_PI / 180.0, toDeg = 180.0 / M_PI;
    /* the angles the head would have looking at the middle from where it is now: what the face model says beyond them is
       its bias (the face's proportions, how the head rests) */
    const double middleYaw = std::atan2(-head[0], head[2]) * toDeg, middleDown = std::atan2(head[1], head[2]) * toDeg;
    lastAngles_ = now;
    if (!neutralDone_) {
      if (count_ == 0) firstAt_ = startAt_ = now;
      /* a full window that was not steady, or poses older than the span the window needs: the oldest go */
      while (count_ == kNeutralMost || (count_ > kNeutral && now - at_[1] >= kNeutralSpanMany)) {
        std::rotate(yaw_.begin(), yaw_.begin() + 1, yaw_.end()), std::rotate(pitch_.begin(), pitch_.begin() + 1, pitch_.end());
        std::rotate(at_.begin(), at_.begin() + 1, at_.end());
        count_--;
      }
      yaw_[(size_t)count_] = yawDegrees - middleYaw, pitch_[(size_t)count_] = pitchDegrees - middleDown, at_[(size_t)count_] = now, count_++;
      firstAt_ = at_[0];
      /* (3.0.56) seven poses (half a second at a webcam's 14 a second), or three once a second went by when angles come
         seldom: before, 31 poses, and meanwhile the point was the head's place, off the middle for whoever sits to one side.
         And only while the head is STEADY (the first third of the poses and the last third agree within kNeutralSpread, by
         their medians, which a single pose's noise does not move much): the head still turning to the middle, or the first
         poses of a camera that just opened, do not become the neutral. After kNeutralGiveUp seconds, whatever there is */
      const double yawMid = median(yaw_, count_), pitchMid = median(pitch_, count_);
      const int third = std::max(1, count_ / 3);
      std::array<double, kNeutralMost> lateYaw{}, latePitch{};
      for (int k = 0; k < third; k++) lateYaw[(size_t)k] = yaw_[(size_t)(count_ - third + k)], latePitch[(size_t)k] = pitch_[(size_t)(count_ - third + k)];
      /* (3.1.2) with many poses their medians are steadier, and two thirds of the spread are allowed */
      const double spread = count_ >= kNeutralMany ? kNeutralSpread * 0.67 : kNeutralSpread;
      const bool steady = std::fabs(median(yaw_, third) - median(lateYaw, third)) <= spread &&
                          std::fabs(median(pitch_, third) - median(latePitch, third)) <= spread;
      const double span = count_ >= kNeutralMany ? kNeutralSpanMany : kNeutralSpan;
      const bool enough = (count_ >= kNeutral && now - firstAt_ >= span - 1e-6) || (count_ >= kNeutralFew && now - firstAt_ >= kNeutralWait);
      if ((enough && steady) || (count_ >= kNeutralFew && now - startAt_ >= kNeutralGiveUp)) {
        yaw0_ = yawMid, pitch0_ = pitchMid;
        neutralAt_ = now;
        neutralDone_ = true;
      } else {
        return 1;
      }
    }
    /* (3.0.22) the face model's angles are the head's own direction (the camera's frame, or the panel's): less the bias,
       that is where it points from where it is. Before, the direction counted from the middle as seen from where the head
       is NOW, so leaning 15 cm to the right while looking at the same place moved the point 16 cm to the left */
    const double yaw = (yawDegrees - yaw0_) * toRad;
    const double up = -(pitchDegrees - pitch0_) * toRad;
    const double limit = 70.0 * toRad;
    double raw[2] = {head[0] + head[2] * std::tan(std::clamp(yaw, -limit, limit)), head[1] + head[2] * std::tan(std::clamp(up, -limit, limit))};
    const bool onPanel = !panel || !(panel[0] > 0.0 && panel[1] > 0.0) ||
                         (std::fabs(raw[0]) <= 0.5 * panel[0] && std::fabs(raw[1]) <= 0.5 * panel[1]);
    hold(raw, panel);
    /* (3.0.56) a running median first, of 3 poses across and 5 up and down: the webcam's pitch jumped 4–5° from one pose to the
       next (Rodolfo's probe, 14:06: 10° to 20° in 0.3 s looking at the middle), and a single wild pose no longer drags the point.
       The height also goes through a slower filter */
    hx_[(size_t)(hn_ % 5)] = raw[0], hy_[(size_t)(hn_ % 5)] = raw[1], hn_++;
    const int have = (int)std::min<long>(hn_, 5);
    auto medianOf = [&](const std::array<double, 5> &h, int n) {
      std::array<double, 5> v{};
      for (int k = 0; k < n; k++) v[(size_t)k] = h[(size_t)((hn_ - 1 - k + 5) % 5)];
      std::nth_element(v.begin(), v.begin() + n / 2, v.begin() + n);
      return v[(size_t)n / 2];
    };
    raw[0] = medianOf(hx_, std::min(have, 3)), raw[1] = medianOf(hy_, have);
    out[0] = fx_(raw[0], now), out[1] = fy_(raw[1], now);
    /* the bias drifts towards what it would be if the head looked at the middle now, so that on the whole the point sits
       where the head usually points: the panel's middle. Only while it is on the panel (a long look at another screen does
       not move it) */
    const bool nearNeutral = std::fabs(yawDegrees - middleYaw - yaw0_) <= kDriftWithin && std::fabs(pitchDegrees - middleDown - pitch0_) <= kDriftWithin;
    if (drift_ && onPanel && nearNeutral && neutralAt_ >= 0.0) {
      const double k = 1.0 - std::exp(-std::min(0.5, std::max(0.0, now - neutralAt_)) / kNeutralSeconds);
      yaw0_ += (yawDegrees - middleYaw - yaw0_) * k, pitch0_ += (pitchDegrees - middleDown - pitch0_) * k;
    }
    neutralAt_ = now;
    direction_ = true, offset_[0] = out[0] - head[0], offset_[1] = out[1] - head[1];
    return 2;
  }
  static double median(const std::array<double, kNeutralMost> &v, int n) {
    std::array<double, kNeutralMost> a = v;
    std::nth_element(a.begin(), a.begin() + n / 2, a.begin() + n);
    return a[(size_t)n / 2];
  }
  /* within the panel and a tenth of it beyond each edge */
  static void hold(double p[2], const double panel[2]) {
    if (!panel || !(panel[0] > 0.0 && panel[1] > 0.0)) return;
    p[0] = std::clamp(p[0], -0.6 * panel[0], 0.6 * panel[0]);
    p[1] = std::clamp(p[1], -0.6 * panel[1], 0.6 * panel[1]);
  }

  std::array<double, kNeutralMost> yaw_{}, pitch_{}, at_{};
  int count_ = 0;
  double startAt_ = 0.0;
  double yaw0_ = 0.0, pitch0_ = 0.0, neutralAt_ = -1.0, firstAt_ = 0.0, forgotAt_ = -1.0, lastAngles_ = -1.0;
  bool direction_ = false, drift_ = true, neutralDone_ = false;
  double offset_[2] = {0.0, 0.0};
  /* measured on a webcam's recorded poses: 0.5 Hz at rest takes the jitter down, and the speed term lets a turn through in
     about a tenth of a second */
  OneEuro fx_{0.5, 0.05}, fy_{0.35, 0.03};
  std::array<double, 5> hx_{}, hy_{};
  long hn_ = 0;
  bool answered_ = false, lastValid_ = false;
  double lastYaw_ = 0.0, lastPitch_ = 0.0, lastHead_[3] = {0.0, 0.0, 0.0}, lastOut_[2] = {0.0, 0.0};
  int lastKind_ = 1;
};

}  // namespace headlook
