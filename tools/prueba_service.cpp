/* prueba_service.cpp — (v1.95) the service under any init system (src/service.h), without running anything.
   g++ -std=c++17 -O1 -Isrc tools/prueba_service.cpp -o /tmp/service && /tmp/service .
   With the repository's folder as its argument it also compares the unit files of systemd/ with the program's text. */
#include "service.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <vector>

static std::string fileText(const std::string &path) {
  std::ifstream in(path);
  std::stringstream text;
  text << in.rdbuf();
  return text.str();
}

static int failures = 0;
#define CHECK(c, what)                                      \
  do {                                                      \
    const bool ok_ = (c);                                   \
    if (!ok_) ++failures;                                   \
    std::printf("%s  %s\n", ok_ ? "ok   " : "FAIL ", what); \
  } while (0)

using namespace service;

int main(int argc, char **argv) {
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
  /* (3.6.28) the unit that tells the session when the service stops at its start limit */
  CHECK(unitText(noticeUnitText(), "/usr/bin").find("\nExecStart=/bin/sh /usr/bin/../lib/odysseyvk/service-notice.sh /usr/bin/spatialhub\n") != std::string::npos &&
            noticeUnitText().find("Type=oneshot\n") != std::string::npos,
        "the notice unit runs the installation's script once, with the installation's program");
  /* a unit from an earlier install, as 3.6.26 wrote it */
  const std::string earlier = "[Unit]\nDescription=SpatialHub full-screen window watcher\nAfter=graphical-session.target\n\n[Service]\nType=simple\n"
                              "ExecStart=/usr/local/bin/spatialhub serve\nRestart=on-failure\nRestartSec=4\nRestartPreventExitStatus=3\n\n[Install]\n"
                              "WantedBy=graphical-session.target\n";
  const std::string limited = unitWithStartLimit(earlier);
  CHECK(limited == "[Unit]\nStartLimitIntervalSec=300\nStartLimitBurst=20\nOnFailure=odysseyvk-serve-notice.service\n" + earlier.substr(7),
        "a unit from an earlier install gets the start limit and the notice at the top of [Unit], and nothing else changes");
  CHECK(unitWithStartLimit(limited) == limited, "and a second time it is left as it is");
  const std::string own = "# mine\n[Unit]\nStartLimitBurst=5\nOnFailure=mine.service\n[Service]\nExecStart=/opt/bin/spatialhub serve\n";
  CHECK(unitWithStartLimit(own) == "# mine\n[Unit]\nStartLimitIntervalSec=300\nStartLimitBurst=5\nOnFailure=mine.service\n[Service]\nExecStart=/opt/bin/spatialhub serve\n",
        "the keys the user wrote stay with their values; only the missing one goes in");
  CHECK(unitWithStartLimit("[Unit]\n# StartLimitBurst=20 is in a comment\n[Service]\n").find("\nStartLimitBurst=20\n") != std::string::npos,
        "a key named in a comment does not count as written");
  CHECK(unitWithStartLimit("[Service]\nExecStart=/bin/true\n") == "[Service]\nExecStart=/bin/true\n", "a text with no [Unit] section is left alone");
  CHECK(unitBindir(earlier) == "/usr/local/bin" && unitBindir(own) == "/opt/bin", "the notice unit goes with the program the unit starts");
  CHECK(unitBindir("[Service]\nExecStart=-/opt/sh/bin/spatialhub serve\n") == "/opt/sh/bin" && unitBindir("[Service]\nExecStart=spatialhub serve\n").empty() &&
            unitBindir("[Unit]\n").empty(),
        "also past systemd's prefixes; a program with no path, or no ExecStart=, gives none");
  if (argc > 1) {
    const std::string repo = argv[1], service = fileText(repo + "/systemd/odysseyvk-serve.service");
    CHECK(!service.empty() && fileText(repo + "/systemd/" + kNoticeUnit) == noticeUnitText(), "the notice unit of systemd/ is the program's text");
    CHECK(unitWithStartLimit(service) == service, "the service's unit of systemd/ already has all three keys");
    CHECK(service.find("\nStartLimitIntervalSec=" + std::to_string(kStartLimitSeconds) + "\n") != std::string::npos &&
              service.find("\nStartLimitBurst=" + std::to_string(kStartLimitBurst) + "\n") != std::string::npos &&
              service.find(std::string("\nOnFailure=") + kNoticeUnit + "\n") != std::string::npos,
          "with the limit the program itself keeps and the notice unit's name");
  } else {
    std::printf("skip   no repository folder given: the unit files of systemd/ are not compared\n");
  }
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
  {
    /* (3.6.28) the start limit: a program that cannot even load ends at once and would be started every 4 seconds for ever */
    std::vector<double> starts;
    int allowed = 0;
    double t = 1000.0;
    for (; allowed < 100 && mayStart(starts, t); allowed++) t += kWaitSeconds;
    CHECK(allowed == kStartLimitBurst, "a start that fails at once, every 4 seconds: the burst and no more");
    CHECK(!mayStart(starts, t + 60.0), "still inside the interval a minute later: not started");
    CHECK(mayStart(starts, 1000.0 + kStartLimitSeconds + 0.5) && (int)starts.size() == kStartLimitBurst, "the interval after the first start: one more, the oldest forgotten");
    std::vector<double> slow;
    bool always = true;
    for (int i = 0; i < 200; i++) always = always && mayStart(slow, 1000.0 + i * 20.0);
    CHECK(always && (int)slow.size() <= kStartLimitBurst, "one that falls every 20 seconds (a compositor restarting now and then) is always started");
    std::vector<double> briefly;
    bool outage = true;
    for (int i = 0; i < 15; i++) outage = outage && mayStart(briefly, 500.0 + i * kWaitSeconds);
    CHECK(outage && mayStart(briefly, 5000.0) && briefly.size() == 1, "a minute without a compositor fits; much later the count starts over");
  }
  const std::string kernel = "[    0.000000] Linux version\n[  100.500000] old\n[ 1000.250000] NVRM: Xid (PCI:0000:01:00): 13, name=Game, x\nno time\n[ab.1] bad\n[ 1001.000000] last";
  const std::vector<std::string> last = since(kernel, 1010.0, 12.0);
  CHECK(last.size() == 2 && last[0].find("Xid") != std::string::npos && last[1].find("last") != std::string::npos, "the kernel's messages of the last seconds");
  CHECK(since(kernel, 1010.0, 2000.0).size() == 4 && since("", 10.0, 10.0).empty(), "all of them, and none");
  std::printf("%s\n", failures ? "THERE ARE FAILURES" : "all ok");
  return failures ? 1 : 0;
}
