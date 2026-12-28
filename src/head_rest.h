/* head_rest.h — (4.0) how the head rests, kept up to date without anyone asking.

   Where the head points is counted from how it rests in front of the screen: a face model's angles carry the face's own
   proportions and the way each person sits. That rest was taken once, from the first poses, and stayed until someone asked
   for a new one («Recentrar cara», «Centrar la postura»). Sitting lower, leaning back or moving the chair left it wrong: the
   tilt of the 3D desktop stayed to one side and the point of «Detalle donde miras» off the place looked at.

   Now the rest follows the head by itself:
   - poses near the rest join a window of the last kWindow * kEvery seconds, and the rest is that window's median, eased. A
     look aside shorter than half the window does not move it at all; a new way of sitting becomes the rest in some eight
     seconds. An average would move a little with every glance; the median does not;
   - poses far from the rest (kNearYaw, kNearPitch) do not join it, so turning to another screen leaves the rest where it was
     and coming back finds it right;
   - a head held far from every known rest for kAdopt seconds, within kSteady degrees, gets a rest of its own there (a
     seat moved to one side, a second screen). The earlier rests are kept, up to kHomes, and coming back to one takes it
     up at once. While the rest in use is still new (fewer than half a window of poses near it: a session that started
     during a glance elsewhere), kAdoptEarly seconds are enough;
   - after kGap seconds without a pose (nobody in front of the camera) most of the window goes, so the way of sitting on
     coming back counts within a couple of seconds.
   Every change reaches the answer eased over kEase seconds, never as a jump.

   Angles in degrees; `now` in seconds on any steady clock. */
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace headrest {

struct Pose {
  double yaw = 0.0, pitch = 0.0, roll = 0.0;
};

class Rest {
 public:
  static constexpr int kHomes = 3;
  static constexpr int kWindow = 80;
  static constexpr double kEvery = 0.2;
  static constexpr double kNearYaw = 18.0, kNearPitch = 14.0;
  static constexpr double kAdopt = 12.0, kAdoptEarly = 4.0, kSteady = 6.0;
  static constexpr double kEase = 1.0;
  static constexpr double kGap = 10.0;

  /* what happened in the last step(), for the log */
  enum class Event { None, Returned, Adopted };

  bool started() const { return active_ >= 0; }
  void forget() {
    const bool hold = hold_;
    *this = Rest();
    hold_ = hold;
  }
  /* the panel calibrates (or anything else needs the rest still): nothing moves meanwhile */
  void hold(bool on) { hold_ = on; }
  Pose rest() const { return out_; }
  Event event() const { return event_; }
  int known() const {
    int n = 0;
    for (const Home &h : homes_) n += h.count > 0;
    return n;
  }

  /* the first rest, as taken from the first poses */
  void start(Pose first, double now) {
    forget();
    active_ = 0, out_ = first, at_ = now;
    seed(homes_[0], first, now);
  }

  /* one new pose; returns the rest it counts from */
  Pose step(Pose measured, double now) {
    event_ = Event::None;
    if (active_ < 0) {
      start(measured, now);
      return out_;
    }
    const double gap = now - at_, dt = std::clamp(gap, 0.0, 0.5);
    at_ = now;
    if (hold_) return out_;
    if (gap > kGap) {
      for (Home &h : homes_) trim(h);
      awaySince_ = -1.0;
    }
    int at = near(homes_[(size_t)active_], measured) ? active_ : -1;
    for (int i = 0; at < 0 && i < kHomes; i++)
      if (i != active_ && homes_[(size_t)i].count > 0 && near(homes_[(size_t)i], measured)) at = i;
    if (at >= 0) {
      awaySince_ = -1.0;
      if (at != active_) active_ = at, event_ = Event::Returned;
      Home &h = homes_[(size_t)at];
      h.usedAt = now;
      if (now - h.sampledAt >= kEvery) push(h, measured), h.sampledAt = now, h.pushed = std::min(h.pushed + 1, kWindow);
    } else if (awaySince_ < 0.0 || std::fabs(measured.yaw - away_.yaw) > kSteady || std::fabs(measured.pitch - away_.pitch) > kSteady) {
      /* away from every rest, and not where the head has been held since it left: the count starts here */
      awaySince_ = awayAt_ = now, away_ = measured, awayN_ = 1;
    } else {
      if (now - awayAt_ >= kEvery) {
        awayAt_ = now, awayN_++;
        const double k = 1.0 / (double)awayN_;
        away_.yaw += (measured.yaw - away_.yaw) * k, away_.pitch += (measured.pitch - away_.pitch) * k;
        away_.roll += (measured.roll - away_.roll) * k;
      }
      if (now - awaySince_ >= (homes_[(size_t)active_].pushed < kWindow / 2 ? kAdoptEarly : kAdopt)) {
        /* held there long enough: it is a way of sitting too. The rest used longest ago makes room for it */
        int slot = -1;
        for (int i = 0; i < kHomes && (slot < 0 || homes_[(size_t)slot].count > 0); i++) {
          if (i == active_) continue;
          if (slot < 0 || homes_[(size_t)i].count == 0 || homes_[(size_t)i].usedAt < homes_[(size_t)slot].usedAt) slot = i;
        }
        seed(homes_[(size_t)slot], away_, now);
        active_ = slot, awaySince_ = -1.0, event_ = Event::Adopted;
      }
    }
    const Pose &to = homes_[(size_t)active_].target;
    const double k = 1.0 - std::exp(-dt / kEase);
    out_.yaw += (to.yaw - out_.yaw) * k, out_.pitch += (to.pitch - out_.pitch) * k, out_.roll += (to.roll - out_.roll) * k;
    return out_;
  }

 private:
  struct Home {
    std::array<Pose, kWindow> window{};
    int count = 0, pushed = 0;   /* poses in the window (the seed's too), and real ones taken so far */
    Pose target;
    double usedAt = 0.0, sampledAt = 0.0;
  };

  static bool near(const Home &h, const Pose &p) {
    return std::fabs(p.yaw - h.target.yaw) <= kNearYaw && std::fabs(p.pitch - h.target.pitch) <= kNearPitch;
  }
  /* a new rest counts as half a window of itself: the first poses after it do not carry it off */
  static void seed(Home &h, const Pose &p, double now) {
    h.count = kWindow / 2;
    for (int i = 0; i < h.count; i++) h.window[(size_t)i] = p;
    h.target = p, h.usedAt = h.sampledAt = now, h.pushed = 0;
  }
  static void push(Home &h, const Pose &p) {
    if (h.count == kWindow) std::rotate(h.window.begin(), h.window.begin() + 1, h.window.end()), h.count--;
    h.window[(size_t)h.count++] = p;
    h.target = {median(h, &Pose::yaw), median(h, &Pose::pitch), median(h, &Pose::roll)};
  }
  /* the newest eighth stays */
  static void trim(Home &h) {
    const int keep = kWindow / 8;
    if (h.count <= keep) return;
    std::rotate(h.window.begin(), h.window.begin() + (h.count - keep), h.window.begin() + h.count);
    h.count = keep;
  }
  static double median(const Home &h, double Pose::*axis) {
    std::array<double, kWindow> v{};
    for (int i = 0; i < h.count; i++) v[(size_t)i] = h.window[(size_t)i].*axis;
    std::nth_element(v.begin(), v.begin() + h.count / 2, v.begin() + h.count);
    return v[(size_t)(h.count / 2)];
  }

  std::array<Home, kHomes> homes_{};
  int active_ = -1, awayN_ = 0;
  Pose out_, away_;
  double at_ = 0.0, awaySince_ = -1.0, awayAt_ = 0.0;
  bool hold_ = false;
  Event event_ = Event::None;
};

}  // namespace headrest
