/* lens_puerto.cpp (Linux) — finding the serial port of the lens board: see lens.h.
   (v1.18) The rest of the lens code (opening the port and its protocol) is POSIX and lives in src/posix/lens.cpp */
#include "lens.h"
#include "supported_monitors.h"
#include "usb_sysfs.h"

#include <filesystem>

namespace fs = std::filesystem;

std::string Lens::findPort(const supported::Monitor &m, const std::string &sysTty) {
  std::error_code ec;
  fs::path base(sysTty);
  if (!fs::is_directory(base, ec)) return {};
  const std::string wanted = m.lens.text();
  for (const auto &e : fs::directory_iterator(base, ec)) {
    std::string name = e.path().filename().string();
    if (name.rfind("ttyACM", 0) != 0) continue;
    if (usbIdBehind(e.path()) == wanted) return "/dev/" + name;
  }
  return {};
}

std::string Lens::findPort(const std::string &sysTty) {
  for (const supported::Monitor &m : supported::all())
    if (supported::usable(m))
      if (const std::string p = findPort(m, sysTty); !p.empty()) return p;
  return {};
}

std::string Lens::findAnyPort(const supported::Monitor **whose, const std::string &sysTty) {
  for (const supported::Monitor &m : supported::all())
    if (const std::string p = findPort(m, sysTty); !p.empty()) {
      if (whose) *whose = &m;
      return p;
    }
  return {};
}

std::string Lens::usbOf(const std::string &port, const std::string &sysTty) {
  std::error_code ec;
  const fs::path real = fs::canonical(port, ec);   /* /dev/serial/by-id/... is a link */
  const std::string name = (ec ? fs::path(port) : real).filename().string();
  return name.empty() ? std::string() : usbIdBehind(fs::path(sysTty) / name);
}
