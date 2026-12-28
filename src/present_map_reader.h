#pragma once
/* present_map_reader.h — (3.5.6) the viewer's side of capa/present_map.h: the map of a game's presents, opened read-only.

   Looked for at most twice a second while it is not there, checked once a second to be the same file (a new game process
   with the same pid makes a new one), and only taken when it is a regular file of this user's whose head names that very
   pid. A map whose game died is unlinked here, as the depth region is (profjuego.cpp). Used on the main thread (how long
   after the game's present a finished frame was taken) and on the depth thread (which depth copy belongs to it), each with
   its own reader. */
#include <fcntl.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <string>

#include "../capa/present_map.h"

class PresentMapReader {
 public:
  PresentMapReader() = default;
  PresentMapReader(const PresentMapReader &) = delete;
  PresentMapReader &operator=(const PresentMapReader &) = delete;
  ~PresentMapReader() { close(); }

  const volatile ShPresentMapHead *open(long pid) {
    const uint64_t now = monotonicNs();
    if (pid != pid_) close(), pid_ = pid, looked_ = 0;
    if (pid_ <= 0) return nullptr;
    char name[64];
    shPresentMapName(pid_, name, sizeof name);
    if (head_ && now - checked_ >= 1000000000ull) {
      checked_ = now;
      struct stat a {}, b {};
      const std::string path = std::string("/dev/shm") + name;
      if (::fstat(fd_, &a) != 0 || ::stat(path.c_str(), &b) != 0 || a.st_ino != b.st_ino) unmap(), looked_ = 0;
    }
    if (head_) return head_;
    if (looked_ && now - looked_ < 500000000ull) return nullptr;
    looked_ = now;
    const int fd = ::shm_open(name, O_RDONLY | O_CLOEXEC, 0);
    if (fd < 0) return nullptr;
    struct stat st {};
    void *m = ::fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_uid == ::getuid() && st.st_size >= (off_t)SH_PRESENT_MAP_BYTES
                  ? ::mmap(nullptr, SH_PRESENT_MAP_BYTES, PROT_READ, MAP_SHARED, fd, 0)
                  : MAP_FAILED;
    if (m == MAP_FAILED) {
      ::close(fd);
      return nullptr;
    }
    const volatile ShPresentMapHead *h = (const volatile ShPresentMapHead *)m;
    if (__atomic_load_n(&h->magic, __ATOMIC_ACQUIRE) != SH_PRESENT_MAP_MAGIC || h->version != SH_PRESENT_MAP_VERSION ||
        h->pid != (int32_t)pid_ || h->entries > SH_PRESENT_MAP_ENTRIES) {
      ::munmap(m, SH_PRESENT_MAP_BYTES);
      ::close(fd);
      return nullptr;
    }
    if (::kill((pid_t)pid_, 0) != 0 && errno == ESRCH) {   /* a game that was killed leaves it behind */
      ::munmap(m, SH_PRESENT_MAP_BYTES);
      ::close(fd);
      ::shm_unlink(name);
      return nullptr;
    }
    fd_ = fd, head_ = h, checked_ = now;
    return head_;
  }
  void close() {
    unmap();
    pid_ = -1;
  }
  static uint64_t monotonicNs() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
  }

 private:
  void unmap() {
    if (head_) ::munmap((void *)head_, SH_PRESENT_MAP_BYTES);
    if (fd_ >= 0) ::close(fd_);
    head_ = nullptr, fd_ = -1;
  }
  long pid_ = -1;
  int fd_ = -1;
  const volatile ShPresentMapHead *head_ = nullptr;
  uint64_t looked_ = 0, checked_ = 0;
};
