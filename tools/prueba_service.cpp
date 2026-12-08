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
  // (2.6.29) what an earlier version wrote with the legacy commands
  const std::string program = "/usr/bin/spatialhub";
  CHECK(modernCommandLine("ExecStart=/usr/local/bin/odysseyvk serve", program) == "ExecStart=/usr/bin/spatialhub serve", "a legacy unit runs the current program");
  CHECK(modernCommandLine("Exec='/usr/local/bin/odysseyvk' service run", program) == "Exec='/usr/bin/spatialhub' service run" &&
            modernCommandLine("Exec=\"/opt/odysseyvk\" service run", program) == "Exec=\"/usr/bin/spatialhub\" service run",
        "a quoted autostart entry keeps its quotes");
  CHECK(modernCommandLine("Exec=odysseyvk-panel --juegos", program) == "Exec=spatialhub-panel --games" &&
            modernCommandLine("TryExec=odysseyvk-panel", program) == "TryExec=spatialhub-panel" &&
            modernCommandLine("Exec=odysseyvk-ajustes", program) == "Exec=spatialhub-workshop" &&
            modernCommandLine("Exec=odysseyvk play %f", program) == "Exec=spatialhub play %f" &&
            modernCommandLine("Exec=/usr/bin/odysseyvk ajustes", program) == "Exec=/usr/bin/spatialhub settings",
        "menu entries name the English commands");
  for (const char *same : {"Exec=spatialhub-panel --games", "ExecStart=/usr/bin/spatialhub serve", "Exec=firefox odysseyvk", "Name=odysseyvk",
                           "Icon=odysseyvk", "StartupWMClass=odysseyvk", "Exec=odysseyvk-priority"})
    CHECK(modernCommandLine(same, program) == same, same);
  CHECK(modernCommandText("[Unit]\nDescription=x\n[Service]\nExecStart=/usr/local/bin/odysseyvk serve\nRestart=on-failure\n", program) ==
            "[Unit]\nDescription=x\n[Service]\nExecStart=/usr/bin/spatialhub serve\nRestart=on-failure\n",
        "only the command line of a whole file changes");
  // (3.2.6) a menu entry left by an earlier source install, with the legacy icon
  CHECK(modernCommandText("[Desktop Entry]\nExec=spatialhub-panel\nIcon=odysseyvk\nStartupWMClass=odysseyvk\n", program) ==
            "[Desktop Entry]\nExec=spatialhub-panel\nIcon=spatialhub\nStartupWMClass=odysseyvk\n",
        "our own menu entry takes the current icon");
  CHECK(modernCommandText("Icon=spatialhub\nIcon=odysseyvk-teclado\n", program) == "Icon=spatialhub\nIcon=odysseyvk-teclado\n", "other icons stay");
  CHECK(autostartText(program).find("Icon=spatialhub\n") != std::string::npos, "the autostart entry names the current icon");
  CHECK(after(false, 0) == Next::End && after(false, 3) == Next::End, "it left on purpose, or said that this desktop cannot do it");
  CHECK(after(false, 1) == Next::Again && after(true, 0) == Next::Again && after(false, 127) == Next::Again, "it fell: again");
  const std::string kernel = "[    0.000000] Linux version\n[  100.500000] old\n[ 1000.250000] NVRM: Xid (PCI:0000:01:00): 13, name=Game, x\nno time\n[ab.1] bad\n[ 1001.000000] last";
  const std::vector<std::string> last = since(kernel, 1010.0, 12.0);
  CHECK(last.size() == 2 && last[0].find("Xid") != std::string::npos && last[1].find("last") != std::string::npos, "the kernel's messages of the last seconds");
  CHECK(since(kernel, 1010.0, 2000.0).size() == 4 && since("", 10.0, 10.0).empty(), "all of them, and none");
  std::printf("%s\n", failures ? "THERE ARE FAILURES" : "all ok");
  return failures ? 1 : 0;
}
