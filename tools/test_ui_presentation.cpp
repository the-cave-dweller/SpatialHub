// c++ -std=c++17 -Isrc tools/test_ui_presentation.cpp -o /tmp/test_ui_presentation
#include "linux/ui_presentation.h"
#include <cassert>
#include <cstdio>
#include <sys/wait.h>

int main() {
  using namespace uipresentation;
  char tmp[] = "/tmp/spatialhub-presentation-XXXXXX";
  assert(::mkdtemp(tmp));
  ::setenv("XDG_RUNTIME_DIR", tmp, 1);
  const std::string path = std::string(tmp) + "/spatialhub-present-ui.lock";
  Watch service;
  assert(!service.active(0) && ::access(path.c_str(), F_OK) != 0);
  {
    Lease lease, other;
    assert(lease.acquire() && !other.acquire());
    assert(!service.active(.1) && service.active(.4));
  }
  assert(!service.active(.8));
  int signal[2];
  assert(::pipe(signal) == 0);
  const auto child = ::fork();
  assert(child >= 0);
  if (!child) {
    ::close(signal[0]);
    Lease lease;
    if (!lease.acquire() || ::write(signal[1], "1", 1) != 1) _exit(1);
    ::pause();
    _exit(2);
  }
  ::close(signal[1]);
  char ready;
  assert(::read(signal[0], &ready, 1) == 1 && service.active(1.2));
  ::close(signal[0]);
  assert(::kill(child, SIGKILL) == 0);
  int status;
  assert(::waitpid(child, &status, 0) == child && WIFSIGNALED(status));
  assert(!service.active(1.6));
  assert(::unlink(path.c_str()) == 0);
  assert(::symlink("other", path.c_str()) == 0);
  assert(!Lease().acquire() && !service.active(2));
  assert(::unlink(path.c_str()) == 0);
  assert(::rmdir(tmp) == 0);
  ::unsetenv("XDG_RUNTIME_DIR");
  assert(!Lease().acquire());
  std::puts("Presentation lease, contention, process exit and invalid runtime passed");
}
