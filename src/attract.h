/* attract.h — (v1.72) the panel at rest: after a while without anybody touching it the interface hides and the games' covers come to the
   front, turning slowly, until the mouse moves and everything goes back to its place. Rodolfo: «luego de un tiempo sin tocar la pantalla
   se esconde la interfaz y las caratulas de juego toman control al frente [...] se mantienen ahi hasta que el usuario mueve el mouse y ya
   vuelven a su lugar para uso normal, son como con fin de adornar»; and about the time: «como 15 seg estara bien?», and
   then «12 seg».

   Here, when, and where each cover is; it is drawn on the card by src/linux/attract_gl.cpp (the panel is painted on the CPU: MEASURED,
   some 50 ms per whole frame on 4K). Alone, without a window: tools/prueba_attract.cpp */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace attract {

/* a cover's own colour, for its edge and its light (here and in Juegos): its pixels, the more vivid the more they count, at a steady
   brightness and with some of the program's blue */
inline void coverGlow(const uint8_t *rgba, int w, int h, float out[3]) {
  double sum[3] = {0.0, 0.0, 0.0}, all = 1e-6;
  const int step = std::max(1, w / 100);
  for (int y = 0; y < h; y += step)
    for (int x = 0; x < w; x += step) {
      const uint8_t *q = rgba + ((size_t)y * (size_t)w + (size_t)x) * 4u;
      const double mx = std::max(q[0], std::max(q[1], q[2])) / 255.0, mn = std::min(q[0], std::min(q[1], q[2])) / 255.0, v = (mx - mn) * (mx - mn) + 0.004;
      for (int k = 0; k < 3; k++) sum[k] += v * q[k] / 255.0;
      all += v;
    }
  double mx = 1e-3;
  for (int k = 0; k < 3; k++) sum[k] /= all, mx = std::max(mx, sum[k]);
  const double blue[3] = {0.28, 0.46, 1.0};
  for (int k = 0; k < 3; k++) out[k] = (float)(0.68 * sum[k] / mx + 0.32 * blue[k]);
}

constexpr double kEnter = 1.10, kLeave = 0.40;   /* seconds it takes to come and to go */
constexpr int kWaitMin = 5, kWaitMax = 300, kWaitStep = 5;   /* (3.0.58) the idle wait's range, in seconds, and its step; 0 = never */
constexpr double kStill = 6.0;                   /* what the mouse has to move to wake it, in points: a nudge of the table is not */
constexpr int kLeast = 3, kMost = 24;            /* with fewer covers there is no ring; more are memory for nothing */

/* how long without touching it: `chosen` is the setting (seconds, 0 = never). (3.0.58) The covers only come while Juegos is the page in
   sight (Rodolfo: «que las portadas flotantes sólo se abran en la sección de juegos»): on any other page the wait is never */
inline double waitFor(double chosen, bool gamesPage) { return chosen <= 0.0 || !gamesPage ? 0.0 : chosen; }

/* the setting as it is kept: 0 (never) or between kWaitMin and kWaitMax */
inline int clampWait(int seconds) { return seconds <= 0 ? 0 : seconds < kWaitMin ? kWaitMin : seconds > kWaitMax ? kWaitMax : seconds; }

/* one step of the spinner: up goes to the next multiple of kWaitStep (never = 0 goes to kWaitMin, the maximum stays), down to the previous
   one, and under kWaitMin to never (0) */
inline int stepWait(int seconds, int dir) {
  const int now = clampWait(seconds);
  if (dir > 0) return now == 0 ? kWaitMin : std::min(kWaitMax, (now / kWaitStep + 1) * kWaitStep);
  if (dir < 0) {
    if (now == 0) return 0;
    const int below = (now - 1) / kWaitStep * kWaitStep;   /* 8 -> 5, 10 -> 5, 5 -> 0 */
    return below < kWaitMin ? 0 : below;
  }
  return now;
}

inline double smooth(double t) {
  t = std::max(0.0, std::min(1.0, t));
  return t * t * t * (t * (t * 6.0 - 15.0) + 10.0);
}

/* what it does: from the last touch and whether it may, when it comes and when it goes */
struct Rest {
  enum Phase { Off, Entering, On, Leaving } phase = Off;
  double since = 0.0;

  bool shown() const { return phase != Off; }
  /* how much of it there is, from 0 to 1 */
  double amount(double now) const {
    if (phase == Entering) return smooth((now - since) / kEnter);
    if (phase == Leaving) return (1.0 - smooth((now - since) / kLeave)) * from;
    return phase == On ? 1.0 : 0.0;
  }
  /* `lastTouch`: the last time anybody touched the panel · `wait`: see waitFor · `may`: there are covers, and nothing is half done.
     True when it has to be put up now */
  bool step(double now, double lastTouch, double wait, bool may) {
    if (phase == Entering && now - since >= kEnter) phase = On;
    if (phase == Leaving && now - since >= kLeave) phase = Off;
    if ((phase == Entering || phase == On) && (!may || wait <= 0.0)) wake(now);
    if (phase != Off || !may || wait <= 0.0 || now - lastTouch < wait) return false;
    phase = Entering, since = now;
    return true;
  }
  void wake(double now) {
    if (phase != Entering && phase != On) return;
    from = amount(now);   /* from where it was, also half way in */
    phase = Leaving, since = now;
  }

 private:
  double from = 1.0;
};

/* which cover is in the middle `t` seconds after it came, counted in covers: it stays still and then passes to the next */
constexpr double kStay = 3.4, kPass = 1.8;
inline double turn(double t) {
  if (t <= 0.0) return 0.0;
  const double lap = kStay + kPass, whole = std::floor(t / lap), in = t - whole * lap;
  return whole + smooth((in - kStay) / kPass);
}
/* how far cover `k` of `n` is from the middle, the short way round: negative on the left */
inline double away(int k, double turned, int n) {
  double d = (double)k - std::fmod(turned, (double)n);
  d -= (double)n * std::floor(d / (double)n + 0.5);
  return d;
}
/* (v1.89) how wide the screen is for the ring: 0 up to 16:9, 1 from 32:9 on. Rodolfo, of a wide screen: «considera tambien reestructurar las
   portadas [...] para que sean consistentes con ese modo, se verian muy grandes»: there the covers are smaller and more, and the ring opens
   towards the sides, which were left empty */
inline double wide(double W, double H) { return std::max(0.0, std::min(1.0, (W / std::max(1.0, H) - 16.0 / 9.0) / (16.0 / 9.0))); }
/* how many are seen on each side */
inline double reach(int n, double wideness = 0.0) { return std::min(4.6 + 3.0 * wideness, 0.5 * (double)n); }

/* where a cover is: its centre from the middle of the screen (x to the right, y downwards, z towards whoever looks), its height, how much
   it is turned (radians, about the vertical) and its light. In pixels of the screen */
struct Pose {
  double x = 0.0, y = 0.0, z = 0.0, h = 0.0, yaw = 0.0, light = 1.0, alpha = 1.0;
};
inline Pose onRing(double d, double W, double H, int n, double t) {
  Pose p;
  const double k = wide(W, H);
  p.h = (0.56 - 0.10 * k) * H;
  const double w = p.h * 2.0 / 3.0, step = 0.36 - 0.14 * k, R = (1.28 + 0.25 * k) * w / std::sin(step), th = d * step, near = std::max(0.0, 1.0 - std::fabs(d));
  p.x = R * std::sin(th);
  p.z = -(1.15 - 0.75 * std::min(1.0, 1.6 * k)) * R * (1.0 - std::cos(th)) + 0.10 * H * smooth(near);
  p.y = -0.045 * H + 0.006 * H * std::sin(0.9 * t + 1.7 * d);   /* they breathe */
  p.yaw = -0.80 * th;
  p.light = 1.0 - 0.17 * std::min(4.0, std::fabs(d));
  p.alpha = std::max(0.0, std::min(1.0, (reach(n, k) - std::fabs(d)) / 0.6));
  return p;
}
constexpr double kEye = 1.7;   /* eye distance in screen heights */

/* In the controller's bounded launcher, keep the front sleeve broad and the adjacent
   covers legible. Lay out their projected centres first, then move them back in depth. */
inline Pose inLauncher(double d, double W, double H, int n, double t) {
  Pose p;
  const double k = wide(W, H), distance = std::fabs(d);
  p.h = std::min(0.61 * H, 0.49 * W);
  p.z = H * (0.045 - 0.53 * (std::hypot(1.0, 1.4 * d) - 1.0));
  const double spacing = std::min((0.465 + 0.14 * k) * H, 0.355 * W);
  const double projection = 1.0 - p.z / (kEye * H);
  p.x = spacing * std::asinh(1.12 * d) / 1.12 * projection;
  p.y = -0.105 * H + 0.004 * H * std::sin(0.9 * t + 1.7 * d);
  p.yaw = -0.35 * std::tanh(d);
  p.light = 0.48 + 0.52 / (1.0 + 0.38 * d * d);
  p.alpha = smooth((reach(n, k) - distance) / 0.5);
  return p;
}
/* (v1.81) inside a game, instead of the ring, its cover alone and beside it what is being played (Rodolfo: «si andas en un juego, abres el hub
   y esperas, en vez de la lista 3d que te salga un currently playing con la portada actual»). The cover turned a little towards the text and
   swaying; the text, `tw` wide (0 = none); the two together in the middle. `hasCover` false: the text alone */
constexpr double kPlayingH = 0.56, kPlayingGap = 0.075, kPlayingText = 0.62;   /* of the screen's height: the cover, the gap and the widest text */
inline double playingTextRoom(double W, double H) { return std::max(0.2 * H, std::min(kPlayingText * H, W - 0.16 * H - kPlayingH * H * 2.0 / 3.0 - kPlayingGap * H)); }
struct Playing {
  Pose cover;
  double textX = 0.0, textY = 0.0;
};
inline Playing playing(double H, double tw, bool hasCover, double t) {
  Playing p;
  p.cover.h = kPlayingH * H;
  const double w = p.cover.h * 2.0 / 3.0, gap = tw > 0.0 ? kPlayingGap * H : 0.0, all = w + gap + tw;
  p.cover.x = -0.5 * all + 0.5 * w;
  p.cover.y = -0.045 * H + 0.006 * H * std::sin(0.9 * t);
  p.cover.z = 0.03 * H;
  p.cover.yaw = tw > 0.0 ? 0.20 + 0.07 * std::sin(0.45 * t) : 0.16 * std::sin(0.45 * t);
  p.textX = hasCover ? 0.5 * all - 0.5 * tw : 0.0;
  p.textY = -0.045 * H;
  return p;
}
/* from its place in the grid to the ring and back: those further from the middle leave a little later */
inline Pose between(const Pose &a, const Pose &b, double amount, double d) {
  const double late = 0.05 * std::min(4.0, std::fabs(d)), t = smooth((amount - late) / (1.0 - 0.2));
  Pose p;
  auto mix = [t](double u, double v) { return u + (v - u) * t; };
  p.x = mix(a.x, b.x), p.y = mix(a.y, b.y), p.z = mix(a.z, b.z), p.h = mix(a.h, b.h), p.yaw = mix(a.yaw, b.yaw);
  p.light = mix(a.light, b.light), p.alpha = mix(a.alpha, b.alpha);
  return p;
}

/* (Rodolfo: «las portadas animadas se inclinan con la cabeza de quien las ve en esa seccion») the head, from -1 to 1 each way: the cover
   turns up to 16 degrees sideways and (v1.84) 17 up and down, before 10, to face it, and shifts against it as it is nearer, as what comes out
   of a window does */
constexpr double kHeadYaw = 0.28, kHeadPitch = 0.30, kHeadShift = 0.050;
/* (v1.84) up and down a head moves little (MEASURED in Rodolfo's log: 5 cm in a minute, around 4.7 over the panel's middle), and it was counted
   over 20 cm and from the middle: 1.3 degrees each way. Now over 8.5 % of the distance, 6 cm, and from the height it rests at, which is the
   one it has when the covers come and follows it slowly. Rodolfo: «hacer mas marcada la inclinacion hacia arriba y abajo al subir y bajar la vista» */
constexpr double kHeadUp = 0.085, kHeadSettle = 20.0;
constexpr double kDesktopVerticalGain = 1.12, kDesktopVerticalLimit = 0.82;
inline void towardsHead(Pose &p, double &pitch, double hx, double hy, double H) {
  hx = std::max(-1.0, std::min(1.0, hx)), hy = std::max(-1.0, std::min(1.0, hy));
  /* (v1.84) those at the sides, seen from the side, less: tilted as much as the middle one they look as if they were falling over */
  const double side = std::cos(p.yaw);
  p.yaw -= kHeadYaw * hx, pitch = -kHeadPitch * hy * side * side;
  const double depth = 0.35 + std::max(-1.2, std::min(0.6, p.z / std::max(1.0, H)));
  p.x -= kHeadShift * H * hx * depth, p.y -= 0.6 * kHeadShift * H * hy * depth;
}
/* (v1.83) whoever looks is in front of the middle, kEye screen heights away, and a cover at the side that turns away enough shows them its back,
   with its picture the other way round (Rodolfo: «se me mostraron las caratulas por detras»): from six covers with the head to one side, and
   with nine or more always. It is turned only up to where it is still seen from the front, edge on at the most */
constexpr double kMostTurn = 1.33;   /* 76 degrees from facing them */
inline double facing(const Pose &p, double H) {   /* 1 = straight at them, 0 = edge on, under it its back */
  const double ex = -p.x, ez = kEye * H - p.z;
  return (-std::sin(p.yaw) * ex + std::cos(p.yaw) * ez) / std::max(1e-9, std::hypot(ex, ez));
}
inline void keepFront(Pose &p, double H) {
  const double eye = std::atan2(-p.x, kEye * H - p.z), off = std::max(-kMostTurn, std::min(kMostTurn, -p.yaw - eye));
  p.yaw = -(eye + off);
}
/* from the pose (centimetres from the panel's middle: x to the right, y upwards, z the distance) to that, following it little by little:
   whoever looks at a panel moves some 25 cm to each side. `seen` false (no face): back to the middle, slowly */
struct Head {
  double x = 0.0, y = 0.0;
  double restY = 0.0;
  bool settled = false;
  void follow(bool seen, double cmX, double cmY, double cmZ, double dt) {
    const double away = std::max(30.0, cmZ), reach = 0.42 * away;
    if (seen && !settled) restY = cmY, settled = true;
    if (seen) restY += (1.0 - std::exp(-std::max(0.0, dt) / kHeadSettle)) * (cmY - restY);
    const double tx = seen ? std::max(-1.0, std::min(1.0, cmX / reach)) : 0.0, ty = seen ? std::max(-1.0, std::min(1.0, -(cmY - restY) / (kHeadUp * away))) : 0.0;
    const double k = 1.0 - std::exp(-std::max(0.0, dt) / (seen ? 0.12 : 0.9));
    x += k * (tx - x), y += k * (ty - y);
  }
};

/* (2.4.1) Full 3D mode's slight up and down (vkview.cpp; Rodolfo: «slight up and down parallax for desktop», «ya tienes un ejemplo bueno en los tile
   de los juegos»), the way Head does it: from the height the head rests at, which follows it slowly (45 s, as the side one on the desktop), over
   kHeadUp of the distance, with a soft limit. `y` downwards in cm, `z` the distance; `gain` the mode's parallax (1 = 100 %), which makes it steeper
   but not larger; `most` the limit, in views. The rest height is taken from the FIRST FACE SEEN: in the first 2.4.1 it was taken on the first frame,
   before the camera had a face, at 0 cm, and the eyes are some 10 cm below the panel's top edge: when the face came the whole desktop jumped up
   by a view and a half and slid back for 45 s (Rodolfo: «un parpadeo extraño», «toda la pantalla») */
struct UpDown {
  double rest = 0.0, now = 0.0;   /* `now`: what goes to the weave, in views, after a 120 ms low pass */
  bool ready = false;
  double step(bool seen, double y, double z, double gain, double most, double dt, double settle = 45.0) {
    dt = std::max(0.0, dt);
    double target = 0.0;   /* without a face it goes back to the middle */
    if (seen) {
      if (!ready) rest = y, ready = true;
      rest += (1.0 - std::exp(-dt / settle)) * (y - rest);
      if (most > 0.0 && gain > 0.0) target = most * std::tanh(gain * (y - rest) / (kHeadUp * std::max(30.0, z)));
    }
    now += (1.0 - std::exp(-dt / 0.12)) * (target - now);
    if (most <= 0.0 && std::fabs(now) < 0.002) now = 0.0;
    return now;
  }
};

}  // namespace attract
