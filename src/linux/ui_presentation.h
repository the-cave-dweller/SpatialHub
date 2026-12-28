#pragma once
#include <cerrno>
#include <cstdlib>
#include <fcntl.h>
#include <string>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace uipresentation {
// The command owns the lease. A closed terminal, interrupt or crash releases
// it in the kernel, even if the empty lock file survives until logout.
inline int openLock(bool create) {
  const char *runtime = std::getenv("XDG_RUNTIME_DIR");
  if (!runtime || runtime[0] != '/') return -1;
  const std::string path = std::string(runtime) + "/spatialhub-present-ui.lock";
  const int mode = create ? O_RDWR | O_CREAT : O_RDONLY;
  const int fd = ::open(path.c_str(), mode | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK, 0600);
  if (fd < 0) return -1;
  struct stat info{};
  if (::fstat(fd, &info) == 0 && S_ISREG(info.st_mode) && info.st_uid == ::getuid() && info.st_nlink == 1) return fd;
  ::close(fd);
  return -1;
}

class Lease {
  int fd_ = -1;
public:
  Lease() = default;
  Lease(const Lease &) = delete;
  Lease &operator=(const Lease &) = delete;
  ~Lease() { if (fd_ >= 0) ::close(fd_); }
  bool acquire() {
    if (fd_ >= 0) return true;
    const int fd = openLock(true);
    if (fd < 0) return false;
    if (::flock(fd, LOCK_EX | LOCK_NB) != 0) {
      ::close(fd);
      return false;
    }
    fd_ = fd;
    return true;
  }
};

class Watch {
  double next_ = -1;
  bool active_ = false;
public:
  bool active(double now) {
    if (now < next_) return active_;
    next_ = now + .35;
    const int fd = openLock(false);
    active_ = fd >= 0 && ::flock(fd, LOCK_SH | LOCK_NB) < 0 && errno == EWOULDBLOCK;
    if (fd >= 0) ::close(fd);
    return active_;
  }
};
} // namespace uipresentation
