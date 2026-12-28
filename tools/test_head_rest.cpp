// (4.0) how the head rests, kept up to date by itself (src/head_rest.h), and the 3D desktop's tilt counted from it (src/gaze.h);
// the lens while nobody is in front of the camera (src/head_away.h); which face is followed among several (src/face_choice.h).
//   c++ -std=c++17 -Isrc tools/test_head_rest.cpp -o /tmp/t && /tmp/t
#include <cmath>
#include <cstdio>

#include "face_choice.h"
#include "gaze.h"
#include "head_away.h"
#include "head_rest.h"

static int failures = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failures++;
}

int main() {
  using headrest::Pose;
  using headrest::Rest;
  double now = 0.0;
  int n = 0;
  // one pose every sixtieth of a second with a little noise, as the stereo camera gives them
  auto pose = [&](Rest &r, double yaw, double pitch, double roll = 0.0) {
    const double wobble = 0.3 * ((n++ % 5) - 2);
    now += 1.0 / 60.0;
    return r.step({yaw + wobble, pitch - 0.5 * wobble, roll}, now);
  };
  auto spend = [&](Rest &r, double seconds, double yaw, double pitch, double roll = 0.0) {
    Pose last;
    for (int k = 0; k < (int)std::lround(seconds * 60.0); k++) last = pose(r, yaw, pitch, roll);
    return last;
  };
  {
    Rest r;
    r.start({4.0, -6.0, 7.0}, now);
    Pose at = spend(r, 30.0, 4.0, -6.0, 7.0);
    check(std::fabs(at.yaw - 4.0) < 0.4 && std::fabs(at.pitch + 6.0) < 0.4 && std::fabs(at.roll - 7.0) < 1e-9, "a head that stays: the rest stays");
    at = spend(r, 5.0, 14.0, -2.0, 7.0);
    check(std::fabs(at.yaw - 4.0) < 0.4 && std::fabs(at.pitch + 6.0) < 0.4, "five seconds looking at a side: the rest does not move at all");
    spend(r, 20.0, 4.0, -6.0, 7.0);
    // sitting lower: four degrees of pitch, which alone would hold the desktop's tilt at its limit
    at = spend(r, 4.0, 4.0, -2.0, 7.0);
    check(std::fabs(at.pitch + 6.0) < 0.4, "a new way of sitting: not yet after four seconds");
    at = spend(r, 10.0, 4.0, -2.0, 7.0);
    check(std::fabs(at.pitch + 2.0) < 0.4 && std::fabs(at.yaw - 4.0) < 0.4, "and it is the rest after fourteen");
    check(r.known() == 1, "all of it one way of sitting");
    // another screen, 40 degrees to the right, for a minute
    at = spend(r, 8.0, 44.0, -3.0, 7.0);
    check(std::fabs(at.yaw - 4.0) < 0.4 && r.known() == 1, "a turn to another screen: the rest waits where it was");
    bool adopted = false;
    for (int k = 0; k < 60 * 52; k++) pose(r, 44.0, -3.0, 7.0), adopted = adopted || r.event() == Rest::Event::Adopted;
    at = r.rest();
    check(adopted && r.known() == 2 && std::fabs(at.yaw - 44.0) < 0.5, "held there: that place gets a rest of its own");
    bool returned = false;
    for (int k = 0; k < 60 * 3; k++) pose(r, 4.0, -2.0, 7.0), returned = returned || r.event() == Rest::Event::Returned;
    at = r.rest();
    check(returned && r.known() == 2 && std::fabs(at.yaw - 4.0) < 2.5 && std::fabs(at.pitch + 2.0) < 0.5, "back at the first screen: its rest is taken up at once");
    at = spend(r, 3.0, 4.0, -2.0, 7.0);
    check(std::fabs(at.yaw - 4.0) < 0.4, "and settles on it");
    // nobody for a while, then sitting two degrees to one side: it counts sooner than a full window
    now += 60.0;
    at = spend(r, 6.0, 9.0, -2.0, 7.0);
    check(std::fabs(at.yaw - 9.0) < 0.5, "after a break, the way of sitting on coming back is the rest within six seconds");
    // the panel calibrates: nothing moves
    r.hold(true);
    at = spend(r, 30.0, 20.0, 6.0, 7.0);
    check(std::fabs(at.yaw - 9.0) < 0.5 && std::fabs(at.pitch + 2.0) < 0.5, "held while the panel calibrates");
    r.hold(false);
  }
  {   // a head moving about far from the rest is not a way of sitting
    Rest r;
    r.start({0.0, 0.0, 0.0}, now);
    bool adopted = false;
    for (int k = 0; k < 60 * 40; k++) {
      pose(r, 30.0 + 12.0 * std::sin(k / 60.0), 0.0);
      adopted = adopted || r.event() == Rest::Event::Adopted;
    }
    check(!adopted && r.known() == 1 && std::fabs(r.rest().yaw) < 0.4, "a head moving about elsewhere gets no rest there");
  }
  {   // a session that began while looking at another screen
    Rest r;
    r.start({-38.0, 2.0, 0.0}, now);
    spend(r, 3.0, -38.0, 2.0);
    Pose at = spend(r, 3.0, 1.0, -5.0);
    check(r.known() == 1 && std::fabs(at.yaw + 38.0) < 0.5, "a rest taken during a glance elsewhere: three seconds in front are not enough");
    at = spend(r, 6.0, 1.0, -5.0);
    check(r.known() == 2 && std::fabs(at.yaw - 1.0) < 0.6 && std::fabs(at.pitch + 5.0) < 0.6, "and nine are: the head in front is the rest");
  }
  {   // only kHomes are kept: the one used longest ago makes room
    Rest r;
    r.start({0.0, 0.0, 0.0}, now);
    spend(r, 2.0, 0.0, 0.0);
    spend(r, 15.0, 40.0, 0.0);
    spend(r, 15.0, -40.0, 0.0);
    check(r.known() == 3, "three places, three rests");
    spend(r, 15.0, 0.0, 30.0);
    check(r.known() == 3, "a fourth takes the place of the one used longest ago");
    bool returned = false, adopted = false;
    for (int k = 0; k < 60 * 2; k++) pose(r, -40.0, 0.0), returned = returned || r.event() == Rest::Event::Returned, adopted = adopted || r.event() == Rest::Event::Adopted;
    check(returned && !adopted, "the latest ones are still known");
  }
  {   // the 3D desktop's tilt: it comes back to the middle by itself after a change of posture
    gaze::HeadDirection d;
    double t = 0.0;
    for (size_t i = 0; i < gaze::HeadDirection::kNeutralSamples; ++i) d.update({4.0, -6.0, 7.0}, t), t += 1.0 / 60.0;
    check(d.ready(), "the first resting orientation is taken as before");
    gaze::Point at;
    for (int k = 0; k < 60 * 2; k++) at = d.update({4.0, -2.0, 7.0}, t), t += 1.0 / 60.0;
    check(at.y > 0.5, "sitting lower tilts the desktop at first");
    for (int k = 0; k < 60 * 12; k++) at = d.update({4.0, -2.0, 7.0}, t), t += 1.0 / 60.0;
    check(at.y == 0.0 && at.x == 0.0, "and it is level again by itself within fourteen seconds");
    at = d.update({-1.0, -2.0, 7.0}, t);
    check(at.x < -0.20, "a turn from the new rest moves it as before");
    gaze::HeadDirection fixed;
    for (size_t i = 0; i < gaze::HeadDirection::kNeutralSamples; ++i) fixed.update({4.0, -6.0, 7.0});
    for (int k = 0; k < 60 * 14; k++) at = fixed.update({4.0, -2.0, 7.0});
    check(at.y > 0.5, "without a time the first resting orientation stays, as the earlier tests expect");
  }
  {   // nobody in front of the camera: the nominal pose comes back, and the measured one returns when a face does
    headaway::Centring c;
    double t = 0.0, w = 0.0;
    auto run = [&](bool seen, double seconds) {
      for (int k = 0; k < (int)std::lround(seconds * 165.0); k++) t += 1.0 / 165.0, w = c.step(seen, t);
      return w;
    };
    check(run(true, 5.0) == 0.0, "a face in sight: the measured pose, all of it");
    check(run(false, 2.9) == 0.0 && !c.away(), "out of sight for under three seconds: the last pose is kept");
    run(true, 0.5);
    check(run(false, 2.9) == 0.0, "each time it is seen the three seconds start again");
    const double half = run(false, 0.1 + 1.25);
    check(half > 0.45 && half < 0.55, "then the nominal pose comes: half way after a second and a quarter");
    check(run(false, 1.3) == 1.0 && run(false, 60.0) == 1.0, "all of it two and a half seconds in, and it stays");
    const double back = run(true, 0.5);
    check(back > 0.45 && back < 0.55, "a face again: half way back in half a second");
    check(run(true, 0.55) == 0.0 && !c.away(), "and the measured pose within a second");
    run(false, 3.0 + 1.25);
    const double held = c.weight();
    check(run(true, 0.2) < held && run(false, 1.0) == w, "a glimpse of a face on the way starts the return, and losing it again holds for three seconds more");
    check(headaway::mix(-12.0, 0.0, 0.25) == -9.0, "the pose shown is between the measured and the nominal one");
    c.reset();
    check(c.step(false, 100.0) == 0.0, "a new session starts from the measured pose");
  }
  {   // several faces in the left view (640 x 480): the one being followed is kept, and a new search takes whoever sits in front
    using facechoice::Face;
    using facechoice::Lock;
    const Face user{330.0, 250.0, 62.0, 0.88}, behind{520.0, 180.0, 30.0, 0.93}, poster{90.0, 120.0, 70.0, 0.61};
    const Face one[] = {behind}, two[] = {behind, user}, three[] = {poster, behind, user};
    check(facechoice::choose(nullptr, 0, Lock(), 640, 480) == -1, "no face: none");
    check(facechoice::choose(one, 1, Lock{true, 330.0, 250.0, 62.0}, 640, 480) == 0, "a single face is that face, wherever the followed one was");
    check(facechoice::choose(two, 2, Lock(), 640, 480) == 1, "a new search: whoever sits in front, not the surest face behind");
    check(facechoice::choose(three, 3, Lock(), 640, 480) == 2, "a wide face the detector doubts (a poster) is not taken for the user");
    Face moved = user;
    moved.x += 100.0, moved.score = 0.70;
    const Face later[] = {behind, moved};
    check(facechoice::choose(later, 2, Lock{true, 330.0, 250.0, 62.0}, 640, 480) == 1, "the followed face is kept while it moves, even with a lower score");
    Face passer = behind;
    passer.x = 400.0, passer.y = 240.0, passer.span = 80.0;
    const Face close[] = {passer, moved};
    check(facechoice::choose(close, 2, Lock{true, 425.0, 250.0, 62.0}, 640, 480) == 1, "someone leaning in beside it does not take it over");
    const Face gone[] = {behind, poster};
    check(facechoice::choose(gone, 2, Lock{true, 330.0, 250.0, 62.0}, 640, 480) == 0, "nobody near where the followed face was: a new search");
    check(facechoice::choose(two, 2, Lock{false, 520.0, 180.0, 30.0}, 640, 480) == 1, "a face followed too long ago does not count");
  }
  return failures != 0;
}
