#pragma once

#include <cstdint>

namespace reflexstate {
// A single atomic word binds a mode accepted on the presented swapchain to its physical device.
// Older layers leave the unused part of the 4 KiB frame-counter page zero (unknown).
enum Mode : uint64_t { Unknown, Off, On, Boost };
inline uint64_t signal(Mode mode, uint64_t pci) { return mode == Unknown ? 0 : (uint64_t(mode) << 40) | pci; }
inline Mode mode(uint64_t signal) { return static_cast<Mode>(signal >> 40); }
inline bool split(uint64_t signal, uint64_t viewer) {
  const uint64_t game = signal & ((uint64_t{1} << 40) - 1);
  return game && viewer && game != viewer;
}
inline const char *name(uint64_t signal) {
  switch (mode(signal)) {
    case Off: return "off";
    case On: return "on";
    case Boost: return "boost";
    default: return "unknown";
  }
}
}  // namespace reflexstate
