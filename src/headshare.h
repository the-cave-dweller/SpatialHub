/* headshare.h — (2.0) the head as the camera's owner sees it, for everyone else in the runtime.

   Rodolfo: «si estoy en modo 3d y entro al hub, la vista previa de juegos en espera pierde la cámara, ¿no puedes compartir la cámara entre
   todos tus servicios?», «recuerda que somos un runtime». The monitor's camera cannot be opened twice. The viewer of a 3D session (Full 3D
   mode too) tracks the head from it, and the hub's covers at rest (and the controller's carousel) asked for it again with `odysseyvk
   headstream`, which could not open it. Now whoever has the camera writes its last pose here, every frame, and whoever needs one reads it
   instead of opening the camera.

   A few bytes of POSIX shared memory, /spatialhub-head-UID, with a sequence number around each write (odd while it is being written): the
   reader never waits and never sees half a pose. A pose is good for half a second, and only while its writer lives.

   (2.7.9) A second part after the first, for the foveated neural rendering (the neural plugin's src/fovea.h, which reads this
   file without SpatialHub's code, inside a game too): where the head points on the panel (headlook.h) and the panel's size.
   It is marked by its own word, so a reader of the first part alone reads on as before; a reader maps the second part only
   when the file is that long. */
#pragma once

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>

#include <fcntl.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace headshare {

struct Pose {
  bool seen = false;               /* a face is in sight */
  double cm[3] = {0.0, 0.0, 60.0}; /* centimetres from the panel's middle: x to the right, y upwards, z the distance */
  int lookKind = 0;                /* (2.7.9) 0 not said · 1 the head's place · 2 the head's direction */
  double look[2] = {0.0, 0.0};     /* where it points on the panel, the same centimetres */
  double panelCm[2] = {0.0, 0.0};  /* the panel's width and height; 0 not known */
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
  /* (2.7.9) */
  uint32_t more;
  int32_t lookKind;
  double look[2];
  double panelCm[2];
};
constexpr uint32_t kMoreMagic = 0x53485832;   /* "SHX2": the second part is there */
constexpr size_t kFirstPart = offsetof(Shared, more);
inline double now() {
  timespec t{};
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec;
}
inline std::string name() {
  if (const char *t = std::getenv("ODYSSEYVK_HEADSHARE")) return t;   /* tests: another name */
  return "/spatialhub-head-" + std::to_string((unsigned)::getuid());
}
/* `*length`: how much of it is mapped (a file of before 2.7.9 holds the first part only; nothing is read past its end) */
inline Shared *map(bool write, size_t *length = nullptr) {
  const int fd = shm_open(name().c_str(), write ? (O_RDWR | O_CREAT) : O_RDONLY, 0600);
  if (fd < 0) return nullptr;
  struct stat st {};
  if (write ? ::ftruncate(fd, sizeof(Shared)) != 0 : (::fstat(fd, &st) != 0 || (size_t)st.st_size < kFirstPart)) {
    ::close(fd);
    return nullptr;
  }
  const size_t size = write || (size_t)st.st_size >= sizeof(Shared) ? sizeof(Shared) : kFirstPart;
  void *p = ::mmap(nullptr, size, write ? (PROT_READ | PROT_WRITE) : PROT_READ, MAP_SHARED, fd, 0);
  ::close(fd);
  if (length) *length = size;
  return p == MAP_FAILED ? nullptr : static_cast<Shared *>(p);
}
}  // namespace detail

/* the camera's owner: its pose now (every frame is fine: it costs nothing). (2.7.9) `lookKind`, `look` and `panelCm` as in Pose */
inline void publish(bool seen, const double cm[3], int lookKind = 0, const double look[2] = nullptr, const double panelCm[2] = nullptr) {
  static detail::Shared *s = detail::map(true);
  if (!s) return;
  const uint32_t q = __atomic_load_n(&s->seq, __ATOMIC_RELAXED);
  __atomic_store_n(&s->seq, q | 1u, __ATOMIC_RELAXED);
  __atomic_thread_fence(__ATOMIC_RELEASE);
  s->magic = detail::kMagic, s->pid = (int32_t)::getpid(), s->seen = seen ? 1 : 0, s->at = detail::now();
  std::memcpy(s->cm, cm, sizeof s->cm);
  s->more = detail::kMoreMagic, s->lookKind = look ? lookKind : 0;
  s->look[0] = look ? look[0] : 0.0, s->look[1] = look ? look[1] : 0.0;
  s->panelCm[0] = panelCm ? panelCm[0] : 0.0, s->panelCm[1] = panelCm ? panelCm[1] : 0.0;
  __atomic_store_n(&s->seq, (q | 1u) + 1u, __ATOMIC_RELEASE);
}

/* the last pose, if it is younger than `fresh` seconds and its writer still lives */
inline bool read(Pose &out, double fresh = 0.5) {
  static detail::Shared *s = nullptr;
  static size_t length = 0;
  if (!s) s = detail::map(false, &length);   /* until the owner makes it, it is looked for again each time */
  if (!s) return false;
  detail::Shared copy{};
  bool whole = false;
  for (int k = 0; k < 4 && !whole; k++) {
    const uint32_t a = __atomic_load_n(&s->seq, __ATOMIC_ACQUIRE);
    if (a & 1u) continue;
    std::memcpy(&copy, (const void *)s, length);
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    whole = __atomic_load_n(&s->seq, __ATOMIC_RELAXED) == a;
  }
  if (!whole || copy.magic != detail::kMagic || detail::now() - copy.at > fresh) return false;
  if (copy.pid <= 0 || (::kill((pid_t)copy.pid, 0) != 0 && errno == ESRCH)) return false;
  out.seen = copy.seen != 0, out.at = copy.at, out.pid = copy.pid;
  std::memcpy(out.cm, copy.cm, sizeof out.cm);
  out.lookKind = length >= sizeof(detail::Shared) && copy.more == detail::kMoreMagic ? copy.lookKind : 0;
  if (out.lookKind) out.look[0] = copy.look[0], out.look[1] = copy.look[1], out.panelCm[0] = copy.panelCm[0], out.panelCm[1] = copy.panelCm[1];
  return true;
}

}  // namespace headshare
