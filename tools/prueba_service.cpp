/* prueba_service.cpp — (v1.95) the service under any init system (src/service.h), without running anything.
   g++ -std=c++17 -O1 -Isrc tools/prueba_service.cpp -o /tmp/service && /tmp/service   */
#include "service.h"

#include <cstdio>

static int failures = 0;
#define CHECK(c, what)                                      \
  do {                                                      \
    const bool ok_ = (c);                                   \
    if (!ok_) ++failures;                                   \
    std::printf("%s  %s\n", ok_ ? "ok   " : "FAIL ", what); \
  } while (0)

using namespace service;

int main() {
  CHECK(kindOf(true, true, "") == Kind::Systemd, "systemd with its user manager: its unit, as always");
  CHECK(kindOf(false, false, "") == Kind::Own && kindOf(true, false, "") == Kind::Own && kindOf(false, true, "") == Kind::Own, "without one of the two, with the session");
  CHECK(kindOf(true, true, "own") == Kind::Own && kindOf(false, false, "systemd") == Kind::Systemd, "and the one that is asked for");
  CHECK(initName(true, false, "systemd") == "systemd" && initName(false, true, "init") == "OpenRC" && initName(false, false, "openrc-init") == "OpenRC" &&
            initName(false, false, "runit") == "runit" && initName(false, false, "dinit") == "dinit" && initName(false, false, "s6-svscan") == "s6" &&
            initName(false, false, "init") == "init",
        "the init systems by their name");
  const std::string entry = autostartText("/usr/local/bin/spatialhub");
  CHECK(entry.find("Exec=\"/usr/local/bin/spatialhub\" service run\n") != std::string::npos && entry.find("Type=Application") != std::string::npos, "the autostart entry uses the public executable");
  CHECK(execQuoted("/home/a b/100%/$x") == "\"/home/a b/100%%/\\$x\"", "a path with spaces and signs");
  const std::string off = autostartHidden(entry, true);
  CHECK(isHidden(off) && !isHidden(entry) && autostartHidden(off, false) == entry && autostartHidden(off, true) == off, "off and on again");
  CHECK(unitText("ExecStart=@BINDIR@/spatialhub serve # @BINDIR@", "/opt/bin") == "ExecStart=/opt/bin/spatialhub serve # /opt/bin", "the unit points to the public executable");
  CHECK(unitText("ExecStart=@BINDIR@/odysseyvk serve", "/opt/bin") == "ExecStart=/opt/bin/odysseyvk serve", "a legacy unit template keeps its executable name");
  CHECK(after(false, 0) == Next::End && after(false, 3) == Next::End, "it left on purpose, or said that this desktop cannot do it");
  CHECK(after(false, 1) == Next::Again && after(true, 0) == Next::Again && after(false, 127) == Next::Again, "it fell: again");
  const std::string kernel = "[    0.000000] Linux version\n[  100.500000] old\n[ 1000.250000] NVRM: Xid (PCI:0000:01:00): 13, name=Game, x\nno time\n[ab.1] bad\n[ 1001.000000] last";
  const std::vector<std::string> last = since(kernel, 1010.0, 12.0);
  CHECK(last.size() == 2 && last[0].find("Xid") != std::string::npos && last[1].find("last") != std::string::npos, "the kernel's messages of the last seconds");
  CHECK(since(kernel, 1010.0, 2000.0).size() == 4 && since("", 10.0, 10.0).empty(), "all of them, and none");
  std::printf("%s\n", failures ? "THERE ARE FAILURES" : "all ok");
  return failures ? 1 : 0;
}
