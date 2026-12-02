/* virtual_input.cpp — the controller's mouse and keyboard through uinput (see virtual_input.h) */
#include "virtual_input.h"

#include <linux/input.h>
#include <linux/uinput.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace {

int make(const char *name, bool mouse, std::string *err) {
  const int fd = ::open("/dev/uinput", O_WRONLY | O_NONBLOCK | O_CLOEXEC);
  if (fd < 0) {
    if (err) *err = std::string("/dev/uinput: ") + std::strerror(errno);
    return -1;
  }
  ioctl(fd, UI_SET_EVBIT, EV_KEY);
  if (mouse) {
    for (int b : {BTN_LEFT, BTN_RIGHT, BTN_MIDDLE}) ioctl(fd, UI_SET_KEYBIT, b);
    ioctl(fd, UI_SET_EVBIT, EV_REL);
    for (int r : {REL_X, REL_Y, REL_WHEEL, REL_WHEEL_HI_RES, REL_HWHEEL, REL_HWHEEL_HI_RES}) ioctl(fd, UI_SET_RELBIT, r);
  } else {
    for (int k = KEY_ESC; k <= KEY_MICMUTE; k++) ioctl(fd, UI_SET_KEYBIT, k);
  }
  uinput_setup s{};
  s.id.bustype = BUS_VIRTUAL, s.id.vendor = 0x1209, s.id.product = mouse ? 0x5301 : 0x5302, s.id.version = 1;
  std::snprintf(s.name, sizeof s.name, "%s", name);
  if (ioctl(fd, UI_DEV_SETUP, &s) != 0 || ioctl(fd, UI_DEV_CREATE) != 0) {
    if (err) *err = std::string("uinput: ") + std::strerror(errno);
    ::close(fd);
    return -1;
  }
  return fd;
}

void send(int fd, int type, int code, int value) {
  if (fd < 0) return;
  input_event e{};
  e.type = (unsigned short)type, e.code = (unsigned short)code, e.value = value;
  if (::write(fd, &e, sizeof e) < 0 && errno != EAGAIN) std::fprintf(stderr, "[mando] uinput: %s\n", std::strerror(errno));
}

}  // namespace

VirtualInput::~VirtualInput() { close(); }

bool VirtualInput::open(std::string *err) {
  if (isOpen()) return true;
  close();
  mouse_ = make("SpatialHub controller mouse", true, err);
  keys_ = mouse_ >= 0 ? make("SpatialHub controller keyboard", false, err) : -1;
  if (keys_ < 0) {
    close();
    return false;
  }
  return true;
}

void VirtualInput::close() {
  releaseAll();
  for (int *fd : {&mouse_, &keys_})
    if (*fd >= 0) ioctl(*fd, UI_DEV_DESTROY), ::close(*fd), *fd = -1;
  wheelRest_ = hwheelRest_ = 0;
}

void VirtualInput::move(int dx, int dy) {
  if (mouse_ < 0 || (dx == 0 && dy == 0)) return;
  if (dx) send(mouse_, EV_REL, REL_X, dx);
  if (dy) send(mouse_, EV_REL, REL_Y, dy);
  send(mouse_, EV_SYN, SYN_REPORT, 0);
}

void VirtualInput::button(int code, bool down) {
  if (mouse_ < 0 || code < 0 || code >= 768 || down_[code] == down) return;
  down_[code] = down;
  send(mouse_, EV_KEY, code, down ? 1 : 0);
  send(mouse_, EV_SYN, SYN_REPORT, 0);
}

void VirtualInput::wheel(int units) {
  if (mouse_ < 0 || units == 0) return;
  send(mouse_, EV_REL, REL_WHEEL_HI_RES, units);
  wheelRest_ += units;
  const int notches = wheelRest_ / 120;
  if (notches) send(mouse_, EV_REL, REL_WHEEL, notches), wheelRest_ -= notches * 120;
  send(mouse_, EV_SYN, SYN_REPORT, 0);
}

void VirtualInput::hwheel(int units) {
  if (mouse_ < 0 || units == 0) return;
  send(mouse_, EV_REL, REL_HWHEEL_HI_RES, units);
  hwheelRest_ += units;
  const int notches = hwheelRest_ / 120;
  if (notches) send(mouse_, EV_REL, REL_HWHEEL, notches), hwheelRest_ -= notches * 120;
  send(mouse_, EV_SYN, SYN_REPORT, 0);
}

void VirtualInput::key(int code, bool down) {
  if (keys_ < 0 || code < 0 || code >= 768 || down_[code] == down) return;
  down_[code] = down;
  send(keys_, EV_KEY, code, down ? 1 : 0);
  send(keys_, EV_SYN, SYN_REPORT, 0);
}

void VirtualInput::releaseAll() {
  for (int c = 0; c < 768; c++)
    if (down_[c]) {
      const bool mouse = c == BTN_LEFT || c == BTN_RIGHT || c == BTN_MIDDLE;
      down_[c] = false;
      send(mouse ? mouse_ : keys_, EV_KEY, c, 0);
      send(mouse ? mouse_ : keys_, EV_SYN, SYN_REPORT, 0);
    }
}
