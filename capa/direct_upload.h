#pragma once
// SPATIALHUB_DIRECT_HOST_UPLOAD=1 in the layer and viewer enables a single-frame mailbox.
// SPATIALHUB_DIRECT_HOST_SLOTS=2 at both ends adds a second independent mailbox.
// Empty -> Wanted -> Writing -> Ready -> Held -> Wanted. The two completions are GPU transfer fences.
// Every present without a request goes through v1. Reconnect/resize retires the inode permanently.
// (Windows) the types only, for the viewer's code that names them: the mailbox is the Linux layer's (shm and
// VK_EXT_external_memory_host); on Windows the DirectX hook hands frames over by its own region, so no mailbox is made
// or opened there (create and open answer none).
#include "direct_share.h"
#include <fcntl.h>
#include <sys/stat.h>
#ifndef _WIN32
#include <sys/mman.h>
#include <sys/random.h>
#include <unistd.h>
#endif

#include <array>
#include <cstdlib>
#include <cerrno>
#include <cstring>
#include <memory>
#include <string>

namespace directupload {
constexpr uint32_t Version = 1, Magic = 0x31425548; // HUB1
constexpr unsigned MaxSlots = 2;
enum Phase : uint32_t { Empty, Wanted, Writing, Ready, Held };
struct Header {
  uint32_t magic, version, width, height, format, phase, retired;
  int32_t producerPid;
  uint64_t token, seq, presentNs;
};
static_assert(sizeof(Header) <= SH_DIRECT_HEADER);
static_assert(__atomic_always_lock_free(8, nullptr) && __atomic_always_lock_free(4, nullptr));

inline bool enabled() {
  static const bool on = [] { const char *e = std::getenv("SPATIALHUB_DIRECT_HOST_UPLOAD"); return e && e[0] == '1' && !e[1]; }();
  return on;
}
inline unsigned configuredSlots() {
  static const unsigned count = [] {
    const char *value = std::getenv("SPATIALHUB_DIRECT_HOST_SLOTS");
    return value && std::strcmp(value, "2") == 0 ? MaxSlots : 1u;
  }();
  return count;
}
inline std::string slotName(const std::string &base, unsigned index) { return base + (index ? ".upload2" : ".upload"); }
inline uint64_t &offeredInode(ShDirectHeader &header, unsigned index) { return index ? header.hostSecondInode : header.hostInode; }
inline uint64_t token() {
  uint64_t v = 0;
#ifdef _WIN32
  return v;
#else
  return getrandom(&v, sizeof v, GRND_NONBLOCK) == sizeof v ? v : 0;
#endif
}
inline bool transition(Header *h, Phase from, Phase to) {
  uint32_t expected = from;
  return __atomic_compare_exchange_n(&h->phase, &expected, uint32_t(to), false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}
inline bool retired(const Header *h) { return __atomic_load_n(&h->retired, __ATOMIC_ACQUIRE) != 0; }
inline void retire(Header *h) { __atomic_store_n(&h->retired, 1u, __ATOMIC_RELEASE); }
inline uint64_t span(uint32_t w, uint32_t h) {
  if (!w || !h || w > SH_DIRECT_MAX_SIDE || h > SH_DIRECT_MAX_SIDE) return 0;
  return shDirectRound(uint64_t(w) * h * 4, SH_DIRECT_HEADER);
}
inline bool validFormat(uint32_t fmt) { return fmt == SH_DIRECT_RGBA8 || fmt == SH_DIRECT_BGRA8; }

// Immutable file size and geometry. Each endpoint maps it once. An imported buffer owns this mapping.
struct Region {
  Header *head;
  uint8_t *pages;
  const uint64_t bytes, inode;
  const uint32_t width, height, format;
  Region(void *m, uint64_t n, uint64_t ino, uint32_t w, uint32_t h, uint32_t fmt)
      : head(static_cast<Header *>(m)), pages(static_cast<uint8_t *>(m) + SH_DIRECT_HEADER),
        bytes(n), inode(ino), width(w), height(h), format(fmt) {}
  Region(const Region &) = delete;
#ifdef _WIN32
  ~Region() = default;   // never made on Windows (see the head of this file)
#else
  ~Region() { munmap(head, SH_DIRECT_HEADER + bytes); }
#endif
  uint64_t pixelsSize() const { return uint64_t(width) * height * 4; }
  bool peek(ShDirectFrame &f) const {
    if (retired(head) || __atomic_load_n(&head->phase, __ATOMIC_ACQUIRE) != Ready) return false;
    // The single reader alone can move Ready. The writer cannot modify metadata again until Wanted.
    f = {};
    f.seq = head->seq; f.presentNs = head->presentNs; f.width = width; f.height = height;
    f.stride = width * 4; f.format = format; f.pixels = pages;
    return f.seq != 0;
  }
};

using Regions = std::array<std::shared_ptr<Region>, MaxSlots>;

// Start with the newest legacy frame, if any. Only the owner can release a Ready slot.
inline Region *newest(const Regions &regions, uint64_t after, ShDirectFrame &frame) {
  Region *best = nullptr;
  for (const auto &region : regions) {
    ShDirectFrame candidate{};
    if (!region || !region->peek(candidate)) continue;
    if (candidate.seq <= after || candidate.seq <= frame.seq) {
      transition(region->head, Ready, Wanted);
    } else {
      if (best) transition(best->head, Ready, Wanted);
      best = region.get();
      frame = candidate;
    }
  }
  return best;
}

#ifdef _WIN32
inline std::shared_ptr<Region> create(const std::string &, uint64_t, uint32_t, uint32_t, uint32_t, std::string *error = nullptr) {
  if (error) *error = "the host-memory mailbox is the Linux layer's";
  return {};
}
inline std::shared_ptr<Region> open(const std::string &, uint64_t, uint64_t, int32_t) { return {}; }
#else
inline std::shared_ptr<Region> create(const std::string &name, uint64_t nonce, uint32_t w, uint32_t h, uint32_t fmt, std::string *error = nullptr) {
  const uint64_t n = span(w, h);
  const auto fail = [&](const char *step, int e) -> std::shared_ptr<Region> {
    if (error) *error = std::string(step) + ": " + std::strerror(e);
    return {};
  };
  if (!nonce || !n || !validFormat(fmt) || n + SH_DIRECT_HEADER > SIZE_MAX) return fail("mailbox geometry", EINVAL);
  int fd = shm_open(name.c_str(), O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
  if (fd < 0) return fail("shm_open", errno);
  struct stat st{};
  void *m = MAP_FAILED;
  const char *step = "posix_fallocate";
  int e = posix_fallocate(fd, 0, SH_DIRECT_HEADER + n);
  if (!e) {
    step = "fstat";
    if (fstat(fd, &st) != 0) e = errno;
    else {
      step = "mmap";
      m = mmap(nullptr, SH_DIRECT_HEADER + n, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
      if (m == MAP_FAILED) e = errno;
    }
  }
  close(fd);
  if (m == MAP_FAILED) { shm_unlink(name.c_str()); return fail(step, e); }
  std::shared_ptr<Region> r;
  try { r = std::make_shared<Region>(m, n, st.st_ino, w, h, fmt); }
  catch (const std::bad_alloc &) { munmap(m, SH_DIRECT_HEADER + n); shm_unlink(name.c_str()); return fail("mailbox owner", ENOMEM); }
  Header &hdr = *r->head;
  hdr.version = Version; hdr.token = nonce; hdr.producerPid = getpid();
  hdr.width = w; hdr.height = h; hdr.format = fmt;
  __atomic_store_n(&hdr.magic, Magic, __ATOMIC_RELEASE);
  return r;
}

inline std::shared_ptr<Region> open(const std::string &name, uint64_t ino, uint64_t nonce, int32_t pid) {
  if (!ino || !nonce) return {};
  int fd = shm_open(name.c_str(), O_RDWR | O_CLOEXEC, 0);
  if (fd < 0) return {};
  struct stat st{};
  const uint64_t maxBytes = SH_DIRECT_HEADER + span(SH_DIRECT_MAX_SIDE, SH_DIRECT_MAX_SIDE);
  void *m = MAP_FAILED;
  if (fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_uid == getuid() && st.st_ino == ino &&
      st.st_size > SH_DIRECT_HEADER && uint64_t(st.st_size) <= maxBytes && uint64_t(st.st_size) <= SIZE_MAX)
    m = mmap(nullptr, st.st_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  close(fd);
  if (m == MAP_FAILED) return {};
  auto *hdr = static_cast<Header *>(m);
  if (__atomic_load_n(&hdr->magic, __ATOMIC_ACQUIRE) == Magic && hdr->version == Version &&
      hdr->token == nonce && hdr->producerPid == pid && !retired(hdr)) {
    const uint32_t w = hdr->width, h = hdr->height, fmt = hdr->format;
    const uint64_t bytes = span(w, h);
    if (bytes && validFormat(fmt) && SH_DIRECT_HEADER + bytes == uint64_t(st.st_size)) {
      try { return std::make_shared<Region>(m, bytes, ino, w, h, fmt); }
      catch (const std::bad_alloc &) {} // Unmap and let the existing staging path continue.
    }
  }
  munmap(m, st.st_size);
  return {};
}
#endif
} // namespace directupload
