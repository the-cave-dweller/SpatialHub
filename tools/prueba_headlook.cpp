/* prueba_headlook.cpp — where on the panel the head points (src/headlook.h), alone: the signs, the filter, the neutral
   that follows the head slowly, and the hold to the panel.
     g++ -std=c++17 -O1 -Isrc tools/prueba_headlook.cpp -o /tmp/prueba_headlook && /tmp/prueba_headlook */
#include "headlook.h"

#include <cmath>
#include <cstdio>
#include <random>

static int bad = 0;
static void check(bool ok, const char *what, double a = NAN, double b = NAN) {
  if (std::isnan(a)) std::printf("%s %s\n", ok ? "ok  " : "BAD ", what);
  else if (std::isnan(b)) std::printf("%s %s (%.2f)\n", ok ? "ok  " : "BAD ", what, a);
  else std::printf("%s %s (%.2f, %.2f)\n", ok ? "ok  " : "BAD ", what, a, b);
  bad += !ok;
}

/* a camera never gives the very same pose twice (a held one is the same, and is not measured again): each pose a hair apart */
static double hair() {
  static long seq = 0;
  return 1e-9 * (double)(++seq);
}

int main() {
  const double panel[2] = {59.7, 33.6};
  const double head[3] = {0.0, 0.0, 70.0};
  const double dt = 1.0 / 30.0;   /* a webcam at 30 poses a second */
  double t = 100.0, out[2];
  /* the neutral: its poses looking at the middle, a bias of its own in the angles (3° right, 2° down) */
  headlook::Look look;
  for (int k = 0; k < headlook::Look::kNeutralMost && !look.ready(); k++, t += dt) look.point(head, true, 3.0 + hair(), 2.0, out, panel, t);
  int kind = look.point(head, true, 3.0 + hair(), 2.0, out, panel, t);
  check(kind == 2 && std::fabs(out[0]) < 0.2 && std::fabs(out[1]) < 0.2, "the neutral points at the middle", out[0], out[1]);
  /* signs: yaw grows to the viewer's right, pitch downwards (track.cpp, both paths) */
  for (int k = 0; k < 30; k++, t += dt) look.point(head, true, 3.0 + 10.0 + hair(), 2.0, out, panel, t);
  check(out[0] > 10.0 && std::fabs(out[1]) < 1.0, "a turn to the right: the point goes right", out[0], out[1]);
  for (int k = 0; k < 30; k++, t += dt) look.point(head, true, 3.0 + hair(), 2.0 + 8.0, out, panel, t);
  check(out[1] < -8.0 && std::fabs(out[0]) < 1.0, "a nod down: the point goes down", out[0], out[1]);
  for (int k = 0; k < 30; k++, t += dt) look.point(head, true, 3.0 + hair(), 2.0, out, panel, t);
  /* the head moves right, still looking at the middle: the point stays */
  const double right[3] = {15.0, 0.0, 70.0};
  const double turned = std::atan2(15.0, 70.0) * 180.0 / M_PI;   /* to look at the middle from there: that much to the left */
  double lastYaw = 0.0;
  for (int k = 0; k < 30; k++, t += dt) look.point(right, true, lastYaw = 3.0 - turned + hair(), 2.0, out, panel, t);
  check(std::fabs(out[0]) < 1.0, "moved right, looking at the middle: still the middle", out[0]);
  /* the same pose asked again and again (the viewer at 165 Hz): the same answer, the filter does not run */
  double again[2];
  look.point(right, true, lastYaw, 2.0, again, panel, t + 0.5);
  check(again[0] == out[0] && again[1] == out[1], "the same pose again: the same answer");
  const double low[3] = {0.0, -10.0, 70.0};
  const double down = std::atan2(-10.0, 70.0) * 180.0 / M_PI;   /* lower, looking up at the middle: a negative pitch */
  for (int k = 0; k < 30; k++, t += dt) look.point(low, true, 3.0 + hair(), 2.0 + down, out, panel, t);
  check(std::fabs(out[1]) < 1.0 && std::fabs(out[0]) < 1.0, "lower, looking at the middle: still the middle", out[0], out[1]);
  for (int k = 0; k < 30; k++, t += dt) look.point(head, true, 3.0 + hair(), 2.0, out, panel, t);

  /* jitter: 1.5° of noise at rest comes out smaller */
  std::mt19937 rng(7);
  std::normal_distribution<double> noise(0.0, 1.5);
  double sum = 0.0, sum2 = 0.0, raw2 = 0.0;
  const int n = 300;
  for (int k = 0; k < n; k++, t += dt) {
    const double e = noise(rng);
    look.point(head, true, 3.0 + e + hair(), 2.0, out, panel, t);
    sum += out[0], sum2 += out[0] * out[0];
    const double r = 70.0 * std::tan(e * M_PI / 180.0);
    raw2 += r * r;
  }
  const double sd = std::sqrt(sum2 / n - (sum / n) * (sum / n)), rawSd = std::sqrt(raw2 / n);
  check(sd < 0.6 * rawSd, "the jitter at rest, filtered against raw (cm)", sd, rawSd);
  /* a quick turn of 20°: most of the way within a fifth of a second */
  for (int k = 0; k < 60; k++, t += dt) look.point(head, true, 3.0 + hair(), 2.0, out, panel, t);
  const double target = 70.0 * std::tan(20.0 * M_PI / 180.0);
  double reached = -1.0;
  for (int k = 0; k < 30; k++, t += dt) {
    look.point(head, true, 3.0 + 20.0 + hair(), 2.0, out, panel, t);
    if (reached < 0.0 && out[0] > 0.8 * target) reached = (k + 1) * dt;
  }
  check(reached > 0.0 && reached <= 0.2, "a 20° turn reaches 80 % (s)", reached);
  /* the hold: a glance far away stays within the panel and a tenth */
  for (int k = 0; k < 30; k++, t += dt) look.point(head, true, 3.0 + 60.0 + hair(), 2.0, out, panel, t);
  check(out[0] <= 0.6 * panel[0] + 1e-9 && out[0] > 0.5 * panel[0], "a glance at another screen: held at the edge", out[0]);
  for (int k = 0; k < 60; k++, t += dt) look.point(head, true, 3.0 + hair(), 2.0, out, panel, t);

  /* a neutral taken while looking away (10° right) is wrong at first, and after a minute of looking about the middle
     (the angles centred on the true one) it is close to right */
  headlook::Look late;
  for (int k = 0; k < headlook::Look::kNeutralMost && !late.ready(); k++, t += dt) late.point(head, true, 10.0 + hair(), 0.0, out, panel, t);
  for (int k = 0; k < 10; k++, t += dt) late.point(head, true, 0.0 + hair(), 0.0, out, panel, t);   /* (3.0.56) the point now starts with the neutral's own pose: a third of a second to settle */
  const double first = out[0];
  for (int k = 0; k < 30 * 90; k++, t += dt) late.point(head, true, 0.0 + 4.0 * std::sin(k * 0.05) + hair(), 0.0, out, panel, t);
  for (int k = 0; k < 30; k++, t += dt) late.point(head, true, 0.0 + hair(), 0.0, out, panel, t);
  check(first < -10.0 && std::fabs(out[0]) < 0.25 * std::fabs(first), "a wrong neutral comes right within 90 s (cm before, after)", first, out[0]);
  /* but a long look at another screen does not move it */
  headlook::Look away;
  for (int k = 0; k < headlook::Look::kNeutralMost && !away.ready(); k++, t += dt) away.point(head, true, 0.0 + hair(), 0.0, out, panel, t);
  for (int k = 0; k < 30 * 60; k++, t += dt) away.point(head, true, 45.0 + hair(), 0.0, out, panel, t);
  check(std::fabs(away.neutralYaw()) < 0.01, "a minute at another screen leaves the neutral alone", away.neutralYaw());

  /* (3.1.2) ten minutes at another screen to the right (45°) with glances that bring the point back to the panel's right
     side (18°): the neutral must not creep there glance by glance (it reached +48.9° in Rodolfo's session of 7 Dec) */
  {
    headlook::Look creep;
    for (int k = 0; k < headlook::Look::kNeutralMost && !creep.ready(); k++, t += dt) creep.point(head, true, 0.0 + hair(), 0.0, out, panel, t);
    for (int k = 0; k < 30 * 600; k++, t += dt) creep.point(head, true, (k % 300 < 60 ? 18.0 : 45.0) + hair(), 0.0, out, panel, t);
    check(std::fabs(creep.neutralYaw()) < 1.0, "ten minutes of another screen with glances back: the neutral stays", creep.neutralYaw());
    for (int k = 0; k < 30; k++, t += dt) creep.point(head, true, 0.0 + hair(), 0.0, out, panel, t);
    check(std::fabs(out[0]) < 2.0, "and looking at the middle again the point is there (cm)", out[0]);
  }

  /* (3.1.2) the stereo camera's 60 poses a second while the head settles: Rodolfo's probe of 7 Dec read 23–27° in the tracker's
     first second and then 18–19° looking at the middle, and the neutral from its first seven poses (0.12 s) was +29°: the point
     sat 11 cm left of the middle. The neutral now needs a steady stretch of a third of a second */
  {
    headlook::Look settle;
    std::mt19937 rng(7);
    std::normal_distribution<double> jitter(0.0, 2.5);
    double ts = 500.0;
    const double stereo = 1.0 / 60.0;
    for (int k = 0; k < 600 && !settle.ready(); k++, ts += stereo) {
      const double s = std::min(1.0, k * stereo / 0.6);   /* 27° to 19° over 0.6 s, then still */
      settle.point(head, true, 27.0 - 8.0 * s + jitter(rng) + hair(), 4.0 + jitter(rng), out, panel, ts);
    }
    check(settle.ready() && std::fabs(settle.neutralYaw() - 19.0) < 2.0, "a settling head at 60 poses a second: the neutral is the settled pose", settle.neutralYaw());
    double mean = 0.0;
    for (int k = 0; k < 120; k++, ts += stereo) settle.point(head, true, 19.0 + jitter(rng) + hair(), 4.0 + jitter(rng), out, panel, ts), mean += out[0] / 120.0;
    check(std::fabs(mean) < 2.0, "and looking at the middle the point is there, on average over two seconds (cm)", mean);
  }

  std::printf("%s\n", bad ? "FAILED" : "all ok");
  return bad != 0;
}
