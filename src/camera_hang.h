/* camera_hang.h — (3.0.56) a monitor camera that hung, remembered until it comes back.

   The Odyssey's stereo camera sometimes stops answering its UVC controls: every VIDIOC_S_FMT fails with EIO, and only turning the
   monitor off and on brings it back. TrackFeed tried its five stereo formats one after another, each failing after the driver's own
   wait, and the webcam got its turn 25.8 s after the camera was asked for (Rodolfo's 2026-12-07 13:41:47 → 13:42:13). Now the first
   EIO ends the stereo attempts, and the hang is remembered here with the camera's USB address: while the same device is there, the
   next start does not wait on it (on a monitor with a lens no webcam takes its place: no tracking, and the panel says to power-cycle
   the monitor). Turning the monitor off and on enumerates the camera again with a new USB address (devnum), and the stereo camera is
   tried again; when it works, the note goes.

   It reads sysfs only, never the camera. `sysRoot` is for the tests (tools/test_camera_hang.cpp) */
#pragma once

#include <climits>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

namespace camhang {

inline std::string readWord(const std::string &path) {
  std::ifstream f(path);
  std::string w;
  f >> w;
  return w;
}

/* «video2 3-7»: the node and its USB device's bus and number; empty when it is not a USB camera (or not there) */
inline std::string usbKey(const std::string &device, const std::string &sysRoot = "/sys") {
  const size_t slash = device.rfind('/');
  const std::string node = slash == std::string::npos ? device : device.substr(slash + 1);
  if (node.empty()) return {};
#ifdef _WIN32
  return {};   /* (Windows) a V4L2 node's USB device: the cameras there are Media Foundation's (docs/PORT-WINDOWS.md, M1) */
#else
  char real[PATH_MAX];
  if (!::realpath((sysRoot + "/class/video4linux/" + node + "/device").c_str(), real)) return {};
  std::string dir = real;
  for (int up = 0; up < 6 && dir.size() > sysRoot.size(); up++) {
    const std::string bus = readWord(dir + "/busnum"), num = readWord(dir + "/devnum");
    if (!bus.empty() && !num.empty()) return node + " " + bus + "-" + num;
    const size_t s = dir.rfind('/');
    if (s == std::string::npos) break;
    dir.resize(s);
  }
  return {};
#endif
}

inline std::string notePath() {
  const char *x = std::getenv("XDG_STATE_HOME");
  const std::string base = x && *x ? x : std::string(std::getenv("HOME") ? std::getenv("HOME") : "/tmp") + "/.local/state";
  return base + "/odysseyvk/camera-hung";
}

/* this camera hung and has not been enumerated again since */
inline bool remembered(const std::string &device, const std::string &sysRoot = "/sys") {
  const std::string key = usbKey(device, sysRoot);
  if (key.empty()) return false;
  std::ifstream f(notePath());
  std::string line;
  std::getline(f, line);
  return line == key;
}
inline void remember(const std::string &device, const std::string &sysRoot = "/sys") {
  const std::string key = usbKey(device, sysRoot);
  if (key.empty()) return;
  if (FILE *f = std::fopen(notePath().c_str(), "we")) {
    std::fprintf(f, "%s\n", key.c_str());
    std::fclose(f);
  }
}
inline void forget() { std::remove(notePath().c_str()); }

/* the monitor camera remembered as hung is still the same device (the panel's warning: «apágalo y enciéndelo») */
inline bool hungNow(const std::string &sysRoot = "/sys") {
  std::ifstream f(notePath());
  std::string node;
  if (!(f >> node)) return false;
  return remembered("/dev/" + node, sysRoot);
}

/* (3.0.56) seconds before the next look for the camera: 2, then 3, 5, and 8 at most (a monitor turned off and on is picked up
   within that, without restarting the session) */
inline double searchDelay(int attempts) { return attempts < 3 ? 2.0 : attempts < 6 ? 3.0 : attempts < 10 ? 5.0 : 8.0; }

/* (3.1.2) the log line of a search that goes on past the sixth attempt (a monitor camera is looked for until it comes), said at the
   sixth and then every 24 attempts (about every three minutes) so the log does not fill; never «could not start» */
inline bool logSearch(int attempts) { return attempts == 6 || (attempts > 6 && attempts % 24 == 6); }
inline std::string searchNote(int attempts, double nextIn, const std::string &why) {
  return "still searching for the camera after " + std::to_string(attempts) + " attempts, next try in " +
         std::to_string((int)(nextIn + 0.5)) + " s: " + why;
}

/* (3.0.56) which camera may follow the head. Rodolfo: «nunca debe usar la webcam, solo cuando no hay lente en el monitor». On a
   monitor with a lens only its own stereo camera, never a webcam, not even when the stereo camera hangs (then no tracking, the
   nominal eye position, and the panel says to power-cycle the monitor); a webcam only for monitors without a lens. `asked`: the
   viewer's --track-mono (-1 auto, 0 the monitor's, 1 a webcam), which a lens overrides */
struct Choice {
  bool monitorOnly = false, webcamOnly = false;
};
inline Choice choose(bool lens, int asked) {
  Choice c;
  if (lens) c.monitorOnly = true;
  else if (asked == 0) c.monitorOnly = true;
  else c.webcamOnly = true;
  return c;
}

}  // namespace camhang
