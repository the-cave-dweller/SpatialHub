/* shared_region.h — a named region of shared memory between a game and the viewer, and the clock both sides stamp it
   with, on POSIX and on Windows (docs/PORT-WINDOWS.md, M5).

   The game channels are a header and slots in one region that the game's side creates and the viewer maps:
   capa/protocolo.h (the depth), capa/direct_share.h (whole frames from another card) and capa/dx_share.h (the frames
   of the DirectX hook). On Linux the Vulkan layer and the viewer open them with shm_open and mmap, each in its own
   code, and keep doing so. This is the same thing behind one class, for the code that has to build on Windows: the
   DirectX hook in src/windows/dx and the Windows branches of the viewer's readers.

   Names. A POSIX name is "/name". On Windows the same name goes in the session's namespace, "Local\name", so the game
   and the viewer of one desktop session find it and other sessions do not. `userTag` stands for getuid() in names; on
   Windows it is the session's number.

   Growing. A POSIX region is made again under its name with another size, and a reader notices by the inode
   (`replaced`). A Windows section cannot grow, and its name stays taken while any process still maps it, so the
   Windows writers number their regions instead: `versioned(base, n)`, n from 1 to kVersions, the first one free; a
   reader looks through them for the one whose header names its game (see each protocol's reader).

   The clock. CLOCK_MONOTONIC on POSIX; on Windows QueryPerformanceCounter, which every process of the machine reads
   alike and which std::chrono::steady_clock reads too with MSVC, so a present time stamped by the hook and the
   viewer's own clock compare directly.

   Header-only. tools/test_shared_region.cpp walks it on Linux. */
#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <utility>

#ifdef _WIN32
#include <windows.h>
/* windows.h still defines the 16-bit `near` and `far` as nothing, and the common code has fields called `near`
   (gamedepth::Map). NEAR and FAR, which other Windows headers use, stay defined as the nothing they were */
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
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#endif

namespace shregion {

constexpr unsigned kVersions = 16;

/* nanoseconds of the machine's monotonic clock */
inline uint64_t monotonicNs() {
#ifdef _WIN32
  static const uint64_t freq = [] {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    return (uint64_t)f.QuadPart;
  }();
  LARGE_INTEGER c;
  QueryPerformanceCounter(&c);
  const uint64_t t = (uint64_t)c.QuadPart;
  return t / freq * 1000000000ull + t % freq * 1000000000ull / freq;
#else
  timespec t{};
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
#endif
}

/* what stands for the user in a region's name: getuid() on POSIX, the session's number on Windows */
inline std::string userTag() {
#ifdef _WIN32
  DWORD session = 0;
  ProcessIdToSessionId(GetCurrentProcessId(), &session);
  return std::to_string((unsigned long)session);
#else
  return std::to_string((long)getuid());
#endif
}

/* "/name" or "name" as the system names it: itself on POSIX, "Local\name" on Windows */
inline std::string systemName(const std::string &name) {
#ifdef _WIN32
  return "Local\\" + (name.empty() || name[0] != '/' ? name : name.substr(1));
#else
  return name.empty() || name[0] == '/' ? name : "/" + name;
#endif
}

inline std::string versioned(const std::string &base, unsigned n) { return base + "." + std::to_string(n); }

#ifdef _WIN32
inline std::wstring wide(const std::string &s) {
  if (s.empty()) return {};
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w((size_t)n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
  return w;
}
#endif

class Region {
public:
  Region() = default;
  ~Region() { close(); }
  Region(const Region &) = delete;
  Region &operator=(const Region &) = delete;
  Region(Region &&o) noexcept { *this = std::move(o); }
  Region &operator=(Region &&o) noexcept {
    if (this == &o) return *this;
    close();
    data_ = o.data_, size_ = o.size_, name_ = std::move(o.name_);
#ifdef _WIN32
    map_ = o.map_, o.map_ = nullptr;
#else
    fd_ = o.fd_, inode_ = o.inode_, o.fd_ = -1, o.inode_ = 0;
#endif
    o.data_ = nullptr, o.size_ = 0;
    return *this;
  }

  /* The game's side: a region of at least `bytes`, zeroed when new. `exclusive`: fail if the name is already taken
     (the Windows writers number their regions with it). `*made` says whether it was new */
  bool create(const std::string &name, uint64_t bytes, bool exclusive = false, bool *made = nullptr) {
    close();
    if (made) *made = false;
    if (bytes == 0) return false;
    name_ = systemName(name);
#ifdef _WIN32
    const std::wstring w = wide(name_);
    map_ = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, (DWORD)(bytes >> 32), (DWORD)bytes, w.c_str());
    if (!map_) return false;
    const bool existed = GetLastError() == ERROR_ALREADY_EXISTS;
    if (existed && exclusive) return close(), false;
    if (!mapView(true)) return close(), false;
    if (size_ < bytes) return close(), false;   /* an older, smaller section under the same name */
    if (made) *made = !existed;
    return true;
#else
    const int flags = O_RDWR | O_CREAT | O_CLOEXEC | (exclusive ? O_EXCL : 0);
    fd_ = shm_open(name_.c_str(), flags, 0600);
    if (fd_ < 0) return false;
    struct stat st {};
    if (fstat(fd_, &st) != 0) return close(), false;
    const bool fresh = st.st_size == 0;
    if ((uint64_t)st.st_size < bytes && ftruncate(fd_, (off_t)bytes) != 0) return close(), false;
    if (fstat(fd_, &st) != 0) return close(), false;
    inode_ = (uint64_t)st.st_ino;
    size_ = (uint64_t)st.st_size;
    void *m = mmap(nullptr, (size_t)size_, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0);
    if (m == MAP_FAILED) return close(), false;
    data_ = (uint8_t *)m;
    if (made) *made = fresh;
    return true;
#endif
  }

  /* The viewer's side: map a region somebody else made. False if there is none or it is smaller than `minBytes` */
  bool open(const std::string &name, bool writable, uint64_t minBytes = 0) {
    close();
    name_ = systemName(name);
#ifdef _WIN32
    const std::wstring w = wide(name_);
    map_ = OpenFileMappingW(writable ? FILE_MAP_READ | FILE_MAP_WRITE : FILE_MAP_READ, FALSE, w.c_str());
    if (!map_) return false;
    if (!mapView(writable)) return close(), false;
#else
    fd_ = shm_open(name_.c_str(), (writable ? O_RDWR : O_RDONLY) | O_CLOEXEC, 0);
    if (fd_ < 0) return false;
    struct stat st {};
    if (fstat(fd_, &st) != 0 || st.st_uid != getuid() || st.st_size <= 0) return close(), false;
    inode_ = (uint64_t)st.st_ino;
    size_ = (uint64_t)st.st_size;
    void *m = mmap(nullptr, (size_t)size_, writable ? PROT_READ | PROT_WRITE : PROT_READ, MAP_SHARED, fd_, 0);
    if (m == MAP_FAILED) return close(), false;
    data_ = (uint8_t *)m;
#endif
    if (size_ < minBytes) return close(), false;
    return true;
  }

  void close() {
#ifdef _WIN32
    if (data_) UnmapViewOfFile(data_);
    if (map_) CloseHandle(map_);
    map_ = nullptr;
#else
    if (data_) munmap(data_, (size_t)size_);
    if (fd_ >= 0) ::close(fd_);
    fd_ = -1, inode_ = 0;
#endif
    data_ = nullptr, size_ = 0;
  }

  /* takes the name away (POSIX; who has it mapped keeps the region). On Windows the section goes with its last user */
  static void remove(const std::string &name) {
#ifdef _WIN32
    (void)name;
#else
    shm_unlink(systemName(name).c_str());
#endif
  }

  /* the name now leads to another region than the mapped one (POSIX: the game made it again); never on Windows */
  bool replaced() const {
#ifdef _WIN32
    return false;
#else
    struct stat a {}, b {};
    if (fd_ < 0 || fstat(fd_, &a) != 0) return true;
    const std::string path = "/dev/shm" + name_;
    return ::stat(path.c_str(), &b) != 0 || a.st_ino != b.st_ino;
#endif
  }

  uint8_t *data() const { return data_; }
  uint64_t size() const { return size_; }
  bool mapped() const { return data_ != nullptr; }
  const std::string &name() const { return name_; }
#ifdef _WIN32
  HANDLE handle() const { return map_; }   /* for D3D12's OpenExistingHeapFromFileMapping */
#endif

private:
#ifdef _WIN32
  bool mapView(bool writable) {
    void *v = MapViewOfFile(map_, writable ? FILE_MAP_READ | FILE_MAP_WRITE : FILE_MAP_READ, 0, 0, 0);
    if (!v) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(v, &mbi, sizeof mbi) == 0) return UnmapViewOfFile(v), false;
    data_ = (uint8_t *)v;
    size_ = (uint64_t)mbi.RegionSize;   /* the view: the section's size rounded up to pages */
    return true;
  }
  HANDLE map_ = nullptr;
#else
  int fd_ = -1;
  uint64_t inode_ = 0;
#endif
  uint8_t *data_ = nullptr;
  uint64_t size_ = 0;
  std::string name_;
};

}  // namespace shregion
