// (3.0.44) the head's calibration (src/head_calibration.h): the fit per axis, its errors and grade, and the files' lookup order
// (the user's, then the packaged default by model, then none), in a folder of its own. (3.0.56) The recentre and the tracker's answer:
// the panel only draws where the head points once the new neutral is complete.
//   c++ -std=c++20 -Isrc tools/test_head_calibration.cpp -o /tmp/t && /tmp/t
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <random>

#include "head_calibration.h"
#include "headlook.h"
#include "pad_launcher.h"

static int failures = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failures++;
}

int main() {
  // (3.0.56) Rodolfo's webcam, as the probe saw it: the point goes 35 cm left but 23 right, the height follows the yaw on the left
  // (12 cm up for 35 cm left), top and bottom only some 4 cm apart, and the centre 2 cm right and 3 down
  const double W = 70.0, H = 40.0;
  auto measure = [](double tx, double ty, double out[2]) {   // where this head's point lands looking at a target (cm)
    const double fx = tx < 0 ? 35.0 / 32.2 : 23.0 / 32.2, dx = tx * fx;
    const double gy = ty > 0 ? 4.0 / 17.6 : 2.0 / 17.6;
    out[0] = 2.0 + dx, out[1] = -3.0 + ty * gy + (dx < 0 ? -0.34 * dx : 0.0);
  };
  std::vector<headcal::Sample> s;
  const double t[9][2] = {{0, 0}, {-0.46, 0}, {0.46, 0}, {0, 0.44}, {0, -0.44}, {-0.46, 0.44}, {0.46, 0.44}, {0.46, -0.44}, {-0.46, -0.44}};
  for (const auto &p : t) {
    headcal::Sample x;
    x.target[0] = p[0] * W, x.target[1] = p[1] * H;
    measure(x.target[0], x.target[1], x.measured);
    s.push_back(x);
  }
  std::vector<double> r;
  const headcal::Mapping m = headcal::fit(s, &r);
  check(m.valid, "the fit holds");
  check(std::fabs(m.centre[0] - 2.0) < 1e-6 && std::fabs(m.centre[1] + 3.0) < 1e-6, "the centre is where the head rested");
  check(m.gainX[0] < m.gainX[1] && m.gainY[1] < m.gainY[0], "each side has its own gain");
  check(std::fabs(m.slopeY[0] + 0.34) < 0.01 && std::fabs(m.slopeY[1]) < 0.01, "the height's pull from the yaw is learnt per side");
  check(r.size() == 9 && m.rms < 0.05 && headcal::grade(m, W) == 0, "every target lands on itself");
  double seen[2];
  measure(-20.0, 10.0, seen);
  headcal::apply(m, seen);
  check(std::fabs(seen[0] + 20.0) < 0.05 && std::fabs(seen[1] - 10.0) < 0.05, "a point between the targets lands where it is looked at");
  measure(-30.0, 0.0, seen);
  headcal::apply(m, seen);
  check(std::fabs(seen[1]) < 0.05, "turning to the left no longer lifts the point");
  // backwards: looking right moves the point left
  std::vector<headcal::Sample> b = s;
  for (auto &x : b) x.measured[0] = 4.0 - x.measured[0];
  const headcal::Mapping back = headcal::fit(b);
  check(back.valid && back.gainX[0] < 0.0 && back.gainX[1] < 0.0, "(3.0.56) a turned-over axis is learned turned over");
  std::vector<headcal::Sample> flat = s;
  for (auto &x : flat) x.measured[1] = -3.0 + 0.001 * x.target[1];
  check(!headcal::fit(flat).valid, "an axis that hardly moved is refused");
  {   // the probe's numbers (14:06): the bottom edge measured above a centre taken high; one line through the two edges then
    std::vector<headcal::Sample> probe = s;
    for (auto &x : probe) {
      if (std::fabs(x.target[0]) < 0.5 && std::fabs(x.target[1]) < 0.5) x.measured[0] = 1.9, x.measured[1] = -2.8;
      if (std::fabs(x.target[0]) < 0.5 && x.target[1] > 0.5) x.measured[0] = -0.6, x.measured[1] = 6.7;
      if (std::fabs(x.target[0]) < 0.5 && x.target[1] < -0.5) x.measured[0] = -0.6, x.measured[1] = 1.9;
    }
    headcal::Mapping pm = headcal::fit(probe);
    double top[2] = {-0.6, 6.7}, bottom[2] = {-0.6, 1.9};
    headcal::apply(pm, top), headcal::apply(pm, bottom);
    check(pm.valid && pm.gainY[0] == pm.gainY[1] && std::fabs(top[1] - 0.44 * H) < 0.5 && std::fabs(bottom[1] + 0.44 * H) < 0.5,
          "both vertical edges on one side of the centre: one line through them");
  }
  std::vector<headcal::Sample> noTop;
  for (const auto &x : s)
    if (x.target[1] <= 0.0) noTop.push_back(x);
  check(!headcal::fit(noTop).valid, "without a target above, no fit");
  // the files
  const std::string dir = std::filesystem::temp_directory_path() / ("headcal-" + std::to_string(::getpid()));
  std::filesystem::create_directories(dir + "/config/spatialhub");
  ::setenv("XDG_CONFIG_HOME", (dir + "/config").c_str(), 1);
  ::setenv("SPATIALHUB_HEAD_DEFAULTS", (dir + "/defaults").c_str(), 1);
  std::ofstream(dir + "/defaults") << "# comment\nOdyssey_G90XF monitor 1.2000 0.600 1.1000 -0.330 1.10\n";
  headcal::From from;
  headcal::Mapping got = headcal::lookup("SAM-123-456", "Odyssey G90XF", "monitor", &from);
  check(from == headcal::From::Default && std::fabs(got.gainX[0] - 1.2) < 1e-6, "no calibration of yours: the packaged one for the model");
  double plain[2] = {1.0, 2.0};
  headcal::apply(got, plain);
  check(std::fabs(plain[0] - (1.2 * 1.0 + 0.6)) < 1e-9 && std::fabs(plain[1] - (1.1 * 2.0 - 0.33)) < 1e-9, "a line of before maps as it did");
  got = headcal::lookup("SAM-123-456", "Odyssey G90XF", "webcam", &from);
  check(from == headcal::From::None && !got.valid, "another camera: none");
  check(headcal::save("SAM-123-456", "monitor", m), "yours saved");
  got = headcal::lookup("SAM-123-456", "Odyssey G90XF", "monitor", &from);
  check(from == headcal::From::User && std::fabs(got.gainX[0] - m.gainX[0]) < 1e-3 && std::fabs(got.slopeY[0] - m.slopeY[0]) < 1e-3, "yours first, saved whole");
  check(headcal::forget("SAM-123-456", "monitor"), "back to the factory one");
  headcal::lookup("SAM-123-456", "Odyssey G90XF", "monitor", &from);
  check(from == headcal::From::Default, "and the packaged one again");
  // (3.0.56) the recentre: asked, taken by the tracker, answered only once the new neutral is complete
  std::filesystem::create_directories(dir + "/state/odysseyvk");
  ::setenv("XDG_STATE_HOME", (dir + "/state").c_str(), 1);
  {
    using padlauncher::Action;
    padlauncher::State wheel;
    wheel.media = true;
    wheel.kdeShortcuts = true;
    check(!wheel.shows(Action::RecenterFace) && wheel.aim(-1, 0) == Action::PlayPause,
          "a video keeps its playback shortcut");
    wheel.game = true;
    check(wheel.shows(Action::RecenterFace) && !wheel.shows(Action::PlayPause) &&
          wheel.aim(-1, 0) == Action::RecenterFace, "the game can recenter without Steam");
    wheel.steam = true;
    check(wheel.aim(-0.97f, -0.26f) == Action::Steam && wheel.aim(-0.97f, 0.26f) == Action::RecenterFace,
          "Steam and game recenter have independently selectable sectors");
  }
  headcal::askRecenter("first");
  headlook::Look look;
  headcal::Tracker cal;
  cal.loadedAt(headcal::wallNow() + 30.0);   // «first» was written (long) before this tracker's program was loaded
  const double head[3] = {5.4, 23.6, 68.0}, panel[2] = {70.0, 40.0};
  double at[2], now = 0.0;
  int n = 0;
  auto frame = [&](double yaw, double pitch) {   // one new pose (a repeated one is not counted), as the viewer runs it
    const double wobble = 0.01 * ((n++ % 3) - 1);
    look.point(head, true, yaw + wobble, pitch - wobble, at, panel, now);
    double mapped[2] = {at[0], at[1]};
    const bool again = cal.step("SAM-123-456", "Odyssey G90XF", true, mapped, now);
    if (again) look.forget();
    cal.settled(look.ready());
    look.drift(!cal.measuring());
    now += 1.0 / 15.0;
    return again;
  };
  for (int k = 0; k < 40; k++) frame(30.0, 15.0);   // an old neutral, taken while looking somewhere
  check(look.ready() && headcal::recenteredTicket().empty(), "the ticket there at the start is not a recentre");
  headcal::markCalibrating(true);
  headcal::askRecenter("second");
  bool forgot = false;
  for (int k = 0; k < 6 && !forgot; k++) forgot = frame(36.0, 18.0);
  check(forgot && headcal::recenteredTicket().empty(), "a new ticket: the neutral goes, no answer yet");
  for (int k = 0; k < headlook::Look::kNeutral - 2; k++) frame(36.0, 18.0);
  check(!look.ready() && headcal::recenteredTicket().empty(), "while the new neutral is gathered: still no answer");
  for (int k = 0; k < 4; k++) frame(36.0, 18.0);
  check(look.ready() && headcal::recenteredTicket() == "second", "the new neutral complete: the answer has the ticket");
  for (int k = 0; k < 20; k++) frame(36.0, 18.0);
  check(std::fabs(at[0]) < 1.0 && std::fabs(at[1]) < 1.0, "looking where the neutral was taken: the point is on the middle");
  const double yaw0 = look.neutralYaw();
  for (int k = 0; k < 60; k++) frame(56.0, 18.0);   // four seconds at an edge
  check(std::fabs(look.neutralYaw() - yaw0) < 1e-9, "while calibrating, the neutral does not drift towards the edge");
  // (3.0.56) no angles after a recentre: the answer says so, and «ok» follows once they come
  headcal::askRecenter("third");
  forgot = false;
  for (int k = 0; k < 6 && !forgot; k++) forgot = frame(36.0, 18.0);
  for (int k = 0; k < 30; k++) {   // two seconds of poses without angles
    look.point(head, false, 0.0, 0.0, at, panel, now);
    double mapped[2] = {at[0], at[1]};
    cal.step("SAM-123-456", "Odyssey G90XF", true, mapped, now);
    cal.settled(look.ready(), look.withoutAngles(now));
    now += 1.0 / 15.0;
  }
  std::string state;
  check(forgot && headcal::recenteredTicket(&state) == "third" && state == "noangles", "no angles for a while: the answer is «noangles»");
  for (int k = 0; k < headlook::Look::kNeutral; k++) frame(36.0, 18.0);
  check(headcal::recenteredTicket(&state) == "third" && state == "ok", "angles again: the answer becomes «ok»");
  // (3.0.56) a recentre asked for after the tracker's program started but before its first look (its camera took 25 s to open)
  {
    headcal::askRecenter("while-opening");
    headcal::Tracker late;
    late.loadedAt(headcal::wallNow() - 30.0);
    double p[2] = {0.0, 0.0};
    check(late.step("SAM-123-456", "Odyssey G90XF", true, p, 100.0), "a ticket written after the program started is answered");
    headcal::Tracker before;
    before.loadedAt(headcal::wallNow() + 30.0);
    check(!before.step("SAM-123-456", "Odyssey G90XF", true, p, 100.0), "one written long before it started is only the baseline");
    // (3.1.2) the viewer restarted right after the panel's request (a monitor power-cycled): the new tracker answers it
    headcal::Tracker restarted;
    restarted.loadedAt(headcal::wallNow() + 1.0);
    check(restarted.step("SAM-123-456", "Odyssey G90XF", true, p, 100.0), "(3.1.2) a ticket from a second before the program loaded, unanswered, is pending");
    restarted.settled(true);
    check(headcal::recenteredTicket() == "while-opening", "(3.1.2) and it is answered with that ticket");
    headcal::Tracker again;
    again.loadedAt(headcal::wallNow() + 1.0);
    check(!again.step("SAM-123-456", "Odyssey G90XF", true, p, 100.0), "(3.1.2) once answered, the same ticket is not run again by the next tracker");
    headcal::askRecenter("old-unanswered");
    headcal::Tracker stale;
    stale.loadedAt(headcal::wallNow() + headcal::kPendingGrace + 3.0);
    check(!stale.step("SAM-123-456", "Odyssey G90XF", true, p, 100.0), "(3.1.2) an unanswered one older than the grace is not run");
  }
  // (3.1.2) the panel notices a new tracker while it waits
  {
    headcal::TrackerWatch w;
    w.seed(0);
    check(!w.changed(0), "(3.1.2) no tracker yet: no change");
    check(w.changed(2813322), "(3.1.2) a tracker appears after the request: asked again");
    check(!w.changed(2813322) && !w.changed(0), "(3.1.2) the same tracker (or none alive) is not a change");
    check(w.changed(2900001), "(3.1.2) another PID: asked again");
    headcal::markCamera("ready");
    check(headcal::cameraPid() == (long)::getpid(), "(3.1.2) the live tracker's PID is read from head-camera");
    std::ofstream(headcal::statePath("head-camera")) << "ready 2147483000\n";
    check(headcal::cameraPid() == 0, "(3.1.2) a dead tracker's PID is not one");
  }
  // (3.0.56) a quick neutral: seven poses, or three once a second went by
  headlook::Look quick;
  double t0 = 0.0;
  int k = 0;
  for (; k < 40 && !quick.ready(); k++, t0 += 1.0 / 15.0) quick.point(head, true, 31.0 + 0.01 * (k % 2), 18.0, at, panel, t0);
  check(k == headlook::Look::kNeutral, "the neutral from the first seven poses (half a second)");
  quick.point(head, true, 31.0, 18.01, at, panel, t0);
  check(std::fabs(at[0]) < 0.5 && std::fabs(at[1]) < 0.5, "the first point after it sits on the middle");
  headlook::Look sparse;
  t0 = 0.0;
  for (k = 0; k < 40 && !sparse.ready(); k++, t0 += 0.4) sparse.point(head, true, 31.0 + 0.01 * k, 18.0, at, panel, t0);
  check(sparse.ready() && k <= 4, "angles seldom: three poses over a second are enough");
  headcal::markCalibrating(false);
  {   // (4.0) what makes a tracker measure the head's angles: the panel calibrating, or a recentre with no «ok» yet
    headcal::Tracker asks;
    double p[2] = {0.0, 0.0}, t = 100.0;
    asks.loadedAt(headcal::wallNow() + 30.0);
    asks.step("SAM-123-456", "Odyssey G90XF", false, p, t);
    check(!asks.wantsAngles(t), "(4.0) nobody waits: the head's angles need not be measured");
    headcal::askRecenter("wheel");
    t += 0.3;
    const bool again = asks.step("SAM-123-456", "Odyssey G90XF", false, p, t);
    check(again && asks.wantsAngles(t), "(4.0) a recentre asked: the angles are wanted until it is answered");
    asks.settled(false, 2.0);
    check(asks.wantsAngles(t) && headcal::recenteredTicket(&state) == "wheel" && state == "noangles", "(4.0) «noangles» does not end the wait");
    check(!asks.wantsAngles(t + headcal::Tracker::kAnglesWait), "(4.0) a recentre nobody could answer stops asking");
    asks.settled(true);
    check(!asks.wantsAngles(t) && headcal::recenteredTicket(&state) == "wheel" && state == "ok", "(4.0) answered «ok»: the angles are no longer asked for");
    headcal::markCalibrating(true);
    t += 0.3;
    asks.step("SAM-123-456", "Odyssey G90XF", false, p, t);
    check(asks.wantsAngles(t + 600.0), "(4.0) the panel calibrates: the angles are wanted for as long as it does");
    headcal::markCalibrating(false);
    t += 0.3;
    asks.step("SAM-123-456", "Odyssey G90XF", false, p, t);
    check(!asks.wantsAngles(t), "(4.0) the calibration over: no longer");
  }
  // (3.0.56) when a target counts (width fractions from the centre, y down): the right edge
  const double edge[2] = {0.46, 0.0};
  auto run = [&](headcal::Hold &h, double seconds, auto where) {
    double t = 0.0, best = 0.0;
    for (; t < seconds && !h.done(); t += 1.0 / 30.0) {
      double j[2];
      where(t, j);
      const double raw[2] = {j[0] * 70.0, -j[1] * 70.0};
      best = std::max(best, h.step(t, j, raw, edge));
    }
    return best;
  };
  std::mt19937 rng(7);
  std::normal_distribution<double> small(0.0, 0.004), big(0.0, 0.05);
  {   // a sweep from the left edge to the right one and back, over the target, in two seconds
    headcal::Hold h;
    run(h, 4.0, [&](double t, double j[2]) { j[0] = -0.46 + 0.92 * std::fabs(std::sin(t * 1.6)), j[1] = small(rng); });
    check(!h.done(), "a sweep across the target never counts");
  }
  {   // a steady hold on the target, the point falling a little short (0.40 of 0.46)
    headcal::Hold h;
    double held = 0.0;
    run(h, 3.0, [&](double t, double j[2]) { held = t, j[0] = 0.40 + small(rng), j[1] = 0.01 + small(rng); });
    check(h.done() && held >= 1.45 && held < 1.7, "a steady hold counts after a second and a half");
    check(std::fabs(h.median()[0] - 0.40 * 70.0) < 0.3 && std::fabs(h.median()[1] + 0.01 * 70.0) < 0.3, "what is kept is the window's median");
  }
  {   // a noisy hold on the target
    headcal::Hold h;
    run(h, 5.0, [&](double, double j[2]) { j[0] = 0.40 + big(rng), j[1] = big(rng); });
    check(!h.done(), "a noisy hold does not count");
  }
  {   // the top edge with a webcam above the panel: 3.5° of pitch (0.06 of the width at 70 cm) against 0.25 for the dot
    const double top[2] = {0.0, -0.44 * 0.5625};
    headcal::Hold h;
    double t = 0.0;
    for (; t < 3.0 && !h.done(); t += 1.0 / 30.0) {
      const double j[2] = {0.01 + small(rng), -0.06 + small(rng)}, raw[2] = {j[0] * 70.0, -j[1] * 70.0};
      h.step(t, j, raw, top);
    }
    check(h.done() && t < 1.7, "a compressed pitch held towards the top counts");
    headcal::Hold sideways;
    for (t = 0.0; t < 3.0; t += 1.0 / 30.0) {   // held, but more to the side than up: not the top edge
      const double j[2] = {0.08 + small(rng), -0.05 + small(rng)}, raw[2] = {0.0, 0.0};
      sideways.step(t, j, raw, top);
    }
    check(!sideways.done(), "held more to the side than up does not count for the top");
    headcal::Hold resting;
    for (t = 0.0; t < 3.0; t += 1.0 / 30.0) {   // resting near the middle, a centimetre up
      const double j[2] = {small(rng), -0.015 + small(rng)}, raw[2] = {0.0, 0.0};
      resting.step(t, j, raw, top);
    }
    check(!resting.done(), "resting near the middle does not count for the top");
  }
  {   // (3.0.56) the first target on an axis counts either way (a turned-over axis); once known, only the drawn way
    const double top[2] = {0.0, -0.25};
    headcal::Hold either;
    either.sign[1] = 0;
    double t = 0.0;
    for (; t < 3.0 && !either.done(); t += 1.0 / 30.0) {
      const double j[2] = {small(rng), 0.05 + small(rng)}, raw[2] = {0.0, 0.0};
      either.step(t, j, raw, top);
    }
    check(either.done() && either.medianJudged()[1] > 0.0, "the first target on an axis counts the other way too, and says so");
    headcal::Hold known;
    for (t = 0.0; t < 3.0; t += 1.0 / 30.0) {
      const double j[2] = {small(rng), 0.05 + small(rng)}, raw[2] = {0.0, 0.0};
      known.step(t, j, raw, top);
    }
    check(!known.done(), "once the axis is known, the other way does not count");
  }
  // (3.0.56) the neutral only from steady poses: a head still turning to the middle does not become it
  {
    headlook::Look steady;
    double tt = 0.0, o[2];
    int k = 0;
    for (; k < 60 && !steady.ready(); k++, tt += 1.0 / 15.0) {
      const double yaw = k < 15 ? -23.0 + 0.9 * k : -10.0 + 0.2 * (k % 3);   // one second turning from -23 to -10, then still
      steady.point(head, true, yaw, 13.5, o, panel, tt);
    }
    check(steady.ready() && std::fabs(steady.neutralYaw() - (-10.0 - std::atan2(-head[0], head[2]) * 57.29578)) < 1.0,
          "the neutral waits for the head to settle");
    headlook::Look wobbly;
    tt = 0.0;
    for (k = 0; k < 120 && !wobbly.ready(); k++, tt += 1.0 / 15.0) wobbly.point(head, true, (k % 2) ? 10.0 : -10.0, 13.5, o, panel, tt);
    check(wobbly.ready() && tt <= 4.2, "never steady: after four seconds, whatever there is");
  }
  {   // the bottom edge measured above the centre, but below the top edge: counted from the top edge, it counts
    const double bottom[2] = {0.0, 0.25};
    headcal::Hold fromTop;
    fromTop.from[1] = -0.10;   // where the top edge was held
    double t = 0.0;
    for (; t < 3.0 && !fromTop.done(); t += 1.0 / 30.0) {
      const double j[2] = {small(rng), -0.06 + small(rng)}, raw[2] = {0.0, 0.0};
      fromTop.step(t, j, raw, bottom);
    }
    check(fromTop.done(), "the second edge of an axis counts from the first");
  }
  {   // arriving, then resting elsewhere half way: the timer starts again
    headcal::Hold h;
    double held = 0.0;
    run(h, 4.0, [&](double t, double j[2]) { held = t, j[0] = t < 1.0 ? 0.40 : t < 1.3 ? 0.0 : 0.40, j[1] = small(rng); });
    check(h.done() && held >= 2.75, "leaving the target resets the timer");
  }
  // (3.1.2) the face mesh's angles have their own calibration: one learned on the five points is not used for them
  check(std::string(headcal::Tracker::cameraKey(false, true)) == "monitor-mesh" && std::string(headcal::Tracker::cameraKey(false, false)) == "monitor" &&
            std::string(headcal::Tracker::cameraKey(true, true)) == "webcam",
        "the face mesh's calibration is kept apart");
  std::filesystem::remove_all(dir);
  std::printf("%s\n", failures ? "FAILED" : "all right");
  return failures ? 1 : 0;
}
