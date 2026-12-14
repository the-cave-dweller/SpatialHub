/* gamescope_mode.h — (v1.57) the resolution of the desktop a game sees inside its gamescope, read and changed with the game open.
   gamescope changes it itself when the root window of its Xwayland is given GAMESCOPE_XWAYLAND_MODE_CONTROL (it is what Steam does
   on the Deck): the root is resized, the full screen game's window with it, and the game is told as if the monitor had changed mode.
   The X protocol goes by hand over its socket (four requests): no library, and nothing that ends the process if that gamescope dies
   half way */
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#ifndef _WIN32   /* gamescope is Linux's: on Windows no process is a gamescope and no Xwayland answers */
#include <dirent.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif

#include "game_command.h"
#include "util.h"

namespace gsmode {

struct Size {
  int w = 0, h = 0;
  bool valid() const { return w > 0 && h > 0; }
  bool operator==(const Size &o) const { return w == o.w && h == o.h; }
  bool operator!=(const Size &o) const { return !(*this == o); }
};

inline std::vector<std::string> argsOf(long pid) {
  std::vector<std::string> v;
  std::string c;
  if (pid <= 0 || !readSmallFile("/proc/" + std::to_string(pid) + "/cmdline", c)) return v;
  for (size_t a = 0; a < c.size();) {
    size_t b = c.find('\0', a);
    if (b == std::string::npos) b = c.size();
    v.push_back(c.substr(a, b - a));
    a = b + 1;
  }
  return v;
}

/* what a gamescope was started with: the size the game sees (-w -h; without them, -W -H; without those, 1280x720) and its scaler */
struct Line {
  Size own;
  std::string scaler;
  bool native = false;   /* no explicit size or scaling, and SpatialHub's game wrapper sets the display resolution */
};
inline Line lineOf(const std::vector<std::string> &args) {
  int w = 0, h = 0, W = 0, H = 0;
  Line l;
  bool sized = false, upscales = false;
  size_t i = 1;
  for (; i < args.size() && args[i] != "--"; i++) {
    std::string k = args[i], v = i + 1 < args.size() ? args[i + 1] : std::string();
    const size_t eq = k.rfind("--", 0) == 0 ? k.find('=') : std::string::npos;
    if (eq != std::string::npos) v = k.substr(eq + 1), k.resize(eq);
    if (k == "-w" || k == "--nested-width") w = std::atoi(v.c_str()), sized = true;
    else if (k == "-h" || k == "--nested-height") h = std::atoi(v.c_str()), sized = true;
    else if (k == "-W" || k == "--output-width") W = std::atoi(v.c_str()), sized = true;
    else if (k == "-H" || k == "--output-height") H = std::atoi(v.c_str()), sized = true;
    else if (k == "-S" || k == "--scaler") l.scaler = v;
    else if (k == "-F" || k == "--filter") upscales = v != "linear" && v != "nearest";
    else if (k == "-U" || k == "-Y") upscales = true;   /* those from before -F */
  }
  const bool wrapped = i < args.size() && !game_command::readPrefix(args, i + 1, args.size()).wrappers.empty();
  /* one that is not ours (typed by hand, Lutris) is left as it is: nothing would set its size before it starts */
  l.native = !sized && !upscales && l.scaler.empty() && wrapped;
  if (H <= 0) H = W > 0 ? W * 9 / 16 : 720;
  if (W <= 0) W = H * 16 / 9;
  if (h <= 0) h = w > 0 ? w * 9 / 16 : H;
  if (w <= 0) w = h == H ? W : h * 16 / 9;
  l.own = {w, h};
  return l;
}
inline Line lineOfPid(long gamescope) { return lineOf(argsOf(gamescope)); }

inline long parentOf(long pid) {
  std::string st;
  if (!readSmallFile("/proc/" + std::to_string(pid) + "/stat", st)) return 0;
  const size_t end = st.rfind(')');
  long pp = 0;
  char s = 0;
  if (end == std::string::npos || std::sscanf(st.c_str() + end + 1, " %c %ld", &s, &pp) != 2) return 0;
  return pp;
}
inline bool isGamescope(long pid) {
  std::string c;
  return pid > 0 && readSmallFile("/proc/" + std::to_string(pid) + "/comm", c) && c.rfind("gamescope", 0) == 0 && c.rfind("gamescopereaper", 0) != 0;
}
/* the gamescope this process hangs from, 0 = none */
inline long gamescopeAbove(long pid) {
  for (int k = 0; k < 12 && pid > 1; k++, pid = parentOf(pid))
    if (isGamescope(pid)) return pid;
  return 0;
}

/* the display of its Xwayland (":1"): the one gamescope gives its own child (its reaper). Further down is of no use: inside Steam's
   container it has another number. And the Xwayland does not hang from it (it starts forked twice) */
inline std::string displayOf(long gamescope) {
  if (gamescope <= 0) return {};
  DIR *d = ::opendir("/proc");
  if (!d) return {};
  std::string display;
  while (display.empty()) {
    dirent *e = ::readdir(d);
    if (!e) break;
    if (e->d_name[0] < '1' || e->d_name[0] > '9' || parentOf(std::atol(e->d_name)) != gamescope) continue;
    std::string env;
    if (!readSmallFile(std::string("/proc/") + e->d_name + "/environ", env)) continue;
    for (size_t a = 0; a < env.size();) {
      size_t b = env.find('\0', a);
      if (b == std::string::npos) b = env.size();
      if (env.compare(a, 9, "DISPLAY=:") == 0) display = env.substr(a + 8, b - a - 8);
      a = b + 1;
    }
  }
  ::closedir(d);
  return display;
}

/* the Steam appid of the game that runs inside that gamescope, by the environment Steam gave what hangs from it (gamescope's own is
   not always readable: it carries a capability). Empty = not from Steam, or it has not started yet */
inline std::string steamAppInside(long gamescope) {
  if (gamescope <= 0) return {};
  DIR *d = ::opendir("/proc");
  if (!d) return {};
  std::string id;
  while (id.empty()) {
    dirent *e = ::readdir(d);
    if (!e) break;
    if (e->d_name[0] < '1' || e->d_name[0] > '9') continue;
    std::string env;
    if (!readSmallFile(std::string("/proc/") + e->d_name + "/environ", env) || env.find("SteamAppId=") == std::string::npos) continue;
    long p = std::atol(e->d_name);
    for (int k = 0; k < 16 && p > 1 && p != gamescope; k++) p = parentOf(p);
    if (p != gamescope) continue;
    for (size_t a = 0; a < env.size();) {
      size_t b = env.find('\0', a);
      if (b == std::string::npos) b = env.size();
      if (env.compare(a, 11, "SteamAppId=") == 0) {
        const std::string v = env.substr(a + 11, b - a - 11);
        if (!v.empty() && v != "0" && v.find_first_not_of("0123456789") == std::string::npos) id = v;
      }
      a = b + 1;
    }
  }
  ::closedir(d);
  return id;
}

/* a connection to that Xwayland, only for this */
#ifdef _WIN32
class X {
 public:
  bool open(const std::string &) { return false; }
  Size rootSize() { return {}; }
  bool setCardinals(const char *, const std::vector<uint32_t> &) { return false; }
  bool tap(uint8_t, uint8_t) { return false; }
};
#else
class X {
 public:
  ~X() {
    if (fd_ >= 0) ::close(fd_);
  }
  bool open(const std::string &display) {
    const size_t c = display.find(':');
    if (c == std::string::npos) return false;
    const int n = std::atoi(display.c_str() + c + 1);
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    std::snprintf(a.sun_path, sizeof a.sun_path, "/tmp/.X11-unix/X%d", n);
    fd_ = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd_ < 0 || ::connect(fd_, (const sockaddr *)&a, sizeof a) != 0) return false;
    const uint8_t hello[12] = {'l', 0, 11, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    uint8_t head[8];
    if (!put(hello, sizeof hello) || !get(head, sizeof head) || head[0] != 1) return false;
    std::vector<uint8_t> b((size_t)(head[6] | head[7] << 8) * 4);
    if (b.size() < 32 || !get(b.data(), b.size())) return false;
    const size_t vendor = (size_t)(b[16] | b[17] << 8), formats = b[21];
    const size_t screen = 32 + ((vendor + 3) & ~(size_t)3) + formats * 8;
    if (b[20] < 1 || b.size() < screen + 24) return false;
    std::memcpy(&root_, &b[screen], 4);
    return true;
  }
  Size rootSize() {
    uint8_t q[8] = {14, 0, 2, 0}, r[32];
    std::memcpy(q + 4, &root_, 4);
    if (!put(q, sizeof q) || !reply(r)) return {};
    return {r[16] | r[17] << 8, r[18] | r[19] << 8};
  }
  bool setCardinals(const char *atomName, const std::vector<uint32_t> &v) {
    const uint32_t a = atom(atomName);
    if (!a) return false;
    std::vector<uint8_t> q(24 + v.size() * 4, 0);
    q[0] = 18, q[2] = (uint8_t)(q.size() / 4), q[16] = 32;
    const uint32_t cardinal = 6, n = (uint32_t)v.size();
    std::memcpy(&q[4], &root_, 4), std::memcpy(&q[8], &a, 4), std::memcpy(&q[12], &cardinal, 4), std::memcpy(&q[20], &n, 4);
    std::memcpy(&q[24], v.data(), v.size() * 4);
    const uint8_t sync[4] = {43, 0, 1, 0};
    uint8_t r[32];
    return put(q.data(), q.size()) && put(sync, sizeof sync) && reply(r);
  }

  /* a key, pressed and released with another one held (X keycodes), by the XTEST extension */
  bool tap(uint8_t held, uint8_t key) {
    const char name[] = "XTEST";
    uint8_t q[16] = {98, 0, 4, 0, 5, 0, 0, 0}, r[32];
    std::memcpy(q + 8, name, 5);
    if (!put(q, sizeof q) || !reply(r) || r[8] != 1) return false;
    const uint8_t opcode = r[9];
    auto fake = [&](uint8_t type, uint8_t code, uint32_t wait) {
      uint8_t f[36] = {opcode, 2, 9, 0, type, code};
      std::memcpy(f + 8, &wait, 4);
      return put(f, sizeof f);
    };
    const uint8_t sync[4] = {43, 0, 1, 0};
    return fake(2, held, 0) && fake(2, key, 40) && fake(3, key, 80) && fake(3, held, 40) && put(sync, sizeof sync) && reply(r);
  }

 private:
  int fd_ = -1;
  uint32_t root_ = 0;
  uint32_t atom(const char *name) {
    const size_t n = std::strlen(name);
    std::vector<uint8_t> q((8 + n + 3) & ~(size_t)3, 0);
    q[0] = 16, q[2] = (uint8_t)(q.size() / 4), q[4] = (uint8_t)n;
    std::memcpy(&q[8], name, n);
    uint8_t r[32];
    uint32_t a = 0;
    if (put(q.data(), q.size()) && reply(r)) std::memcpy(&a, r + 8, 4);
    return a;
  }
  bool put(const void *p, size_t n) {
    const uint8_t *b = (const uint8_t *)p;
    while (n > 0) {
      const ssize_t k = ::send(fd_, b, n, MSG_NOSIGNAL);
      if (k <= 0) return false;
      b += k, n -= (size_t)k;
    }
    return true;
  }
  bool get(void *p, size_t n) {
    uint8_t *b = (uint8_t *)p;
    while (n > 0) {
      pollfd f{fd_, POLLIN, 0};
      if (::poll(&f, 1, 1500) <= 0) return false;
      const ssize_t k = ::recv(fd_, b, n, 0);
      if (k <= 0) return false;
      b += k, n -= (size_t)k;
    }
    return true;
  }
  /* the next reply; events on the way are let go */
  bool reply(uint8_t *r) {
    for (int k = 0; k < 64; k++) {
      if (!get(r, 32)) return false;
      if (r[0] == 0) return false;
      if (r[0] != 1) continue;
      uint32_t more = 0;
      std::memcpy(&more, r + 4, 4);
      std::vector<uint8_t> rest((size_t)more * 4);
      return rest.size() < 65536 && (rest.empty() || get(rest.data(), rest.size()));
    }
    return false;
  }
};
#endif

/* `scaler`: -1 = as it is, 2 = fit, 3 = fill, 4 = stretch (gamescope's numbers) */
inline bool set(const std::string &display, Size s, int scaler = -1) {
  X x;
  if (!s.valid() || !x.open(display)) return false;
  if (scaler >= 0) x.setCardinals("GAMESCOPE_NEW_SCALING_SCALER", {(uint32_t)scaler});
  return x.setCardinals("GAMESCOPE_XWAYLAND_MODE_CONTROL", {0u, (uint32_t)s.w, (uint32_t)s.h, 1u});
}
/* Alt+Enter, for the game that has the focus in there: the usual shortcut for going in and out of full screen */
inline bool altEnter(const std::string &display) {
  X x;
  return x.open(display) && x.tap(64, 36);
}
inline Size get(const std::string &display) {
  X x;
  return x.open(display) ? x.rootSize() : Size{};
}

}  // namespace gsmode
