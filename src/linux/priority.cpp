/* priority.cpp — (v1.64) `odysseyvk-priority`: it starts the viewer with CAP_SYS_NICE, what NVIDIA's driver asks for to give its queue
   high or real time priority on the card (`prioridad_video`, `prioridad_juego`, vkdev.cpp).
   The permission on the program itself (`setcap`, 26 Nov) started it in the system's secure mode: KWin could not read who it was, the
   user's bus was not found, and each installation took it away without saying so: in 33 sessions out of 33 the queue came out normal. So it
   goes on this one, which does a single thing: it passes the permission to the program next to it (bin/odysseyvk), as an ambient one,
   which does not start the secure mode, and only for the orders that open the viewer. The viewer drops it as soon as it has its queue.
   Without the permission it starts the viewer all the same. install.sh gives it unless both priorities are taken off (v1.68, priority_choice.h; before, only
   to whoever chose one).
   It is an ordinary C++ file without libcap: it is small on purpose */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include <linux/capability.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

int main(int argc, char **argv) {
  char buf[4096];
  const ssize_t n = ::readlink("/proc/self/exe", buf, sizeof buf - 1);
  if (n <= 0) return 127;
  std::string self(buf, (size_t)n);
  /* PREFIX/lib/odysseyvk/odysseyvk-priority -> PREFIX/bin/odysseyvk, and nothing else */
  std::string prefix = self;
  for (int i = 0; i < 3; i++) prefix.resize(prefix.rfind('/') == std::string::npos ? 0 : prefix.rfind('/'));
  const std::string viewer = prefix + "/bin/odysseyvk";
  if (argc < 2) return 2;
  /* (2.0) and Full 3D mode's: without it, its queue came out normal («alta no: sin permiso») */
  const bool opens = !std::strcmp(argv[1], "capture3d") || !std::strcmp(argv[1], "test") || !std::strcmp(argv[1], "play") || !std::strcmp(argv[1], "full3d");

  __user_cap_header_struct head{_LINUX_CAPABILITY_VERSION_3, 0};
  __user_cap_data_struct data[2]{};
  const unsigned bit = 1u << CAP_SYS_NICE;
  if (opens && syscall(SYS_capget, &head, data) == 0 && (data[0].permitted & bit)) {
    /* somebody else's file is not given anything: it has to be root's, and only root's to write */
    struct stat st{};
    const bool trusted = ::stat(viewer.c_str(), &st) == 0 && st.st_uid == 0 && !(st.st_mode & (S_IWGRP | S_IWOTH));
    if (trusted) {
      for (const char *v : {"LD_PRELOAD", "LD_AUDIT", "LD_LIBRARY_PATH"}) ::unsetenv(v);
      data[0].effective = data[0].permitted = data[0].inheritable = bit;
      data[1].effective = data[1].permitted = data[1].inheritable = 0;
      if (syscall(SYS_capset, &head, data) == 0) prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_RAISE, CAP_SYS_NICE, 0, 0);
    }
  }
  argv[0] = const_cast<char *>(viewer.c_str());
  ::execv(viewer.c_str(), argv);
  std::perror(viewer.c_str());
  return 127;
}
