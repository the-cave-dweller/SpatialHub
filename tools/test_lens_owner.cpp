/* test_lens_owner.cpp — src/lens_owner.h on fixture sysfs trees: the board on cdc_acm, passed to a VM through usbfs (and who
   holds it), unbound, absent, without permission, on another driver, two boards with the same id; the decision with
   `--no-lens` and SPATIALHUB_LENS_GATE=0; and the service's tracker (a board that leaves is believed after it stays away, one
   that comes back at once).
   g++ -std=c++17 -O1 -Isrc tools/test_lens_owner.cpp -o /tmp/test_lens_owner && /tmp/test_lens_owner */
#include "lens_owner.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace fs = std::filesystem;
using namespace lensowner;

static int failures = 0;
#define CHECK(c)                                                                     \
  do {                                                                               \
    if (!(c)) std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c), failures++; \
  } while (0)

struct Itf {
  std::string driver;   /* "" none */
  std::string tty;      /* cdc_acm's node, "" none */
};
struct Dev {
  std::string name, vid, pid;
  int bus = 8, dev = 25;
  std::vector<Itf> itfs;
  std::string deviceDriver = "usb";
  bool devNode = true;   /* /dev/<tty> exists */
};

static void put(const fs::path &p, const std::string &text) {
  fs::create_directories(p.parent_path());
  std::ofstream(p) << text << "\n";
}

/* root/devices/... holds the devices, root/bus/usb/devices links to them as sysfs does, root/dev has the tty nodes */
static std::string tree(const std::string &root, const std::vector<Dev> &devs) {
  fs::remove_all(root);
  fs::create_directories(root + "/bus/usb/devices");
  fs::create_directories(root + "/dev");
  for (const Dev &d : devs) {
    const fs::path dir = fs::path(root) / "devices/pci0000:00/usb8" / d.name;
    fs::create_directories(dir);
    put(dir / "idVendor", d.vid), put(dir / "idProduct", d.pid);
    put(dir / "busnum", std::to_string(d.bus)), put(dir / "devnum", std::to_string(d.dev));
    if (!d.deviceDriver.empty()) fs::create_directory_symlink("../../../../bus/usb/drivers/" + d.deviceDriver, dir / "driver");
    int n = 0;
    for (const Itf &i : d.itfs) {
      const fs::path itf = dir / (d.name + ":1." + std::to_string(n++));
      fs::create_directories(itf);
      put(itf / "bInterfaceClass", n == 1 ? "02" : "0a");
      if (!i.driver.empty()) fs::create_directory_symlink("../../../../../bus/usb/drivers/" + i.driver, itf / "driver");
      if (!i.tty.empty()) {
        fs::create_directories(itf / "tty" / i.tty);
        if (d.devNode) put(fs::path(root) / "dev" / i.tty, "");
      }
    }
    fs::create_directory_symlink(fs::absolute(dir), fs::path(root) / "bus/usb/devices" / d.name);
  }
  return root + "/bus/usb/devices";
}

static const char *kBoard = "354b:0116";

static Dev board(const std::vector<Itf> &itfs) { return Dev{"8-5.2.4.2", "354b", "0116", 8, 25, itfs}; }
static const Dev camera{"8-5.2.3", "04e8", "20d7", 8, 22, {{"uvcvideo", ""}}};
static const Dev scaler{"8-5.2.4.1", "1b20", "0300", 8, 24, {{"usb-storage", ""}}};

int main() {
  const std::string base = "/tmp/test_lens_owner." + std::to_string(::getpid());
  const std::string dev = base + "/dev";

  {   /* the board on Linux, as on Rodolfo's PC (8-5.2.4.2:1.0 cdc_acm with ttyACM0, 1.1 cdc_acm) */
    const std::string usb = tree(base, {camera, scaler, board({{"cdc_acm", "ttyACM0"}, {"cdc_acm", ""}})});
    const Report r = look(kBoard, usb, dev);
    CHECK(r.state == State::Usable);
    CHECK(r.device == "8-5.2.4.2" && r.tty == "ttyACM0" && r.driver == "cdc_acm");
    CHECK(r.usbfsNode() == "/dev/bus/usb/008/025");
    CHECK(weaveAllowed(r.state));
    CHECK(holderOf(r, base + "/proc").empty());   /* not claimed: nobody to name */
    CHECK(describe(r).find("/dev/ttyACM0") != std::string::npos);
  }
  {   /* passed to the VM: QEMU's usb-host detached cdc_acm and claimed both interfaces through usbfs; the tty is gone */
    const std::string usb = tree(base, {camera, board({{"usbfs", ""}, {"usbfs", ""}})});
    const Report r = look(kBoard, usb, dev);
    CHECK(r.state == State::Claimed && r.driver == "usbfs" && r.tty.empty());
    CHECK(!weaveAllowed(r.state));
    /* who: the process with /dev/bus/usb/008/025 open; another one's fds and /proc/self do not count */
    const fs::path proc = base + "/proc";
    put(proc / "4242/comm", "qemu-system-x86_64");
    fs::create_directories(proc / "4242/fd");
    fs::create_symlink("/dev/null", proc / "4242/fd/0");
    fs::create_symlink("/dev/bus/usb/008/025", proc / "4242/fd/17");
    put(proc / "99/comm", "kwin_wayland");
    fs::create_directories(proc / "99/fd");
    fs::create_symlink("/dev/bus/usb/008/022", proc / "99/fd/3");   /* the camera's node: not the board */
    fs::create_directories(proc / "self/fd");
    fs::create_symlink("/dev/bus/usb/008/025", proc / "self/fd/5");
    CHECK(holderOf(r, proc.string()) == "qemu-system-x86_64 (PID 4242)");
    CHECK(describe(r).find("usbfs") != std::string::npos);
  }
  {   /* one interface claimed while the other is still cdc_acm: claimed all the same */
    const std::string usb = tree(base, {board({{"cdc_acm", "ttyACM0"}, {"usbfs", ""}})});
    CHECK(look(kBoard, usb, dev).state == State::Claimed);
  }
  {   /* present but bound to no driver (between QEMU letting go and cdc_acm coming back, or unbound by hand) */
    const std::string usb = tree(base, {board({{"", ""}, {"", ""}})});
    const Report r = look(kBoard, usb, dev);
    CHECK(r.state == State::Unbound && r.driver.empty());
    CHECK(!weaveAllowed(r.state));
  }
  {   /* cdc_acm bound, but udev has not made /dev/ttyACM0 yet: a moment, not a missing permission */
    Dev d = board({{"cdc_acm", "ttyACM0"}, {"cdc_acm", ""}});
    d.devNode = false;
    const std::string usb = tree(base, {d});
    CHECK(look(kBoard, usb, dev).state == State::Unbound);
  }
  {   /* absent: the camera and the scaler are there, the board is not (cable, or the whole controller passed to the VM) */
    const std::string usb = tree(base, {camera, scaler});
    const Report r = look(kBoard, usb, dev);
    CHECK(r.state == State::Absent && r.device.empty());
    CHECK(!weaveAllowed(r.state));
    CHECK(look(kBoard, base + "/nothing-here", dev).state == State::Absent);   /* no sysfs at all */
  }
  if (::geteuid() != 0) {   /* the tty is there but this user may not open it */
    const std::string usb = tree(base, {board({{"cdc_acm", "ttyACM0"}, {"cdc_acm", ""}})});
    ::chmod((dev + "/ttyACM0").c_str(), 0);
    const Report r = look(kBoard, usb, dev);
    CHECK(r.state == State::NoAccess && r.tty == "ttyACM0");
    CHECK(!weaveAllowed(r.state));
    ::chmod((dev + "/ttyACM0").c_str(), 0600);
    CHECK(look(kBoard, usb, dev).state == State::Usable);
  }
  {   /* shared over the network: usbip-host holds the whole device */
    Dev d = board({{"", ""}, {"", ""}});
    d.deviceDriver = "usbip-host";
    const std::string usb = tree(base, {d});
    const Report r = look(kBoard, usb, dev);
    CHECK(r.state == State::OtherDriver && r.driver == "usbip-host");
  }
  {   /* a vendor driver on the interface */
    const std::string usb = tree(base, {board({{"some_vendor", ""}})});
    CHECK(look(kBoard, usb, dev).state == State::OtherDriver);
  }
  {   /* capitals in sysfs, and the id asked in capitals */
    Dev d = board({{"cdc_acm", "ttyACM3"}});
    d.vid = "354B";
    const std::string usb = tree(base, {d});
    CHECK(look(kBoard, usb, dev).state == State::Usable);
    CHECK(look("354B:0116", usb, dev).tty == "ttyACM3");
  }
  {   /* two boards with the same id: the usable one decides */
    Dev a = board({{"usbfs", ""}});
    Dev b{"3-1", "354b", "0116", 3, 4, {{"cdc_acm", "ttyACM1"}}};
    const std::string usb = tree(base, {a, b});
    const Report r = look(kBoard, usb, dev);
    CHECK(r.state == State::Usable && r.device == "3-1" && r.tty == "ttyACM1");
  }
  {   /* the Acer's board is another id: the Odyssey's is not taken for it */
    Dev acer{"1-2", "354b", "0118", 1, 3, {{"cdc_acm", "ttyACM0"}}};
    const std::string usb = tree(base, {acer});
    CHECK(look(kBoard, usb, dev).state == State::Absent);
    CHECK(look("354b:0118", usb, dev).state == State::Usable);
  }

  /* the decision */
  CHECK(weaveAllowed(State::Usable, false, true));
  for (State s : {State::NoAccess, State::Claimed, State::OtherDriver, State::Unbound, State::Absent}) {
    CHECK(!weaveAllowed(s, false, true));
    CHECK(weaveAllowed(s, true, true));    /* --no-lens: the board does not matter */
    CHECK(weaveAllowed(s, false, false));  /* the gate off */
  }
  ::unsetenv("SPATIALHUB_LENS_GATE");
  CHECK(gateEnabled());
  ::setenv("SPATIALHUB_LENS_GATE", "0", 1);
  CHECK(!gateEnabled());
  ::setenv("SPATIALHUB_LENS_GATE", "1", 1);
  CHECK(gateEnabled());
  ::unsetenv("SPATIALHUB_LENS_GATE");

  {   /* the tracker: leaving is believed after 2 s away, coming back at once; one reading a second */
    size_t reads = 0;
    State next = State::Usable;
    Tracker t([&](const std::string &) {
      ++reads;
      Report r;
      r.state = next;
      return r;
    });
    CHECK(!t.known(kBoard) && t.stable(kBoard) == State::Usable);
    t.refresh(kBoard, 0.0);
    CHECK(reads == 1 && t.latest(kBoard).state == State::Usable && t.take().empty());
    t.refresh(kBoard, 0.5);
    CHECK(reads == 1);   /* not read again within a second */
    next = State::Claimed;
    t.refresh(kBoard, 1.0);
    CHECK(reads == 2 && t.latest(kBoard).state == State::Claimed);   /* a new session is not started at once */
    CHECK(t.stable(kBoard) == State::Usable && t.take().empty());    /* but a running one is not closed yet */
    t.refresh(kBoard, 2.0);
    CHECK(t.stable(kBoard) == State::Usable);
    t.refresh(kBoard, 3.0);
    CHECK(t.stable(kBoard) == State::Claimed);
    auto changes = t.take();
    CHECK(changes.size() == 1 && changes[0].from == State::Usable && changes[0].to == State::Claimed);
    CHECK(t.take().empty());
    next = State::Usable;
    t.refresh(kBoard, 4.0);
    CHECK(t.stable(kBoard) == State::Usable);   /* back at once */
    changes = t.take();
    CHECK(changes.size() == 1 && changes[0].from == State::Claimed && changes[0].to == State::Usable);
    /* QEMU taking it: unbound first, then claimed; the time away counts from the first */
    next = State::Unbound;
    t.refresh(kBoard, 5.0);
    next = State::Claimed;
    t.refresh(kBoard, 6.0);
    CHECK(t.stable(kBoard) == State::Usable);
    t.refresh(kBoard, 7.0);
    CHECK(t.stable(kBoard) == State::Claimed);
    changes = t.take();
    CHECK(changes.size() == 1 && changes[0].to == State::Claimed);
    /* a short blink (a hub re-enumerating) is not told */
    next = State::Usable;
    t.refresh(kBoard, 8.0);
    t.take();
    next = State::Absent;
    t.refresh(kBoard, 9.0);
    next = State::Usable;
    t.refresh(kBoard, 10.0);
    CHECK(t.stable(kBoard) == State::Usable && t.take().empty());
  }
  {   /* a board that was never there is told once, after 2 s */
    Tracker t([](const std::string &) { return Report{}; });
    t.refresh(kBoard, 0.0);
    t.refresh(kBoard, 1.0);
    CHECK(t.take().empty() && t.latest(kBoard).state == State::Absent);
    t.refresh(kBoard, 2.0);
    const auto changes = t.take();
    CHECK(changes.size() == 1 && changes[0].to == State::Absent && t.stableReport(kBoard).state == State::Absent);
    t.refresh(kBoard, 3.0);
    t.refresh(kBoard, 9.0);
    CHECK(t.take().empty());
  }
  {   /* each board on its own */
    Tracker t([](const std::string &id) {
      Report r;
      r.state = id == kBoard ? State::Claimed : State::Usable;
      return r;
    });
    t.refresh(kBoard, 0.0), t.refresh("354b:0118", 0.0);
    t.refresh(kBoard, 2.0), t.refresh("354b:0118", 2.0);
    CHECK(t.stable(kBoard) == State::Claimed && t.stable("354b:0118") == State::Usable);
  }
  {   /* refreshKnown: the session closed for the board was reaped and nothing asks for it any more; the hub's once-a-second
         call still sees it go away and come back, and boards never asked about are not read */
    size_t reads = 0;
    State next = State::Usable;
    Tracker t([&](const std::string &id) {
      ++reads;
      Report r;
      r.state = id == kBoard ? next : State::Usable;
      return r;
    });
    t.refreshKnown(0.0);
    CHECK(reads == 0 && !t.known(kBoard));   /* nothing asked about yet */
    t.refresh(kBoard, 0.0);
    CHECK(reads == 1);
    t.refreshKnown(0.5);
    CHECK(reads == 1);   /* still within a second */
    next = State::Claimed;
    for (double now = 1.0; now <= 3.0; now += 1.0) t.refreshKnown(now);
    CHECK(t.stable(kBoard) == State::Claimed);
    auto changes = t.take();
    CHECK(changes.size() == 1 && changes[0].from == State::Usable && changes[0].to == State::Claimed);
    t.refreshKnown(4.0);
    CHECK(t.take().empty());
    next = State::Usable;
    t.refreshKnown(5.0);
    CHECK(t.stable(kBoard) == State::Usable);
    changes = t.take();
    CHECK(changes.size() == 1 && changes[0].from == State::Claimed && changes[0].to == State::Usable);
    CHECK(!t.known("354b:0118"));
  }

  fs::remove_all(base);
  std::printf("%s\n", failures ? "FAILED" : "all the lens owner checks pass");
  return failures ? 1 : 0;
}
