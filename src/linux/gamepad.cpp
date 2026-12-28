/* gamepad.cpp — the controllers through evdev (see gamepad.h).

   Each /dev/input/eventN whose sysfs capabilities have BTN_SOUTH is a gamepad in the kernel's sense (Documentation/input/
   gamepad.rst: xpad, hid-playstation, hid-nintendo, hid-steam and Steam Input's virtual pad all follow it), so its codes say
   where each button is without a mapping table. A device with only joystick buttons (BTN_TRIGGER...) has no known layout and
   is left alone. Nothing is opened to find out: sysfs says it, and the monitor's camera (04e8:20d7) is skipped by name too. */
#include "gamepad.h"
#include "pad_symbols.h"

#include <linux/input.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <sstream>
#include <sys/ioctl.h>
#include <unistd.h>

namespace {

std::string readLine(const std::string &path) {
  std::ifstream f(path);
  std::string s;
  std::getline(f, s);
  return s;
}

/* bit `code` of a sysfs capability mask ("7cdb000000000000 0 0 0 0": words of a long, the highest first) */
bool hasBit(const std::string &mask, int code) {
  std::vector<std::string> words;
  std::istringstream in(mask);
  for (std::string w; in >> w;) words.push_back(w);
  const int bits = (int)sizeof(long) * 8, word = code / bits;
  if (word >= (int)words.size()) return false;
  const unsigned long v = std::strtoul(words[words.size() - 1 - (size_t)word].c_str(), nullptr, 16);
  return (v >> (code % bits)) & 1ul;
}

struct Axis {
  bool has = false;
  int min = 0, max = 0, value = 0;
  float norm() const { return max > min ? 2.0f * (float)(value - min) / (float)(max - min) - 1.0f : 0.0f; }   /* -1..1 */
  float travel() const { return max > min ? (float)(value - min) / (float)(max - min) : 0.0f; }               /* 0..1 */
};

struct Device {
  int fd = -1;
  bool writable = false, taken = false, takeFailed = false;
  bool dropped = false;
  bool rumble = false;
  int rumbleEffect = -1;
  double activity = -1.0;
  bool xboxOrder = false;   /* xpad (and Steam's copy of an Xbox pad) give X and Y the other way round from the spec's north and west */
  bool effectsShortcut = false;
  std::string path, name;
  pad::Family family = pad::Family::Xbox;
  bool key[pad::kButtons] = {};
  Axis x, y, z, rz, hatX, hatY, rx, ry;
  bool triggersAnalog = false;   /* ABS_Z / ABS_RZ are the triggers when there is a right stick (ABS_RX); otherwise they may be it */
  int stick = -1;
  bool lt = false, rt = false;

  float pressure(pad::Button button) const {
    if (button == pad::LT && triggersAnalog && z.has) return z.travel();
    if (button == pad::RT && triggersAnalog && rz.has) return rz.travel();
    if (key[button] || stick == button) return 1.0f;
    if (button == pad::Up) return hatY.has && hatY.value < 0;
    if (button == pad::Down) return hatY.has && hatY.value > 0;
    if (button == pad::Left) return hatX.has && hatX.value < 0;
    if (button == pad::Right) return hatX.has && hatX.value > 0;
    return 0.0f;
  }

  /* the logical buttons from what was read (into the union) */
  void addTo(bool down[pad::kButtons], bool stickArrows) {
    for (int b = 0; b < pad::kButtons; b++) down[b] = down[b] || key[b];
    stick = stickArrows && x.has && y.has ? pad::stickDirection(x.norm(), y.norm(), stick) : -1;
    if (stick >= 0) down[stick] = true;
    if (hatX.has && hatX.value < 0) down[pad::Left] = true;
    if (hatX.has && hatX.value > 0) down[pad::Right] = true;
    if (hatY.has && hatY.value < 0) down[pad::Up] = true;
    if (hatY.has && hatY.value > 0) down[pad::Down] = true;
    if (triggersAnalog) {
      lt = z.has && pad::triggerDown(z.travel(), lt);
      rt = rz.has && pad::triggerDown(rz.travel(), rt);
      down[pad::LT] = down[pad::LT] || lt;
      down[pad::RT] = down[pad::RT] || rt;
    }
  }
  bool atRest() const {
    for (bool k : key)
      if (k) return false;
    if (stick >= 0 || lt || rt) return false;
    return !(hatX.has && hatX.value != 0) && !(hatY.has && hatY.value != 0);
  }
};

/* the evdev code of each physical button. Y is always the top one: the spec says BTN_NORTH (hid-playstation's
   triangle, hid-nintendo's X), but xpad sends the Xbox X as BTN_X and Y as BTN_Y, which are the same codes the other way round */
int buttonOf(int code, const Device &device) {
  switch (code) {
    case KEY_RECORD: return device.effectsShortcut ? pad::Effects : -1;
    case BTN_SOUTH: return pad::A;
    case BTN_EAST: return pad::B;
    case BTN_NORTH: return device.xboxOrder ? pad::X : pad::Y;
    case BTN_WEST: return device.xboxOrder ? pad::Y : pad::X;
    case BTN_TL: return pad::LB;
    case BTN_TR: return pad::RB;
    case BTN_TL2: return pad::LT;
    case BTN_TR2: return pad::RT;
    case BTN_SELECT: return pad::View;
    case BTN_START: return pad::Menu;
    case BTN_MODE: return pad::Guide;
    case BTN_THUMBL: return pad::L3;
    case BTN_THUMBR: return pad::R3;
    case BTN_DPAD_UP: return pad::Up;
    case BTN_DPAD_DOWN: return pad::Down;
    case BTN_DPAD_LEFT: return pad::Left;
    case BTN_DPAD_RIGHT: return pad::Right;
    default: return -1;
  }
}

void readAxis(int fd, int code, Axis &a) {
  input_absinfo info{};
  if (ioctl(fd, EVIOCGABS(code), &info) == 0) a.has = true, a.min = info.minimum, a.max = info.maximum, a.value = info.value;
}

}  // namespace

struct Gamepads::Impl {
  bool stickArrows = true;   /* (2.0) the left stick is also the arrows (false: it is the pointer; the d-pad alone is) */
  std::vector<Device> devs;
  pad::Edges edges;
  pad::Bindings bindings;
  unsigned revision = 0;
  double nextScan = -1.0;
  bool grabbed = false, east = false, fresh = false;

  auto activeDevice() {
    return std::max_element(devs.begin(), devs.end(), [](const Device &a, const Device &b) { return a.activity < b.activity; });
  }

  /* what the device holds now (on opening, and after the kernel dropped events: SYN_DROPPED) */
  void sync(Device &v) {
    v.dropped = false;
    unsigned long keys[(KEY_MAX + 1) / (8 * sizeof(long)) + 1] = {};
    if (ioctl(v.fd, EVIOCGKEY(sizeof keys), keys) >= 0) {
      for (bool &k : v.key) k = false;
      for (int code = KEY_RECORD; code <= BTN_DPAD_RIGHT; code++) {
        const int b = buttonOf(code, v);
        if (b >= 0 && ((keys[code / (8 * sizeof(long))] >> (code % (8 * sizeof(long)))) & 1ul)) v.key[b] = true;
      }
    }
    readAxis(v.fd, ABS_X, v.x), readAxis(v.fd, ABS_Y, v.y), readAxis(v.fd, ABS_HAT0X, v.hatX), readAxis(v.fd, ABS_HAT0Y, v.hatY);
    readAxis(v.fd, ABS_RX, v.rx), readAxis(v.fd, ABS_RY, v.ry);
    v.triggersAnalog = v.rx.has;
    if (v.triggersAnalog) readAxis(v.fd, ABS_Z, v.z), readAxis(v.fd, ABS_RZ, v.rz);
  }

  void scan() {
    DIR *dir = opendir("/sys/class/input");
    if (!dir) return;
    std::vector<std::string> found;
    while (dirent *e = readdir(dir)) {
      if (std::strncmp(e->d_name, "event", 5) != 0) continue;
      const std::string sys = std::string("/sys/class/input/") + e->d_name + "/device/";
      if (!hasBit(readLine(sys + "capabilities/key"), BTN_SOUTH)) continue;
      if (readLine(sys + "id/vendor") == "04e8" && readLine(sys + "id/product") == "20d7") continue;   /* the monitor's camera */
      /* ODYSSEYVK_MANDO_NOMBRE (tests): only those whose name has it, so that a fake one is tested without touching the real one */
      static const char *only = std::getenv("ODYSSEYVK_MANDO_NOMBRE");
      if (only && readLine(sys + "name").find(only) == std::string::npos) continue;
      found.push_back(std::string("/dev/input/") + e->d_name);
    }
    closedir(dir);
    for (const std::string &path : found) {
      if (std::any_of(devs.begin(), devs.end(), [&](const Device &v) { return v.path == path; })) continue;
      Device v;
      v.path = path;
      v.fd = open(path.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
      v.writable = v.fd >= 0;
      if (v.fd < 0) v.fd = open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
      if (v.fd < 0) continue;   /* not ours (no uaccess): quietly, it is tried again on the next look */
      constexpr int wordBits = 8 * sizeof(unsigned long);
      unsigned long forceFeedback[FF_MAX / wordBits + 1] = {};
      if (v.writable && ioctl(v.fd, EVIOCGBIT(EV_FF, sizeof forceFeedback), forceFeedback) >= 0)
        v.rumble = (forceFeedback[FF_RUMBLE / wordBits] & (1ul << (FF_RUMBLE % wordBits))) != 0;
      input_id identity{};
      if (ioctl(v.fd, EVIOCGID, &identity) == 0)
        v.effectsShortcut = identity.bustype == BUS_USB && identity.vendor == 0x0e6f && identity.product == 0x0302;
      char n[256] = {0};
      if (ioctl(v.fd, EVIOCGNAME(sizeof n - 1), n) >= 0) v.name = n;
      {
        char drv[512] = {0};
        const std::string link = std::string("/sys/class/input/") + path.substr(path.rfind('/') + 1) + "/device/device/driver";
        const ssize_t dl = readlink(link.c_str(), drv, sizeof drv - 1);
        const std::string driver = dl > 0 ? std::string(drv, (size_t)dl).substr(std::string(drv, (size_t)dl).rfind('/') + 1) : std::string();
        v.family = pad::detectFamily(identity.vendor, v.name, driver, identity.product, &v.xboxOrder);
      }
      sync(v);
      if (grabbed) take(v, true);
      fresh = true;   /* what it holds now is not a press */
      std::printf("[mando] %s: %s%s\n", path.c_str(), v.name.c_str(), v.taken ? " (taken: the hub has the controller)" : "");
      std::fflush(stdout);
      devs.push_back(std::move(v));
      ++revision;
    }
  }

  /* before the grab, the others are told that everything was let go: a key up for what is held, the sticks in the middle and the
     triggers and the hat at rest. Writing to an evdev node injects the event into that device for all its readers */
  void release(Device &v) {
    if (!v.writable) return;
    std::vector<input_event> evs;
    auto put = [&](int type, int code, int value) {
      input_event e{};
      e.type = (unsigned short)type, e.code = (unsigned short)code, e.value = value;
      evs.push_back(e);
    };
    unsigned long keys[(KEY_MAX + 1) / (8 * sizeof(long)) + 1] = {};
    if (ioctl(v.fd, EVIOCGKEY(sizeof keys), keys) >= 0)
      for (int code = BTN_MISC; code <= BTN_DPAD_RIGHT; code++)
        if ((keys[code / (8 * sizeof(long))] >> (code % (8 * sizeof(long)))) & 1ul) put(EV_KEY, code, 0);
    for (int code : {ABS_X, ABS_Y, ABS_RX, ABS_RY, ABS_Z, ABS_RZ, ABS_HAT0X, ABS_HAT0Y}) {
      input_absinfo a{};
      if (ioctl(v.fd, EVIOCGABS(code), &a) != 0) continue;
      const bool trigger = (code == ABS_Z || code == ABS_RZ) && v.triggersAnalog;
      const int rest = trigger ? a.minimum : (code == ABS_HAT0X || code == ABS_HAT0Y) ? 0 : (a.minimum + a.maximum) / 2;
      if (std::abs(a.value - rest) > std::max(a.flat, (a.maximum - a.minimum) / 16)) put(EV_ABS, code, rest);
    }
    if (evs.empty()) return;
    put(EV_SYN, SYN_REPORT, 0);
    if (write(v.fd, evs.data(), evs.size() * sizeof(input_event)) < 0)
      std::printf("[mando] %s: could not let go of what was held for the others: %s\n", v.path.c_str(), std::strerror(errno));
  }

  /* EBUSY: another process has it (the viewer letting it go to the settings panel, or the other way round): tried again on each poll */
  void take(Device &v, bool on) {
    if (!on) {
      if (v.taken) ioctl(v.fd, EVIOCGRAB, 0);
      v.taken = v.takeFailed = false;
      return;
    }
    if (v.taken) return;
    release(v);
    v.taken = ioctl(v.fd, EVIOCGRAB, 1) == 0;
    if (!v.taken && !v.takeFailed)
      std::printf("[mando] %s: could not take it yet (%s): the game still gets it\n", v.path.c_str(), std::strerror(errno));
    v.takeFailed = !v.taken;
  }

  void drop(size_t i, const char *why) {
    std::printf("[mando] %s: %s (%s)\n", devs[i].path.c_str(), devs[i].name.c_str(), why);
    std::fflush(stdout);
    close(devs[i].fd);
    devs.erase(devs.begin() + (long)i);
    ++revision;
  }

  /* the union of all of them, as they are now */
  void unite(bool down[pad::kButtons]) {
    bool raw[pad::kButtons] = {};
    for (Device &v : devs) v.addTo(raw, stickArrows);
    for (int b = 0; b < pad::kButtons; ++b) down[b] = raw[bindings.input[b]];
    if (east) std::swap(down[pad::A], down[pad::B]);
  }

  /* what came from one; each report (SYN_REPORT) is a step of the presses: a press and its release read together are both seen */
  void read(Device &v, bool &gone, bool &input, double now, std::vector<pad::Event> &out) {
    input_event evs[64];
    for (;;) {
      const ssize_t n = ::read(v.fd, evs, sizeof evs);
      if (n < 0) {
        if (errno == ENODEV) gone = true;
        return;
      }
      if (n == 0) return;
      for (size_t k = 0; k < (size_t)n / sizeof(input_event); k++) {
        const input_event &e = evs[k];
        if (e.type == EV_SYN && e.code == SYN_DROPPED) {
          // A missing release invalidates pending holds even if the next report is a poll away.
          v.dropped = true;
          ++revision;
          continue;
        }
        if (v.dropped) {
          if (e.type != EV_SYN || e.code != SYN_REPORT) continue;
          sync(v);
          ++revision; // Treat the recovered snapshot like a reconnect.
          bool held[pad::kButtons];
          unite(held);
          edges.prime(held);
          continue;
        }
        if (e.type == EV_SYN && e.code == SYN_REPORT) {
          bool down[pad::kButtons];
          unite(down);
          edges.step(down, now, out);
        } else if (e.type == EV_KEY) {
          const int b = buttonOf(e.code, v);
          if (b >= 0 && e.value != 2 && v.key[b] != (e.value != 0)) {
            input = true;
            v.key[b] = e.value != 0;
            v.activity = now;
          }
        } else if (e.type == EV_ABS) {
          Axis *a = e.code == ABS_X ? &v.x : e.code == ABS_Y ? &v.y : e.code == ABS_HAT0X ? &v.hatX : e.code == ABS_HAT0Y ? &v.hatY
                    : e.code == ABS_Z && v.triggersAnalog ? &v.z : e.code == ABS_RZ && v.triggersAnalog ? &v.rz
                    : e.code == ABS_RX ? &v.rx : e.code == ABS_RY ? &v.ry : nullptr;
          if (a) {
            if (e.value != a->value) input = true;
            if (std::abs(e.value - a->value) > (a->max - a->min) / 32) v.activity = now;
            a->value = e.value;
          }
        }
      }
    }
  }
};

Gamepads::Gamepads() : d(new Impl) {}

Gamepads::~Gamepads() {
  /* taken: it is let go once nothing is held (at most half a second), so that the game does not get a lone release of the button that
     closed the hub or the viewer */
  if (std::any_of(d->devs.begin(), d->devs.end(), [](const Device &v) { return v.taken; })) {
    std::vector<pad::Event> last;
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
    while (!idle() && std::chrono::steady_clock::now() < until) {
      for (size_t i = 0; i < d->devs.size(); i++) {
        bool gone = false;
        bool input = false;
        d->read(d->devs[i], gone, input, 0.0, last);
      }
      usleep(5000);
    }
  }
  for (Device &v : d->devs) {
    if (v.taken) ioctl(v.fd, EVIOCGRAB, 0);
    close(v.fd);
  }
}

bool Gamepads::poll(double now, std::vector<pad::Event> &out) {
  /* ODYSSEYVK_MANDO_REGISTRO=1: each press in the log, to see what a controller really sends */
  static const bool logAll = [] {
    const char *e = std::getenv("ODYSSEYVK_MANDO_REGISTRO");
    return e && e[0] == '1';
  }();
  const size_t from = out.size();
  struct Log {
    const std::vector<pad::Event> &out;
    size_t from;
    bool on;
    ~Log() {
      if (!on) return;
      for (size_t i = from; i < out.size(); i++) std::printf("[mando] %s %s\n", pad::name(out[i].button), pad::kindName(out[i].kind));
      if (out.size() > from) std::fflush(stdout);
    }
  } log{out, from, logAll};
  if (now >= d->nextScan) {
    d->nextScan = now + 2.0;
    d->scan();
  }
  bool down[pad::kButtons];
  if (d->fresh) {   /* what a controller just opened holds is not a press */
    d->fresh = false;
    d->unite(down);
    d->edges.prime(down);
  }
  bool input = false;
  for (size_t i = 0; i < d->devs.size();) {
    if (d->grabbed && !d->devs[i].taken) d->take(d->devs[i], true);
    bool gone = false;
    d->read(d->devs[i], gone, input, now, out);
    if (gone) {
      d->drop(i, "unplugged");
      // A held button on another controller is not a new press when its peer disappears.
      d->unite(down);
      d->edges.prime(down);
      continue;
    }
    i++;
  }
  d->unite(down);
  d->edges.step(down, now, out);   /* the repeats */
  return input;
}

void Gamepads::settle() {
  for (Device &v : d->devs) {
    input_event evs[64];
    while (::read(v.fd, evs, sizeof evs) > 0) {}   /* what queued up is old */
    d->sync(v);
  }
  bool down[pad::kButtons];
  d->unite(down);
  d->edges.prime(down);
}

void Gamepads::grab(bool on) {
  if (on == d->grabbed) return;
  d->grabbed = on;
  for (Device &v : d->devs) d->take(v, on);
  std::printf("[mando] %s (%zu)\n", on ? "the hub takes the controller: the game does not get it" : "the controller goes back to the game",
              d->devs.size());
  std::fflush(stdout);
}

bool Gamepads::grabbed() const { return d->grabbed; }

bool Gamepads::ownsGrab() const {
  return !d->devs.empty() && std::all_of(d->devs.begin(), d->devs.end(), [](const Device &v) { return v.taken; });
}

bool Gamepads::takenElsewhere() {
  if (d->grabbed) return false;
  for (Device &v : d->devs) {
    Device now = v;
    d->sync(now);
    for (int b = 0; b < pad::kButtons; b++)
      if (now.key[b] != v.key[b]) return true;
    const Axis Device::*axes[] = {&Device::x, &Device::y, &Device::z, &Device::rz, &Device::hatX, &Device::hatY, &Device::rx, &Device::ry};
    for (const Axis Device::*a : axes)
      if ((now.*a).has && (v.*a).has && (now.*a).value != (v.*a).value) return true;
  }
  return false;
}

bool Gamepads::guideDown() const {
  return std::any_of(d->devs.begin(), d->devs.end(), [](const Device &v) { return v.key[pad::Guide]; });
}

bool Gamepads::idle() const {
  return std::all_of(d->devs.begin(), d->devs.end(), [](const Device &v) { return v.atRest(); });
}

int Gamepads::count() const { return (int)d->devs.size(); }
unsigned Gamepads::deviceRevision() const { return d->revision; }

pad::Family Gamepads::family(pad::Family previous) const {
  const auto active = d->activeDevice();
  if (active == d->devs.end()) return previous;
  // A newly opened editor has not seen the button that opened it.
  if (active->activity <= 0 && std::any_of(d->devs.begin(), d->devs.end(),
      [previous](const Device &v) { return v.family == previous; })) return previous;
  return active->family;
}

std::string Gamepads::names() const {
  std::string s;
  for (const Device &v : d->devs) s += (s.empty() ? "" : ", ") + v.name;
  return s;
}

pad::Snapshot Gamepads::snapshot() const {
  const auto device = d->activeDevice();
  if (device == d->devs.end()) return {};
  pad::Snapshot result;
  result.name = device->name;
  result.rumble = device->rumble;
  result.grabbed = device->taken;
  result.lx = device->x.norm(), result.ly = device->y.norm();
  result.rx = device->rx.norm(), result.ry = device->ry.norm();
  for (int button = 0; button < pad::kButtons; ++button)
    result.pressure[button] = device->pressure(static_cast<pad::Button>(button));
  return result;
}

bool Gamepads::testRumble() {
  const auto device = d->activeDevice();
  if (device == d->devs.end() || !device->rumble) return false;
  ff_effect effect{};
  effect.type = FF_RUMBLE;
  effect.id = device->rumbleEffect;
  effect.replay.length = 400;
  effect.u.rumble.strong_magnitude = 0x7800;
  effect.u.rumble.weak_magnitude = 0x5000;
  if (ioctl(device->fd, EVIOCSFF, &effect) < 0) return false;
  device->rumbleEffect = effect.id;
  input_event play{};
  play.type = EV_FF;
  play.code = static_cast<unsigned short>(effect.id);
  play.value = 1;
  return write(device->fd, &play, sizeof play) == sizeof play;
}

void Gamepads::setBindings(const pad::Bindings &bindings) {
  if (d->bindings.input != bindings.input && idle()) d->bindings = bindings;
}

const pad::Bindings &Gamepads::bindings() const { return d->bindings; }

void Gamepads::rightStick(float *x, float *y) const {
  float bx = 0.0f, by = 0.0f;
  for (const Device &v : d->devs) {
    if (!v.rx.has || !v.ry.has) continue;
    const float sx = v.rx.norm(), sy = v.ry.norm();
    if (sx * sx + sy * sy > bx * bx + by * by) bx = sx, by = sy;
  }
  *x = bx, *y = by;
}

void Gamepads::leftStickArrows(bool on) { d->stickArrows = on; }

void Gamepads::leftStick(float *x, float *y) const {
  float bx = 0.0f, by = 0.0f;
  for (const Device &v : d->devs) {
    if (!v.x.has || !v.y.has) continue;
    const float sx = v.x.norm(), sy = v.y.norm();
    if (sx * sx + sy * sy > bx * bx + by * by) bx = sx, by = sy;
  }
  *x = bx, *y = by;
}

void Gamepads::triggers(float *lt, float *rt) const {
  float l = 0.0f, r = 0.0f;
  for (const Device &v : d->devs) {
    l = std::max(l, v.pressure(d->bindings.input[pad::LT]));
    r = std::max(r, v.pressure(d->bindings.input[pad::RT]));
  }
  *lt = l, *rt = r;
}

void Gamepads::confirmEast(bool on) {
  d->east = on;
}
