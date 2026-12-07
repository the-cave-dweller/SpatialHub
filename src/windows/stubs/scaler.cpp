/* Windows stub for M0 of docs/PORT-WINDOWS.md: the seam links and says "not available" until the real implementation lands. */
#include "scaler.h"

Scaler::~Scaler() { close(); }
std::string Scaler::findDevice() { return {}; }
bool Scaler::open(const std::string &) {
  last_error_ = "the monitor's 3D switch is not implemented on Windows yet";
  return false;
}
void Scaler::close() { fd_ = -1; }
bool Scaler::set3d(bool, int *status, int *host_status) {
  if (status) *status = -1;
  if (host_status) *host_status = -1;
  last_error_ = "the monitor's 3D switch is not implemented on Windows yet";
  return false;
}
