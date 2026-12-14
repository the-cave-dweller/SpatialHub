/* dx_share.h — the DirectX hook's frames, from inside the game (src/windows/dx) to the viewer (docs/PORT-WINDOWS.md, M5).

   The hook copies the game's back buffer once per present into textures of its own, and how they reach the viewer
   depends on the cards:
     SHARED  the viewer's Vulkan device is on the game's adapter (the same LUID): three textures created shareable (NT
             handles, D3D11_RESOURCE_MISC_SHARED_NTHANDLE or D3D12_HEAP_FLAG_SHARED) and a shared fence, all by name,
             which the viewer imports once per generation with VK_KHR_external_memory_win32 and
             VK_KHR_external_semaphore_win32 (the fence as a timeline semaphore). Nothing crosses the bus;
     HOST    the viewer is on another card (the game on the RTX 4090, the monitor on the RTX 5080): the frame is read back
             to the processor and written into capa/direct_share.h's slots, with its seqlock, as the Linux layer's
             direct path does; the viewer uploads it to its own card. On Windows those slots live in their own section,
             named by generation, because a section cannot grow (capa/shared_region.h);
     CROSS   (reserved) a D3D12 cross-adapter heap both cards can open. Not written yet: see docs/PORT-WINDOWS.md.
   The depth does not go here: it keeps capa/protocolo.h's region and layout, so the viewer's depth readers are the
   Linux ones (capa/host_slots.h writes it from the processor).

   This region: "/spatialhub-dx-<pid>" ("Local\spatialhub-dx-<pid>" on Windows; SPATIALHUB_DX_SHM changes it for
   tests), SH_DX_HEADER bytes: the header below, made by the hook. The viewer writes its part: who it is (readerLuid),
   what it can take (readerPaths), that it is there (readerBeat, readerWants) and which frame it is reading
   (readerHold). The hook copies only while the viewer asks and was heard from in the last two seconds.

   SHARED's slots. The textures are slot 0, 1 and 2 of a generation, named by shDxTextureName; the fence by
   shDxFenceName. Writer (the hook, one thread):
     1. k = shDxWriterSlot: neither the newest whole slot (the viewer may take it next) nor the one it holds;
     2. claim it (slot.seq = 0), a full fence, and look at readerHold again: if the viewer took that frame meanwhile,
        let it be (shDxWriterClaim);
     3. the card copies the back buffer into texture k and signals the fence to a new value V;
     4. slot.fenceValue = V and the rest, then slot.seq = seq and lastSeq = seq, both with release (shDxWriterPublish).
   Reader (the viewer):
     1. s = lastSeq, k = the slot holding s;
     2. readerHold = s, a full fence, and slot k still holds s (shDxReaderTake); otherwise try again next turn;
     3. its card waits for the fence to reach slot.fenceValue and copies texture k;
     4. it keeps holding s until that copy is done on its card, and only then takes another frame.
   Steps 2 of both are Dekker's: each writes, fences and reads what the other wrote, so they cannot both go ahead on the
   same slot. With three slots the writer always has one.

   Pure: no system calls. tools/test_dx_share.cpp walks it, a writer and a reader in two threads among the tests. */
#pragma once

#include "msvc_atomics.h"
#include "shared_region.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

#define SH_DX_MAGIC 0x58444853u   /* "SHDX" */
#define SH_DX_VERSION 1u
#define SH_DX_HEADER 4096u
#define SH_DX_SLOTS 3u
#define SH_DX_STALE_NS 2000000000ull

/* ShDxHeader::path */
#define SH_DX_PATH_NONE 0u
#define SH_DX_PATH_SHARED 1u
#define SH_DX_PATH_HOST 2u
#define SH_DX_PATH_CROSS 3u
#define SH_DX_TAKES(path) (1u << (path))   /* readerPaths bits */

/* ShDxHeader::reason: why the path is NONE, or why it is not SHARED */
#define SH_DX_WHY_NONE 0u
#define SH_DX_WHY_NO_READER 1u      /* nobody asks, or the viewer was not heard from */
#define SH_DX_WHY_FORMAT 2u         /* a back buffer format the copy does not take */
#define SH_DX_WHY_DEVICE 3u         /* the device could not make shareable textures or a shared fence */
#define SH_DX_WHY_NO_PATH 4u        /* the viewer takes no path this hook can give with these cards */
#define SH_DX_WHY_OTHER_CARD 5u     /* SHARED is not possible: the viewer is on another adapter (the path is HOST) */

/* ShDxHeader::api */
#define SH_DX_API_D3D11 1u
#define SH_DX_API_D3D12 2u
#define SH_DX_API_D3D9 3u    /* D3D9 or D3D9Ex: HOST only (no shared textures); dxgiFormat is the DXGI equivalent of its D3DFORMAT */

/* ShDxSlot::flags */
#define SH_DX_SLOT_SRGB 1u   /* the game's back buffer view was sRGB: the bytes are sRGB-encoded */

typedef struct ShDxSlot {
  uint64_t seq;            /* the frame it holds; 0 = being written */
  uint64_t fenceValue;     /* the shared fence reaches it when the copy is done on the game's card */
  uint64_t presentNs;      /* the game's Present, on capa/shared_region.h's clock */
  uint64_t presentIndex;   /* the game's present count at that frame */
  uint32_t width, height;
  uint32_t flags;          /* SH_DX_SLOT_* */
  uint32_t reserved;
} ShDxSlot;

typedef struct ShDxHeader {
  uint32_t magic;
  uint32_t version;
  int32_t pid;               /* the game's process */
  uint32_t api;              /* SH_DX_API_* */
  uint64_t adapterLuid;      /* the game's adapter: LowPart | HighPart << 32 */
  uint64_t generation;       /* +1 each time the textures are made again (size, format): their names carry it */
  uint32_t path;             /* SH_DX_PATH_* now */
  uint32_t reason;           /* SH_DX_WHY_* */
  uint32_t width, height;    /* the textures' (the back buffer's) */
  uint32_t dxgiFormat;       /* the textures' DXGI_FORMAT */
  uint32_t vkFormat;         /* the same as a VkFormat */
  uint64_t lastSeq;          /* the newest whole slot; 0 = none yet */
  uint64_t presents;         /* the game's presents */
  uint64_t layerBeat;        /* the last present, on the shared clock */
  uint64_t copies;           /* frames copied for the viewer */
  uint64_t skipped;          /* presents that found no slot (the viewer held the only free one) */
  /* written by the viewer */
  uint64_t readerBeat;       /* the shared clock */
  uint64_t readerLuid;       /* the viewer's adapter (VkPhysicalDeviceIDProperties::deviceLUID) */
  uint64_t readerHold;       /* the frame it is reading; 0 = none */
  uint32_t readerWants;      /* 1 = it shows this game and takes its frames from here */
  uint32_t readerPaths;      /* SH_DX_TAKES(path) of each path it can take */
  uint32_t readerMaxFps;     /* copies a second at most; 0 = every present */
  uint32_t readerReserved;
  ShDxSlot slot[SH_DX_SLOTS];
} ShDxHeader;

static_assert(sizeof(ShDxHeader) <= SH_DX_HEADER, "the header fits its page");
static_assert(offsetof(ShDxHeader, readerBeat) == 96, "the reader's part does not move");
static_assert(offsetof(ShDxHeader, slot) == 136, "the slots do not move");
static_assert(sizeof(ShDxSlot) == 48, "a slot's layout");

/* ---- names ---- */
inline std::string shDxRegionName(long pid) {
  const char *e = std::getenv("SPATIALHUB_DX_SHM");
  if (e && *e) return e;
  return "/spatialhub-dx-" + std::to_string(pid);
}
/* a shared texture's and the fence's object names, as the system takes them ("Local\..." on Windows) */
inline std::string shDxTextureName(long pid, uint64_t generation, unsigned slot) {
  return shregion::systemName("spatialhub-dx-" + std::to_string(pid) + "-" + std::to_string((unsigned long long)generation) + "-c" +
                              std::to_string(slot));
}
inline std::string shDxFenceName(long pid, uint64_t generation) {
  return shregion::systemName("spatialhub-dx-" + std::to_string(pid) + "-" + std::to_string((unsigned long long)generation) + "-fence");
}
/* HOST: capa/direct_share.h's header region, and on Windows its slots in a section of their own per generation */
inline std::string shDxHostSlotsName(const std::string &directRegion, uint64_t generation) {
  return directRegion + ".g" + std::to_string((unsigned long long)generation);
}

/* ---- who is reading ---- */
/* the viewer asks and was heard from lately (a beat a little ahead of `nowNs` was written after the caller read its clock) */
inline bool shDxReaderOn(const ShDxHeader *h, uint64_t nowNs) {
  const uint64_t beat = __atomic_load_n(&h->readerBeat, __ATOMIC_RELAXED);
  if (__atomic_load_n(&h->readerWants, __ATOMIC_RELAXED) != 1u || beat == 0) return false;
  return beat > nowNs ? beat - nowNs < SH_DX_STALE_NS : nowNs - beat < SH_DX_STALE_NS;
}

/* The path for the next frames. `sharedOk`: the game's device made the shareable textures and the fence; `hostOk`: it
   can read frames back (the HOST copy) */
inline uint32_t shDxChoosePath(const ShDxHeader *h, uint64_t gameLuid, uint64_t nowNs, bool sharedOk, bool hostOk, uint32_t *reason) {
  uint32_t why = SH_DX_WHY_NONE, path = SH_DX_PATH_NONE;
  const uint32_t takes = __atomic_load_n(&h->readerPaths, __ATOMIC_RELAXED);
  const uint64_t luid = __atomic_load_n(&h->readerLuid, __ATOMIC_RELAXED);
  if (!shDxReaderOn(h, nowNs)) {
    why = SH_DX_WHY_NO_READER;
  } else if (luid && luid == gameLuid && (takes & SH_DX_TAKES(SH_DX_PATH_SHARED)) && sharedOk) {
    path = SH_DX_PATH_SHARED;
  } else if ((takes & SH_DX_TAKES(SH_DX_PATH_HOST)) && hostOk) {
    path = SH_DX_PATH_HOST;
    why = luid && luid != gameLuid ? SH_DX_WHY_OTHER_CARD : !sharedOk && luid == gameLuid ? SH_DX_WHY_DEVICE : SH_DX_WHY_NONE;
  } else {
    why = luid == gameLuid && !sharedOk && (takes & SH_DX_TAKES(SH_DX_PATH_SHARED)) ? SH_DX_WHY_DEVICE : SH_DX_WHY_NO_PATH;
  }
  if (reason) *reason = why;
  return path;
}

/* the reader's cap: may a copy be made now, `lastCopyNs` being the last one */
inline bool shDxCapAllows(const ShDxHeader *h, uint64_t nowNs, uint64_t lastCopyNs) {
  const uint32_t fps = __atomic_load_n(&h->readerMaxFps, __ATOMIC_RELAXED);
  if (fps == 0 || lastCopyNs == 0 || nowNs < lastCopyNs) return true;
  return nowNs - lastCopyNs + 500000ull >= 1000000000ull / fps;   /* half a millisecond early still counts */
}

/* ---- the writer (the hook) ---- */
/* the hook's header, new: no slots yet */
inline void shDxInit(ShDxHeader *h, int32_t pid, uint32_t api, uint64_t adapterLuid) {
  const uint64_t keepBeat = h->readerBeat, keepLuid = h->readerLuid;
  const uint32_t keepWants = h->readerWants, keepPaths = h->readerPaths, keepFps = h->readerMaxFps;
  *h = ShDxHeader{};
  h->version = SH_DX_VERSION, h->pid = pid, h->api = api, h->adapterLuid = adapterLuid;
  /* a viewer that opened the region before the game made its device already said what it wants */
  h->readerBeat = keepBeat, h->readerLuid = keepLuid, h->readerWants = keepWants, h->readerPaths = keepPaths, h->readerMaxFps = keepFps;
  __atomic_thread_fence(__ATOMIC_RELEASE);
  __atomic_store_n(&h->magic, SH_DX_MAGIC, __ATOMIC_RELEASE);
}

/* new textures (another size or format): the next generation, with no frame in any slot */
inline void shDxNewGeneration(ShDxHeader *h, uint32_t w, uint32_t hgt, uint32_t dxgiFormat, uint32_t vkFormat) {
  __atomic_store_n(&h->lastSeq, (uint64_t)0, __ATOMIC_RELEASE);
  for (unsigned i = 0; i < SH_DX_SLOTS; i++) __atomic_store_n(&h->slot[i].seq, (uint64_t)0, __ATOMIC_RELEASE);
  h->width = w, h->height = hgt, h->dxgiFormat = dxgiFormat, h->vkFormat = vkFormat;
  __atomic_thread_fence(__ATOMIC_RELEASE);
  __atomic_store_n(&h->generation, h->generation + 1, __ATOMIC_RELEASE);
}

/* the slot for the next frame: neither the newest whole one nor the one the viewer holds; the oldest of the rest */
inline int shDxWriterSlot(const ShDxHeader *h) {
  const uint64_t newest = __atomic_load_n(&h->lastSeq, __ATOMIC_ACQUIRE);
  const uint64_t hold = __atomic_load_n(&h->readerHold, __ATOMIC_ACQUIRE);
  int best = -1;
  uint64_t bestSeq = 0;
  for (unsigned i = 0; i < SH_DX_SLOTS; i++) {
    const uint64_t s = __atomic_load_n(&h->slot[i].seq, __ATOMIC_ACQUIRE);
    if ((s && s == newest) || (s && s == hold)) continue;
    if (best < 0 || s < bestSeq) best = (int)i, bestSeq = s;
  }
  return best;
}

/* step 2: claim slot k. False = the viewer took that frame meanwhile: the slot is left as it was */
inline bool shDxWriterClaim(ShDxHeader *h, int k) {
  if (k < 0 || k >= (int)SH_DX_SLOTS) return false;
  const uint64_t old = __atomic_load_n(&h->slot[k].seq, __ATOMIC_ACQUIRE);
  __atomic_store_n(&h->slot[k].seq, (uint64_t)0, __ATOMIC_RELAXED);
  __atomic_thread_fence(__ATOMIC_SEQ_CST);
  if (old && __atomic_load_n(&h->readerHold, __ATOMIC_ACQUIRE) == old) {
    __atomic_store_n(&h->slot[k].seq, old, __ATOMIC_RELEASE);
    return false;
  }
  return true;
}

/* step 4: the copy into slot k is submitted and signals `fenceValue`: the frame is the newest */
inline void shDxWriterPublish(ShDxHeader *h, int k, uint64_t seq, uint64_t fenceValue, uint64_t presentNs, uint64_t presentIndex,
                              uint32_t w, uint32_t hgt, uint32_t flags) {
  ShDxSlot &s = h->slot[k];
  s.fenceValue = fenceValue, s.presentNs = presentNs, s.presentIndex = presentIndex;
  s.width = w, s.height = hgt, s.flags = flags;
  __atomic_store_n(&s.seq, seq, __ATOMIC_RELEASE);
  __atomic_store_n(&h->lastSeq, seq, __ATOMIC_RELEASE);
  __atomic_store_n(&h->copies, h->copies + 1, __ATOMIC_RELAXED);
}

/* ---- the reader (the viewer) ---- */
typedef struct ShDxTaken {
  uint64_t seq, generation, fenceValue, presentNs, presentIndex;
  uint32_t slot, width, height, flags;
} ShDxTaken;

/* step 1 and 2: the newest frame after `after`, held. False = nothing new, or the hook is writing it right now */
inline bool shDxReaderTake(ShDxHeader *h, uint64_t after, ShDxTaken *out) {
  if (__atomic_load_n(&h->magic, __ATOMIC_ACQUIRE) != SH_DX_MAGIC || h->version != SH_DX_VERSION) return false;
  const uint64_t gen = __atomic_load_n(&h->generation, __ATOMIC_ACQUIRE);
  const uint64_t s = __atomic_load_n(&h->lastSeq, __ATOMIC_ACQUIRE);
  if (s == 0 || s <= after) return false;
  int k = -1;
  for (unsigned i = 0; i < SH_DX_SLOTS; i++)
    if (__atomic_load_n(&h->slot[i].seq, __ATOMIC_ACQUIRE) == s) k = (int)i;
  if (k < 0) return false;
  const uint64_t before = __atomic_load_n(&h->readerHold, __ATOMIC_RELAXED);
  __atomic_store_n(&h->readerHold, s, __ATOMIC_RELAXED);
  __atomic_thread_fence(__ATOMIC_SEQ_CST);
  if (__atomic_load_n(&h->slot[k].seq, __ATOMIC_ACQUIRE) != s || __atomic_load_n(&h->generation, __ATOMIC_ACQUIRE) != gen) {
    __atomic_store_n(&h->readerHold, before, __ATOMIC_RELEASE);
    return false;
  }
  const ShDxSlot &sl = h->slot[k];
  out->seq = s, out->generation = gen, out->slot = (uint32_t)k;
  out->fenceValue = sl.fenceValue, out->presentNs = sl.presentNs, out->presentIndex = sl.presentIndex;
  out->width = sl.width, out->height = sl.height, out->flags = sl.flags;
  return true;
}

/* the viewer's copy of the held frame is done and it takes nothing else for now */
inline void shDxReaderRelease(ShDxHeader *h) { __atomic_store_n(&h->readerHold, (uint64_t)0, __ATOMIC_RELEASE); }

/* the viewer's beat and wishes, on every turn while it shows the game */
inline void shDxReaderBeat(ShDxHeader *h, uint64_t nowNs, bool wants, uint64_t luid, uint32_t paths, uint32_t maxFps) {
  __atomic_store_n(&h->readerLuid, luid, __ATOMIC_RELAXED);
  __atomic_store_n(&h->readerPaths, paths, __ATOMIC_RELAXED);
  __atomic_store_n(&h->readerMaxFps, maxFps, __ATOMIC_RELAXED);
  __atomic_store_n(&h->readerWants, wants ? 1u : 0u, __ATOMIC_RELAXED);
  __atomic_store_n(&h->readerBeat, nowNs, __ATOMIC_RELEASE);
}

inline const char *shDxPathText(uint32_t path) {
  switch (path) {
    case SH_DX_PATH_SHARED: return "shared textures";
    case SH_DX_PATH_HOST: return "host memory";
    case SH_DX_PATH_CROSS: return "cross-adapter heap";
    default: return "none";
  }
}
inline const char *shDxReasonText(uint32_t why) {
  switch (why) {
    case SH_DX_WHY_NO_READER: return "no viewer asks";
    case SH_DX_WHY_FORMAT: return "back buffer format not taken";
    case SH_DX_WHY_DEVICE: return "no shareable textures or fence on this device";
    case SH_DX_WHY_NO_PATH: return "the viewer takes no path this hook can give";
    case SH_DX_WHY_OTHER_CARD: return "the viewer is on another card";
    default: return "";
  }
}
