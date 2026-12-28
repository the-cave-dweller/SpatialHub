/* lens_owner.h — (3.5.10) whether Linux holds a monitor's lens board, and so whether it may weave on that monitor.

   Weave belongs to whoever holds the lens board. A USB device is bound on one side only: when the board is passed to a
   virtual machine (QEMU detaches cdc_acm and claims its interfaces through usbfs), unplugged, or left without its driver,
   Linux cannot switch the lenticular lens, so a lattice woven here would never be seen right, or would land over the
   guest's own weave. Before 3.5.10 a missing board only logged a warning and the session kept weaving (session.cpp).
   Now the viewer refuses to start, a running 3D session closes, Full 3D yields that monitor and the UI says why; when the
   board comes back everything goes on as usual, without a restart.

   Everything is read from sysfs, from /dev's permission bits and from /proc's fd links (only to name who holds the board):
   nothing opens the board. The roots are parameters, so tools/test_lens_owner.cpp runs on fixture trees. */
#pragma once

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <string>
#include <unistd.h>
#include <vector>

namespace lensowner {

enum class State {
  Usable,       /* bound to cdc_acm, with a tty node this user may read and write */
  NoAccess,     /* the tty is there, but this user may not open it (no udev rule) */
  Claimed,      /* an interface is held through usbfs: QEMU passing it to a VM, or another user-space program */
  OtherDriver,  /* bound to a driver that is not cdc_acm (usbip-host, a vendor driver) */
  Unbound,      /* the device is there, but no driver holds its interfaces (or the tty node is not there yet) */
  Absent,       /* no USB device with the board's id */
};

/* one word per state, for the log and the hub file */
inline const char *word(State s) {
  switch (s) {
    case State::Usable: return "usable";
    case State::NoAccess: return "no_access";
    case State::Claimed: return "claimed";
    case State::OtherDriver: return "other_driver";
    case State::Unbound: return "unbound";
    case State::Absent: return "absent";
  }
  return "absent";
}

struct Report {
  State state = State::Absent;
  std::string device;   /* the sysfs name, "8-5.2.4.2" */
  std::string driver;   /* the driver seen on it: "cdc_acm", "usbfs", "usbip-host"; "" none */
  std::string tty;      /* "ttyACM0", when cdc_acm made one */
  int busnum = 0, devnum = 0;
  /* the usbfs node a process holds when it claims the board: "/dev/bus/usb/008/025" */
  std::string usbfsNode() const {
    if (busnum <= 0 || devnum <= 0) return {};
    char b[48];
    std::snprintf(b, sizeof b, "/dev/bus/usb/%03d/%03d", busnum, devnum);
    return b;
  }
};

namespace detail {

inline std::string firstLine(const std::filesystem::path &p) {
  std::ifstream f(p);
  std::string l;
  std::getline(f, l);
  while (!l.empty() && (l.back() == ' ' || l.back() == '\n' || l.back() == '\r' || l.back() == '\t')) l.pop_back();
  return l;
}

inline std::string lower(std::string s) {
  for (char &c : s) c = (char)((c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c);
  return s;
}

/* the name of the driver a sysfs node is bound to: the last part of its `driver` link; "" with none */
inline std::string driverOf(const std::filesystem::path &node) {
  std::error_code ec;
  const std::filesystem::path target = std::filesystem::read_symlink(node / "driver", ec);
  return ec ? std::string() : target.filename().string();
}

/* the lower the better: of several boards with the same id, the most usable one decides */
inline int rank(State s) { return (int)s; }

}  // namespace detail

/* One USB device of sysfs (`dev`, named `name`): its interfaces are its children named "<name>:<config>.<number>" */
inline Report lookDevice(const std::filesystem::path &dev, const std::string &name, const std::string &devRoot = "/dev") {
  namespace fs = std::filesystem;
  Report r;
  r.device = name;
  r.busnum = std::atoi(detail::firstLine(dev / "busnum").c_str());
  r.devnum = std::atoi(detail::firstLine(dev / "devnum").c_str());
  std::vector<fs::path> interfaces;
  std::error_code ec;
  for (const auto &e : fs::directory_iterator(dev, ec)) {
    const std::string child = e.path().filename().string();
    if (child.rfind(name + ":", 0) == 0) interfaces.push_back(e.path());
  }
  std::sort(interfaces.begin(), interfaces.end());
  bool usbfs = false, cdc = false;
  std::string other, tty;
  for (const fs::path &itf : interfaces) {
    const std::string driver = detail::driverOf(itf);
    if (driver == "usbfs") {
      usbfs = true;
    } else if (driver == "cdc_acm") {
      cdc = true;
      for (const auto &t : fs::directory_iterator(itf / "tty", ec))
        if (tty.empty() && t.path().filename().string().rfind("tty", 0) == 0) tty = t.path().filename().string();
    } else if (!driver.empty() && other.empty()) {
      other = driver;
    }
  }
  const std::string deviceDriver = detail::driverOf(dev);
  if (usbfs) {
    r.state = State::Claimed, r.driver = "usbfs";
  } else if (!deviceDriver.empty() && deviceDriver != "usb") {
    r.state = State::OtherDriver, r.driver = deviceDriver;   /* usbip-host binds the whole device */
  } else if (!other.empty() && !cdc) {
    r.state = State::OtherDriver, r.driver = other;
  } else if (!cdc || tty.empty()) {
    r.state = State::Unbound, r.driver = cdc ? "cdc_acm" : "";
  } else {
    r.driver = "cdc_acm", r.tty = tty;
    const std::string node = devRoot + "/" + tty;
    if (::access(node.c_str(), R_OK | W_OK) == 0) r.state = State::Usable;
    else r.state = errno == ENOENT ? State::Unbound : State::NoAccess;   /* udev has not made the node yet: a moment */
  }
  return r;
}

/* The board with that USB id ("354b:0116", as supported::UsbId::text writes it). Of several with the same id, the most
   usable. `usbRoot`: /sys/bus/usb/devices; `devRoot`: /dev */
inline Report look(const std::string &usbId, const std::string &usbRoot = "/sys/bus/usb/devices",
                   const std::string &devRoot = "/dev") {
  namespace fs = std::filesystem;
  const std::string wanted = detail::lower(usbId);
  Report best;
  bool found = false;
  std::error_code ec;
  for (const auto &e : fs::directory_iterator(usbRoot, ec)) {
    const std::string name = e.path().filename().string();
    if (name.find(':') != std::string::npos) continue;   /* an interface */
    const std::string id = detail::lower(detail::firstLine(e.path() / "idVendor")) + ":" +
                           detail::lower(detail::firstLine(e.path() / "idProduct"));
    if (id != wanted) continue;
    const Report r = lookDevice(e.path(), name, devRoot);
    if (!found || detail::rank(r.state) < detail::rank(best.state)) best = r;
    found = true;
  }
  return best;
}

/* Who holds a claimed board: the process with its usbfs node open, from /proc/PID/fd ("qemu-system-x86_64 (PID 4242)").
   "" when it is not claimed or it is not seen (another user's processes cannot be looked into) */
inline std::string holderOf(const Report &r, const std::string &procRoot = "/proc") {
  namespace fs = std::filesystem;
  const std::string node = r.usbfsNode();
  if (r.state != State::Claimed || node.empty()) return {};
  std::error_code ec;
  for (const auto &p : fs::directory_iterator(procRoot, ec)) {
    const std::string pid = p.path().filename().string();
    if (pid.empty() || !std::all_of(pid.begin(), pid.end(), [](char c) { return c >= '0' && c <= '9'; })) continue;
    std::error_code fdErr;
    for (const auto &fd : fs::directory_iterator(p.path() / "fd", fdErr)) {
      std::error_code linkErr;
      if (fs::read_symlink(fd.path(), linkErr).string() != node || linkErr) continue;
      const std::string comm = detail::firstLine(p.path() / "comm");
      return (comm.empty() ? std::string("PID ") + pid : comm + " (PID " + pid + ")");
    }
  }
  return {};
}

/* `SPATIALHUB_LENS_GATE=0` turns the gate off: weaving without the board on purpose, as before 3.5.10 */
inline bool gateEnabled() {
  const char *e = std::getenv("SPATIALHUB_LENS_GATE");
  return !(e && e[0] == '0');
}

/* The decision: Linux weaves on a monitor only while it holds that monitor's board. `noLens`: the viewer was told to leave
   the lens alone (`--no-lens`: ShaderHub's 2D sessions, tests in a compositor apart), so the board does not matter */
inline bool weaveAllowed(State s) { return s == State::Usable; }
inline bool weaveAllowed(State s, bool noLens, bool gateOn) { return noLens || !gateOn || weaveAllowed(s); }

/* The board seen in English, for the log: "8-5.2.4.2 claimed through usbfs" */
inline std::string describe(const Report &r) {
  const std::string where = r.device.empty() ? std::string("the board") : r.device;
  switch (r.state) {
    case State::Usable: return where + " on " + (r.tty.empty() ? std::string("cdc_acm") : "/dev/" + r.tty);
    case State::NoAccess: return where + ": /dev/" + r.tty + " cannot be opened by this user (udev rule missing?)";
    case State::Claimed: return where + " claimed through usbfs by another process (passed to a virtual machine?)";
    case State::OtherDriver: return where + " bound to " + r.driver + ", not cdc_acm";
    case State::Unbound: return where + " present but bound to no driver";
    case State::Absent: return "not in sysfs (is the monitor's USB-B cable missing, or the board passed to a virtual machine?)";
  }
  return where;
}

/* The service's view, looked at once a second for each board it is asked about. A board that leaves Linux is believed once it
   stays away `settle` seconds (cdc_acm binds a moment after the device shows up; QEMU unbinds, then claims), one that comes back
   at once. `latest` is the plain last reading, for not starting a session; `stable` is for closing one, and for telling */
class Tracker {
public:
  using Reader = std::function<Report(const std::string &usbId)>;
  struct Change {
    std::string usbId;
    State from = State::Usable, to = State::Usable;
    Report report;
  };

  explicit Tracker(Reader reader = {}, double every = 1.0, double settle = 2.0)
      : reader_(reader ? std::move(reader) : Reader([](const std::string &id) { return look(id); })), every_(every),
        settle_(settle) {}

  /* reads the board again if its last reading is older than `every` */
  void refresh(const std::string &usbId, double now) {
    Board &b = boards_[usbId];
    if (b.readAt > -1e300 && now - b.readAt < every_) return;
    b.readAt = now;
    b.latest = reader_(usbId);
    if (weaveAllowed(b.latest.state)) {
      b.awaySince = -1.0;
      settle(usbId, b, b.latest);
      return;
    }
    if (b.awaySince < 0.0) b.awaySince = now;
    if (now - b.awaySince >= settle_) settle(usbId, b, b.latest);
  }

  /* reads again every board asked about before. The other callers only look while a session or a candidate needs it, so a
     board that left while nothing was asking (the session it closed was reaped) would never be seen coming back */
  void refreshKnown(double now) {
    std::vector<std::string> ids;
    ids.reserve(boards_.size());
    for (const auto &b : boards_) ids.push_back(b.first);
    for (const std::string &id : ids) refresh(id, now);
  }

  const Report &latest(const std::string &usbId) const {
    static const Report none = assumed();
    const auto it = boards_.find(usbId);
    return it == boards_.end() ? none : it->second.latest;
  }
  State stable(const std::string &usbId) const {
    const auto it = boards_.find(usbId);
    return it == boards_.end() ? State::Usable : it->second.stable.state;
  }
  const Report &stableReport(const std::string &usbId) const {
    static const Report none = assumed();
    const auto it = boards_.find(usbId);
    return it == boards_.end() ? none : it->second.stable;
  }
  bool known(const std::string &usbId) const { return boards_.count(usbId) != 0; }
  /* the changes of the stable state since the last call, oldest first */
  std::vector<Change> take() {
    std::vector<Change> out;
    out.swap(changes_);
    return out;
  }

private:
  static Report assumed() {
    Report r;
    r.state = State::Usable;
    return r;
  }
  struct Board {
    double readAt = -1e301;
    double awaySince = -1.0;
    Report latest = assumed();
    Report stable = assumed();   /* until it is seen otherwise: a board that was never there is told once, after `settle` */
  };
  void settle(const std::string &usbId, Board &b, const Report &r) {
    if (r.state == b.stable.state) {
      b.stable = r;
      return;
    }
    changes_.push_back({usbId, b.stable.state, r.state, r});
    b.stable = r;
  }

  Reader reader_;
  double every_, settle_;
  std::map<std::string, Board> boards_;
  std::vector<Change> changes_;
};

}  // namespace lensowner
