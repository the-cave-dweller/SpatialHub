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
   when the file is that long.

   (Windows, docs/PORT-WINDOWS.md M1) the same layout in named sections, without the user's number: `Local\spatialhub-head`
   (and -source, -angles) written by the camera's owner in this session, and `Global\spatialhub-head` written by a service
   (session 0: the VM bridge, which gives a Windows guest the Linux host's pose, its `at` on this machine's clock). A
   reader takes Global\ first and Local\ when Global\ has no fresh pose; a service writes Global\ readable by every
   user. The clock is QueryPerformanceCounter's (the monotonic clock of posix_compat.h), which every process of the machine
   reads alike; whether the writer lives is OpenProcess's answer (kill(pid, 0) there). */
#pragma once

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>

#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#ifdef _WIN32
#include "../capa/msvc_atomics.h"   /* the GCC atomic builtins, for MSVC */
#include <windows.h>
#include <sddl.h>
/* windows.h still defines the 16-bit `near` and `far` as nothing; the common code has names like them (capa/shared_region.h) */
#ifdef near
#undef near
#undef NEAR
#define NEAR
#endif
#ifdef far
#undef far
#undef FAR
#define FAR
#endif
#else
#include <sys/mman.h>
#include <unistd.h>
#endif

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
#ifdef _WIN32
  static const double tick = [] {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    return 1.0 / (double)f.QuadPart;
  }();
  LARGE_INTEGER c;
  QueryPerformanceCounter(&c);
  return (double)c.QuadPart * tick;
#else
  timespec t{};
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec;
#endif
}
inline int32_t selfPid() {
#ifdef _WIN32
  return (int32_t)GetCurrentProcessId();
#else
  return (int32_t)::getpid();
#endif
}
#ifdef _WIN32
/* the section's name without its namespace: "spatialhub-head", or the test's (ODYSSEYVK_HEADSHARE, its leading '/' left out) */
inline std::string name() {
  if (const char *t = std::getenv("ODYSSEYVK_HEADSHARE")) return t[0] == '/' ? t + 1 : t;   /* tests: another name */
  return "spatialhub-head";
}
inline std::wstring wide(const std::string &s) {
  std::wstring w;
  for (char c : s) w.push_back((wchar_t)(unsigned char)c);   /* the names are ASCII */
  return w;
}
/* a service (session 0) writes in Global\, any other process in its session's Local\ */
inline bool serviceSession() {
  DWORD session = 1;
  return ProcessIdToSessionId(GetCurrentProcessId(), &session) && session == 0;
}
/* a section to write, `bytes` long, kept for the whole process (as the POSIX mapping is); Global\ ones readable by every
   user. Null if it could not be made */
inline void *writeSection(const std::string &base, size_t bytes) {
  const bool global = serviceSession();
  const std::wstring full = wide((global ? "Global\\" : "Local\\") + base);
  SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, FALSE};
  PSECURITY_DESCRIPTOR sd = nullptr;
  /* SYSTEM and administrators all, authenticated users read */
  if (global && ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:(A;;GA;;;SY)(A;;GA;;;BA)(A;;GR;;;AU)", SDDL_REVISION_1, &sd, nullptr))
    sa.lpSecurityDescriptor = sd;
  HANDLE h = CreateFileMappingW(INVALID_HANDLE_VALUE, sa.lpSecurityDescriptor ? &sa : nullptr, PAGE_READWRITE, 0, (DWORD)bytes, full.c_str());
  if (sd) LocalFree(sd);
  if (!h) return nullptr;
  void *v = MapViewOfFile(h, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, bytes);
  if (!v) CloseHandle(h);
  return v;   /* the handle stays open with the view: the section lives while this process does */
}
/* a section to read, Global\ (`global`) or Local\; null without one. `*length` its mapped size (a section is whole pages) */
inline void *readSection(const std::string &base, bool global, size_t *length) {
  const std::wstring full = wide((global ? "Global\\" : "Local\\") + base);
  HANDLE h = OpenFileMappingW(FILE_MAP_READ, FALSE, full.c_str());
  if (!h) return nullptr;
  void *v = MapViewOfFile(h, FILE_MAP_READ, 0, 0, 0);
  CloseHandle(h);   /* the view keeps the section */
  MEMORY_BASIC_INFORMATION mbi{};
  if (v && VirtualQuery(v, &mbi, sizeof mbi) == 0) UnmapViewOfFile(v), v = nullptr;
  if (length) *length = v ? (size_t)mbi.RegionSize : 0;
  return v;
}
inline void unmapSection(const void *view) {
  if (view) UnmapViewOfFile(view);
}
inline bool alive(int32_t pid) {
  if (pid <= 0) return false;
  HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, (DWORD)pid);
  if (!p) return GetLastError() == ERROR_ACCESS_DENIED;   /* a service's process: there, but not ours to open */
  const bool running = WaitForSingleObject(p, 0) == WAIT_TIMEOUT;
  CloseHandle(p);
  return running;
}
#else
inline std::string name() {
  if (const char *t = std::getenv("ODYSSEYVK_HEADSHARE")) return t;   /* tests: another name */
  return "/spatialhub-head-" + std::to_string((unsigned)::getuid());
}
#endif
/* `*length`: how much of it is mapped (a file of before 2.7.9 holds the first part only; nothing is read past its end) */
#ifdef _WIN32
inline Shared *map(bool write, size_t *length = nullptr, bool global = false) {
  if (write) {
    if (length) *length = sizeof(Shared);
    return static_cast<Shared *>(writeSection(name(), sizeof(Shared)));
  }
  size_t mapped = 0;
  void *v = readSection(name(), global, &mapped);
  if (v && mapped < kFirstPart) unmapSection(v), v = nullptr;
  if (length) *length = mapped >= sizeof(Shared) ? sizeof(Shared) : kFirstPart;
  return static_cast<Shared *>(v);
}
#else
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
#endif
}  // namespace detail

/* the camera's owner: its pose now (every frame is fine: it costs nothing). (2.7.9) `lookKind`, `look` and `panelCm` as in Pose */
inline void publish(bool seen, const double cm[3], int lookKind = 0, const double look[2] = nullptr, const double panelCm[2] = nullptr) {
  static detail::Shared *s = detail::map(true);
  if (!s) return;
  const uint32_t q = __atomic_load_n(&s->seq, __ATOMIC_RELAXED);
  __atomic_store_n(&s->seq, q | 1u, __ATOMIC_RELAXED);
  __atomic_thread_fence(__ATOMIC_RELEASE);
  s->magic = detail::kMagic, s->pid = detail::selfPid(), s->seen = seen ? 1 : 0, s->at = detail::now();
  std::memcpy(s->cm, cm, sizeof s->cm);
  s->more = detail::kMoreMagic, s->lookKind = look ? lookKind : 0;
  s->look[0] = look ? look[0] : 0.0, s->look[1] = look ? look[1] : 0.0;
  s->panelCm[0] = panelCm ? panelCm[0] : 0.0, s->panelCm[1] = panelCm ? panelCm[1] : 0.0;
  __atomic_store_n(&s->seq, (q | 1u) + 1u, __ATOMIC_RELEASE);
}

/* the last pose, if it is younger than `fresh` seconds and its writer still lives */
#ifdef _WIN32
/* one section's pose, as the POSIX read below takes it */
inline bool readFrom(const detail::Shared *s, size_t length, Pose &out, double fresh) {
  detail::Shared copy{};
  bool whole = false;
  for (int k = 0; k < 4 && !whole; k++) {
    const uint32_t a = __atomic_load_n(&s->seq, __ATOMIC_ACQUIRE);
    if (a & 1u) continue;
    std::memcpy(&copy, (const void *)s, length);
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    whole = __atomic_load_n(&s->seq, __ATOMIC_RELAXED) == a;
  }
  if (!whole || copy.magic != detail::kMagic || detail::now() - copy.at > fresh || !detail::alive(copy.pid)) return false;
  out.seen = copy.seen != 0, out.at = copy.at, out.pid = copy.pid;
  std::memcpy(out.cm, copy.cm, sizeof out.cm);
  out.lookKind = length >= sizeof(detail::Shared) && copy.more == detail::kMoreMagic ? copy.lookKind : 0;
  if (out.lookKind) out.look[0] = copy.look[0], out.look[1] = copy.look[1], out.panelCm[0] = copy.panelCm[0], out.panelCm[1] = copy.panelCm[1];
  return true;
}
/* Global\ first, then Local\. A section whose pose is not good is let go and looked for again once a second: its writer
   may be gone, and the name with it, while this view kept the old section */
inline bool read(Pose &out, double fresh = 0.5) {
  struct Held {
    detail::Shared *s = nullptr;
    size_t length = 0;
    double lookedAt = -10.0;
  };
  static Held held[2];   /* Global\, Local\ */
  const double now = detail::now();
  for (int k = 0; k < 2; k++) {
    Held &h = held[k];
    if (!h.s && now - h.lookedAt >= (k == 0 ? 1.0 : 0.0)) h.lookedAt = now, h.s = detail::map(false, &h.length, k == 0);
    if (!h.s) continue;
    if (readFrom(h.s, h.length, out, fresh)) return true;
    if (now - h.lookedAt >= 1.0) detail::unmapSection(h.s), h.s = nullptr, h.lookedAt = now;
  }
  return false;
}
#else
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
#endif

/* ---- (3.0.22) which camera the head comes from, for the panel ----
   Rodolfo: «y la webcam»: the panel says which camera follows the head and, when the monitor's camera does not answer and
   a webcam stands in for it, says so. Its own small file beside the pose's (/spatialhub-head-source-UID), written once a
   second by the same writers: the pose's file keeps its size, so no reader of an older version maps past its end */
struct Source {
  enum Kind { None = 0, Monitor = 1, Webcam = 2, WebcamStandIn = 3 };
  int kind = None;
  std::string camera;          /* what the driver calls it: "HP 320 FHD Webcam: HP 320 FHD W" */
  std::string why;             /* WebcamStandIn: what the monitor's camera answered */
  double posesPerSecond = 0.0; /* poses measured a second */
  double latencyMs = -1.0;     /* from the picture to its pose, the usual one */
  double at = 0.0;
  int pid = 0;
};

namespace detail {
constexpr uint32_t kSourceMagic = 0x53485331;   /* "SHS1" */
struct SharedSource {
  uint32_t magic;
  uint32_t seq;
  int32_t pid;
  int32_t kind;
  double at;
  double posesPerSecond;
  double latencyMs;
  char camera[96];
  char why[160];
};
inline std::string sourceName() { return name() + "-source"; }
#ifdef _WIN32
inline SharedSource *mapSource(bool write, bool global = false) {
  if (write) return static_cast<SharedSource *>(writeSection(sourceName(), sizeof(SharedSource)));
  size_t mapped = 0;
  void *v = readSection(sourceName(), global, &mapped);
  if (v && mapped < sizeof(SharedSource)) unmapSection(v), v = nullptr;
  return static_cast<SharedSource *>(v);
}
#else
inline SharedSource *mapSource(bool write) {
  const int fd = shm_open(sourceName().c_str(), write ? (O_RDWR | O_CREAT) : O_RDONLY, 0600);
  if (fd < 0) return nullptr;
  struct stat st {};
  if (write ? ::ftruncate(fd, sizeof(SharedSource)) != 0 : (::fstat(fd, &st) != 0 || (size_t)st.st_size < sizeof(SharedSource))) {
    ::close(fd);
    return nullptr;
  }
  void *p = ::mmap(nullptr, sizeof(SharedSource), write ? (PROT_READ | PROT_WRITE) : PROT_READ, MAP_SHARED, fd, 0);
  ::close(fd);
  return p == MAP_FAILED ? nullptr : static_cast<SharedSource *>(p);
}
#endif
}  // namespace detail

inline void publishSource(const Source &src) {
  static detail::SharedSource *s = detail::mapSource(true);
  if (!s) return;
  const uint32_t q = __atomic_load_n(&s->seq, __ATOMIC_RELAXED);
  __atomic_store_n(&s->seq, q | 1u, __ATOMIC_RELAXED);
  __atomic_thread_fence(__ATOMIC_RELEASE);
  s->magic = detail::kSourceMagic, s->pid = detail::selfPid(), s->kind = src.kind, s->at = detail::now();
  s->posesPerSecond = src.posesPerSecond, s->latencyMs = src.latencyMs;
  std::snprintf(s->camera, sizeof s->camera, "%s", src.camera.c_str());
  std::snprintf(s->why, sizeof s->why, "%s", src.why.c_str());
  __atomic_store_n(&s->seq, (q | 1u) + 1u, __ATOMIC_RELEASE);
}

/* the camera the head comes from, if said in the last `fresh` seconds by a writer that still lives */
inline bool readSource(Source &out, double fresh = 3.0) {
#ifdef _WIN32
  /* Global\ first, then Local\, each mapped for the read */
  for (bool global : {true, false}) {
    detail::SharedSource *s = detail::mapSource(false, global);
    if (!s) continue;
    detail::SharedSource copy{};
    bool whole = false;
    for (int k = 0; k < 4 && !whole; k++) {
      const uint32_t a = __atomic_load_n(&s->seq, __ATOMIC_ACQUIRE);
      if (a & 1u) continue;
      std::memcpy(&copy, (const void *)s, sizeof copy);
      __atomic_thread_fence(__ATOMIC_ACQUIRE);
      whole = __atomic_load_n(&s->seq, __ATOMIC_RELAXED) == a;
    }
    detail::unmapSection(s);
    if (!whole || copy.magic != detail::kSourceMagic || detail::now() - copy.at > fresh || !detail::alive(copy.pid)) continue;
    copy.camera[sizeof copy.camera - 1] = 0, copy.why[sizeof copy.why - 1] = 0;
    out.kind = copy.kind, out.camera = copy.camera, out.why = copy.why, out.posesPerSecond = copy.posesPerSecond, out.latencyMs = copy.latencyMs;
    out.at = copy.at, out.pid = copy.pid;
    return true;
  }
  return false;
#else
  detail::SharedSource *s = detail::mapSource(false);   /* small and rare: mapped each time, so a new writer's file is seen */
  if (!s) return false;
  detail::SharedSource copy{};
  bool whole = false;
  for (int k = 0; k < 4 && !whole; k++) {
    const uint32_t a = __atomic_load_n(&s->seq, __ATOMIC_ACQUIRE);
    if (a & 1u) continue;
    std::memcpy(&copy, (const void *)s, sizeof copy);
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    whole = __atomic_load_n(&s->seq, __ATOMIC_RELAXED) == a;
  }
  ::munmap(s, sizeof(detail::SharedSource));
  if (!whole || copy.magic != detail::kSourceMagic || detail::now() - copy.at > fresh) return false;
  if (copy.pid <= 0 || (::kill((pid_t)copy.pid, 0) != 0 && errno == ESRCH)) return false;
  copy.camera[sizeof copy.camera - 1] = 0, copy.why[sizeof copy.why - 1] = 0;
  out.kind = copy.kind, out.camera = copy.camera, out.why = copy.why, out.posesPerSecond = copy.posesPerSecond, out.latencyMs = copy.latencyMs;
  out.at = copy.at, out.pid = copy.pid;
  return true;
#endif
}

/* ---- (3.0.56) the face model's angles behind the point, for `spatialhub-panel --head-probe` ----
   Rodolfo's live test of which way the head goes: the probe logs the raw yaw and pitch, the neutral and the point before the
   calibration's mapping. Its own small file (/spatialhub-head-angles-UID), written with every pose by the same writers */
struct Angles {
  bool valid = false, neutralReady = false;
  double yaw = 0.0, pitch = 0.0;               /* degrees: yaw grows to the viewer's right, pitch downwards (track.cpp) */
  double neutralYaw = 0.0, neutralPitch = 0.0; /* the face model's bias the point counts from (headlook.h) */
  double raw[2] = {0.0, 0.0};                  /* where it points before the calibration's mapping, centimetres, y up */
  bool mesh = false;                           /* (3.1.2) the angles come from the face mesh (face_mesh.h), not YuNet's five points */
  double at = 0.0;
  int pid = 0;
};

namespace detail {
constexpr uint32_t kAnglesMagic = 0x53484131;   /* "SHA1" */
struct SharedAngles {
  uint32_t magic;
  uint32_t seq;
  int32_t pid;
  int32_t flags;   /* 1 valid · 2 neutral ready · 4 (3.1.2) from the face mesh */
  double at, yaw, pitch, neutralYaw, neutralPitch, raw[2];
};
#ifdef _WIN32
inline SharedAngles *mapAngles(bool write, bool global = false) {
  if (write) return static_cast<SharedAngles *>(writeSection(name() + "-angles", sizeof(SharedAngles)));
  size_t mapped = 0;
  void *v = readSection(name() + "-angles", global, &mapped);
  if (v && mapped < sizeof(SharedAngles)) unmapSection(v), v = nullptr;
  return static_cast<SharedAngles *>(v);
}
#else
inline SharedAngles *mapAngles(bool write) {
  const int fd = shm_open((name() + "-angles").c_str(), write ? (O_RDWR | O_CREAT) : O_RDONLY, 0600);
  if (fd < 0) return nullptr;
  struct stat st {};
  if (write ? ::ftruncate(fd, sizeof(SharedAngles)) != 0 : (::fstat(fd, &st) != 0 || (size_t)st.st_size < sizeof(SharedAngles))) {
    ::close(fd);
    return nullptr;
  }
  void *p = ::mmap(nullptr, sizeof(SharedAngles), write ? (PROT_READ | PROT_WRITE) : PROT_READ, MAP_SHARED, fd, 0);
  ::close(fd);
  return p == MAP_FAILED ? nullptr : static_cast<SharedAngles *>(p);
}
#endif
}  // namespace detail

inline void publishAngles(const Angles &a) {
  static detail::SharedAngles *s = detail::mapAngles(true);
  if (!s) return;
  const uint32_t q = __atomic_load_n(&s->seq, __ATOMIC_RELAXED);
  __atomic_store_n(&s->seq, q | 1u, __ATOMIC_RELAXED);
  __atomic_thread_fence(__ATOMIC_RELEASE);
  s->magic = detail::kAnglesMagic, s->pid = detail::selfPid(), s->flags = (a.valid ? 1 : 0) | (a.neutralReady ? 2 : 0) | (a.mesh ? 4 : 0);
  s->at = detail::now(), s->yaw = a.yaw, s->pitch = a.pitch, s->neutralYaw = a.neutralYaw, s->neutralPitch = a.neutralPitch;
  s->raw[0] = a.raw[0], s->raw[1] = a.raw[1];
  __atomic_store_n(&s->seq, (q | 1u) + 1u, __ATOMIC_RELEASE);
}

inline bool readAngles(Angles &out, double fresh = 0.5) {
#ifdef _WIN32
  for (bool global : {true, false}) {
    detail::SharedAngles *s = detail::mapAngles(false, global);
    if (!s) continue;
    detail::SharedAngles copy{};
    bool whole = false;
    for (int k = 0; k < 4 && !whole; k++) {
      const uint32_t a = __atomic_load_n(&s->seq, __ATOMIC_ACQUIRE);
      if (a & 1u) continue;
      std::memcpy(&copy, (const void *)s, sizeof copy);
      __atomic_thread_fence(__ATOMIC_ACQUIRE);
      whole = __atomic_load_n(&s->seq, __ATOMIC_RELAXED) == a;
    }
    detail::unmapSection(s);
    if (!whole || copy.magic != detail::kAnglesMagic || detail::now() - copy.at > fresh || !detail::alive(copy.pid)) continue;
    out.valid = copy.flags & 1, out.neutralReady = copy.flags & 2, out.mesh = copy.flags & 4, out.yaw = copy.yaw, out.pitch = copy.pitch;
    out.neutralYaw = copy.neutralYaw, out.neutralPitch = copy.neutralPitch, out.raw[0] = copy.raw[0], out.raw[1] = copy.raw[1];
    out.at = copy.at, out.pid = copy.pid;
    return true;
  }
  return false;
#else
  detail::SharedAngles *s = detail::mapAngles(false);
  if (!s) return false;
  detail::SharedAngles copy{};
  bool whole = false;
  for (int k = 0; k < 4 && !whole; k++) {
    const uint32_t a = __atomic_load_n(&s->seq, __ATOMIC_ACQUIRE);
    if (a & 1u) continue;
    std::memcpy(&copy, (const void *)s, sizeof copy);
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    whole = __atomic_load_n(&s->seq, __ATOMIC_RELAXED) == a;
  }
  ::munmap(s, sizeof(detail::SharedAngles));
  if (!whole || copy.magic != detail::kAnglesMagic || detail::now() - copy.at > fresh) return false;
  if (copy.pid <= 0 || (::kill((pid_t)copy.pid, 0) != 0 && errno == ESRCH)) return false;
  out.valid = copy.flags & 1, out.neutralReady = copy.flags & 2, out.mesh = copy.flags & 4, out.yaw = copy.yaw, out.pitch = copy.pitch;
  out.neutralYaw = copy.neutralYaw, out.neutralPitch = copy.neutralPitch, out.raw[0] = copy.raw[0], out.raw[1] = copy.raw[1];
  out.at = copy.at, out.pid = copy.pid;
  return true;
#endif
}

}  // namespace headshare
