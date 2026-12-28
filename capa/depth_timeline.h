// Optional CPU records in the unused part of the depth header page. One writer
// under the layer lock. An older layer leaves this area zeroed. No change to
// the depth slots, ABI or GPU commands, including the 32-bit DXVK path.
#pragma once

#include "protocolo.h"
#include <cstdint>

namespace depth_timeline {

struct Entry {
  uint64_t number, timeNs;
  uint64_t depthNumber, seq, origin;
};
constexpr unsigned kCount = 8, kOffset = 256;
static_assert(sizeof(OdvkProfCabecera) <= kOffset && kOffset + kCount * sizeof(Entry) <= ODVK_PROF_CABECERA);
static_assert(sizeof(Entry) == 40);
inline Entry *entries(uint8_t *base) { return reinterpret_cast<Entry *>(base + kOffset); }

inline void present(uint8_t *base, uint64_t number, uint64_t timeNs) {
  Entry &e = entries(base)[number % kCount];
  __atomic_store_n(&e.number, 0, __ATOMIC_SEQ_CST);
  __atomic_store_n(&e.timeNs, timeNs, __ATOMIC_RELAXED);
  __atomic_store_n(&e.number, number, __ATOMIC_RELEASE);
}

// Native depth is copied before the following clear. DLSS depth is copied
// inside the current frame, before its present. A skipped copy leaves a gap.
inline void recorded(uint8_t *base, uint64_t presented, uint64_t seq, uint32_t origin) {
  const uint64_t number = presented + (origin == 0);
  if (!number || !seq) return;
  Entry &e = entries(base)[number % kCount];
  __atomic_store_n(&e.depthNumber, 0, __ATOMIC_SEQ_CST);
  __atomic_store_n(&e.seq, seq, __ATOMIC_RELAXED);
  __atomic_store_n(&e.origin, origin, __ATOMIC_RELAXED);
  __atomic_store_n(&e.depthNumber, number, __ATOMIC_RELEASE);
}

// Use the last presentation no later than capture. Never substitute a different
// frame when its depth has not been written. A compositor can add delay, so this
// is a time match, not a substitute for the game's explicit vector association.
inline uint64_t find(uint8_t *base, uint64_t captureNs, uint32_t origin, uint64_t maxAgeNs) {
  if (!captureNs || origin > 1) return 0;
  uint64_t best = 0, time = 0;
  for (unsigned i = 0; i < kCount; ++i) {
    const Entry &e = entries(base)[i];
    const uint64_t n = __atomic_load_n(&e.number, __ATOMIC_ACQUIRE);
    const uint64_t t = __atomic_load_n(&e.timeNs, __ATOMIC_RELAXED);
    if (!n || t > captureNs || t <= time) continue;
    if (__atomic_load_n(&e.number, __ATOMIC_ACQUIRE) != n) return 0;
    best = n;
    time = t;
  }
  if (!best || captureNs - time > maxAgeNs) return 0;
  const Entry &e = entries(base)[best % kCount];
  if (__atomic_load_n(&e.depthNumber, __ATOMIC_ACQUIRE) != best) return 0;
  const uint64_t seq = __atomic_load_n(&e.seq, __ATOMIC_RELAXED);
  if (__atomic_load_n(&e.origin, __ATOMIC_RELAXED) != origin ||
      __atomic_load_n(&e.depthNumber, __ATOMIC_ACQUIRE) != best ||
      __atomic_load_n(&e.number, __ATOMIC_ACQUIRE) != best) return 0;
  return seq;
}
}  // namespace depth_timeline
