/* test_dx_share.cpp — the DirectX hook's channels on Linux, without DirectX: capa/dx_share.h (which path, the shared
   textures' slots, a writer and a reader racing in two threads) and capa/host_slots.h (frames and depths written from the
   processor, read back with the viewer's own readers: capa/direct_share.h's shDirectLatest and src/game_depth_reader.h).
   tools/test_dx_share.sh builds and runs it. */
#include "../capa/dx_share.h"
#include "../capa/host_slots.h"
#include "../src/game_depth_reader.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

static int g_failed = 0, g_checks = 0;
#define CHECK(x)                                                                    \
  do {                                                                              \
    g_checks++;                                                                     \
    if (!(x)) g_failed++, std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); \
  } while (0)

namespace {

#ifdef _WIN32
long processId() { return (long)GetCurrentProcessId(); }
void setVariable(const char *n, const char *v) { _putenv_s(n, v); }
#else
long processId() { return (long)getpid(); }
void setVariable(const char *n, const char *v) { setenv(n, v, 1); }
#endif

constexpr uint64_t kGame = 0x1111, kOther = 0x2222;
constexpr uint64_t kSecond = 1000000000ull;

void paths() {
  ShDxHeader h{};
  shDxInit(&h, 42, SH_DX_API_D3D11, kGame);
  uint32_t why = 99;
  const uint64_t now = 100 * kSecond;
  CHECK(shDxChoosePath(&h, kGame, now, true, true, &why) == SH_DX_PATH_NONE && why == SH_DX_WHY_NO_READER);
  const uint32_t both = SH_DX_TAKES(SH_DX_PATH_SHARED) | SH_DX_TAKES(SH_DX_PATH_HOST);
  shDxReaderBeat(&h, now, true, kGame, both, 0);
  CHECK(shDxChoosePath(&h, kGame, now, true, true, &why) == SH_DX_PATH_SHARED && why == SH_DX_WHY_NONE);
  CHECK(shDxChoosePath(&h, kGame, now, false, true, &why) == SH_DX_PATH_HOST && why == SH_DX_WHY_DEVICE);
  CHECK(shDxChoosePath(&h, kGame, now, false, false, &why) == SH_DX_PATH_NONE && why == SH_DX_WHY_DEVICE);
  shDxReaderBeat(&h, now, true, kOther, both, 0);
  CHECK(shDxChoosePath(&h, kGame, now, true, true, &why) == SH_DX_PATH_HOST && why == SH_DX_WHY_OTHER_CARD);
  CHECK(shDxChoosePath(&h, kGame, now, true, false, &why) == SH_DX_PATH_NONE && why == SH_DX_WHY_NO_PATH);
  shDxReaderBeat(&h, now, true, kGame, SH_DX_TAKES(SH_DX_PATH_HOST), 0);
  CHECK(shDxChoosePath(&h, kGame, now, true, true, &why) == SH_DX_PATH_HOST);
  /* stale, a little ahead, far ahead, not wanting */
  shDxReaderBeat(&h, now, true, kGame, both, 0);
  CHECK(shDxChoosePath(&h, kGame, now + 3 * kSecond, true, true, &why) == SH_DX_PATH_NONE && why == SH_DX_WHY_NO_READER);
  CHECK(shDxReaderOn(&h, now - kSecond / 100));
  CHECK(!shDxReaderOn(&h, now - 5 * kSecond));
  shDxReaderBeat(&h, now, false, kGame, both, 0);
  CHECK(!shDxReaderOn(&h, now));
  /* the viewer's part survives the hook's init (a viewer that opened the region first) */
  shDxReaderBeat(&h, now, true, kGame, both, 30);
  shDxInit(&h, 43, SH_DX_API_D3D12, kGame);
  CHECK(h.pid == 43 && h.api == SH_DX_API_D3D12 && h.readerWants == 1 && h.readerLuid == kGame && h.readerMaxFps == 30);
  CHECK(h.magic == SH_DX_MAGIC && h.lastSeq == 0);
  /* the cap */
  CHECK(shDxCapAllows(&h, now, 0));
  CHECK(!shDxCapAllows(&h, now + kSecond / 60, now));
  CHECK(shDxCapAllows(&h, now + kSecond / 30, now));
  CHECK(shDxCapAllows(&h, now + kSecond / 30 - 400000, now));   /* half a millisecond early */
}

void slots() {
  ShDxHeader h{};
  shDxInit(&h, 1, SH_DX_API_D3D11, kGame);
  shDxNewGeneration(&h, 1920, 1080, 87, 44);
  CHECK(h.generation == 1 && h.width == 1920 && h.dxgiFormat == 87 && h.vkFormat == 44);
  ShDxTaken t{};
  CHECK(!shDxReaderTake(&h, 0, &t));   /* nothing yet */
  for (uint64_t seq = 1; seq <= 3; seq++) {
    const int k = shDxWriterSlot(&h);
    CHECK(k >= 0);
    CHECK(shDxWriterClaim(&h, k));
    shDxWriterPublish(&h, k, seq, seq * 10, seq * 1000, seq, 1920, 1080, 0);
  }
  CHECK(shDxReaderTake(&h, 0, &t));
  CHECK(t.seq == 3 && t.fenceValue == 30 && t.presentNs == 3000 && t.generation == 1 && h.readerHold == 3);
  CHECK(!shDxReaderTake(&h, 3, &t));   /* nothing newer */
  /* the writer avoids the newest (3, held) and takes the oldest of the other two (1) */
  int k = shDxWriterSlot(&h);
  CHECK(h.slot[k].seq == 1);
  CHECK(shDxWriterClaim(&h, k));
  shDxWriterPublish(&h, k, 4, 40, 4000, 4, 1920, 1080, 0);
  /* now: 2, 3 (held), 4 (newest): only slot of 2 is free */
  k = shDxWriterSlot(&h);
  CHECK(h.slot[k].seq == 2);
  /* the viewer takes 4 and lets 3 go: writer gets the oldest of 2 and 3 */
  CHECK(shDxReaderTake(&h, 3, &t) && t.seq == 4);
  k = shDxWriterSlot(&h);
  CHECK(h.slot[k].seq == 2);
  /* the race: the viewer holds a frame the writer had picked before the hold was seen */
  shDxReaderRelease(&h);
  k = shDxWriterSlot(&h);
  const uint64_t old = h.slot[k].seq;
  h.readerHold = old;   /* as if the viewer had taken it between the pick and the claim */
  CHECK(!shDxWriterClaim(&h, k));
  CHECK(h.slot[k].seq == old);   /* left as it was */
  /* the other way: the writer claimed first, the viewer's take fails */
  h.readerHold = 0;
  const int newestSlot = (int)(std::find_if(std::begin(h.slot), std::end(h.slot), [&](const ShDxSlot &s) { return s.seq == h.lastSeq; }) - std::begin(h.slot));
  h.slot[newestSlot].seq = 0;   /* claimed (can only happen to the newest through a damaged header; the take must not trust it) */
  CHECK(!shDxReaderTake(&h, 0, &t));
  /* a new generation empties every slot */
  shDxNewGeneration(&h, 2560, 1440, 87, 44);
  CHECK(h.generation == 2 && h.lastSeq == 0 && !shDxReaderTake(&h, 0, &t));
  CHECK(std::strcmp(shDxPathText(SH_DX_PATH_HOST), "host memory") == 0);
  /* object names as the system takes them: "/name" here, "Local\name" on Windows */
  CHECK(shDxTextureName(10, 2, 1) == shregion::systemName("spatialhub-dx-10-2-c1"));
  CHECK(shDxFenceName(10, 2) == shregion::systemName("spatialhub-dx-10-2-fence"));
#ifdef _WIN32
  CHECK(shDxTextureName(10, 2, 1) == "Local\\spatialhub-dx-10-2-c1");
#else
  CHECK(shDxTextureName(10, 2, 1) == "/spatialhub-dx-10-2-c1");
#endif
  CHECK(shDxHostSlotsName("/spatialhub-direct-10", 3) == "/spatialhub-direct-10.g3");
}

/* A writer and a reader in two threads: every frame the reader takes is whole, never one the writer is filling */
void race() {
  static ShDxHeader h{};
  shDxInit(&h, 1, SH_DX_API_D3D11, kGame);
  shDxNewGeneration(&h, 64, 64, 87, 44);
  constexpr size_t kBytes = 16384;
  static std::vector<uint8_t> tex[SH_DX_SLOTS];
  for (auto &t : tex) t.assign(kBytes, 0);
  std::atomic<bool> stop{false};
  std::atomic<uint64_t> written{0}, skipped{0};
  std::thread writer([&] {
    for (uint64_t seq = 1; seq <= 200000; seq++) {
      const int k = shDxWriterSlot(&h);
      if (k < 0 || !shDxWriterClaim(&h, k)) {
        skipped++;
        continue;
      }
      std::memset(tex[k].data(), (int)(seq & 0xff), kBytes);
      std::memcpy(tex[k].data(), &seq, sizeof seq);
      __atomic_thread_fence(__ATOMIC_RELEASE);
      shDxWriterPublish(&h, k, seq, seq, seq, seq, 64, 64, 0);
      written++;
    }
    stop = true;
  });
  uint64_t after = 0, taken = 0, torn = 0, backwards = 0;
  while (!stop.load()) {
    ShDxTaken t{};
    if (!shDxReaderTake(&h, after, &t)) continue;
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    const std::vector<uint8_t> &b = tex[t.slot];
    uint64_t inside = 0;
    std::memcpy(&inside, b.data(), sizeof inside);
    bool whole = inside == t.seq;
    for (size_t i = 8; i < kBytes && whole; i += 97) whole = b[i] == (uint8_t)(t.seq & 0xff);
    std::memcpy(&inside, b.data(), sizeof inside);   /* and still the same at the end of the copy */
    whole = whole && inside == t.seq;
    torn += !whole;
    backwards += t.seq <= after;
    after = t.seq;
    taken++;
    shDxReaderRelease(&h);
  }
  writer.join();
  std::printf("  race: %llu written, %llu skipped, %llu taken, %llu torn\n", (unsigned long long)written.load(),
              (unsigned long long)skipped.load(), (unsigned long long)taken, (unsigned long long)torn);
  CHECK(torn == 0);
  CHECK(backwards == 0);
  CHECK(taken > 100);
  CHECK(written.load() > 100000);
}

void directHost() {
  constexpr uint32_t w = 37, hgt = 21;
  const uint64_t slotSize = hostslots::directSlotSize(w, hgt);
  std::vector<uint8_t> region(SH_DIRECT_HEADER + hostslots::directSlotsBytes(slotSize), 0);
  auto *h = (ShDirectHeader *)region.data();
  uint8_t *slots = region.data() + SH_DIRECT_HEADER;
  const uint64_t slotsBytes = hostslots::directSlotsBytes(slotSize);
  hostslots::directLayout(h, 77, w, hgt, slotSize);
  CHECK(h->magic == SH_DIRECT_MAGIC && h->generation == 1 && h->slots == SH_DIRECT_SLOTS && h->slotSize == slotSize);
  /* a mapped texture: rows padded to 256 bytes */
  const uint32_t pitch = 256;
  std::vector<uint8_t> src((size_t)pitch * hgt, 0xEE);
  for (uint32_t y = 0; y < hgt; y++)
    for (uint32_t x = 0; x < w * 4; x++) src[(size_t)y * pitch + x] = (uint8_t)(x + y * 3);
  CHECK(hostslots::directWrite(h, slots, slotsBytes, 1, 5555, w, hgt, SH_DIRECT_BGRA8, src.data(), pitch));
  ShDirectFrame f{};
  CHECK(shDirectLatest(h, slots, slotsBytes, 0, &f) == 1);
  CHECK(f.seq == 1 && f.presentNs == 5555 && f.width == w && f.height == hgt && f.stride == w * 4 && f.format == SH_DIRECT_BGRA8);
  bool same = true;
  for (uint32_t y = 0; y < hgt; y++) same = same && std::memcmp(f.pixels + (size_t)y * f.stride, src.data() + (size_t)y * pitch, w * 4) == 0;
  CHECK(same);
  CHECK(shDirectStill(slots, slotSize, &f) == 1);
  CHECK(shDirectLatest(h, slots, slotsBytes, 1, &f) == 0);   /* nothing newer */
  /* a slot half written (its head says the new frame, its tail the old one) is not taken */
  CHECK(hostslots::directWrite(h, slots, slotsBytes, 2, 6666, w, hgt, SH_DIRECT_RGBA8, src.data(), pitch));
  uint8_t *s2 = slots + shDirectSlotOf(2) * slotSize;
  std::memcpy(s2 + slotSize - 8, "\0\0\0\0\0\0\0\0", 8);
  CHECK(shDirectLatest(h, slots, slotsBytes, 0, &f) == 0);
  /* the copy starts on the slot while the reader copies: shDirectStill says so */
  CHECK(hostslots::directWrite(h, slots, slotsBytes, 4, 7777, w, hgt, SH_DIRECT_RGBA8, src.data(), pitch));
  CHECK(shDirectLatest(h, slots, slotsBytes, 0, &f) == 1 && f.seq == 4);
  std::memcpy(slots + f.slot * slotSize, "\x07\0\0\0\0\0\0\0", 8);   /* seq 7 starts there */
  CHECK(shDirectStill(slots, slotSize, &f) == 0);
  /* another layout: the old generation's slots are not taken */
  hostslots::directLayout(h, 77, w, hgt, slotSize);
  CHECK(h->generation == 2 && h->lastSeq == 0);
  CHECK(!hostslots::directWrite(h, slots, slotsBytes, 5, 0, w * 4, hgt, SH_DIRECT_RGBA8, src.data(), pitch));   /* too big */
  CHECK(!hostslots::directWrite(h, slots, slotsBytes, 5, 0, w, hgt, SH_DIRECT_RGBA8, src.data(), w));         /* pitch too small */
}

/* the depth, written with host_slots.h and read by the viewer's Weft reader (src/game_depth_reader.h) */
void depthHost() {
  constexpr uint32_t w = 320, hgt = 180;
  /* the reader looks for the name itself on Linux, and for its numbered sections on Windows */
  const std::string base = "/spatialhub-test-depth-" + std::to_string(processId());
#ifdef _WIN32
  const std::string name = shregion::versioned(base, 1);
#else
  const std::string name = base;
#endif
  setVariable("ODYSSEYVK_PROFUNDIDAD_SHM", base.c_str());
  const uint64_t total = hostslots::depthTotal(w, hgt, 4);
  shregion::Region r;
  CHECK(r.create(name, total));
  auto *c = (OdvkProfCabecera *)r.data();
  c->lectorTopeFps = 0;
  CHECK(hostslots::depthLayout(r.data(), r.size(), 4242, w, hgt, hostslots::kVkD32S8, 4));
  CHECK(c->magia == ODVK_PROF_MAGIA && c->version == ODVK_PROF_VERSION && c->origen == 1 && c->hudHuecos == 0);
  CHECK(!hostslots::depthLayout(r.data(), 4096, 4242, w, hgt, hostslots::kVkD32S8, 4));   /* does not fit */
  /* wanted only with a fresh beat; the cap */
  const uint64_t now = shregion::monotonicNs();
  CHECK(!hostslots::depthWanted(c, now, 0));
  c->lectorLatido = now;
  CHECK(hostslots::depthWanted(c, now, 0));
  c->lectorTopeFps = 30;
  CHECK(!hostslots::depthWanted(c, now + kSecond / 60, now));
  CHECK(hostslots::depthWanted(c, now + kSecond / 30, now));
  c->lectorTopeFps = 0;
  CHECK(!hostslots::depthWanted(c, now + 3 * kSecond, 0));
  /* a D32_FLOAT_S8X24 depth: 8 bytes a point, rows padded; normal Z, the ground (below) nearer */
  const uint32_t pitch = w * 8 + 64;
  std::vector<uint8_t> src((size_t)pitch * hgt, 0);
  for (uint32_t y = 0; y < hgt; y++)
    for (uint32_t x = 0; x < w; x++) {
      const float d = y < hgt / 4 ? 1.0f : 1.0f - 0.8f * (float)(y - hgt / 4) / (float)(hgt - hgt / 4);
      std::memcpy(&src[(size_t)y * pitch + (size_t)x * 8], &d, 4);
      src[(size_t)y * pitch + (size_t)x * 8 + 4] = 0x55;   /* the stencil, which must not land in the slot */
    }
  CHECK(hostslots::depthWrite(r.data(), r.size(), 1, src.data(), pitch, 8));
  hostslots::depthPresented(r.data());
  CHECK(c->ultimoSeq == 1 && c->presentes == 1);
  const uint8_t *slot = r.data() + odvkHueco(c, 1 % c->huecos);
  uint64_t before = 0, after = 0;
  std::memcpy(&before, slot, 8);
  std::memcpy(&after, slot + odvkSeqDespues(c), 8);
  CHECK(before == 1 && after == 1);
  float first = 0.0f, last = 0.0f;
  std::memcpy(&first, slot + ODVK_PROF_DATOS, 4);
  std::memcpy(&last, slot + ODVK_PROF_DATOS + ((size_t)(hgt - 1) * w + (w - 1)) * 4, 4);
  CHECK(first == 1.0f && std::fabs(last - 0.2f) < 0.01f);
  /* the viewer's reader takes it as the frame before's depth (origen 1), with the near end below */
  gamedepth::Reader reader;
  reader.poll(1.0, false, 4242);
  CHECK(reader.opened());
  gamedepth::Map map;
  CHECK(reader.take(1, 0, map));
  CHECK(map.seq == 1 && map.pid == 4242 && map.late == 1 && map.origin == 1 && map.sourceW == w && !map.reversed);
  CHECK(map.near.size() == (size_t)gamedepth::kMapW * gamedepth::kMapH);
  if (map.near.size() == (size_t)gamedepth::kMapW * gamedepth::kMapH)
    CHECK(map.near[(size_t)(gamedepth::kMapH - 1) * gamedepth::kMapW] > map.near[(size_t)(gamedepth::kMapH / 2) * gamedepth::kMapW]);
  /* a 16-bit depth needs a 2-byte source */
  CHECK(hostslots::depthLayout(r.data(), r.size(), 4242, w, hgt, hostslots::kVkD16, 2));
  CHECK(!hostslots::depthWrite(r.data(), r.size(), 2, src.data(), pitch, 8));
  std::vector<uint8_t> d16((size_t)w * hgt * 2, 0x40);
  CHECK(hostslots::depthWrite(r.data(), r.size(), 2, d16.data(), w * 2, 2));
  CHECK(c->lectorLatido == now);   /* the viewer's beat survived the new layout */
  r.close();
  shregion::Region::remove(name);
}

}  // namespace

int main() {
  paths();
  slots();
  race();
  directHost();
  depthHost();
  std::printf("test_dx_share: %d checks, %d failed\n", g_checks, g_failed);
  return g_failed ? 1 : 0;
}
