#pragma once
/* forge_sink_path.h — (3.5.6) where the viewer listens for Neural Forge's finished frames, shared by the launcher (which
   points NEURAL_FORGE_SECOND_GPU_SINK there), the viewer (which binds it) and the tests.

   The socket lives in a directory of our own, /tmp/spatialhub-forge-<euid>/viewer.sock, so the viewer never fights Neural
   Forge's /tmp/neural-forge-$UID or the layer's /tmp/odysseyvk-capa-UID. /tmp is shared with native Steam's pressure-vessel
   container (the layer's directory already proves it); Flatpak Steam has a private /tmp and is not covered.
   SPATIALHUB_FORGE_SINK_SOCKET, when absolute, replaces the whole path (the bench and the tests).

   The directory must be private: made 0700 where missing (the umask is never touched), then opened without following a
   symlink and checked to be a directory of this user with no group or other bits. Anything else is refused with the reason;
   nothing is ever chmod'ed. Neural Forge checks the same on its side before it connects.

   Written from Neural Forge's published finished-frame protocol v1 (docs/FINISHED_FRAME_CONSUMER_DESIGN.md); no Neural Forge
   code is used. */
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace forgesink {

constexpr const char *kForgeSinkEnv = "NEURAL_FORGE_SECOND_GPU_SINK";
constexpr const char *kSocketOverrideEnv = "SPATIALHUB_FORGE_SINK_SOCKET";

inline std::string socketPath() {
  const char *over = std::getenv(kSocketOverrideEnv);
  if (over && over[0] == '/') return over;
  return "/tmp/spatialhub-forge-" + std::to_string((unsigned long)geteuid()) + "/viewer.sock";
}

// The directory part of an absolute path ("/" for "/x").
inline std::string parentOf(const std::string &path) {
  const size_t slash = path.rfind('/');
  if (slash == std::string::npos) return std::string();
  return slash == 0 ? std::string("/") : path.substr(0, slash);
}

// Absolute, not abstract (no NUL anywhere), and short enough for sockaddr_un with its terminating NUL.
inline bool pathFits(const std::string &path) {
  return !path.empty() && path[0] == '/' && path.find('\0') == std::string::npos && path.size() < sizeof(((sockaddr_un *)nullptr)->sun_path);
}

inline bool ensurePrivateDir(const std::string &dir, std::string &why) {
  if (dir.empty() || dir[0] != '/') {
    why = "the directory " + dir + " is not absolute";
    return false;
  }
  // every missing level, from the top, made 0700
  for (size_t at = 1; at <= dir.size(); at++) {
    if (at != dir.size() && dir[at] != '/') continue;
    const std::string level = dir.substr(0, at);
    if (::mkdir(level.c_str(), 0700) != 0 && errno != EEXIST) {
      why = "could not make " + level + ": " + std::strerror(errno);
      return false;
    }
  }
  const int fd = ::open(dir.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
  if (fd < 0) {
    why = dir + " cannot be opened as a directory without following a link: " + std::strerror(errno);
    return false;
  }
  struct stat st {};
  const int rc = ::fstat(fd, &st);
  ::close(fd);
  if (rc != 0) {
    why = dir + ": " + std::strerror(errno);
    return false;
  }
  if (!S_ISDIR(st.st_mode)) {
    why = dir + " is not a directory";
    return false;
  }
  if (st.st_uid != geteuid()) {
    why = dir + " belongs to another user";
    return false;
  }
  if ((st.st_mode & 077) != 0) {
    char mode[8];
    std::snprintf(mode, sizeof mode, "%04o", (unsigned)(st.st_mode & 07777));
    why = dir + " is open to others (mode " + mode + ")";
    return false;
  }
  return true;
}

}  // namespace forgesink
