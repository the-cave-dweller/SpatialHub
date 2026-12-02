/* headshare.h — (2.0) the head as the camera's owner sees it, for everyone else in the runtime.

   Rodolfo: «si estoy en modo 3d y entro al hub, la vista previa de juegos en espera pierde la cámara, ¿no puedes compartir la cámara entre
   todos tus servicios?», «recuerda que somos un runtime». The monitor's camera cannot be opened twice. The viewer of a 3D session (Full 3D
   mode too) tracks the head from it, and the hub's covers at rest (and the controller's carousel) asked for it again with `odysseyvk
   headstream`, which could not open it. Now whoever has the camera writes its last pose here, every frame, and whoever needs one reads it
   instead of opening the camera.

   A few bytes of POSIX shared memory, /spatialhub-head-UID, with a sequence number around each write (odd while it is being written): the
   reader never waits and never sees half a pose. A pose is good for half a second, and only while its writer lives. */
#pragma once

#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>

#include <fcntl.h>
#include <signal.h>
#include <sys/mman.h>
#include <unistd.h>

namespace headshare {

struct Pose {
  bool seen = false;               /* a face is in sight */
  double cm[3] = {0.0, 0.0, 60.0}; /* centimetres from the panel's middle: x to the right, y upwards, z the distance */
  double at = 0.0;                 /* when (CLOCK_MONOTONIC, seconds) */
  int pid = 0;                     /* who wrote it */
};

namespace detail {
constexpr uint32_t kMagic = 0x53484431;   /* "SHD1" */
struct Shared {
  uint32_t magic;
  uint32_t seq;
  int32_t pid;
  int32_t seen;
  double at;
  double cm[3];
};
inline double now() {
  timespec t{};
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec;
}
inline std::string name() {
  if (const char *t = std::getenv("ODYSSEYVK_HEADSHARE")) return t;   /* tests: another name */
  return "/spatialhub-head-" + std::to_string((unsigned)::getuid());
}
inline Shared *map(bool write) {
  const int fd = shm_open(name().c_str(), write ? (O_RDWR | O_CREAT) : O_RDONLY, 0600);
  if (fd < 0) return nullptr;
  if (write && ::ftruncate(fd, sizeof(Shared)) != 0) {
    ::close(fd);
    return nullptr;
  }
  void *p = ::mmap(nullptr, sizeof(Shared), write ? (PROT_READ | PROT_WRITE) : PROT_READ, MAP_SHARED, fd, 0);
  ::close(fd);
  return p == MAP_FAILED ? nullptr : static_cast<Shared *>(p);
}
}  // namespace detail

/* the camera's owner: its pose now (every frame is fine: it costs nothing) */
inline void publish(bool seen, const double cm[3]) {
  static detail::Shared *s = detail::map(true);
  if (!s) return;
  const uint32_t q = __atomic_load_n(&s->seq, __ATOMIC_RELAXED);
  __atomic_store_n(&s->seq, q | 1u, __ATOMIC_RELAXED);
  __atomic_thread_fence(__ATOMIC_RELEASE);
  s->magic = detail::kMagic, s->pid = (int32_t)::getpid(), s->seen = seen ? 1 : 0, s->at = detail::now();
  std::memcpy(s->cm, cm, sizeof s->cm);
  __atomic_store_n(&s->seq, (q | 1u) + 1u, __ATOMIC_RELEASE);
}

/* the last pose, if it is younger than `fresh` seconds and its writer still lives */
inline bool read(Pose &out, double fresh = 0.5) {
  static detail::Shared *s = nullptr;
  if (!s) s = detail::map(false);   /* until the owner makes it, it is looked for again each time */
  if (!s) return false;
  detail::Shared copy{};
  bool whole = false;
  for (int k = 0; k < 4 && !whole; k++) {
    const uint32_t a = __atomic_load_n(&s->seq, __ATOMIC_ACQUIRE);
    if (a & 1u) continue;
    std::memcpy(&copy, (const void *)s, sizeof copy);
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    whole = __atomic_load_n(&s->seq, __ATOMIC_RELAXED) == a;
  }
  if (!whole || copy.magic != detail::kMagic || detail::now() - copy.at > fresh) return false;
  if (copy.pid <= 0 || (::kill((pid_t)copy.pid, 0) != 0 && errno == ESRCH)) return false;
  out.seen = copy.seen != 0, out.at = copy.at, out.pid = copy.pid;
  std::memcpy(out.cm, copy.cm, sizeof out.cm);
  return true;
}

}  // namespace headshare
