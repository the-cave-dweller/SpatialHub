// One return to the library after the launcher panel exits. A marker only restores focus, never starts a game.
#pragma once

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <sstream>
#include <string>
#include <unistd.h>
#include <vector>

namespace padresume {

struct Selection {
  std::string id;
  int fromEnd = 0;
  bool carousel = false;
  explicit operator bool() const {
    return id.size() > 6 && id.size() <= 512 && id.compare(0, 6, "juego:") == 0 &&
           id.find_first_of("\n\r\0", 0, 3) == std::string::npos && fromEnd >= 0;
  }
  // The alphabetical copy stays last even if launching the game just added it to Recents.
  int row(const std::vector<std::string> &ids) const {
    if (!*this) return -1;
    int skip = fromEnd, match = -1;
    for (int i = (int)ids.size() - 1; i >= 0; --i) {
      if (ids[(size_t)i] != id) continue;
      match = i;
      if (skip-- == 0) break;
    }
    return match;
  }
};

inline Selection capture(const std::vector<std::string> &ids, int row, const std::string &id, bool carousel) {
  Selection result{id, 0, carousel};
  if (!result || carousel) return result;
  if (row < 0 || (size_t)row >= ids.size() || ids[(size_t)row] != id) return {};
  for (size_t i = (size_t)row + 1; i < ids.size(); ++i)
    if (ids[i] == id) ++result.fromEnd;
  return result;
}

inline std::string marker() {
  const char *dir = std::getenv("XDG_RUNTIME_DIR");
  return dir && *dir == '/' ? std::string(dir) + "/spatialhub-pad-return" : std::string();
}

inline bool save(const Selection &s, long long now) {
  const auto path = marker();
  if (!s || path.empty()) return false;
  std::string temp = path + "-XXXXXX";
  const int fd = ::mkstemp(temp.data());
  if (fd < 0) return false;
  const auto data = std::to_string(now) + " " + std::to_string(s.fromEnd) + (s.carousel ? " 1\n" : " 0\n") + s.id;
  const bool wrote = ::write(fd, data.data(), data.size()) == (ssize_t)data.size();
  if (::close(fd) == 0 && wrote && std::rename(temp.c_str(), path.c_str()) == 0) return true;
  std::remove(temp.c_str());
  return false;
}

inline Selection take(long long now) {
  const auto path = marker();
  if (path.empty()) return {};
  const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
  if (fd < 0) return {};
  char buf[640];
  const ssize_t n = ::unlink(path.c_str()) == 0 ? ::read(fd, buf, sizeof buf) : -1;
  ::close(fd);
  if (n <= 0 || (size_t)n == sizeof buf) return {};
  std::istringstream in(std::string(buf, (size_t)n));
  long long saved;
  Selection s;
  if (!(in >> saved >> s.fromEnd >> s.carousel) || in.get() != '\n' || !std::getline(in, s.id) ||
      !in.eof() || !s || saved < 0 || saved > now || now - saved > 24 * 60 * 60) return {};
  return s;
}

// A stick already tilted on reconnect must return to centre before it moves the pointer or library.
// Drift on an axis must never lock out the buttons.
struct AxisPair {
  bool blocked = false;
  void filter(float &x, float &y, float deadZone = 0.18f) {
    if (!blocked) return;
    blocked = x*x + y*y > deadZone * deadZone;
    x = y = 0.0f;
  }
};

struct Reconnect {
  unsigned revision = 0;
  bool waiting = false;
  AxisPair left, right, triggers;
  bool changed(unsigned observed) {
    if (revision == observed) return false;
    revision = observed;
    waiting = left.blocked = right.blocked = triggers.blocked = true;
    return true;
  }
  bool block(bool idle) {
    if (!waiting) return false;
    waiting = !idle;
    return true;
  }
};

}  // namespace padresume
