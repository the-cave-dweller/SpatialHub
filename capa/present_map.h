/* present_map.h — (3.5.6) which depth copy belongs to each of the game's presents, from the layer to the viewer.

   Neural Forge hands its finished frame to the viewer with `source_present`: its own count of presents per swapchain lineage
   (every vkQueuePresentKHR at its place in the layer chain counts, skipped ones too; a swapchain made with oldSwapchain
   carries the count on, one made after destroying the old starts again at 1). Our layer sits above Neural Forge and counts
   only the presents it passes down (not those of a swapchain its bridge takes, which never reach Neural Forge, but the
   window's first frame the bridge presents, which does), so it keeps the same count, and publishes here, for each present,
   the newest depth copy recorded so far. The colour reaches the viewer 50-90 ms after the game's present (3-5 frames at
   60 FPS); with this map the viewer reads the depth of that very present from a longer depth ring (SPATIALHUB_DEPTH_SLOTS).

   Shared memory `/dev/shm/spatialhub-present-<pid>`, 4096 bytes, mode 0600, keyed by the game's pid like
   spatialhub-direct-<pid> (capa/direct_share.h). Made by the layer on the first present when SPATIALHUB_PRESENT_MAP=1 (the
   launcher sets it in Neural Forge's two-GPU route), unlinked when the device closes; the viewer unlinks one whose pid died.
   A 64-byte head and 96 entries of 40 bytes, a ring: entry `written % entries` is the next. Each entry is a seqlock on its
   own `present`: 0 while it is being written.

   C layout; the layer, the viewer and tools/test_present_map.cpp include it. GCC/Clang __atomic builtins. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define SH_PRESENT_MAP_MAGIC 0x4d504853u /* "SHPM" */
#define SH_PRESENT_MAP_VERSION 1u
#define SH_PRESENT_MAP_ENTRIES 96u
#define SH_PRESENT_MAP_BYTES 4096u

typedef struct ShPresentMapHead {
  uint32_t magic;    /* SH_PRESENT_MAP_MAGIC, written last */
  uint32_t version;  /* SH_PRESENT_MAP_VERSION */
  int32_t pid;       /* the game's process */
  uint32_t entries;  /* SH_PRESENT_MAP_ENTRIES */
  uint64_t written;  /* entries written so far */
  uint8_t pad[40];
} ShPresentMapHead;

typedef struct ShPresentEntry {
  uint64_t present;         /* the lineage's present count (Neural Forge's source_present); 0 while being written */
  uint64_t devicePresents;  /* every present of the device so far (the depth header's `presentes`) */
  uint64_t depthSeq;        /* the newest depth copy recorded when the game presented (0 = none yet) */
  uint64_t presentNs;       /* CLOCK_MONOTONIC */
  uint32_t epoch;           /* the swapchain lineage */
  uint16_t width, height;   /* the swapchain's extent */
} ShPresentEntry;

#ifdef __cplusplus
static_assert(sizeof(ShPresentMapHead) == 64, "present map head");
static_assert(sizeof(ShPresentEntry) == 40, "present map entry");
static_assert(sizeof(ShPresentMapHead) + SH_PRESENT_MAP_ENTRIES * sizeof(ShPresentEntry) <= SH_PRESENT_MAP_BYTES, "present map size");
#endif

static inline void shPresentMapName(long pid, char *out, size_t size) { snprintf(out, size, "/spatialhub-present-%ld", pid); }

static inline volatile ShPresentEntry *shPresentEntries(volatile ShPresentMapHead *h) {
  return (volatile ShPresentEntry *)((volatile uint8_t *)h + sizeof(ShPresentMapHead));
}
static inline const volatile ShPresentEntry *shPresentEntriesConst(const volatile ShPresentMapHead *h) {
  return (const volatile ShPresentEntry *)((const volatile uint8_t *)h + sizeof(ShPresentMapHead));
}

/* the writer (one, under the layer's lock): present=0, the fields, present=P, then `written` */
static inline void shPresentWrite(volatile ShPresentMapHead *h, const ShPresentEntry *e) {
  const uint32_t n = h->entries ? h->entries : SH_PRESENT_MAP_ENTRIES;
  const uint64_t w = __atomic_load_n(&h->written, __ATOMIC_RELAXED);
  volatile ShPresentEntry *slot = shPresentEntries(h) + (w % n);
  __atomic_store_n(&slot->present, (uint64_t)0, __ATOMIC_RELAXED);
  __atomic_thread_fence(__ATOMIC_RELEASE);
  __atomic_store_n(&slot->devicePresents, e->devicePresents, __ATOMIC_RELAXED);
  __atomic_store_n(&slot->depthSeq, e->depthSeq, __ATOMIC_RELAXED);
  __atomic_store_n(&slot->presentNs, e->presentNs, __ATOMIC_RELAXED);
  __atomic_store_n(&slot->epoch, e->epoch, __ATOMIC_RELAXED);
  __atomic_store_n(&slot->width, e->width, __ATOMIC_RELAXED);
  __atomic_store_n(&slot->height, e->height, __ATOMIC_RELAXED);
  __atomic_store_n(&slot->present, e->present, __ATOMIC_RELEASE);
  __atomic_store_n(&h->written, w + 1, __ATOMIC_RELEASE);
}

/* one entry, whole or not at all: its `present` read again after the fields */
static inline bool shPresentRead(const volatile ShPresentEntry *slot, ShPresentEntry *out) {
  const uint64_t p = __atomic_load_n(&slot->present, __ATOMIC_ACQUIRE);
  if (p == 0) return false;
  out->devicePresents = __atomic_load_n(&slot->devicePresents, __ATOMIC_RELAXED);
  out->depthSeq = __atomic_load_n(&slot->depthSeq, __ATOMIC_RELAXED);
  out->presentNs = __atomic_load_n(&slot->presentNs, __ATOMIC_RELAXED);
  out->epoch = __atomic_load_n(&slot->epoch, __ATOMIC_RELAXED);
  out->width = __atomic_load_n(&slot->width, __ATOMIC_RELAXED);
  out->height = __atomic_load_n(&slot->height, __ATOMIC_RELAXED);
  __atomic_thread_fence(__ATOMIC_ACQUIRE);
  if (__atomic_load_n(&slot->present, __ATOMIC_RELAXED) != p) return false;
  out->present = p;
  return true;
}

static inline bool shPresentFresh(const ShPresentEntry *e, uint64_t nowNs, uint64_t maxAgeNs) {
  return e->presentNs > nowNs || nowNs - e->presentNs <= maxAgeNs;
}

/* the entry of present `present` at extent w x h, no older than maxAgeNs; the newest wins (two lineages with equal counts) */
static inline bool shPresentFind(const volatile ShPresentMapHead *h, uint64_t present, uint32_t w, uint32_t hgt, uint64_t nowNs,
                                 uint64_t maxAgeNs, ShPresentEntry *out) {
  if (!h || !present || __atomic_load_n(&h->magic, __ATOMIC_ACQUIRE) != SH_PRESENT_MAP_MAGIC) return false;
  const uint32_t n = h->entries <= SH_PRESENT_MAP_ENTRIES ? h->entries : SH_PRESENT_MAP_ENTRIES;
  bool found = false;
  for (uint32_t i = 0; i < n; i++) {
    ShPresentEntry e;
    if (!shPresentRead(shPresentEntriesConst(h) + i, &e)) continue;
    if (e.present != present || e.width != w || e.height != hgt || !shPresentFresh(&e, nowNs, maxAgeNs)) continue;
    if (!found || e.presentNs > out->presentNs) *out = e, found = true;
  }
  return found;
}

/* the newest entry at extent w x h, no older than maxAgeNs (whether our count is behind Neural Forge's) */
static inline bool shPresentNewest(const volatile ShPresentMapHead *h, uint32_t w, uint32_t hgt, uint64_t nowNs, uint64_t maxAgeNs,
                                   ShPresentEntry *out) {
  if (!h || __atomic_load_n(&h->magic, __ATOMIC_ACQUIRE) != SH_PRESENT_MAP_MAGIC) return false;
  const uint32_t n = h->entries <= SH_PRESENT_MAP_ENTRIES ? h->entries : SH_PRESENT_MAP_ENTRIES;
  bool found = false;
  for (uint32_t i = 0; i < n; i++) {
    ShPresentEntry e;
    if (!shPresentRead(shPresentEntriesConst(h) + i, &e)) continue;
    if (e.width != w || e.height != hgt || !shPresentFresh(&e, nowNs, maxAgeNs)) continue;
    if (!found || e.presentNs > out->presentNs) *out = e, found = true;
  }
  return found;
}

/* whether our count runs AHEAD of Neural Forge's at extent w x h: present `present` is not in the map, our newest number there
   is at least SH_PRESENT_AHEAD_MIN above it, and its entry would still be there if the counts agreed. That holds when its
   frame arrived (arrivedNs, CLOCK_MONOTONIC) at most SH_PRESENT_FRESH_NS ago and the map still holds an entry of that extent
   presented SH_PRESENT_LATENCY_NS or more before the arrival: Neural Forge's present-to-FRAME time is far below that (50-90 ms
   measured), so the game made that present inside what the map holds and within maxAgeNs (SH_PRESENT_FRESH_NS +
   SH_PRESENT_LATENCY_NS must stay below it). A frame that waited (a paused source), a map whose ring is shorter than that
   (a very high frame rate) or a lead of a few presents at a low frame rate says nothing. `newest` is filled when true */
#define SH_PRESENT_FRESH_NS 250000000ull
#define SH_PRESENT_LATENCY_NS 300000000ull
#define SH_PRESENT_AHEAD_MIN 8u
static inline bool shPresentAhead(const volatile ShPresentMapHead *h, uint64_t present, uint32_t w, uint32_t hgt, uint64_t arrivedNs,
                                  uint64_t nowNs, uint64_t maxAgeNs, ShPresentEntry *newest) {
  if (!h || !present || !arrivedNs || arrivedNs > nowNs || nowNs - arrivedNs > SH_PRESENT_FRESH_NS || arrivedNs < SH_PRESENT_LATENCY_NS ||
      __atomic_load_n(&h->magic, __ATOMIC_ACQUIRE) != SH_PRESENT_MAP_MAGIC)
    return false;
  const uint64_t before = arrivedNs - SH_PRESENT_LATENCY_NS;
  const uint32_t n = h->entries <= SH_PRESENT_MAP_ENTRIES ? h->entries : SH_PRESENT_MAP_ENTRIES;
  bool found = false, reaches = false;
  for (uint32_t i = 0; i < n; i++) {
    ShPresentEntry e;
    if (!shPresentRead(shPresentEntriesConst(h) + i, &e)) continue;
    if (e.width != w || e.height != hgt || !shPresentFresh(&e, nowNs, maxAgeNs)) continue;
    if (e.present == present) return false;
    if (e.presentNs <= before) reaches = true;
    if (!found || e.presentNs > newest->presentNs) *newest = e, found = true;
  }
  return found && reaches && newest->present > present && newest->present - present >= SH_PRESENT_AHEAD_MIN;
}

/* a swapchain's lineage: the old one's when the game passed a known oldSwapchain, else a new epoch counted from 0 */
typedef struct ShLineage {
  uint32_t epoch;
  uint64_t presents;
} ShLineage;
static inline ShLineage shLineageForNew(const ShLineage *oldOrNull, uint32_t *epochCounter) {
  if (oldOrNull) return *oldOrNull;
  ShLineage l;
  l.epoch = ++*epochCounter;
  l.presents = 0;
  return l;
}

/* the depth copy of present P: origin 0 (the depth the game gives DLSS) is recorded before P's present; origin 1 (the most
   used depth buffer) is copied one frame late, so it is the one recorded by P+1's present (0 while P+1 has not come) */
static inline uint64_t shDepthSeqFor(uint32_t origin, const ShPresentEntry *atP, const ShPresentEntry *atPplus1) {
  if (origin == 1) return atPplus1 ? atPplus1->depthSeq : 0;
  return atP ? atP->depthSeq : 0;
}

/* the depth ring still holds copy `seq` when the newest is `latest` */
static inline bool shSlotHolds(uint64_t seq, uint64_t latest, uint32_t slots) {
  return seq != 0 && latest >= seq && latest - seq < slots;
}
