/* camera_hang.h — (3.0.56) a monitor camera that hung, remembered until it comes back.

   The Odyssey's stereo camera sometimes stops answering its UVC controls: every VIDIOC_S_FMT fails with EIO, and only turning the
   monitor off and on brings it back. TrackFeed tried its five stereo formats one after another, each failing after the driver's own
   wait, and the webcam got its turn 25.8 s after the camera was asked for (Rodolfo's 2026-12-07 13:41:47 → 13:42:13). Now the first
   EIO ends the stereo attempts, and the hang is remembered here with the camera's USB address: while the same device is there, the
   next start goes straight to the webcam. Turning the monitor off and on enumerates the camera again with a new USB address
   (devnum), and the stereo camera is tried again; when it works, the note goes.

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

}  // namespace camhang
