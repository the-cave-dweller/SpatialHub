/* vm_device_bridge.h — (3.6.2) SpatialHub's side of vm-device-bridge, the separate program that lets the pads on this PC
   play in a Guesthouse Windows VM (https://github.com/the-cave-dweller/vm-device-bridge, GPL-2.0-or-later). The bridge
   needs nothing of SpatialHub, and SpatialHub needs nothing of it: without it every call here is a quiet no-op and the
   hub behaves as before. No code of the bridge is in SpatialHub; this speaks the text protocol of its local socket, as
   its README documents it:

     client -> bridge   hub panel=0|1 viewer=MACHINE|- game=MACHINE|-    what the hub does, again whenever it changes
                        guide hold=MS                                     Windows' Xbox button, pressed for the hub
                        status                                            ask for the status line
     bridge -> client   status state=off|booting|ready|forwarding notice=NOTICE pads=N machine=M focus=0|1 forward=0|1|?

   Link, for the service (serve): connects to $XDG_RUNTIME_DIR/vm-device-bridge.sock (again every 2 s while it is
   missing), sends the hub line on every change and after each reconnect, and reads the status lines. While the bridge has
   the VM ready and the active window is the machine's Guesthouse window, that window counts as the game in front. What
   the hub said goes away with the connection, so a crashed service never holds the pads back.

   One-shot calls, for the panel: the wheel's «Botón Xbox en Windows» (sendGuideTap), the settings row's status
   (queryStatus), whether the row shows at all (relevant), and the vm_pad key in the bridge's own settings file
   ($XDG_CONFIG_HOME/vm-device-bridge/bridge.conf), which the bridge reads again by itself (readSettings, writeMode).

   Linux only, header only. Test: tools/test_vm_device_bridge.cpp */
#pragma once

#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <iterator>
#include <poll.h>
#include <sstream>
#include <string>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#include <vector>

namespace vmbridge {

enum class Mode { kAuto, kAlways, kOff };
enum class State { kOff, kBooting, kReady, kForwarding };
enum class Notice { kNone, kDisabled, kStarting, kReady, kMissingBridge, kGuestError, kPadTaken };

inline constexpr uint16_t kDefaultPort = 43241;
inline constexpr const char *kScreenAppId = "io.github.xnixy.Guesthouse.Screen";

/* the bridge's settings that the panel shows (its file has more keys; they are kept as they are) */
struct Settings {
  Mode mode = Mode::kAuto;
  std::string machine = "w11";
  uint16_t port = kDefaultPort;
};

struct Status {
  State state = State::kOff;
  Notice notice = Notice::kNone;
  int pads = 0;
  std::string machine;   /* empty when the line did not say */
  bool focus = false;    /* the bridge's focus rule holds (the machine's window, or the hub's viewer or game shows it) */
  int forward = -1;      /* QEMU has the port forward: -1 unknown, 0 no, 1 yes */
};

/* what the hub tells the bridge */
struct HubState {
  bool panelOpen = false;     /* the hub owns the pads (its panel, or a grab of serve's own): Windows gets them released */
  std::string viewerMachine;  /* our viewer is in front showing this machine */
  std::string gameMachine;    /* a VM game the hub started runs on this machine */
  bool operator==(const HubState &o) const {
    return panelOpen == o.panelOpen && viewerMachine == o.viewerMachine && gameMachine == o.gameMachine;
  }
};

inline const char *modeWord(Mode m) { return m == Mode::kAlways ? "always" : m == Mode::kOff ? "off" : "auto"; }

/* 1..64 of [A-Za-z0-9._-], as the bridge and Guesthouse name machines */
inline bool validMachine(const std::string &name) {
  if (name.empty() || name.size() > 64) return false;
  for (char c : name)
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-'))
      return false;
  return true;
}

inline std::string envOr(const char *name, const std::string &fallback) {
  const char *v = std::getenv(name);
  return v && *v ? std::string(v) : fallback;
}

inline std::string socketPath() {
  return envOr("XDG_RUNTIME_DIR", "/run/user/" + std::to_string(::getuid())) + "/vm-device-bridge.sock";
}

inline std::string settingsPath() {
  return envOr("XDG_CONFIG_HOME", envOr("HOME", "") + "/.config") + "/vm-device-bridge/bridge.conf";
}

inline std::string hubLine(const HubState &h) {
  return std::string("hub panel=") + (h.panelOpen ? "1" : "0") +
         " viewer=" + (validMachine(h.viewerMachine) ? h.viewerMachine : std::string("-")) +
         " game=" + (validMachine(h.gameMachine) ? h.gameMachine : std::string("-")) + "\n";
}

inline std::string guideLine(uint16_t holdMs) {
  if (holdMs < 1) holdMs = 1;
  if (holdMs > 2000) holdMs = 2000;
  return "guide hold=" + std::to_string(holdMs) + "\n";
}

/* "status k=v ...". Only the head is checked: the bridge ships apart from SpatialHub, so a newer one may send a state, a
   notice or a key this version does not know, or a value out of today's range. Such a word leaves its field at the
   default and the rest of the line still counts; refusing the line would leave the link without any status at all. */
inline bool parseStatusLine(const std::string &line, Status *out) {
  std::istringstream in(line);
  std::string word;
  if (!(in >> word) || word != "status") return false;
  Status s;
  while (in >> word) {
    const size_t eq = word.find('=');
    if (eq == std::string::npos || eq == 0) continue;
    const std::string k = word.substr(0, eq), v = word.substr(eq + 1);
    if (k == "state") {
      if (v == "off") s.state = State::kOff;
      else if (v == "booting") s.state = State::kBooting;
      else if (v == "ready") s.state = State::kReady;
      else if (v == "forwarding") s.state = State::kForwarding;
    } else if (k == "notice") {
      static const char *const words[] = {"none", "disabled", "starting", "ready", "missing-bridge", "guest-error",
                                          "pad-taken"};
      for (int i = 0; i < 7; i++)
        if (v == words[i]) s.notice = Notice(i);   /* unknown: stays kNone */
    } else if (k == "pads") {
      char *end = nullptr;
      const long n = std::strtol(v.c_str(), &end, 10);
      if (!v.empty() && !*end && n >= 0 && n <= 16) s.pads = int(n);
    } else if (k == "machine") {
      if (validMachine(v)) s.machine = v;
    } else if (k == "focus") {
      if (v == "0" || v == "1") s.focus = v == "1";
    } else if (k == "forward") {
      if (v == "0" || v == "1" || v == "?") s.forward = v == "?" ? -1 : v == "1" ? 1 : 0;
    }
  }
  *out = s;
  return true;
}

inline std::string trimmed(const std::string &s) {
  const size_t a = s.find_first_not_of(" \t\r");
  if (a == std::string::npos) return std::string();
  const size_t b = s.find_last_not_of(" \t\r\n");
  return s.substr(a, b - a + 1);
}

/* the keys the panel needs from the bridge's file; anything else is the bridge's business */
inline Settings parseSettings(const std::string &text) {
  Settings s;
  std::istringstream in(text);
  for (std::string line; std::getline(in, line);) {
    line = trimmed(line);
    if (line.empty() || line[0] == '#') continue;
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string k = trimmed(line.substr(0, eq)), v = trimmed(line.substr(eq + 1));
    if (k == "vm_pad") {
      if (v == "auto") s.mode = Mode::kAuto;
      else if (v == "always") s.mode = Mode::kAlways;
      else if (v == "off") s.mode = Mode::kOff;
    } else if (k == "vm_pad_machine") {
      if (validMachine(v)) s.machine = v;
    } else if (k == "vm_pad_port") {
      char *end = nullptr;
      const long p = std::strtol(v.c_str(), &end, 10);
      if (!v.empty() && !*end && p >= 1 && p <= 65535) s.port = uint16_t(p);
    }
  }
  return s;
}

/* the file with vm_pad set to `mode`: its first vm_pad line replaced, later ones dropped, every other line kept */
inline std::string withMode(const std::string &text, Mode mode) {
  std::string out;
  bool done = false;
  std::istringstream in(text);
  for (std::string line; std::getline(in, line);) {
    const std::string t = trimmed(line);
    const size_t eq = t.find('=');
    if (!t.empty() && t[0] != '#' && eq != std::string::npos && trimmed(t.substr(0, eq)) == "vm_pad") {
      if (!done) out += std::string("vm_pad = ") + modeWord(mode) + "\n";
      done = true;
      continue;
    }
    out += line + "\n";
  }
  if (!done) out += std::string("vm_pad = ") + modeWord(mode) + "\n";
  return out;
}

/* the machine of a Show Screen window, from its process: `guesthouse-screen [options] MACHINE` */
inline std::string screenMachineOfCommand(const std::string &cmdline) {
  std::vector<std::string> args;
  size_t at = 0;
  while (at < cmdline.size()) {
    const size_t end = cmdline.find('\0', at);
    args.push_back(cmdline.substr(at, end == std::string::npos ? std::string::npos : end - at));
    if (end == std::string::npos) break;
    at = end + 1;
  }
  if (args.empty()) return std::string();
  const size_t slash = args[0].rfind('/');
  if (args[0].compare(slash == std::string::npos ? 0 : slash + 1, std::string::npos, "guesthouse-screen") != 0)
    return std::string();
  for (size_t k = 1; k < args.size(); k++) {
    if (args[k].empty() || args[k][0] == '-') continue;
    return validMachine(args[k]) ? args[k] : std::string();
  }
  return std::string();
}

inline std::string screenMachine(long pid, const std::string &procRoot = "/proc") {
  if (pid <= 0) return std::string();
  std::ifstream f(procRoot + "/" + std::to_string(pid) + "/cmdline", std::ios::binary);
  std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  if (text.size() > 4096) text.resize(4096);
  return screenMachineOfCommand(text);
}

/* the window is one of Guesthouse's for that machine: its Show Screen (any Show Screen while its machine is unknown) or an
   app window guesthouse-MACHINE-PROGRAM */
inline bool guesthouseWindow(const std::string &appId, const std::string &screenMachine, const std::string &machine) {
  if (appId == kScreenAppId) return screenMachine.empty() || machine.empty() || screenMachine == machine;
  if (machine.empty()) return false;
  const std::string prefix = "guesthouse-" + machine + "-";
  return appId.size() > prefix.size() && appId.compare(0, prefix.size(), prefix) == 0;
}

/* the VM's window counts as the game in front: the bridge has the VM ready and its focus rule holds for that window */
inline bool vmInFront(const Status &s, const std::string &appId, const std::string &screenMachine) {
  if (s.state != State::kReady && s.state != State::kForwarding) return false;
  return s.focus && guesthouseWindow(appId, screenMachine, s.machine);
}

inline int connectTo(const std::string &path) {
  sockaddr_un a{};
  a.sun_family = AF_UNIX;
  if (path.empty() || path.size() >= sizeof a.sun_path) return -1;
  std::memcpy(a.sun_path, path.c_str(), path.size());
  const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
  if (fd < 0) return -1;
  if (::connect(fd, reinterpret_cast<sockaddr *>(&a), sizeof a) != 0) {
    ::close(fd);
    return -1;
  }
  return fd;
}

inline bool sendLine(int fd, const std::string &line) {
  return ::send(fd, line.data(), line.size(), MSG_NOSIGNAL | MSG_DONTWAIT) == ssize_t(line.size());
}

class Link {
 public:
  Link() = default;
  Link(const Link &) = delete;
  Link &operator=(const Link &) = delete;
  ~Link() { close(); }
  void setSocketPath(const std::string &path) { path_ = path; }   /* tests */

  /* every loop of the service; never blocks */
  void step(double now, const HubState &hub) {
    if (fd_ < 0) {
      if (now < nextConnect_) return;
      nextConnect_ = now + 2.0;
      fd_ = connectTo(path_.empty() ? socketPath() : path_);
      if (fd_ < 0) return;
      sent_ = statusSeen_ = false;
    }
    if (!sent_ || !(hub == lastSent_)) {
      if (!sendLine(fd_, hubLine(hub))) return close();
      sent_ = true;
      lastSent_ = hub;
    }
    char buf[1024];
    for (;;) {
      const ssize_t n = ::recv(fd_, buf, sizeof buf, 0);
      if (n > 0) {
        in_.append(buf, size_t(n));
        if (in_.size() > 4096) return close();   /* a bridge that never ends a line */
        continue;
      }
      if (n < 0 && errno == EINTR) continue;
      if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK)) return close();
      break;
    }
    for (size_t nl; (nl = in_.find('\n')) != std::string::npos;) {
      Status s;
      if (parseStatusLine(in_.substr(0, nl), &s)) status_ = s, statusSeen_ = true;
      in_.erase(0, nl + 1);
    }
  }

  bool connected() const { return fd_ >= 0 && statusSeen_; }
  const Status &status() const { return status_; }
  /* appId and pid of the active window */
  bool vmInFront(const std::string &appId, uint32_t pid) const {
    return connected() && vmbridge::vmInFront(status_, appId, screenMachineOf(appId, pid));
  }
  /* the window is one of Guesthouse's for the bridge's machine, whatever the bridge's state */
  bool showsVm(const std::string &appId, uint32_t pid) const {
    return connected() && guesthouseWindow(appId, screenMachineOf(appId, pid), status_.machine);
  }
  /* the bridge forwards right now (vm_pad = always, or our viewer showing the VM): the pads are Windows', so they must not
     also be the desktop's mouse */
  bool padsInVm() const { return connected() && status_.state == State::kForwarding; }

 private:
  void close() {
    if (fd_ >= 0) ::close(fd_);
    fd_ = -1;
    sent_ = statusSeen_ = false;
    in_.clear();
    status_ = Status();
  }
  std::string screenMachineOf(const std::string &appId, uint32_t pid) const {
    if (appId != kScreenAppId) return std::string();
    if (pid != screenPid_) screenPid_ = pid, screenMachine_ = screenMachine(long(pid));
    return screenMachine_;
  }
  int fd_ = -1;
  std::string path_;
  double nextConnect_ = 0;
  bool sent_ = false, statusSeen_ = false;
  HubState lastSent_;
  std::string in_;
  Status status_;
  mutable uint32_t screenPid_ = 0;
  mutable std::string screenMachine_;
};

/* the wheel's «Botón Xbox en Windows»: the pad's own Guide never reaches Windows, so the hub asks the bridge for it */
inline bool sendGuideTap(uint16_t holdMs, std::string *error, const std::string &path = std::string()) {
  const int fd = connectTo(path.empty() ? socketPath() : path);
  if (fd < 0) {
    if (error) *error = "vm-device-bridge is not running";
    return false;
  }
  const bool ok = sendLine(fd, guideLine(holdMs));
  if (!ok && error) *error = std::string("send: ") + std::strerror(errno);
  ::close(fd);
  return ok;
}

/* the bridge's status, waiting at most timeoutMs; false when it is not running */
inline bool queryStatus(Status *out, int timeoutMs, const std::string &path = std::string()) {
  const int fd = connectTo(path.empty() ? socketPath() : path);
  if (fd < 0) return false;
  sendLine(fd, "status\n");
  std::string in;
  bool ok = false;
  for (int waited = 0; waited <= timeoutMs && !ok;) {
    pollfd p{fd, POLLIN, 0};
    const int slice = timeoutMs - waited < 10 ? timeoutMs - waited : 10;
    if (::poll(&p, 1, slice < 0 ? 0 : slice) > 0) {
      char buf[512];
      const ssize_t n = ::recv(fd, buf, sizeof buf, 0);
      if (n <= 0) break;
      in.append(buf, size_t(n));
      for (size_t nl; !ok && (nl = in.find('\n')) != std::string::npos;) {
        ok = parseStatusLine(in.substr(0, nl), out);
        in.erase(0, nl + 1);
      }
    }
    waited += slice > 0 ? slice : 1;
  }
  ::close(fd);
  return ok;
}

/* the settings row makes sense here: the bridge runs or is installed, or a Guesthouse machine exists */
inline bool relevant() {
  struct stat st {};
  if (::stat(socketPath().c_str(), &st) == 0) return true;
  const std::string data = envOr("XDG_DATA_HOME", envOr("HOME", "") + "/.local/share") + "/guesthouse/machines";
  if (DIR *d = ::opendir(data.c_str())) {
    bool any = false;
    while (dirent *e = ::readdir(d))
      if (e->d_name[0] != '.' && ::stat((data + "/" + e->d_name).c_str(), &st) == 0 && S_ISDIR(st.st_mode)) any = true;
    ::closedir(d);
    if (any) return true;
  }
  std::stringstream dirs(envOr("PATH", ""));
  for (std::string dir; std::getline(dirs, dir, ':');)
    if (!dir.empty() && ::access((dir + "/vm-device-bridge").c_str(), X_OK) == 0) return true;
  return false;
}

inline Settings readSettings(const std::string &path = std::string()) {
  std::ifstream f(path.empty() ? settingsPath() : path);
  std::stringstream s;
  s << f.rdbuf();
  return parseSettings(s.str());
}

/* sets vm_pad in the bridge's file and keeps its other lines; the bridge notices the change within a second */
inline bool writeMode(Mode mode, std::string *error, const std::string &path = std::string()) {
  const std::string file = path.empty() ? settingsPath() : path;
  std::string text;
  {
    std::ifstream f(file);
    std::stringstream s;
    s << f.rdbuf();
    text = s.str();
  }
  const size_t slash = file.rfind('/');
  if (slash == std::string::npos) {
    if (error) *error = "bad settings path " + file;
    return false;
  }
  const std::string dir = file.substr(0, slash);
  if (::mkdir(dir.c_str(), 0700) != 0 && errno != EEXIST) {
    ::mkdir(dir.substr(0, dir.rfind('/')).c_str(), 0700);   /* $XDG_CONFIG_HOME itself may be missing */
    if (::mkdir(dir.c_str(), 0700) != 0 && errno != EEXIST) {
      if (error) *error = "cannot make " + dir + ": " + std::strerror(errno);
      return false;
    }
  }
  const std::string tmp = file + ".new";
  {
    std::ofstream f(tmp, std::ios::trunc);
    f << withMode(text, mode);
    if (!f.good()) {
      if (error) *error = "cannot write " + tmp;
      return false;
    }
  }
  if (::rename(tmp.c_str(), file.c_str()) != 0) {
    if (error) *error = "cannot replace " + file + ": " + std::strerror(errno);
    ::unlink(tmp.c_str());
    return false;
  }
  return true;
}

}  // namespace vmbridge
