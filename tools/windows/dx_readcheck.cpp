/* dx_readcheck.cpp — spatialhub-dx-readcheck.exe: a stand-in for the viewer (which does not build on Windows yet), to check
   what a hooked game hands over through host memory. For a while it asks the game for its frames on the HOST path as the
   viewer would (capa/dx_share.h), keeps the depth reader's beat (capa/protocolo.h), reads every new frame and depth with the
   readers' own check (both ends of a slot carry its number), counts the whole and the torn ones and how late they arrive,
   and writes the last whole frame and depth as images. Built x64: against a 32-bit game it also checks that both sides lay
   the regions out alike.

     spatialhub-dx-readcheck PID [SECONDS] [OUTDIR] [--no-read] [--fps N]

   --no-read  only ask (the hook still copies everything): what the game pays without a reader's own copies
   --no-depth do not ask for the depth (frames only)
   --fps N    the viewer's cap, as its readers set it: frames and depths at most N a second

   A line a second (presents, frames and depths read, torn, latency), a summary, and OUTDIR\frame.ppm (the color) and
   OUTDIR\depth.pgm (the depth, 16 bits, stretched over its range). Windows only. */
#include "../../capa/msvc_atomics.h"
#include "../../capa/direct_share.h"
#include "../../capa/dx_share.h"
#include "../../capa/protocolo.h"
#include "../../capa/shared_region.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

struct Count {
  uint64_t whole = 0, torn = 0;
  double latencyMs = 0.0;
};

bool writePpm(const std::string &path, const std::vector<uint8_t> &bgra, uint32_t w, uint32_t h, bool rgba) {
  FILE *f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  std::fprintf(f, "P6\n%u %u\n255\n", w, h);
  std::vector<uint8_t> row((size_t)w * 3);
  for (uint32_t y = 0; y < h; y++) {
    const uint8_t *s = bgra.data() + (size_t)y * w * 4;
    for (uint32_t x = 0; x < w; x++) {
      row[x * 3 + 0] = s[x * 4 + (rgba ? 0 : 2)];
      row[x * 3 + 1] = s[x * 4 + 1];
      row[x * 3 + 2] = s[x * 4 + (rgba ? 2 : 0)];
    }
    std::fwrite(row.data(), 1, row.size(), f);
  }
  std::fclose(f);
  return true;
}

bool writePgm(const std::string &path, const std::vector<float> &d, uint32_t w, uint32_t h) {
  FILE *f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  float lo = 1e30f, hi = -1e30f;
  for (float v : d) lo = std::min(lo, v), hi = std::max(hi, v);
  const float span = hi > lo ? hi - lo : 1.0f;
  std::fprintf(f, "P5\n%u %u\n65535\n", w, h);
  std::vector<uint8_t> row((size_t)w * 2);
  for (uint32_t y = 0; y < h; y++) {
    for (uint32_t x = 0; x < w; x++) {
      const uint16_t v = (uint16_t)std::clamp((d[(size_t)y * w + x] - lo) / span * 65535.0f, 0.0f, 65535.0f);
      row[x * 2] = (uint8_t)(v >> 8), row[x * 2 + 1] = (uint8_t)(v & 0xFF);
    }
    std::fwrite(row.data(), 1, row.size(), f);
  }
  std::fclose(f);
  std::printf("depth range %.6f .. %.6f\n", lo, hi);
  return true;
}

}  // namespace

int main(int argc, char **argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: spatialhub-dx-readcheck PID [SECONDS] [OUTDIR]\n");
    return 2;
  }
  const long pid = std::strtol(argv[1], nullptr, 10);
  const double seconds = argc > 2 ? std::atof(argv[2]) : 10.0;
  const std::string out = argc > 3 ? argv[3] : ".";
  bool read = true, wantDepth = true;
  uint32_t maxFps = 0;
  for (int i = 4; i < argc; i++) {
    if (std::strcmp(argv[i], "--no-read") == 0) read = false;
    else if (std::strcmp(argv[i], "--no-depth") == 0) wantDepth = false;
    else if (std::strcmp(argv[i], "--fps") == 0 && i + 1 < argc) maxFps = (uint32_t)std::atoi(argv[++i]);
  }
  shregion::Region dx, direct, slots, depth;
  const uint64_t start = shregion::monotonicNs();
  while (!dx.open(shDxRegionName(pid), true, SH_DX_HEADER)) {
    if (shregion::monotonicNs() - start > 15000000000ull) {
      std::fprintf(stderr, "no frames region for game %ld\n", pid);
      return 1;
    }
    Sleep(100);
  }
  auto *h = (ShDxHeader *)dx.data();
  std::printf("frames region: api %u, adapter %08llx\n", h->api, (unsigned long long)h->adapterLuid);
  const std::string directName = "/spatialhub-direct-" + std::to_string(pid);
  uint64_t slotsGeneration = 0, seenFrame = 0, seenDepth = 0, lastPresents = h->presents;
  Count frames, depths;
  std::vector<uint8_t> lastFrame, buf;
  uint32_t frameW = 0, frameH = 0, frameFormat = 0;
  std::vector<float> lastDepth;
  uint32_t depthW = 0, depthH = 0;
  uint64_t nextLine = start + 1000000000ull;
  const uint64_t end = start + (uint64_t)(seconds * 1e9);
  for (uint64_t now = start; now < end; now = shregion::monotonicNs()) {
    shDxReaderBeat(h, now, true, 0, SH_DX_TAKES(SH_DX_PATH_HOST), maxFps);
    /* the depth region of this game: one of the session's numbered sections */
    if (wantDepth && (!depth.mapped() || ((OdvkProfCabecera *)depth.data())->pid != (int32_t)pid || ((OdvkProfCabecera *)depth.data())->magia != ODVK_PROF_MAGIA)) {
      depth.close();
      for (unsigned n = 1; n <= shregion::kVersions && !depth.mapped(); n++) {
        if (!depth.open(shregion::versioned("/odysseyvk-profundidad-" + shregion::userTag(), n), true, ODVK_PROF_CABECERA)) continue;
        const auto *c = (const OdvkProfCabecera *)depth.data();
        if (c->magia != ODVK_PROF_MAGIA || c->pid != (int32_t)pid) depth.close();
      }
    }
    if (depth.mapped()) {
      auto *c = (OdvkProfCabecera *)depth.data();
      __atomic_store_n(&c->lectorLatido, now, __ATOMIC_RELEASE);
      __atomic_store_n(&c->lectorTopeFps, maxFps, __ATOMIC_RELAXED);
      const uint64_t seq = __atomic_load_n(&c->ultimoSeq, __ATOMIC_ACQUIRE);
      const uint64_t need = ODVK_PROF_CABECERA + (uint64_t)c->huecos * c->tamHueco;
      if (!read && seq != seenDepth) {
        seenDepth = seq, depths.whole++;
      } else if (seq && seq != seenDepth && c->bytesPunto == 4 && depth.size() >= need) {
        seenDepth = seq;
        const uint8_t *s = depth.data() + odvkHueco(c, seq % c->huecos);
        const uint64_t before = __atomic_load_n((const uint64_t *)s, __ATOMIC_ACQUIRE);
        const uint32_t w = c->ancho, hh = c->alto;
        std::vector<float> d((size_t)w * hh);
        std::memcpy(d.data(), s + ODVK_PROF_DATOS, d.size() * 4);
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        const uint64_t after = __atomic_load_n((const uint64_t *)(s + odvkSeqDespues(c)), __ATOMIC_RELAXED);
        if (before == seq && after == seq) depths.whole++, lastDepth.swap(d), depthW = w, depthH = hh;
        else depths.torn++;
      } else if (seq && depth.size() < need) {
        depth.close();   /* grown: open it again at its new size */
      }
    }
    /* the frames: capa/direct_share.h's header and its slots, a section per generation */
    if (!direct.mapped()) direct.open(directName, true, SH_DIRECT_HEADER);
    if (direct.mapped()) {
      auto *dh = (ShDirectHeader *)direct.data();
      __atomic_store_n(&dh->readerBeat, now, __ATOMIC_RELEASE);
      __atomic_store_n(&dh->readerWants, 1u, __ATOMIC_RELEASE);
      const uint64_t gen = __atomic_load_n(&dh->generation, __ATOMIC_ACQUIRE);
      if (gen && gen != slotsGeneration) {
        slots.close();
        if (slots.open(shDxHostSlotsName(directName, gen), false, (uint64_t)SH_DIRECT_SLOTS * dh->slotSize)) slotsGeneration = gen;
      }
      const uint64_t seq = __atomic_load_n(&dh->lastSeq, __ATOMIC_ACQUIRE);
      if (!read && seq && seq != seenFrame) {
        seenFrame = seq, frames.whole++;
      } else if (slots.mapped() && seq && seq != seenFrame) {
        seenFrame = seq;
        const uint64_t slotSize = dh->slotSize;
        const uint8_t *s = slots.data() + shDirectSlotOf(seq) * slotSize;
        const uint64_t before = __atomic_load_n((const uint64_t *)s, __ATOMIC_ACQUIRE);
        ShDirectSlot head;
        std::memcpy(&head, s, sizeof head);
        const size_t bytes = (size_t)head.stride * head.height;
        if (head.width && head.height && SH_DIRECT_DATA + bytes + 8 <= slotSize) {
          buf.resize(bytes);
          std::memcpy(buf.data(), s + SH_DIRECT_DATA, bytes);
          __atomic_thread_fence(__ATOMIC_ACQUIRE);
          const uint64_t after = __atomic_load_n((const uint64_t *)(s + slotSize - 8), __ATOMIC_RELAXED);
          if (before == seq && after == seq && head.generation == gen) {
            frames.whole++;
            frames.latencyMs += (double)(now - head.presentNs) / 1e6;
            lastFrame.swap(buf), frameW = head.width, frameH = head.height, frameFormat = head.format;
          } else {
            frames.torn++;
          }
        }
      }
    }
    if (now >= nextLine) {
      const uint64_t presents = h->presents;
      std::printf("presents %llu (+%llu) | frames %llu whole, %llu torn, latency %.2f ms | depths %llu whole, %llu torn | path %s %s\n",
                  (unsigned long long)presents, (unsigned long long)(presents - lastPresents), (unsigned long long)frames.whole,
                  (unsigned long long)frames.torn, frames.whole ? frames.latencyMs / frames.whole : 0.0, (unsigned long long)depths.whole,
                  (unsigned long long)depths.torn, shDxPathText(h->path), h->reason ? shDxReasonText(h->reason) : "");
      std::fflush(stdout);
      lastPresents = presents;
      nextLine += 1000000000ull;
    }
    Sleep(1);
  }
  shDxReaderBeat(h, shregion::monotonicNs(), false, 0, SH_DX_TAKES(SH_DX_PATH_HOST), 0);
  std::printf("summary: frames %llu whole, %llu torn, mean latency %.2f ms; depths %llu whole, %llu torn\n", (unsigned long long)frames.whole,
              (unsigned long long)frames.torn, frames.whole ? frames.latencyMs / frames.whole : 0.0, (unsigned long long)depths.whole,
              (unsigned long long)depths.torn);
  if (!lastFrame.empty() && writePpm(out + "\\frame.ppm", lastFrame, frameW, frameH, frameFormat == SH_DIRECT_RGBA8))
    std::printf("frame %ux%u written\n", frameW, frameH);
  if (!lastDepth.empty() && writePgm(out + "\\depth.pgm", lastDepth, depthW, depthH)) std::printf("depth %ux%u written\n", depthW, depthH);
  return frames.whole || depths.whole ? 0 : 1;
}
