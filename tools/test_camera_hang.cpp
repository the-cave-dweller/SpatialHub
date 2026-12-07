// (3.0.56) a monitor camera that hung (src/camera_hang.h): remembered by its USB address, skipped while it is the same device,
// tried again once it is enumerated anew (the monitor turned off and on). On a fake sysfs, never a camera.
//   c++ -std=c++17 -Isrc tools/test_camera_hang.cpp -o /tmp/t && /tmp/t
#include <cstdio>
#include <filesystem>
#include <fstream>

#include "camera_hang.h"

namespace fs = std::filesystem;
static int failures = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failures++;
}

int main() {
  const fs::path root = fs::temp_directory_path() / ("camhang-" + std::to_string(::getpid()));
  const fs::path usb = root / "devices/pci0000:00/usb3/3-2", iface = usb / "3-2:1.0";
  fs::create_directories(iface / "video4linux/video2");
  fs::create_directories(root / "class/video4linux");
  std::ofstream(usb / "busnum") << "3\n";
  std::ofstream(usb / "devnum") << "7\n";
  fs::create_directory_symlink(iface / "video4linux/video2", root / "class/video4linux/video2");
  fs::create_directory_symlink(iface, iface / "video4linux/video2/device");
  fs::create_directories(root / "state/odysseyvk");
  ::setenv("XDG_STATE_HOME", (root / "state").c_str(), 1);
  const std::string sys = root.string();

  check(camhang::usbKey("/dev/video2", sys) == "video2 3-7", "the key is the node and its USB bus and number");
  check(camhang::usbKey("/dev/video9", sys).empty(), "a node that is not there has no key");
  check(!camhang::remembered("/dev/video2", sys), "nothing remembered at first");
  camhang::remember("/dev/video2", sys);
  check(camhang::remembered("/dev/video2", sys), "after the hang: remembered, straight to the webcam");
  std::ofstream(usb / "devnum") << "8\n";   // the monitor off and on: the camera comes back with a new number
  check(!camhang::remembered("/dev/video2", sys), "enumerated again: the stereo camera is tried again");
  camhang::remember("/dev/video2", sys);
  camhang::forget();
  check(!camhang::remembered("/dev/video2", sys), "it worked: the note goes");
  fs::remove_all(root);
  std::printf("%s\n", failures ? "FAILED" : "all right");
  return failures ? 1 : 0;
}
