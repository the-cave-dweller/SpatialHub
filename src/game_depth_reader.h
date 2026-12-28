#pragma once
/* game_depth_reader.h — (3.2.22) the game's own depth of each real frame, for Weft (weft.h, «with a depth map of each real
   frame»). Header-only and without Vulkan, like game_motion.h, so weft_test tests it without a game or a card.

   Why not the viewer's map. The weave holds one depth image for whatever it draws (VkWeave::depth_): 518 x 518, made a few
   times a second by the network or from the game's depth, smoothed over time, stretched to each map's own nearest and
   farthest point, with the HUD moved to the screen's plane, and none at all with 3D off. Weft needs the depth OF EACH REAL
   FRAME, in step with its picture: a step of depth that is a frame's motion away from the outline it belongs to is worse
   than no depth. Only the game has that, and the layer already copies it (capa/protocolo.h): this reads the same shared
   memory, on its own, a frame at a time.

   Which depth goes with which real frame. The layer records one field of motion vectors per game frame, and each field
   carries the number of the last depth the layer had recorded by then (`depthSeq`, capa/motion_share.h).
   gamemotion::Reader::take picks the field of the real frame that arrived; its depthSeq names the depth, and how many
   fields before it carry the same number says how old that depth is (the layer does not copy on every frame when the
   viewer caps it or Smoke holds it back). By where the layer took it from (the region's `origen`):
     0, the depth the game hands DLSS: recorded in the same launch as the vectors, the frame's own;
     1, the game's most used depth buffer: copied when the game starts its NEXT frame, so the number a field carries is the
        frame before's. The frame's own is the next number, taken if the card has already written it when the picture
        arrives, with just one game present since the field and no cap; if not, the frame
        before's, one game frame late.
   A map more than one game frame late is not given: Weft then goes by the picture, as without maps. MEASURED in weft_test
   edges with the game's vectors (false edges per thousand pixels around what moves in front; the vectors alone 2.88): the
   frame's own map 2.36, one frame late 2.74; and the pixels off by more than 40, 3.16 % with the vectors alone, 2.36 and
   2.52 %.
   Without a field (a game with no DLSS: no vectors, and so no number to pair by) no map is given either: pairing by the
   clock alone cannot tell a frame's depth from the one before or after it.

   What is read. Not the whole depth (15 MB at 2560 x 1440): one point of each block, kMapW x kMapH of them, straight from
   the shared memory, about a hundredth of it. MEASURED in weft_test edges: a quarter of the frame's size by points draws
   the same false edges as the whole map (2.36 against 2.35). As nearness, 1 = near and the sky 0: the depth is linear in
   1/distance either way round (profjuego.cpp), and which way is told as there (the sky's end, or the ground nearer than
   what is above it). Its scale is the 98th percentile of what is not sky, followed slowly from map to map so that two
   maps in a row are in the same scale (Weft compares a texel's depth in one map with a depth in the other), and the
   square root of it: 1/distance crowds a street into its first tenth, and Weft tells two surfaces apart by a fixed step
   of the range (weft.cpp, kDepthApart).

   What it costs. The game: nothing more, by default: this does not ask the layer for anything, it reads what the layer is
   already copying for the viewer's 3D (the layer copies only while someone says it reads, capa/protocolo.h). With
   SPATIALHUB_WEFT_DEPTH=ask it says so itself, and the game then copies its depth on every frame for Weft alone (3D off,
   ShaderHub): the same copy 3D makes. The processor: MEASURED in weft_test depthreader, 0.5 ms for one map of a
   2560 x 1440 depth, on the viewer's thread, once per real frame. The card: a 130 KB upload per real frame (fgvideo.cpp,
   depthBefore).

   The HUD is not in the game's depth: under it the map holds the scene behind, moving. See weft.h for what that does and
   how it is held. */
#include "../capa/depth_device.h"
#include "../capa/depth_timeline.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

namespace gamedepth {

constexpr int kMapW = 480, kMapH = 270;

/* one real frame's depth: kMapW x kMapH bytes over the whole frame, 255 = near, 0 = the sky */
struct Map {
  uint64_t seq = 0;       /* the depth's number in the layer's region */
  int32_t pid = 0;        /* the producer that owns this frame's map */
  int late = 0;           /* game frames behind its picture: 0 or 1 */
  uint32_t origin = 0;    /* capa/protocolo.h, `origen` */
  uint32_t sourceW = 0, sourceH = 0;
  bool reversed = false;  /* the game's depth has its far end at 0 */
  std::vector<uint8_t> near;
};

inline std::string shmName() {
  if (const char *e = std::getenv("ODYSSEYVK_PROFUNDIDAD_SHM")) return e;
  return "/odysseyvk-profundidad-" + std::to_string((long)getuid());
}

class Reader {
public:
  ~Reader() { close(); }
  /* once per real frame while Weft runs over a game: is the region there, or was it made again. `ask`: also tell the
     layer that someone reads, so that it copies the depth even with the viewer's 3D off (see the head of this file) */
  void poll(double now, bool ask, int32_t capturedPid) {
    if (capturedPid != pid_) scale_ = 0.0f, previousTimed_ = 0;
    pid_ = capturedPid;
    if (now - lastOpen_ > 1.0 || now < lastOpen_) {
      lastOpen_ = now;
      if (!map_ || stale()) open();
    }
    if (!matches()) return;
    auto *header = (volatile OdvkProfCabecera *)map_;
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    const uint64_t readAt = (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
    // A passive Weft reader must yield to the viewer actually requesting depth.
    if (ask || !depthdevice::fresh(header->lectorLatido, readAt)) depthdevice::publish(header, readAt);
    if (ask) header->lectorLatido = readAt;
  }
  bool opened() const { return map_ != nullptr; }
  /* the depth of the real frame whose field of vectors carries `depthSeq`, the same number as `fieldsOld` fields before
     it (gamemotion::Reader::takenDepth). False = none for this frame */
  bool take(uint64_t depthSeq, int fieldsOld, Map &out, uint64_t fieldPresents = UINT64_MAX) {
    if (!depthSeq || fieldsOld < 0 || fieldsOld > 1 || !matches()) return false;
    return read(depthSeq, fieldsOld, out, fieldPresents, -1);
  }

  // The motion field is optional. A time match names the actual slot, even
  // for native depth. Never apply the motion reader's one-frame offset twice.
  bool takeTimed(uint64_t captureNs, uint64_t maxAgeNs, Map &out) {
    if (!matches()) return false;
    const volatile auto *header = (const volatile OdvkProfCabecera *)map_;
    const uint32_t origin = header->origen;
    const uint64_t seq = depth_timeline::find(map_, captureNs, origin, std::min<uint64_t>(maxAgeNs, 100000000));
    if (!seq || seq <= previousTimed_ || seq > header->ultimoSeq) return false;
    if (!read(seq, 0, out, 0, int(origin))) return false;
    previousTimed_ = seq;
    return true;
  }

private:
  uint64_t previousTimed_ = 0;
  bool read(uint64_t depthSeq, int fieldsOld, Map &out, uint64_t fieldPresents, int timedOrigin) {
    const volatile OdvkProfCabecera *c = (const volatile OdvkProfCabecera *)map_;
    const uint32_t w = c->ancho, h = c->alto, bpp = c->bytesPunto, slots = c->huecos, format = c->formato, origin = c->origen;
    const uint64_t slotSize = c->tamHueco;
    if (w < 16 || h < 16 || (bpp != 2 && bpp != 4) || slots == 0 || slotSize < ODVK_PROF_DATOS + 8 || slotSize % 8 ||
        slotSize > (size_ - ODVK_PROF_CABECERA) / slots || (uint64_t)w * h > (slotSize - ODVK_PROF_DATOS - 8) / bpp)
      return false;
    const bool known = bpp == 2 ? format == 124 || format == 128 : format == 100 || format == 125 || format == 126 || format == 129 || format == 130;
    if (!known || origin > 1) return false;
    /* the frame's own depth first, then the one a game frame late (see the head of this file) */
    uint64_t tries[2] = {0, 0};
    int lates[2] = {0, 0}, count = 0;
    if (timedOrigin >= 0) {
      if (origin != uint32_t(timedOrigin)) return false;
      tries[count++] = depthSeq;
    } else if (origin == 1) {
      if (fieldsOld == 0 && fieldPresents != UINT64_MAX && c->presentes == fieldPresents + 1 && c->lectorTopeFps == 0 && c->ultimoSeq == depthSeq + 1)
        tries[count] = depthSeq + 1, lates[count++] = 0;
      if (fieldsOld == 0) tries[count] = depthSeq, lates[count++] = 1;
    } else if (fieldsOld <= 1) {
      tries[count] = depthSeq, lates[count++] = fieldsOld;
    }
    for (int i = 0; i < count; i++) {
      if (!sample(tries[i], w, h, bpp, slots, slotSize, format)) continue;
      if (!matches() || c->origen != origin) return false;
      out.seq = tries[i], out.pid = pid_, out.late = lates[i], out.origin = origin, out.sourceW = w, out.sourceH = h;
      return nearness(out);
    }
    return false;
  }

  bool matches() const {
    const volatile auto *c = (const OdvkProfCabecera *)map_;
    return c && pid_ > 0 && c->magia == ODVK_PROF_MAGIA && c->version == ODVK_PROF_VERSION && c->pid == pid_;
  }
  bool stale() const {
    struct stat a{}, b{};
    return fd_ < 0 || fstat(fd_, &a) != 0 || stat(("/dev/shm" + name_).c_str(), &b) != 0 || a.st_ino != b.st_ino;
  }
  void open() {
    close();
    name_ = shmName();
    fd_ = shm_open(name_.c_str(), O_RDWR, 0600);
    if (fd_ < 0) return;
    struct stat st{};
    if (fstat(fd_, &st) != 0 || (size_t)st.st_size < ODVK_PROF_CABECERA + 4096) return close();
    size_ = (size_t)st.st_size;
    void *m = mmap(nullptr, size_, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0);
    if (m == MAP_FAILED) return close();
    map_ = (uint8_t *)m;
    scale_ = 0.0f;
    previousTimed_ = 0;
  }
  void close() {
    if (map_) munmap(map_, size_);
    if (fd_ >= 0) ::close(fd_);
    map_ = nullptr, fd_ = -1, size_ = 0;
  }
  /* one point of each block of depth number `seq`, as the game wrote it in 0..1, into raw_; false if the card has not
     finished that slot, has started on it again, or it is not a depth (a float image half made: profjuego.cpp) */
  bool sample(uint64_t seq, uint32_t w, uint32_t h, uint32_t bpp, uint32_t slots, uint64_t slotSize, uint32_t format) {
    const uint8_t *slot = map_ + ODVK_PROF_CABECERA + (seq % slots) * slotSize;
    if (*(volatile const uint64_t *)(slot + slotSize - 8) != seq) return false;
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    const uint8_t *data = slot + ODVK_PROF_DATOS;
    raw_.resize((size_t)kMapW * kMapH);
    // Every row samples the same source columns, including when the frame is narrower than the map.
    size_t columns[kMapW];
    for (int i = 0; i < kMapW; ++i)
      columns[i] = std::min<size_t>(w - 1, size_t((double(i) + 0.5) * w / kMapW));
    size_t bad = 0;
    for (int j = 0; j < kMapH; j++) {
      const size_t y = std::min<size_t>(h - 1, (size_t)(((double)j + 0.5) * h / kMapH));
      const uint8_t *row = data + y * (size_t)w * bpp;
      float *to = &raw_[(size_t)j * kMapW];
      for (int i = 0; i < kMapW; i++) {
        const size_t x = columns[i];
        float v;
        if (bpp == 2) {
          uint16_t u;
          std::memcpy(&u, row + x * 2, 2);
          v = (float)u / 65535.0f;
        } else if (format == 125 || format == 129) {
          uint32_t u;
          std::memcpy(&u, row + x * 4, 4);
          v = (float)(u & 0xFFFFFFu) / 16777215.0f;
        } else {
          std::memcpy(&v, row + x * 4, 4);
          if (!(v >= 0.0f && v <= 1.0f)) v = 0.0f, bad++;   /* NaN too */
        }
        to[i] = v;
      }
    }
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    if (*(volatile const uint64_t *)slot != seq) return false;
    return bad <= raw_.size() / 1000;
  }
  /* raw_ as nearness bytes; false if the map has no scene (a menu, a loading screen: nearly all of it sky) */
  bool nearness(Map &out) {
    const size_t n = raw_.size();
    size_t zeros = 0, ones = 0;
    for (size_t i = 0; i < n; i += 3) zeros += raw_[i] <= 0.0f, ones += raw_[i] >= 1.0f;
    bool reversed;
    if (std::max(zeros, ones) * 3 > n / 500 && zeros != ones) {
      reversed = zeros > ones;
    } else {   /* no sky: the ground, below, is nearer than what is above it */
      double below = 0.0, above = 0.0;
      for (int x = 0; x < kMapW; x += 4) below += raw_[(size_t)(kMapH - 1 - kMapH / 8) * kMapW + x], above += raw_[(size_t)(kMapH / 8) * kMapW + x];
      reversed = below > above;
    }
    sorted_.clear();
    for (size_t i = 0; i < n; i += 5) {
      const float v = reversed ? raw_[i] : 1.0f - raw_[i];
      if (v > 0.0f) sorted_.push_back(v);
    }
    if (sorted_.size() < n / 5 / 12) return false;   /* under 8 % of scene */
    const size_t at = (sorted_.size() - 1) * 98 / 100;
    std::nth_element(sorted_.begin(), sorted_.begin() + (long)at, sorted_.end());
    const float top = std::max(sorted_[at], 1e-9f);
    /* followed slowly; at once the first time and across what can only be another scene */
    scale_ = scale_ <= 0.0f || top > 2.0f * scale_ || top < 0.5f * scale_ ? top : 0.85f * scale_ + 0.15f * top;
    out.reversed = reversed;
    out.near.resize(n);
    const float inv = 1.0f / scale_;
    for (size_t i = 0; i < n; i++) {
      const float v = reversed ? raw_[i] : 1.0f - raw_[i];
      // The value is nonnegative and at most 255. Add the half in double so a float just below a tie stays below it.
      const float byte = 255.0f * std::sqrt(std::min(1.0f, std::max(0.0f, v * inv)));
      out.near[i] = uint8_t(double(byte) + 0.5);
    }
    return true;
  }

  std::string name_;
  int fd_ = -1;
  int32_t pid_ = 0;
  uint8_t *map_ = nullptr;
  size_t size_ = 0;
  double lastOpen_ = -10.0;
  float scale_ = 0.0f;   /* the nearness that maps to 1 */
  std::vector<float> raw_, sorted_;
};

}  // namespace gamedepth
