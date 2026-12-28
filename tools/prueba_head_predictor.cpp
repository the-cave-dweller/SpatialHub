/* prueba_head_predictor.cpp — checks head_predictor.h without a camera.
   g++ -std=c++17 -O1 -Isrc tools/prueba_head_predictor.cpp -o /tmp/head_predictor && /tmp/head_predictor */
#include "head_predictor.h"

#include <cstdio>

static int failures = 0;
static void check(bool ok, const char *what) {
  if (!ok) ++failures;
  std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
}

int main() {
  const double dt = 1.0 / 60.0;
  {
    HeadPredictor a;
    for (int i = 0; i < 2; i++) a.addSample(i * dt, i * 5.0);
    check(a.at(2 * dt, 1.25, 0.035) == 1.25, "with two samples, the filtered pose");
  }
  {
    HeadPredictor a;
    for (int i = 0; i < 20; i++) a.addSample(i * dt, 20.0 * i * dt);   /* 20 cm/s */
    const double now = 19 * dt + 0.004;
    check(std::fabs(a.at(now, 0.0, 0.035) - 20.0 * (now + 0.035)) < 1e-9, "on a straight line it is exact, between samples too");
    double worst = 0.0, before = a.at(now, 0.0, 0.035);
    for (int k = 1; k <= 3; k++) {   /* the drawn frames between two camera frames advance evenly */
      const double e = a.at(now + k / 165.0, 0.0, 0.035);
      worst = std::max(worst, std::fabs((e - before) - 20.0 / 165.0));
      before = e;
    }
    check(worst < 1e-9, "drawn frames between two samples advance evenly (what used to shake)");
    check(a.at(19 * dt + 0.2, 7.0, 0.035) == 7.0, "0.2 s without samples: the filtered pose");
    check(a.at(now, 7.0, 0.0) == 7.0, "with 0 ms it changes nothing");
  }
  {
    HeadPredictor a;
    for (int i = 0; i < 20; i++) a.addSample(i * dt, 10.0 + (i % 2 ? 0.008 : -0.008));
    check(a.at(19 * dt, 10.0, 0.035) == 10.0, "at rest, the filtered pose exactly");
  }
  {
    HeadPredictor a;
    for (int i = 0; i < 20; i++) a.addSample(i * dt, 300.0 * i * dt);
    const double now = 19 * dt;
    check(std::fabs(a.at(now, 0.0, 0.06) - (300.0 * now + HeadPredictor::kMaxLead)) < 1e-9, "never more than 3 cm ahead");
  }
  for (double direction : {-1.0, 1.0}) {
    const double lead = 0.049;
    HeadPredictor still;
    for (int i = 0; i < 6; i++) still.addSample(i * dt, 0.0, 0.0);
    still.addSample(6 * dt, direction * 8.0, 0.0);
    check(still.at(6 * dt, 0.0, lead) == 0.0, "an isolated jump cannot move a still desktop in either direction");

    HeadPredictor moving;
    const double speed = direction * 45.0;
    for (int i = 0; i < 6; i++) moving.addSample(i * dt, speed * i * dt, speed * std::max(0, i - 1) * dt);
    const double expected = speed * (6 * dt + lead);
    moving.addSample(6 * dt, speed * 6 * dt + direction * 8.0, speed * 5 * dt);
    check(std::fabs(moving.at(6 * dt, speed * 5 * dt, lead) - expected) < 1e-9,
          "an isolated jump cannot break an ongoing quick turn");
    moving.addSample(7 * dt, speed * 7 * dt, speed * 6 * dt);
    check(std::fabs(moving.at(7 * dt, speed * 6 * dt, lead) - speed * (7 * dt + lead)) < 1e-9,
          "a valid sample after a jump preserves anticipation during a quick turn");
    const double measured = speed * 5 * dt;
    const double shortLead = moving.at(7 * dt, measured, 0.016, HeadPredictor::Origin::Measured);
    check(std::fabs(shortLead - measured - speed * 0.016) < 1e-9,
          "desktop anticipation adds only the requested lead to the measured pose");
    check(std::fabs(moving.at(7 * dt, measured, 1e-6, HeadPredictor::Origin::Measured) - measured) < 0.001,
          "desktop anticipation converges to the measured pose at zero lead");
  }
  {
    // With a 16 ms lead the lens must reject a raw spike even if the tracker
    // accepted the median. A real continuous turn must retain its full lead.
    HeadPredictor old, guarded;
    for (int i = 0; i < 7; ++i) {
      const double raw = i == 6 ? 3.0 : 0.0;
      old.addSample(i * dt, raw);
      guarded.addSample(i * dt, raw, 0.0);
    }
    const double before = old.at(6 * dt, 0.0, 0.016);
    const double after = guarded.at(6 * dt, 0.0, 0.016);
    std::printf("Isolated 3 cm outlier at 60 Hz, 16 ms lead: %.3f -> %.3f cm\n", before, after);
    check(before > 1.0 && after == 0.0, "reject a single bad sample with game anticipation");
    guarded.reset();
    for (int i = 0; i < 8; ++i) guarded.addSample(i * dt, 40 * i * dt, 40 * std::max(i - 1, 0) * dt);
    check(std::fabs(guarded.at(7 * dt, 40 * 6 * dt, 0.016) - 40 * (7 * dt + 0.016)) < 1e-9,
          "preserve game lens anticipation in a steady turn");
  }
  {
    // An Odyssey trace froze for about a quarter second, then jumped 7.8 cm sideways on re-lock.
    const double jump = -7.8;
    double previous = 0.0, largestStep = 0.0;
    for (int i = 0; i <= 17; i++) {
      const double position = jump * headRecoveryBlend(i / 165.0);
      largestStep = std::max(largestStep, std::fabs(position - previous));
      previous = position;
    }
    check(largestStep < 0.75 && previous == jump, "re-lock reaches the measured pose without a sudden seven centimetre jump");
  }
  std::printf("%s\n", failures ? "FAILURES" : "all good");
  return failures ? 1 : 0;
}
