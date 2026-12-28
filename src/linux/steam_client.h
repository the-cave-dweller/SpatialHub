#pragma once

#include "steam_store.h"
#include <cerrno>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

namespace steamstore {
// Success only means the detached handler started. Steam owns the result.
inline bool dispatch(const Request &request, bool flatpakInstalled) {
  const std::string link = request.clientURI();
  const char *uri = link.c_str();
  // The protocol handler owns login, the cart and all purchases. Only pass
  // fixed URIs. Close the status pipe on exec, even if the client stays up.
  int status[2];
  if (::pipe2(status, O_CLOEXEC) != 0) return false;
  const pid_t pid = ::fork();
  if (pid == 0) {
    ::close(status[0]);
    ::setsid();
    const pid_t worker = ::fork();
    if (worker > 0) ::_exit(0);
    if (worker == 0) {
      ::execlp("steam", "steam", uri, (char *)nullptr);
      if (flatpakInstalled)
        ::execlp("flatpak", "flatpak", "run", "com.valvesoftware.Steam", uri, (char *)nullptr);
      ::execlp("xdg-open", "xdg-open", uri, (char *)nullptr);
    }
    const char failed = 1;
    const auto sent = ::write(status[1], &failed, 1);
    (void)sent;
    ::_exit(127);
  }
  ::close(status[1]);
  char failure;
  ssize_t n;
  do n = ::read(status[0], &failure, 1); while (n < 0 && errno == EINTR);
  ::close(status[0]);
  if (pid <= 0) return false;
  int code = 0;
  pid_t waited;
  do waited = ::waitpid(pid, &code, 0); while (waited < 0 && errno == EINTR);
  return waited == pid && n == 0 && WIFEXITED(code) && WEXITSTATUS(code) == 0;
}
} // namespace steamstore
