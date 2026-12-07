// (3.0.44) the head's calibration (src/head_calibration.h): the fit per axis, its errors and grade, and the files' lookup order
// (the user's, then the packaged default by model, then none), in a folder of its own.
//   c++ -std=c++20 -Isrc tools/test_head_calibration.cpp -o /tmp/t && /tmp/t
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

#include "head_calibration.h"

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
  std::filesystem::remove_all(dir);
  std::printf("%s\n", failures ? "FAILED" : "all right");
  return failures ? 1 : 0;
}
