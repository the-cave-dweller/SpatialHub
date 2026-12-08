// (3.0.56) a monitor camera that hung (src/camera_hang.h): remembered by its USB address, skipped while it is the same device,
// tried again once it is enumerated anew (the monitor turned off and on). On a fake sysfs, never a camera. And which camera may
// follow the head: on a monitor with a lens only its own.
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
  check(camhang::remembered("/dev/video2", sys), "after the hang: remembered, not waited on again");
  std::ofstream(usb / "devnum") << "8\n";   // the monitor off and on: the camera comes back with a new number
  check(!camhang::remembered("/dev/video2", sys), "enumerated again: the stereo camera is tried again");
  camhang::remember("/dev/video2", sys);
  check(camhang::hungNow(sys), "the panel sees the hang while it is the same device");
  camhang::forget();
  check(!camhang::hungNow(sys), "and not once the note is gone");
  check(!camhang::remembered("/dev/video2", sys), "it worked: the note goes");
  // (3.0.56) «nunca debe usar la webcam, solo cuando no hay lente en el monitor»
  for (int asked : {-1, 0, 1}) {
    const camhang::Choice lens = camhang::choose(true, asked);
    check(lens.monitorOnly && !lens.webcamOnly, asked == -1 ? "a lens monitor, automatic: its own camera only"
                                                : asked == 0 ? "a lens monitor, its camera asked for: its own camera only"
                                                             : "a lens monitor, a webcam asked for: still its own camera only");
  }
  check(camhang::choose(false, -1).webcamOnly && !camhang::choose(false, -1).monitorOnly, "a monitor without a lens: the webcam");
  check(camhang::choose(false, 0).monitorOnly, "a monitor without a lens, the 3D monitor's camera asked for by hand: that one");
  // (3.0.56) looked for until it comes: soon at first, then every 8 s at most
  check(camhang::searchDelay(0) == 2.0 && camhang::searchDelay(4) == 3.0 && camhang::searchDelay(100) == 8.0, "the search slows down, but never stops");
  // (3.1.2) still searching after the sixth attempt: the delay stays 8 s, and the log says so (not «could not start»)
  check(camhang::searchDelay(6) == 5.0 && camhang::searchDelay(10) == 8.0 && camhang::searchDelay(7) > 0.0, "(3.1.2) after six attempts the search goes on");
  check(camhang::searchNote(6, 5.0, "boom") == "still searching for the camera after 6 attempts, next try in 5 s: boom", "(3.1.2) the log says it keeps searching");
  check(camhang::logSearch(6) && !camhang::logSearch(7) && camhang::logSearch(30) && !camhang::logSearch(31) && !camhang::logSearch(24), "(3.1.2) the search line is not repeated every 8 s");
  // turned off and on while remembered as hung: the new enumeration (a new number) is tried at once
  camhang::remember("/dev/video2", sys);
  std::ofstream(usb / "devnum") << "9\n";
  check(!camhang::remembered("/dev/video2", sys) && !camhang::hungNow(sys), "a new enumeration is not the hung one");
  fs::remove_all(root);
  std::printf("%s\n", failures ? "FAILED" : "all right");
  return failures ? 1 : 0;
}
