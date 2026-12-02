#pragma once

#include <cstdlib>
#include <fcntl.h>
#include <string>
#include <unistd.h>

namespace hubvisibility {

// A shared lock follows each settings layer. Its optional taskbar window can be on another output.
inline std::string lockPath(const std::string &connector) {
  const char *dir = std::getenv("XDG_RUNTIME_DIR");
  if (!dir || !*dir || connector.empty() || connector.find('/') != std::string::npos) return {};
  return std::string(dir) + "/odysseyvk-hub-on-" + connector;
}

class Presence {
public:
  Presence() = default;
  Presence(const Presence &) = delete;
  Presence &operator=(const Presence &) = delete;
  ~Presence() { if (fd >= 0) ::close(fd); }

  void moveTo(const std::string &connector) {
    if (connector == output) return;
    if (fd >= 0) ::close(fd);
    fd = -1;
    output.clear();
    const std::string path = lockPath(connector);
    if (path.empty()) return;
    fd = ::open(path.c_str(), O_CREAT | O_RDWR | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (fd < 0) return;
    struct flock lock{};
    lock.l_type = F_RDLCK;
    lock.l_whence = SEEK_SET;
    if (::fcntl(fd, F_OFD_SETLK, &lock) == 0) output = connector;
    else { ::close(fd); fd = -1; }
  }

private:
  std::string output;
  int fd = -1;
};

inline bool on(const std::string &connector) {
  const std::string path = lockPath(connector);
  if (path.empty()) return false;
  const int fd = ::open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
  if (fd < 0) return false;
  struct flock lock{};
  lock.l_type = F_WRLCK;
  lock.l_whence = SEEK_SET;
  const bool held = ::fcntl(fd, F_OFD_GETLK, &lock) == 0 && lock.l_type != F_UNLCK;
  ::close(fd);
  return held;
}

inline std::string gameDestinationNotice(bool hubVisible, const std::string &hub, const std::string &destination) {
  if (!hubVisible || hub.empty() || destination.empty() || hub == destination || on(destination)) return {};
  return destination;
}

}  // namespace hubvisibility
