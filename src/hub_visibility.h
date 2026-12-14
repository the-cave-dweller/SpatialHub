#pragma once

#include <cstdlib>
#include <fcntl.h>
#include <string>
#include <unistd.h>
#ifdef _WIN32
#include "plataforma.h"   /* (M8) a named flag of the session instead of the runtime folder's lock file */
#endif

namespace hubvisibility {

// A shared lock follows each settings layer. Its optional taskbar window can be on another output.
inline std::string lockPath(const std::string &connector) {
#ifdef _WIN32
  if (connector.empty() || connector.find_first_of("/\\") != std::string::npos) return {};
  return "odysseyvk-hub-on-" + connector;   /* the flag's name */
#else
  const char *dir = std::getenv("XDG_RUNTIME_DIR");
  if (!dir || !*dir || connector.empty() || connector.find('/') != std::string::npos) return {};
  return std::string(dir) + "/odysseyvk-hub-on-" + connector;
#endif
}

class Presence {
public:
  Presence() = default;
  Presence(const Presence &) = delete;
  Presence &operator=(const Presence &) = delete;
#ifdef _WIN32
  ~Presence() { plat::releaseFlag(flag); }
  void moveTo(const std::string &connector) {
    if (connector == output) return;
    plat::releaseFlag(flag);
    flag = nullptr;
    output.clear();
    const std::string name = lockPath(connector);
    if (!name.empty() && (flag = plat::holdFlag(name))) output = connector;
  }

private:
  std::string output;
  void *flag = nullptr;
};
#else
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
#endif

inline bool on(const std::string &connector) {
  const std::string path = lockPath(connector);
  if (path.empty()) return false;
#ifdef _WIN32
  return plat::flagHeld(path);
#else
  const int fd = ::open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
  if (fd < 0) return false;
  struct flock lock{};
  lock.l_type = F_WRLCK;
  lock.l_whence = SEEK_SET;
  const bool held = ::fcntl(fd, F_OFD_GETLK, &lock) == 0 && lock.l_type != F_UNLCK;
  ::close(fd);
  return held;
#endif
}

inline std::string gameDestinationNotice(bool hubVisible, const std::string &hub, const std::string &destination) {
  if (!hubVisible || hub.empty() || destination.empty() || hub == destination || on(destination)) return {};
  return destination;
}

}  // namespace hubvisibility
