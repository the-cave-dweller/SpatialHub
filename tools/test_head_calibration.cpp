// (3.0.44) the head's calibration (src/head_calibration.h): the fit per axis, its errors and grade, and the files' lookup order
// (the user's, then the packaged default by model, then none), in a folder of its own. (3.0.56) The recentre and the tracker's answer:
// the panel only draws where the head points once the new neutral is complete.
//   c++ -std=c++20 -Isrc tools/test_head_calibration.cpp -o /tmp/t && /tmp/t
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

#include "head_calibration.h"
#include "headlook.h"

static int failures = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failures++;
}

int main() {
  // a head whose point falls short of the edges (gain 0.6) and sits 2 cm left and 1 cm high
  const double W = 70.0, H = 40.0;
  std::vector<headcal::Sample> s;
  const double t[9][2] = {{0, 0}, {-0.46, 0}, {0.46, 0}, {0, 0.44}, {0, -0.44}, {-0.46, 0.44}, {0.46, 0.44}, {-0.46, -0.44}, {0.46, -0.44}};
  for (const auto &p : t) {
    headcal::Sample x;
    x.target[0] = p[0] * W, x.target[1] = p[1] * H;
    x.measured[0] = 0.6 * x.target[0] - 2.0 + (p[0] > 0 ? 0.3 : -0.2), x.measured[1] = 0.6 * x.target[1] + 1.0;
    x.axis[0] = p[0] != 0.0 || (p[0] == 0.0 && p[1] == 0.0), x.axis[1] = p[1] != 0.0 || (p[0] == 0.0 && p[1] == 0.0);
    s.push_back(x);
  }
  std::vector<double> r;
  const headcal::Mapping m = headcal::fit(s, &r);
  check(m.valid, "the fit holds");
  check(std::fabs(m.gain[0] - 1.0 / 0.6) < 0.05 && std::fabs(m.gain[1] - 1.0 / 0.6) < 0.01, "the gains undo the shortfall");
  double p[2] = {-2.0, 1.0};
  headcal::apply(m, p);
  check(std::fabs(p[0]) < 0.5 && std::fabs(p[1]) < 0.1, "the middle lands on the middle");
  check(r.size() == 9 && m.rms < 0.6 && headcal::grade(m, W) == 0, "small errors: very good");
  // backwards: looking right moves the point left
  std::vector<headcal::Sample> b = s;
  for (auto &x : b) x.measured[0] = -x.measured[0];
  check(!headcal::fit(b).valid, "a backwards axis is refused");
  // the files
  const std::string dir = std::filesystem::temp_directory_path() / ("headcal-" + std::to_string(::getpid()));
  std::filesystem::create_directories(dir + "/config/spatialhub");
  ::setenv("XDG_CONFIG_HOME", (dir + "/config").c_str(), 1);
  ::setenv("SPATIALHUB_HEAD_DEFAULTS", (dir + "/defaults").c_str(), 1);
  std::ofstream(dir + "/defaults") << "# comment\nOdyssey_G90XF monitor 1.2000 0.500 1.1000 -0.300 1.10\n";
  headcal::From from;
  headcal::Mapping got = headcal::lookup("SAM-123-456", "Odyssey G90XF", "monitor", &from);
  check(from == headcal::From::Default && std::fabs(got.gain[0] - 1.2) < 1e-6, "no calibration of yours: the packaged one for the model");
  got = headcal::lookup("SAM-123-456", "Odyssey G90XF", "webcam", &from);
  check(from == headcal::From::None && !got.valid, "another camera: none");
  check(headcal::save("SAM-123-456", "monitor", m), "yours saved");
  got = headcal::lookup("SAM-123-456", "Odyssey G90XF", "monitor", &from);
  check(from == headcal::From::User && std::fabs(got.gain[0] - m.gain[0]) < 1e-3, "yours first");
  check(headcal::forget("SAM-123-456", "monitor"), "back to the factory one");
  headcal::lookup("SAM-123-456", "Odyssey G90XF", "monitor", &from);
  check(from == headcal::From::Default, "and the packaged one again");
  // (3.0.56) the recentre: asked, taken by the tracker, answered only once the new neutral is complete
  std::filesystem::create_directories(dir + "/state/odysseyvk");
  ::setenv("XDG_STATE_HOME", (dir + "/state").c_str(), 1);
  headcal::askRecenter("first");
  headlook::Look look;
  headcal::Tracker cal;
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
  headcal::markCalibrating(false);
  std::filesystem::remove_all(dir);
  std::printf("%s\n", failures ? "FAILED" : "all right");
  return failures ? 1 : 0;
}
