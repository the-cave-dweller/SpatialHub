/* lens_puerto.cpp (Linux) — finding the serial port of the lens board: see lens.h.
   (v1.18) The rest of the lens code (opening the port and its protocol) is POSIX and lives in src/posix/lens.cpp */
#include "lens.h"
#include "util.h"

#include <filesystem>

namespace fs = std::filesystem;

static const uint16_t FPC_VID = 0x354B;
static const uint16_t FPC_PID = 0x0116;

/* the USB folder of the board in sysfs, and the name of its tty; empty if it is not connected */
static fs::path boardFolder(std::string *tty) {
  std::error_code ec;
  fs::path base("/sys/class/tty");
  if (!fs::is_directory(base, ec)) return {};
  for (const auto &e : fs::directory_iterator(base, ec)) {
    std::string name = e.path().filename().string();
    if (name.rfind("ttyACM", 0) != 0) continue;
    std::error_code ec2;
    fs::path dev = fs::canonical(e.path() / "device", ec2);
    for (int depth = 0; depth < 8 && dev != fs::path("/"); depth++, dev = dev.parent_path()) {
      std::string vid, pid;
      if (!readSmallFile((dev / "idVendor").string(), vid) || !readSmallFile((dev / "idProduct").string(), pid))
        continue;
      if (strLower(strTrim(vid)) == usbIdToHex(FPC_VID) && strLower(strTrim(pid)) == usbIdToHex(FPC_PID)) {
        if (tty) *tty = name;
        return dev;
      }
    }
  }
  return {};
}

std::string Lens::findPort() {
  std::string tty;
  return boardFolder(&tty).empty() ? std::string() : "/dev/" + tty;
}

std::string Lens::boardSerial() {
  const fs::path dev = boardFolder(nullptr);
  std::string serial;
  if (dev.empty() || !readSmallFile((dev / "serial").string(), serial)) return {};
  return strTrim(serial);
}
