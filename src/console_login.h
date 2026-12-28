#pragma once

#include "console_startup.h"
#include "service.h"

#include <cerrno>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

namespace consolestart {

inline std::string readSmall(const std::string &path) {
  const int fd = ::open(path.c_str(), O_RDONLY | O_NONBLOCK | O_NOFOLLOW | O_CLOEXEC);
  if (fd < 0) return {};
  char buf[4096];
  struct stat st{};
  const auto n = ::fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_uid == ::getuid()
      ? ::read(fd, buf, sizeof buf) : -1;
  ::close(fd);
  return n > 0 && n < (ssize_t)sizeof buf ? std::string(buf, n) : std::string();
}

inline bool replace(const std::string &path, const std::string &text) {
  if (path.empty() || text.empty() || text.size() >= 4096) return false;
  std::string tmp = path + ".XXXXXX";
  const int fd = ::mkostemp(tmp.data(), O_CLOEXEC);
  if (fd < 0) return false;
  const bool wrote = ::write(fd, text.data(), text.size()) == (ssize_t)text.size();
  if (::close(fd) == 0 && wrote && std::rename(tmp.c_str(), path.c_str()) == 0) return true;
  ::unlink(tmp.c_str());
  return false;
}

inline Mode lastMode(const std::string &path) {
  return readSmall(path) == "console\n" ? Mode::Console : Mode::Desktop;
}

inline bool remember(const std::string &path, Mode mode) {
  if (mode == Mode::Remember) return false;
  const auto value = std::string(name(mode)) + "\n";
  return readSmall(path) == value || replace(path, value);
}

// The desktop runs this once at sign-in. It never starts or enables the service.
inline std::string loginPath() {
  const auto *config = std::getenv("XDG_CONFIG_HOME"), *home = std::getenv("HOME");
  const std::string base = config && *config == '/' ? config :
      home && *home == '/' ? std::string(home) + "/.config" : "";
  return base.empty() ? "" : base + "/autostart/spatialhub-console.desktop";
}

inline constexpr char signature[] = "[Desktop Entry]\nX-SpatialHub-Console-Login=true\n";

inline std::string loginEntry(const std::string &program) {
  if (program.empty() || program.front() != '/' || program.find_first_of("\r\n\t") != std::string::npos) return {};
  // Desktop Entry unescapes the value before it parses quoted Exec arguments.
  std::string executable;
  for (char c : service::execQuoted(program)) {
    if (c == '\\') executable += '\\';
    executable += c;
  }
  return std::string(signature) + "Type=Application\nName=SpatialHub Console\nExec=" + executable +
         " service console-login\nIcon=spatialhub\nTerminal=false\nStartupNotify=false\nX-KDE-autostart-phase=2\n";
}

inline bool removeLogin() {
  const auto path = loginPath();
  return readSmall(path).rfind(signature, 0) != 0 || ::unlink(path.c_str()) == 0 || errno == ENOENT;
}

template<class Save>
bool setMode(Mode mode, const std::string &program, Save save) {
  const auto path = loginPath();
  if (mode == Mode::Desktop) {
    if (!save(name(mode))) return false;
    // A leftover entry is inert because the service also checks the saved mode.
    removeLogin();
    return true;
  }
  const auto entry = loginEntry(program);
  if (path.empty() || entry.empty()) return false;
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
  if (ec) return false;
  const auto previous = readSmall(path);
  struct stat st{};
  if (::lstat(path.c_str(), &st) == 0 && previous.rfind(signature, 0) != 0) return false;
  if (previous != entry && !replace(path, entry)) return false;
  if (save(name(mode))) return true;
  if (previous.empty()) removeLogin();
  else if (previous != entry) replace(path, previous);
  return false;
}

// Scope the one-shot login request to this compositor socket. Either the XDG
// entry or the existing service can be first during graphical startup.
inline std::string requestPath() {
  const auto *runtime = std::getenv("XDG_RUNTIME_DIR"), *display = std::getenv("WAYLAND_DISPLAY");
  if (!runtime || *runtime != '/' || !display || !*display) return {};
  const auto socket = *display == '/' ? std::string(display) : std::string(runtime) + "/" + display;
  struct stat st{};
  if (::stat(socket.c_str(), &st) != 0 || !S_ISSOCK(st.st_mode) || st.st_uid != ::getuid()) return {};
  return std::string(runtime) + "/spatialhub-console-login-" + std::to_string(st.st_dev) + "-" + std::to_string(st.st_ino);
}

inline long long bootSeconds() {
  timespec ts{};
  return ::clock_gettime(CLOCK_BOOTTIME, &ts) == 0 ? ts.tv_sec : -1;
}

inline bool requestLogin() {
  const auto now = bootSeconds();
  return now >= 0 && replace(requestPath(), std::to_string(now));
}

inline bool takeLogin(const std::string &path, long long now) {
  const auto text = readSmall(path);
  if (text.empty() || ::unlink(path.c_str()) != 0 || now < 0) return false;
  // A service restart much later must never replay a login attempt.
  long long issued = 0;
  const auto end = text.data() + text.size();
  const auto result = std::from_chars(text.data(), end, issued);
  return result.ec == std::errc{} && result.ptr == end && issued >= 0 && issued <= now && now - issued <= 30;
}

// A service restart has no new ticket. Give the first desktop state (and
// the Full 3D viewer, if enabled) time to reach the panel before opening it.
class LoginWindow {
public:
  explicit LoginWindow(std::string path) : path_(std::move(path)) {}

  bool poll(double now) {
    if (path_.empty() || now < next_) return false;
    if (start_ < 0) {
      start_ = now;
      next_ = now + 1.5;
      return false;
    }
    if (now - start_ > 30) {
      path_.clear();
      return false;
    }
    next_ = now + 0.5;
    if (!takeLogin(path_, bootSeconds())) return false;
    path_.clear();
    return true;
  }

private:
  std::string path_;
  double start_ = -1, next_ = -1;
};

} // namespace consolestart
