/* plataforma.cpp (POSIX) — the part of plataforma.h that is the same on Linux and macOS. (v1.18) */
#include "plataforma.h"

#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

namespace plat {

/* double fork with setsid: the grandchild is orphaned (init reaps it) and in its own session; the intermediate child is
   reaped right here, so no zombies are left */
bool lanzarSuelto(const std::vector<std::string> &argv) {
  if (argv.empty()) return false;
  const pid_t pid = ::fork();
  if (pid < 0) return false;
  if (pid == 0) {
    ::setsid();
    if (::fork() != 0) ::_exit(0);
    const int nulo = ::open("/dev/null", O_RDWR);
    if (nulo >= 0) {
      ::dup2(nulo, 0);
      ::dup2(nulo, 1);
      ::dup2(nulo, 2);
    }
    std::vector<char *> a;
    for (const std::string &s : argv) a.push_back(const_cast<char *>(s.c_str()));
    a.push_back(nullptr);
    ::execvp(a[0], a.data());
    ::_exit(127);
  }
  int st = 0;
  ::waitpid(pid, &st, 0);
  return true;
}

}  // namespace plat
