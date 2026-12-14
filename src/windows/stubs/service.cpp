/* service.cpp — (Windows, M8 of docs/PORT-WINDOWS.md) service.h until M7 brings `spatialhub service` from the HKCU Run key: no
   service manager to ask, and the programs the panel would start apart from it are started loose (plat::lanzarSuelto). */
#include "service.h"

#include "plataforma.h"

namespace service {
Kind kind() { return Kind::Own; }
std::string initNow() { return "windows"; }
bool active() { return false; }
bool enabled() { return false; }
bool start(std::string *err) {
  if (err) *err = "the Windows service comes with the installer (M7)";
  return false;
}
bool stop() { return false; }
bool restart(std::string *err) { return start(err); }
bool enable(bool, std::string *err) { return start(err); }
bool install(const std::string &, const std::string &, std::string *err) { return start(err); }
void removeFiles() {}
std::string logCommand(int, bool) { return {}; }
int run(const std::string &) { return 1; }
bool apart(const std::vector<std::string> &args, const std::string &, std::string *err) {
  if (args.empty() || !plat::lanzarSuelto(args)) {
    if (err) *err = "could not start it";
    return false;
  }
  return true;
}
std::string kernelSince(long) { return {}; }
std::vector<std::string> migrateLegacyCommands() { return {}; }
}  // namespace service
