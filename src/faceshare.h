/* faceshare.h — (2.7.9) the faces the viewer sees, for the neural plugin's «Caras con detalle» (plugin 0.4.1, its src/fovea.h,
   which reads this file without SpatialHub's code, inside a game too).

   Rodolfo: whenever a face is seen, a full-detail box on it. The plugin cannot look for faces inside a game (no OpenCV in
   Steam's container); the viewer has the captured frame already, looks for them a few times a second (face_watch.h) and
   writes the boxes here: POSIX shared memory, /spatialhub-faces-UID, with a sequence number around each write (odd while it
   is being written), as the headshare (headshare.h). A file of its own, not a third part of the headshare: that one's
   writer is the camera's owner, which may be another process (`headstream --share`). */
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace faceshare {

constexpr int kMax = 8;
struct Face {
  float x, y, w, h;   /* the face's box in parts of the frame: its top left corner and its size, y down */
  float score;
  uint32_t id;        /* the same face from one detection to the next */
};

namespace detail {
constexpr uint32_t kMagic = 0x53484631;   /* "SHF1" */
struct Shared {
  uint32_t magic;
  uint32_t seq;
  int32_t pid;
  uint32_t count;
  double at;          /* CLOCK_MONOTONIC */
  uint32_t content;   /* 0 desktop · 1 video · 2 game */
  uint32_t width, height;
  uint32_t serial;
  char app[32];
  Face faces[kMax];
};
static_assert(sizeof(Shared) == 264, "faceshare: the plugin reads this layout");
inline std::string name() {
  if (const char *t = std::getenv("SPATIALHUB_FACESHARE")) return t;   /* tests: another name */
  return "/spatialhub-faces-" + std::to_string((unsigned)::getuid());
}
}  // namespace detail

/* the viewer: this frame's faces (`count` of them, at most kMax), what the frame shows and its size */
inline void publish(const Face *faces, int count, int content, const std::string &app, int width, int height) {
  static detail::Shared *s = [] {
    const int fd = shm_open(detail::name().c_str(), O_RDWR | O_CREAT, 0600);
    if (fd < 0) return (detail::Shared *)nullptr;
    void *p = ::ftruncate(fd, sizeof(detail::Shared)) == 0 ? ::mmap(nullptr, sizeof(detail::Shared), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0) : MAP_FAILED;
    ::close(fd);
    return p == MAP_FAILED ? (detail::Shared *)nullptr : static_cast<detail::Shared *>(p);
  }();
  if (!s) return;
  timespec t{};
  clock_gettime(CLOCK_MONOTONIC, &t);
  const uint32_t q = __atomic_load_n(&s->seq, __ATOMIC_RELAXED);
  __atomic_store_n(&s->seq, q | 1u, __ATOMIC_RELAXED);
  __atomic_thread_fence(__ATOMIC_RELEASE);
  s->magic = detail::kMagic, s->pid = (int32_t)::getpid(), s->at = (double)t.tv_sec + 1e-9 * (double)t.tv_nsec;
  s->content = (uint32_t)content, s->width = (uint32_t)width, s->height = (uint32_t)height, s->serial++;
  std::memset(s->app, 0, sizeof s->app);
  std::strncpy(s->app, app.c_str(), sizeof s->app - 1);
  s->count = (uint32_t)(count < 0 ? 0 : count > kMax ? kMax : count);
  for (uint32_t i = 0; i < s->count; i++) s->faces[i] = faces[i];
  __atomic_store_n(&s->seq, (q | 1u) + 1u, __ATOMIC_RELEASE);
}

}  // namespace faceshare
