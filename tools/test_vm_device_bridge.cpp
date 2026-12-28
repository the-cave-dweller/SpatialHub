/* test_vm_device_bridge.cpp — (3.6.2) src/vm_device_bridge.h, SpatialHub's side of vm-device-bridge's local socket, against a
   stand-in bridge on a socket in a private temporary folder: the hub line on change and after a reconnect, the status lines,
   the VM's window as the game in front, the wheel's Guide press, the status query, a bridge that goes away, the vm_pad key
   written into the bridge's file without touching its other lines, and when the settings row shows. Nothing real is
   touched: no bridge, no VM, no Guesthouse, and the environment points at the temporary folder.
   g++ -std=c++17 -O1 -Isrc tools/test_vm_device_bridge.cpp -o /tmp/test_vm_device_bridge && /tmp/test_vm_device_bridge */
#include "vm_device_bridge.h"

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(c)                                                                     \
  do {                                                                               \
    if (!(c)) std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c), failures++; \
  } while (0)

/* the bridge's side, as small as it gets: one listening socket, its clients, the lines they sent */
struct StandIn {
  int listenFd = -1;
  std::vector<int> clients;
  std::vector<std::string> lines;
  std::string pending, status = "status state=ready notice=ready pads=2 machine=w11 focus=1 forward=1\n";

  explicit StandIn(const std::string &path) {
    ::unlink(path.c_str());
    listenFd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    std::snprintf(a.sun_path, sizeof a.sun_path, "%s", path.c_str());
    ::bind(listenFd, reinterpret_cast<sockaddr *>(&a), sizeof a);
    ::listen(listenFd, 8);
  }
  ~StandIn() {
    for (int c : clients) ::close(c);
    if (listenFd >= 0) ::close(listenFd);
  }
  /* accepts, sends the status to new clients, reads what came; a "status" line gets the status back */
  void pump() {
    for (int c; (c = ::accept4(listenFd, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC)) >= 0;) {
      clients.push_back(c);
      ::send(c, status.data(), status.size(), MSG_NOSIGNAL);
    }
    for (int c : clients) {
      char buf[512];
      for (ssize_t n; (n = ::recv(c, buf, sizeof buf, 0)) > 0;) pending.append(buf, size_t(n));
      for (size_t nl; (nl = pending.find('\n')) != std::string::npos;) {
        const std::string line = pending.substr(0, nl);
        pending.erase(0, nl + 1);
        lines.push_back(line);
        if (line == "status") ::send(c, status.data(), status.size(), MSG_NOSIGNAL);
      }
    }
  }
  void say(const std::string &line) {
    status = line;
    for (int c : clients) ::send(c, line.data(), line.size(), MSG_NOSIGNAL);
  }
  size_t count(const std::string &line) const {
    size_t n = 0;
    for (const std::string &l : lines) n += l == line;
    return n;
  }
};

/* a command line as /proc/PID/cmdline has it: NUL after each word */
static std::string commandLine(const std::vector<std::string> &words) {
  std::string out;
  for (const std::string &w : words) out += w + '\0';
  return out;
}

static void testLines() {
  using namespace vmbridge;
  HubState h;
  CHECK(hubLine(h) == "hub panel=0 viewer=- game=-\n");
  h.panelOpen = true;
  h.viewerMachine = "w11";
  h.gameMachine = "bad name";   /* never sent as it is */
  CHECK(hubLine(h) == "hub panel=1 viewer=w11 game=-\n");
  CHECK(guideLine(150) == "guide hold=150\n" && guideLine(0) == "guide hold=1\n" && guideLine(9000) == "guide hold=2000\n");

  Status s;
  CHECK(parseStatusLine("status state=forwarding notice=ready pads=3 machine=w11 focus=1 forward=1", &s));
  CHECK(s.state == State::kForwarding && s.notice == Notice::kReady && s.pads == 3 && s.machine == "w11" && s.focus &&
        s.forward == 1);
  CHECK(parseStatusLine("status state=off notice=none pads=0 focus=0 forward=? newer=thing", &s));   /* unknown keys pass */
  CHECK(s.state == State::kOff && s.machine.empty() && s.forward == -1);
  CHECK(parseStatusLine("status state=ready notice=pad-taken pads=1 forward=0", &s) && s.notice == Notice::kPadTaken &&
        s.forward == 0);
  CHECK(parseStatusLine("status notice=missing-bridge", &s) && s.notice == Notice::kMissingBridge);
  CHECK(parseStatusLine("status notice=guest-error", &s) && s.notice == Notice::kGuestError);
  /* a newer bridge's words: the field keeps its default and the line still reads */
  CHECK(parseStatusLine("status state=ready notice=sensor-busy pads=2 machine=w11 focus=1 forward=1", &s) &&
        s.state == State::kReady && s.notice == Notice::kNone && s.pads == 2 && s.machine == "w11" && s.focus);
  CHECK(parseStatusLine("status state=sleeping notice=ready pads=99", &s) && s.state == State::kOff &&
        s.notice == Notice::kReady && s.pads == 0);
  CHECK(parseStatusLine("status machine=a/b focus=yes forward=maybe =1 flag", &s) && s.machine.empty() && !s.focus &&
        s.forward == -1);
  CHECK(!parseStatusLine("hub panel=1", &s) && !parseStatusLine("", &s) && !parseStatusLine("statusx state=ready", &s));
}

static void testSettings() {
  using namespace vmbridge;
  Settings c = parseSettings("# mine\nvm_pad = always\nvm_pad_machine = w10\nvm_pad_port = 50000\nvm_pad_generic = 1\n");
  CHECK(c.mode == Mode::kAlways && c.machine == "w10" && c.port == 50000);
  c = parseSettings("vm_pad = maybe\nvm_pad_machine = bad name\nvm_pad_port = 70000\n");
  CHECK(c.mode == Mode::kAuto && c.machine == "w11" && c.port == kDefaultPort);
  CHECK(parseSettings("").mode == Mode::kAuto);
  /* only vm_pad changes: comments, other keys and their order stay; a second vm_pad line goes */
  CHECK(withMode("# mine\nvm_pad_machine = w10\nvm_pad = always\nvm_pad_port = 50000\nvm_pad=auto\n", Mode::kOff) ==
        "# mine\nvm_pad_machine = w10\nvm_pad = off\nvm_pad_port = 50000\n");
  CHECK(withMode("", Mode::kAlways) == "vm_pad = always\n");
  CHECK(withMode("# vm_pad = off\n", Mode::kAuto) == "# vm_pad = off\nvm_pad = auto\n");   /* a comment is not the key */
}

static void testWindows(const fs::path &root) {
  using namespace vmbridge;
  const std::string cmd = commandLine({"/usr/bin/guesthouse-screen", "--fullscreen", "w11"});
  CHECK(screenMachineOfCommand(cmd) == "w11");
  CHECK(screenMachineOfCommand(commandLine({"guesthouse-screen"})).empty());
  CHECK(screenMachineOfCommand(commandLine({"/usr/bin/other", "w11"})).empty());
  CHECK(screenMachineOfCommand(commandLine({"guesthouse-screen", "../x"})).empty());
  CHECK(screenMachineOfCommand(commandLine({"/opt/not-guesthouse-screen", "w11"})).empty());
  /* from a /proc of our own */
  fs::create_directories(root / "proc/4242");
  std::ofstream(root / "proc/4242/cmdline", std::ios::binary) << cmd;
  CHECK(screenMachine(4242, (root / "proc").string()) == "w11" && screenMachine(4243, (root / "proc").string()).empty());

  CHECK(guesthouseWindow(kScreenAppId, "w11", "w11") && !guesthouseWindow(kScreenAppId, "w10", "w11"));
  CHECK(guesthouseWindow(kScreenAppId, "", "w11"));   /* its machine unknown: any Show Screen */
  CHECK(guesthouseWindow("guesthouse-w11-notepad", "", "w11") && !guesthouseWindow("guesthouse-w11-", "", "w11"));
  CHECK(!guesthouseWindow("guesthouse-w10-notepad", "", "w11") && !guesthouseWindow("org.kde.konsole", "", "w11"));
  Status s;
  s.state = State::kReady;
  s.focus = true;
  s.machine = "w11";
  CHECK(vmInFront(s, "guesthouse-w11-notepad", ""));
  s.focus = false;   /* vm_pad = off, or the bridge's rule does not hold */
  CHECK(!vmInFront(s, "guesthouse-w11-notepad", ""));
  s.focus = true;
  s.state = State::kBooting;
  CHECK(!vmInFront(s, "guesthouse-w11-notepad", ""));
}

static void testLink(const fs::path &root) {
  using namespace vmbridge;
  const std::string sock = (root / "b.sock").string();
  Link link;
  link.setSocketPath(sock);
  HubState hub;
  /* no bridge: nothing happens, nothing is held */
  link.step(0.0, hub);
  CHECK(!link.connected() && !link.padsInVm() && !link.vmInFront("guesthouse-w11-notepad", 0));
  link.step(1.0, hub);   /* not tried again before 2 s */

  auto stand = std::make_unique<StandIn>(sock);
  link.step(1.5, hub);
  CHECK(!link.connected());   /* still waiting for the retry */
  link.step(2.1, hub);
  stand->pump();
  link.step(2.2, hub);
  CHECK(link.connected() && link.status().state == State::kReady && link.status().machine == "w11");
  CHECK(stand->count("hub panel=0 viewer=- game=-") == 1);
  CHECK(link.vmInFront("guesthouse-w11-notepad", 0) && !link.vmInFront("org.kde.dolphin", 0) && !link.padsInVm());
  CHECK(link.showsVm("guesthouse-w11-notepad", 0) && !link.showsVm("guesthouse-w10-x", 0));
  /* the same state is not sent again; a change is */
  link.step(2.3, hub);
  stand->pump();
  CHECK(stand->lines.size() == 1);
  hub.panelOpen = true;
  link.step(2.4, hub);
  stand->pump();
  CHECK(stand->count("hub panel=1 viewer=- game=-") == 1);
  stand->say("status state=forwarding notice=ready pads=2 machine=w11 focus=1 forward=1\n");
  link.step(2.5, hub);
  CHECK(link.padsInVm());
  /* the bridge goes away: everything falls back, and it is found again with the state said once more */
  stand.reset();
  link.step(2.6, hub);
  CHECK(!link.connected() && !link.padsInVm() && !link.vmInFront("guesthouse-w11-notepad", 0));
  stand = std::make_unique<StandIn>(sock);
  link.step(5.0, hub);
  stand->pump();
  link.step(5.1, hub);
  CHECK(link.connected() && stand->count("hub panel=1 viewer=- game=-") == 1);

  /* a newer bridge whose first line has a notice and a key this version does not know still connects the link */
  {
    const std::string sock2 = (root / "b2.sock").string();
    StandIn newer(sock2);
    newer.status = "status state=ready notice=sensor-busy pads=1 machine=w11 focus=1 forward=1 sensors=2\n";
    Link link2;
    link2.setSocketPath(sock2);
    HubState idle;
    link2.step(0.0, idle);
    newer.pump();
    link2.step(0.1, idle);
    CHECK(link2.connected() && link2.status().notice == Notice::kNone && link2.status().state == State::kReady);
    CHECK(link2.vmInFront("guesthouse-w11-notepad", 0));
  }

  /* one-shot calls */
  std::string error;
  CHECK(sendGuideTap(150, &error, sock));
  stand->pump();
  CHECK(stand->count("guide hold=150") == 1);
  CHECK(!sendGuideTap(150, &error, (root / "none.sock").string()) && error == "vm-device-bridge is not running");
  Status s;
  CHECK(!queryStatus(&s, 30, (root / "none.sock").string()));
}

/* queryStatus needs an answer while it waits: a stand-in in a child process */
static void testQuery(const fs::path &root) {
  const std::string sock = (root / "q.sock").string();
  const pid_t child = ::fork();
  if (child == 0) {
    StandIn stand(sock);
    stand.status = "status state=ready notice=starting pads=1 machine=w11 focus=0 forward=0\n";
    for (int i = 0; i < 400; i++) {
      stand.pump();
      ::usleep(5000);
    }
    std::_Exit(0);
  }
  vmbridge::Status s;
  bool ok = false;
  for (int i = 0; i < 100 && !ok; i++) {
    ::usleep(10000);
    ok = vmbridge::queryStatus(&s, 200, sock);
  }
  CHECK(ok && s.state == vmbridge::State::kReady && s.notice == vmbridge::Notice::kStarting && s.forward == 0);
  ::kill(child, SIGTERM);
  int st = 0;
  ::waitpid(child, &st, 0);
}

static void testFiles(const fs::path &root) {
  using namespace vmbridge;
  ::setenv("XDG_CONFIG_HOME", (root / "config").c_str(), 1);
  ::setenv("XDG_RUNTIME_DIR", (root / "run").c_str(), 1);
  ::setenv("XDG_DATA_HOME", (root / "data").c_str(), 1);
  ::setenv("PATH", (root / "bin").c_str(), 1);
  CHECK(settingsPath() == (root / "config/vm-device-bridge/bridge.conf").string());
  CHECK(socketPath() == (root / "run/vm-device-bridge.sock").string());
  /* the config folder itself may be missing */
  std::string error;
  CHECK(writeMode(Mode::kOff, &error) && readSettings().mode == Mode::kOff);
  std::ofstream(settingsPath()) << "# mine\nvm_pad_machine = w10\nvm_pad = always\nvm_pad_port = 50000\n";
  CHECK(writeMode(Mode::kAuto, &error));
  std::ifstream in(settingsPath());
  std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  CHECK(text == "# mine\nvm_pad_machine = w10\nvm_pad = auto\nvm_pad_port = 50000\n");
  CHECK(readSettings().machine == "w10" && readSettings().port == 50000);
  CHECK(!fs::exists(settingsPath() + ".new"));

  /* the row: nothing of the bridge or Guesthouse here, then each of the three reasons */
  CHECK(!relevant());
  fs::create_directories(root / "data/guesthouse/machines/w11");
  CHECK(relevant());
  fs::remove_all(root / "data");
  fs::create_directories(root / "bin");
  std::ofstream(root / "bin/vm-device-bridge") << "#!/bin/sh\n";
  CHECK(!relevant());   /* not executable */
  fs::permissions(root / "bin/vm-device-bridge", fs::perms::owner_all);
  CHECK(relevant());
  fs::remove(root / "bin/vm-device-bridge");
  fs::create_directories(root / "run");
  std::ofstream(root / "run/vm-device-bridge.sock") << "";
  CHECK(relevant());
}

int main() {
  char tmpl[] = "/tmp/vmbridge-test-XXXXXX";
  const char *dir = ::mkdtemp(tmpl);
  if (!dir) return 2;
  const fs::path root(dir);
  testLines();
  testSettings();
  testWindows(root);
  testLink(root);
  testQuery(root);
  testFiles(root);
  fs::remove_all(root);
  if (failures) {
    std::printf("%d failure(s)\n", failures);
    return 1;
  }
  std::printf("test_vm_device_bridge: all checks passed\n");
  return 0;
}
