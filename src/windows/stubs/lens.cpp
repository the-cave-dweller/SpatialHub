/* Windows stub for M1 of docs/PORT-WINDOWS.md: the lens board is a COM port on Windows (USB\VID_354B&PID_0116, usbser.sys);
   its I/O from the out-of-tree windows-port/src/lens.cpp joins with the SR+ protocol shared with src/posix/lens.cpp. Until
   then the viewer stays in 2D on Windows and says why. */
#include "lens.h"

namespace {
const char *kNotYet = "the lens board is not driven on Windows yet";
}

Lens::~Lens() { close(); }
std::string Lens::findPort(const supported::Monitor &, const std::string &) { return {}; }
std::string Lens::findPort(const std::string &) { return {}; }
std::string Lens::findAnyPort(const supported::Monitor **whose, const std::string &) {
  if (whose) *whose = nullptr;
  return {};
}
std::string Lens::usbOf(const std::string &, const std::string &) { return {}; }
bool Lens::open(const std::string &port) {
  port_ = port;
  last_error_ = kNotYet;
  return false;
}
void Lens::close() { fd_ = -1; }
std::map<std::string, std::string> Lens::info() { return {}; }
bool Lens::authenticated() { return false; }
bool Lens::state() { return false; }
bool Lens::on() {
  last_error_ = kNotYet;
  return false;
}
bool Lens::off() { return fd_ < 0; }
bool Lens::authenticate() {
  last_error_ = kNotYet;
  return false;
}
bool Lens::readFixed(const std::string &, size_t, int, std::vector<uint8_t> &out) {
  out.clear();
  last_error_ = kNotYet;
  return false;
}
std::string Lens::cmd(const std::string &, int) { return {}; }
std::string Lens::value(const std::string &) { return {}; }
