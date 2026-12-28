#pragma once
/* direct_frames.h — (3.2.34) the viewer's side of capa/direct_share.h: the frames of a game drawn on another card than the
   monitor's, taken straight from the game (capa/direct_present.h) instead of from its window.

   The viewer asks (`beat(true, …)` on every turn while it shows that game) and the layer inside the game then gives the game
   images of its own and has the game's card copy each presented frame into the shared region. `latest` gives the newest whole
   one, still inside the region: the caller uploads it from there (one copy, into its own staging memory) and then calls `done`,
   which says whether the card started on that slot meanwhile. When the viewer stops asking, or is gone, the layer puts the game
   back on its window within two seconds.

   No Vulkan here. tools/test_direct_frames.cpp walks it against a writer of its own; tools/direct_probe.cpp is a reader for the
   bench (frames a second, age, torn ones, a picture of one). */
#include <fcntl.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <string>

#include <fstream>
#include <iterator>

#include "../capa/direct_upload.h"
#include "direct_arm.h"   /* (4.0) what a running game's environment says of the path */

namespace directframes {

inline uint64_t nowNs() {
  timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

/* the region of the game with that process: SPATIALHUB_DIRECT_SHM changes it (testing), as in the layer */
inline std::string regionName(long pid) {
  const char *e = std::getenv("SPATIALHUB_DIRECT_SHM");
  if (e && *e) return e;
  return "/spatialhub-direct-" + std::to_string(pid);
}

// All accepted frames in one diagnostic interval. Bucket upper edges are half a millisecond apart.
struct AgeWindow {
  static constexpr uint64_t StepNs = 500000;
  std::array<uint32_t, 257> buckets{};
  uint64_t samples = 0;
  double totalMs = 0.0;

  void add(uint64_t ns) {
    ++samples;
    totalMs += double(ns) / 1e6;
    const uint64_t bin = ns / StepNs + (ns % StepNs != 0);
    if (bin < buckets.size()) ++buckets[bin];
  }
  double meanMs() const { return samples ? totalMs / samples : 0.0; }
  std::string p99() const {
    if (!samples) return "n/a";
    uint64_t needed = samples - samples / 100;
    for (unsigned i = 0; i < buckets.size(); ++i) {
      if (needed <= buckets[i]) {
        char result[24];
        std::snprintf(result, sizeof result, "%.1f ms", double(i * StepNs) / 1e6);
        return result;
      }
      needed -= buckets[i];
    }
    return ">128.0 ms";
  }
};

class Reader {
 public:
  Reader() = default;
  Reader(const Reader &) = delete;
  Reader &operator=(const Reader &) = delete;
  ~Reader() { close(); }

  /* The region of the game `pid`, opened if it is there (looked for at most twice a second, and again if the game made a new
     one under the same name). False while the game has none: it was not armed, or it has no device yet */
  bool open(long pid) {
    const uint64_t now = nowNs();
    if (pid != pid_) close(), pid_ = pid, looked_ = 0;
    if (pid_ <= 0) return false;
    if (h_ && now - looked_ >= 1000000000ull) {   /* still the same file? */
      looked_ = now;
      struct stat a {}, b {};
      const std::string path = "/dev/shm" + regionName(pid_);
      if (fstat(fd_, &a) != 0 || stat(path.c_str(), &b) != 0 || a.st_ino != b.st_ino) unmap(), looked_ = 0;   /* and the new one, now */
    }
    if (h_) return true;
    if (looked_ && now - looked_ < 500000000ull) return false;
    looked_ = now;
    const int fd = shm_open(regionName(pid_).c_str(), O_RDWR, 0);
    if (fd < 0) return false;
    struct stat sb {};
    /* (3.2.38) only a regular file of this user's: the name alone does not make it the game's */
    void *m = fstat(fd, &sb) == 0 && S_ISREG(sb.st_mode) && sb.st_uid == getuid() && sb.st_size >= (off_t)SH_DIRECT_HEADER
                  ? mmap(nullptr, SH_DIRECT_HEADER, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0)
                  : MAP_FAILED;
    if (m == MAP_FAILED) {
      ::close(fd);
      return false;
    }
    const ShDirectHeader *h = (const ShDirectHeader *)m;
    const char *named = std::getenv("SPATIALHUB_DIRECT_SHM");
    const bool byName = named && *named;
    if (__atomic_load_n(&h->magic, __ATOMIC_ACQUIRE) != SH_DIRECT_MAGIC || h->version != SH_DIRECT_VERSION || h->slots != SH_DIRECT_SLOTS ||
        (!byName && h->pid != (int32_t)pid_)) {
      munmap(m, SH_DIRECT_HEADER);
      ::close(fd);
      return false;
    }
    /* (3.2.38) a game that was killed leaves its region behind (95 MiB at 3840x2160): it is taken away here */
    if (!byName && h->pid > 0 && kill((pid_t)h->pid, 0) != 0 && errno == ESRCH) {
      munmap(m, SH_DIRECT_HEADER);
      ::close(fd);
      shm_unlink(regionName(pid_).c_str());
      return false;
    }
    fd_ = fd, h_ = (ShDirectHeader *)m;
    last_ = 0, generation_ = 0;
    return true;
  }

  /* stops asking and lets go of the region */
  void close() {
    unmap();
    pid_ = -1;
  }
  bool isOpen() const { return h_ != nullptr; }

  /* On every turn of the viewer. `wants`: it shows this game and takes its frames from here */
  void beat(bool wants, double refreshHz) {
    if (!h_) return;
    if (h_->hostVersion == directupload::Version && directupload::enabled()) {
      if (!wants) releaseHost();
      else {
        const uint64_t now = nowNs();
        if (!hostToken_) hostToken_ = directupload::token();
        uint64_t owner = __atomic_load_n(&h_->hostRequest, __ATOMIC_ACQUIRE);
        const uint64_t beat = __atomic_load_n(&h_->hostBeat, __ATOMIC_ACQUIRE);
        if (hostToken_ && owner != hostToken_ && (!owner || (now > beat && now - beat >= SH_DIRECT_STALE_NS)))
          __atomic_compare_exchange_n(&h_->hostRequest, &owner, hostToken_, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
        if (hostToken_ && __atomic_load_n(&h_->hostRequest, __ATOMIC_ACQUIRE) == hostToken_) {
          if (hostSlots() == 2 && __atomic_load_n(&h_->hostSecondRequest, __ATOMIC_RELAXED) != hostToken_)
            __atomic_store_n(&h_->hostSecondRequest, hostToken_, __ATOMIC_RELEASE);
          __atomic_store_n(&h_->hostBeat, now, __ATOMIC_RELEASE);
        }
      }
    }
    const uint32_t mhz = refreshHz > 0.0 ? (uint32_t)(refreshHz * 1000.0 + 0.5) : 0u;
    if (h_->readerRefreshMhz != mhz) h_->readerRefreshMhz = mhz;
    __atomic_store_n(&h_->readerBeat, nowNs(), __ATOMIC_RELAXED);
    if (__atomic_load_n(&h_->readerWants, __ATOMIC_RELAXED) != (wants ? 1u : 0u)) __atomic_store_n(&h_->readerWants, wants ? 1u : 0u, __ATOMIC_RELEASE);
  }

  /* the layer's side */
  bool on() const { return h_ && __atomic_load_n(&h_->state, __ATOMIC_ACQUIRE) == SH_DIRECT_ON; }
  uint32_t reason() const { return h_ ? h_->reason : SH_DIRECT_WHY_NONE; }
  uint32_t surface() const { return h_ ? h_->surface : SH_DIRECT_SURFACE_OTHER; }
  uint32_t width() const { return h_ ? h_->width : 0; }
  uint32_t height() const { return h_ ? h_->height : 0; }
  int presentMode() const { return h_ && h_->presentMode ? (int)h_->presentMode - 1 : -1; }
  uint64_t presents() const { return h_ ? h_->presents : 0; }
  uint64_t waits() const { return h_ ? h_->waits : 0; }
  uint64_t switches() const { return h_ ? h_->switches : 0; }
  uint64_t layerBeat() const { return h_ ? __atomic_load_n(&h_->layerBeat, __ATOMIC_RELAXED) : 0; }
  /* the game presented something lately (whichever way) */
  bool gameAlive(uint64_t now) const {
    const uint64_t b = layerBeat();
    return b != 0 && b <= now && now - b < SH_DIRECT_STALE_NS;
  }

  /* The newest whole frame after the last accepted sequence. Looking never consumes it. */
  bool latest(ShDirectFrame *f) {
    if (!h_ || !on()) return false;
    const uint64_t g = h_->generation;
    if (g != generation_ || !slots_) {
      if (slots_) munmap(slots_, slotsBytes_);
      slots_ = nullptr, slotsBytes_ = 0;
      const uint64_t total = h_->total, slotSize = h_->slotSize;
      struct stat sb {};
      /* (3.2.38) sizes that cannot overflow, whatever the header says */
      const uint64_t kMaxSlot = SH_DIRECT_DATA + (uint64_t)SH_DIRECT_MAX_SIDE * SH_DIRECT_MAX_SIDE * 4u + 8u + 65536u;
      if (slotSize == 0 || slotSize > kMaxSlot || total < SH_DIRECT_HEADER + SH_DIRECT_SLOTS * slotSize || total > SH_DIRECT_HEADER + (SH_DIRECT_SLOTS + 1) * kMaxSlot ||
          fstat(fd_, &sb) != 0 || (uint64_t)sb.st_size < total)
        return false;
      void *m = mmap(nullptr, total - SH_DIRECT_HEADER, PROT_READ, MAP_SHARED, fd_, SH_DIRECT_HEADER);
      if (m == MAP_FAILED) return false;
      slots_ = (uint8_t *)m, slotsBytes_ = total - SH_DIRECT_HEADER, slotSize_ = slotSize, generation_ = g;
      if (h_->generation != g) return false;   /* laid out again meanwhile: the next turn */
    }
    return shDirectLatest(h_, slots_, slotsBytes_, last_, f) != 0;
  }

  unsigned hostSlots() const {
    return h_ && h_->hostSlotLimit == directupload::MaxSlots ? directupload::configuredSlots() : 1u;
  }
  std::shared_ptr<directupload::Region> hostRegion(unsigned index = 0) {
    if (index >= hostSlots()) return {};
    if (!hostToken_ || !on() || __atomic_load_n(&h_->hostRequest, __ATOMIC_ACQUIRE) != hostToken_) return {};
    const uint64_t ino = __atomic_load_n(&directupload::offeredInode(*h_, index), __ATOMIC_ACQUIRE);
    auto &region = hostRegions_[index];
    if (ino != hostInodes_[index]) {
      region.reset();
      hostInodes_[index] = ino;
      if (ino) region = directupload::open(directupload::slotName(regionName(pid_), index), ino, hostToken_, h_->pid);
    }
    return region && !directupload::retired(region->head) ? region : nullptr;
  }
  uint64_t lastAccepted() const { return last_; }

  /* Check immediately after copying to private staging, before the GPU can use those bytes. */
  bool validCopy(const ShDirectFrame &f) {
    __atomic_thread_fence(__ATOMIC_ACQUIRE);   /* finish reading the pixels before checking the writer's markers */
    if (!h_ || !slots_ || __atomic_load_n(&h_->generation, __ATOMIC_ACQUIRE) != generation_ || !shDirectStill(slots_, slotSize_, &f)) {
      torn_++;
      return false;
    }
    return true;
  }
  /* A validated snapshot was submitted. The writer may already have reused its shared slot. */
  void accept(const ShDirectFrame &f) {
    if (last_ && f.seq > last_ + 1) skipped_ += f.seq - last_ - 1;
    last_ = f.seq;
    taken_++;
  }
  /* Synchronous readers such as direct_probe finish copying and consume the snapshot together. */
  bool done(const ShDirectFrame &f) {
    if (!validCopy(f)) return false;
    accept(f);
    return true;
  }

  uint64_t taken() const { return taken_; }
  uint64_t torn() const { return torn_; }
  uint64_t skipped() const { return skipped_; }   /* frames the game presented between two taken ones */

 private:
  void releaseHost() {
    if (!hostToken_) return;
    for (const auto &region : hostRegions_) if (region) directupload::retire(region->head);
    uint64_t owner = hostToken_;
    if (h_) __atomic_compare_exchange_n(&h_->hostRequest, &owner, uint64_t(0), false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
    hostToken_ = 0;
    hostInodes_ = {};
    hostRegions_ = {};
  }
  void unmap() {
    releaseHost();
    if (h_) {
      __atomic_store_n(&h_->readerWants, 0u, __ATOMIC_RELEASE);
      munmap(h_, SH_DIRECT_HEADER);
    }
    if (slots_) munmap(slots_, slotsBytes_);
    if (fd_ >= 0) ::close(fd_);
    h_ = nullptr, slots_ = nullptr, slotsBytes_ = 0, slotSize_ = 0, fd_ = -1, generation_ = 0, last_ = 0;
  }

  directupload::Regions hostRegions_;
  std::array<uint64_t, directupload::MaxSlots> hostInodes_{};
  uint64_t hostToken_ = 0;
  long pid_ = -1;
  int fd_ = -1;
  ShDirectHeader *h_ = nullptr;
  uint8_t *slots_ = nullptr;
  uint64_t slotsBytes_ = 0, slotSize_ = 0, generation_ = 0, last_ = 0, looked_ = 0;
  uint64_t taken_ = 0, torn_ = 0, skipped_ = 0;
};

inline const char *reasonText(uint32_t why) {
  switch (why) {
    case SH_DIRECT_WHY_NO_READER: return "no viewer asks for the frames";
    case SH_DIRECT_WHY_FORMAT: return "the game's swapchain is not 8 bits per channel in sRGB";
    case SH_DIRECT_WHY_DEVICE: return "the game's device cannot";
    case SH_DIRECT_WHY_SHAPE: return "layers, protected or shared presentation";
    case SH_DIRECT_WHY_BUSY: return "another window of the game has the path";
    default: return "";
  }
}
inline const char *surfaceText(uint32_t kind) {
  return kind == SH_DIRECT_SURFACE_X11 ? "X11 (Xwayland)" : kind == SH_DIRECT_SURFACE_WAYLAND ? "Wayland" : "other";
}

/* ---- (4.0) a game armed for the direct frames whose region never appears ----
   MEASURED on 23 Dec 2026: a launcher armed a game drawn on the other card whose line did not load the layer; the viewer's
   state said `direct_frames = -`, the same as for a game nobody armed, while the window crossed cards on the CPU. The viewer
   now looks at the game itself: its environment (was it armed, was the layer asked for) and its mapped files (is the layer
   there), and says which it is (directarm::withoutRegion). Only text is read from /proc, a few seconds after the game is first
   shown and then now and again: a game makes its device, and with it the region, a while after its first window */
inline std::string environmentOf(long pid, const std::string &proc = "/proc") {
  std::ifstream f(proc + "/" + std::to_string(pid) + "/environ", std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}
/* SpatialHub's layer is among the files that process has mapped: VkLayer_odysseyvk_capa.so, or its 32-bit one */
inline bool layerMappedIn(long pid, const std::string &proc = "/proc") {
  std::ifstream f(proc + "/" + std::to_string(pid) + "/maps");
  std::string line;
  while (std::getline(f, line))
    if (line.find("VkLayer_odysseyvk_capa") != std::string::npos) return true;
  return false;
}
struct NoRegion {
  static constexpr double kGrace = 8.0, kAgain = 30.0;
  long pid = 0;
  double since = 0.0, lookedAt = -1000.0;
  std::string state;   /* for the state file; empty = nothing to say (not armed, or too soon) */
  bool said = false;
  /* on each turn the viewer shows the game with process `gamePid` and finds no region for it. True the first time there is
     something to say about that process, for the log */
  bool step(long gamePid, double now, const std::string &proc = "/proc") {
    if (gamePid != pid) pid = gamePid, since = now, lookedAt = -1000.0, state.clear(), said = false;
    if (pid <= 0 || now - since < kGrace || (now >= lookedAt && now - lookedAt < kAgain)) return false;
    lookedAt = now;
    const directarm::InGame g = directarm::inGame(environmentOf(pid, proc));
    state = directarm::withoutRegion(g, g.armed && layerMappedIn(pid, proc));
    if (state.empty() || said) return false;
    return said = true;
  }
};

}  // namespace directframes
