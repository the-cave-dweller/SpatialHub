/* Windows stub for M0 of docs/PORT-WINDOWS.md: the seam links and says "not available" until the real implementation lands. */
#include "ircam.h"

IrCam::~IrCam() { close(); }
std::vector<std::string> IrCam::findDevices(const std::string &) { return {}; }
bool IrCam::open(const std::string &) {
  last_error_ = "the IR camera is not implemented on Windows yet";
  return false;
}
void IrCam::close() { fd_ = -1; }
bool IrCam::getCur(int, int, std::vector<uint8_t> &) { return false; }
bool IrCam::setCur(int, int, const std::vector<uint8_t> &) { return false; }
