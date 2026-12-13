#pragma once

#include "protocolo.h"

#include <atomic>
#include <cstdio>
#include <cstddef>

namespace depthdevice {

static_assert(offsetof(OdvkProfCabecera, readerPci) == 136);

// Both ends use the PCI address of the Vulkan device they actually opened.
inline uint64_t pciId(const char *address) {
  unsigned domain, bus, slot, function;
  char tail;
  if (!address || std::sscanf(address, "%4x:%2x:%2x.%1x%c", &domain, &bus, &slot, &function, &tail) != 4 ||
      domain > 0xffff || bus > 0xff || slot > 31 || function > 7) return 0;
  return (uint64_t{1} << 32) | (uint64_t{domain} << 16) | (bus << 8) | (slot << 3) | function;
}

inline std::atomic<uint64_t> viewer{0};

inline bool fresh(uint64_t stamp, uint64_t now) {
  return stamp && now >= stamp && now - stamp < 2000000000ull;
}

inline void publish(volatile OdvkProfCabecera *header, uint64_t now) {
  __atomic_store_n(&header->readerPci, viewer.load(std::memory_order_relaxed), __ATOMIC_RELAXED);
  __atomic_store_n(&header->readerPciAt, now, __ATOMIC_RELEASE);
}

inline bool separate(uint64_t game, const volatile OdvkProfCabecera *header, uint64_t now) {
  if (!game || !header || !fresh(__atomic_load_n(&header->readerPciAt, __ATOMIC_ACQUIRE), now)) return false;
  const uint64_t reader = __atomic_load_n(&header->readerPci, __ATOMIC_RELAXED);
  return reader && game != reader;
}
}  // namespace depthdevice
