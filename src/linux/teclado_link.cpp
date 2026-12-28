/* teclado_link.cpp — the controller keyboard's socket, as its clients see it: the service (controller as the desktop's mouse) and the hub's
   panel (a text field opened with the controller). The keyboard process itself is teclado.cpp */
#include "teclado.h"
#include "pad_symbols.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

std::string keyboardSocketPath(bool panel) {
  const char *x = std::getenv("XDG_RUNTIME_DIR");
  return x && *x ? std::string(x) + (panel ? "/odysseyvk-teclado-panel.sock" : "/odysseyvk-teclado.sock") : std::string();
}

/* ---- the service's end ---------------------------------------------------------------------------------------------------------------- */

KeyboardLink::~KeyboardLink() { drop(); }

void KeyboardLink::drop() {
  if (fd_ >= 0) ::close(fd_);
  fd_ = -1;
  shown_ = field_ = false;
  lead_ = layout_ = -1;
}

void KeyboardLink::send(const std::string &m) {
  if (fd_ < 0) return;
  if (::send(fd_, m.data(), m.size(), MSG_NOSIGNAL | MSG_DONTWAIT) < 0 && errno != EAGAIN) drop();
}

void KeyboardLink::step(double now) {
  if (fd_ < 0) {
    if (now - tried_ < 2.0) return;
    tried_ = now;
    const std::string path = keyboardSocketPath(panel_);
    if (path.empty() || path.size() >= sizeof(sockaddr_un::sun_path)) return;
    const int fd = ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return;
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    std::memcpy(a.sun_path, path.c_str(), path.size() + 1);
    if (::connect(fd, reinterpret_cast<sockaddr *>(&a), sizeof a) != 0) {
      ::close(fd);
      return;
    }
    fd_ = fd;
    std::printf(panel_ ? "[teclado] the hub's panel is linked to the on-screen keyboard\n" : "[teclado] the on-screen keyboard is there: Y brings it\n");
    std::fflush(stdout);
  }
  char b[256];
  for (;;) {
    const ssize_t n = ::recv(fd_, b, sizeof b - 1, MSG_DONTWAIT);
    if (n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
      std::printf("[teclado] the on-screen keyboard went away\n");
      std::fflush(stdout);
      drop();
      return;
    }
    if (n < 0) return;
    b[n] = 0;
    int shown = 0, field = 0;
    if (std::sscanf(b, "state %d %d", &shown, &field) == 2) shown_ = shown != 0, field_ = field != 0;
  }
}

void KeyboardLink::layout(pad::Family family) {
  if (fd_ < 0 || layout_ == int(family)) return;
  const auto packet = std::string("layout ") + pad::familyName(family);
  if (::send(fd_, packet.data(), packet.size(), MSG_NOSIGNAL | MSG_DONTWAIT) >= 0) layout_ = int(family);
  else if (errno != EAGAIN) drop();
}

void KeyboardLink::lead(bool on) {
  if (fd_ < 0 || lead_ == (on ? 1 : 0)) return;
  lead_ = on ? 1 : 0;
  send(on ? "lead 1" : "lead 0");
}

void KeyboardLink::showIfLead() { send("show-if-lead"); }

void KeyboardLink::pad(const char *button, char kind) {
  if (fd_ < 0) return;
  send(std::string("pad ") + button + " " + kind);
}
