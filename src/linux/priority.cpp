/* priority.cpp — (v1.64) `odysseyvk-priority`: it starts the viewer with CAP_SYS_NICE, what NVIDIA's driver asks for to give its queue
   high or real time priority on the card (`prioridad_video`, `prioridad_juego`, vkdev.cpp).
   The permission on the program itself (`setcap`, 26 Nov) started it in the system's secure mode: KWin could not read who it was, the
   user's bus was not found, and each installation took it away without saying so: in 33 sessions out of 33 the queue came out normal. So it
   goes on this one, which does a single thing: it passes the permission to SpatialHub as an ambient one,
   which does not start the secure mode, and only for the orders that open the viewer. The viewer drops it as soon as it has its queue.
   Without the permission it starts the viewer all the same. install.sh gives it unless both priorities are taken off (v1.68, priority_choice.h; before, only
   to whoever chose one).
   It is an ordinary C++ file without libcap: it is small on purpose */
#include "../util.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <elf.h>
#include <fcntl.h>
#include <linux/capability.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace {

bool rootOwned(const struct stat &entry) {
  return entry.st_uid == 0 && !(entry.st_mode & (S_IWGRP | S_IWOTH));
}

int openTrustedDirectory(const std::string &path) {
  if (path.empty() || path.front() != '/') return -1;
  constexpr int flags = O_PATH | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;
  int dir = ::open("/", flags);
  for (size_t begin = 1; dir >= 0;) {
    struct stat info{};
    if (::fstat(dir, &info) != 0 || !rootOwned(info)) {
      ::close(dir);
      return -1;
    }
    if (begin == path.size()) return dir;
    const size_t slash = path.find('/', begin);
    const std::string component = path.substr(begin, slash - begin);
    const int next = component.empty() || component == "." || component == ".." ? -1 : ::openat(dir, component.c_str(), flags);
    ::close(dir);
    dir = next;
    begin = slash == std::string::npos ? path.size() : slash + 1;
  }
  return -1;
}

bool isTrustedElf(int fd) {
  struct stat info{};
  if (::fstat(fd, &info) != 0 || !S_ISREG(info.st_mode) || !rootOwned(info) ||
      (info.st_mode & (S_ISUID | S_ISGID)) || !(info.st_mode & (S_IXUSR | S_IXGRP | S_IXOTH))) return false;

#if __SIZEOF_POINTER__ == 8
  Elf64_Ehdr header{};
  constexpr int elfClass = ELFCLASS64;
  constexpr size_t programHeaderSize = sizeof(Elf64_Phdr);
#else
  Elf32_Ehdr header{};
  constexpr int elfClass = ELFCLASS32;
  constexpr size_t programHeaderSize = sizeof(Elf32_Phdr);
#endif
  constexpr int elfByteOrder = __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__ ? ELFDATA2LSB : ELFDATA2MSB;
  if (::pread(fd, &header, sizeof header, 0) != static_cast<ssize_t>(sizeof header) ||
      std::memcmp(header.e_ident, ELFMAG, SELFMAG) != 0 ||
      header.e_ident[EI_CLASS] != elfClass || header.e_ident[EI_DATA] != elfByteOrder ||
      header.e_ident[EI_VERSION] != EV_CURRENT || header.e_version != EV_CURRENT ||
      (header.e_type != ET_EXEC && header.e_type != ET_DYN) || header.e_entry == 0 ||
      header.e_ehsize != sizeof header || header.e_phentsize != programHeaderSize || header.e_phnum == 0) return false;
  const auto size = static_cast<uint64_t>(info.st_size);
  return header.e_phoff >= sizeof header && header.e_phoff <= size && header.e_phnum <= (size - header.e_phoff) / programHeaderSize;
}

struct ViewerFile {
  int fd = -1;
  const char *name = nullptr;
};

ViewerFile openTrustedViewer(const std::string &bindir) {
  const int dir = openTrustedDirectory(bindir);
  if (dir < 0) return {};
  for (const char *name : {hubidentity::kAppId, hubidentity::kLegacyAppId}) {
    const int fd = ::openat(dir, name, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) continue;
    if (isTrustedElf(fd)) {
      ::close(dir);
      return {fd, name};
    }
    ::close(fd);
  }
  ::close(dir);
  return {};
}

}  // namespace

int main(int argc, char **argv) {
  if (argc < 2) return 2;
  char buf[4096];
  const ssize_t n = ::readlink("/proc/self/exe", buf, sizeof buf);
  if (n <= 0 || n == static_cast<ssize_t>(sizeof buf)) return 127;
  std::string self(buf, (size_t)n);
  // Only the main executable under the helper's own installation prefix can receive the capability.
  std::string prefix = self;
  for (int i = 0; i < 3; i++) prefix.resize(prefix.rfind('/') == std::string::npos ? 0 : prefix.rfind('/'));
  const std::string bindir = prefix + "/bin";
  /* (2.0) and Full 3D mode's: without it, its queue came out normal («alta no: sin permiso») */
  const bool opens = !std::strcmp(argv[1], "capture3d") || !std::strcmp(argv[1], "test") || !std::strcmp(argv[1], "play") || !std::strcmp(argv[1], "full3d");

  __user_cap_header_struct head{_LINUX_CAPABILITY_VERSION_3, 0};
  __user_cap_data_struct data[2]{};
  const unsigned bit = 1u << CAP_SYS_NICE;
  if (opens && syscall(SYS_capget, &head, data) == 0 && (data[0].permitted & bit)) {
    const ViewerFile target = openTrustedViewer(bindir);
    if (target.fd >= 0) {
      data[0].effective = data[0].permitted = data[0].inheritable = bit;
      data[1].effective = data[1].permitted = data[1].inheritable = 0;
      if (syscall(SYS_capset, &head, data) == 0 && prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_RAISE, CAP_SYS_NICE, 0, 0) == 0) {
        // Execute the inode we validated, even if the package is replaced concurrently.
        std::string viewer = bindir + '/' + target.name;
        argv[0] = viewer.data();
        std::vector<char *> env;
        for (char **var = environ; *var; ++var)
          if (std::strncmp(*var, "LD_", 3) != 0) env.push_back(*var);
        env.push_back(nullptr);
        ::fexecve(target.fd, argv, env.data());
      }
      ::close(target.fd);
    }
  }

  // The ordinary launch may run the rollback script. Clearing permitted and inheritable capabilities also clears ambient ones.
  const __user_cap_data_struct none[2]{};
  if (syscall(SYS_capset, &head, none) != 0) {
    std::perror("spatialhub: could not drop capabilities");
    return 126;
  }
  std::string viewer = bindir + '/' + hubidentity::kAppId;
  argv[0] = viewer.data();
  ::execv(viewer.c_str(), argv);
  if (errno == ENOENT) {
    viewer = bindir + '/' + hubidentity::kLegacyAppId;
    argv[0] = viewer.data();
    ::execv(viewer.c_str(), argv);
  }
  std::perror(viewer.c_str());
  return 127;
}
