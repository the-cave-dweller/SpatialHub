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

// Pack one swapchain epoch and two 24-bit counters in a single shared atomic word.
// A fresh epoch also invalidates a reader's baseline when an application restarts its IDs.
constexpr uint32_t kFrameMask = (1u << 24) - 1;
struct Frames {
  uint16_t generation = 0;
  uint32_t simulations = 0, presents = 0, extraRenders = 0;
  uint64_t lastId = 0;

  void simulation(uint64_t id, uint16_t freshGeneration) {
    if (generation && id == lastId) return;
    if (!generation || id < lastId) {
      generation = freshGeneration;
      simulations = presents = extraRenders = 0;
    }
    lastId = id;
    ++simulations;
  }
  uint64_t renderWork() const {
    return generation ? (uint64_t(generation) << 48) | (uint64_t(presents & 0xffff) << 32) | extraRenders : 0;
  }
  uint64_t present() {
    if (!generation) return 0;
    ++presents;
    return (uint64_t(generation) << 48) | (uint64_t(simulations & kFrameMask) << 24) | (presents & kFrameMask);
  }
};
inline bool rates(uint64_t before, uint64_t after, double seconds, float &simulations, float &output) {
  if (!before || before >> 48 != after >> 48 || !(seconds > 0.0)) return false;
  const uint32_t rendered = (uint32_t(after >> 24) - uint32_t(before >> 24)) & kFrameMask;
  const uint32_t presented = (uint32_t(after) - uint32_t(before)) & kFrameMask;
  if (!rendered || !presented) return false;
  simulations = float(rendered / seconds);
  output = float(presented / seconds);
  return true;
}
// The paired word carries the epoch and the low 16 bits of the exact same present count.
// A reader racing a publication can discard that inference while keeping its atomic simulation/output rate.
inline bool matchingWork(uint64_t frames, uint64_t work) {
  return frames && (frames >> 48) == (work >> 48) && uint16_t(frames) == uint16_t(work >> 32);
}
inline float generatedRate(uint64_t before, uint64_t after, uint64_t workBefore, uint64_t workAfter, double seconds) {
  if (!(seconds > 0.0) || (before >> 48) != (after >> 48) || !matchingWork(before, workBefore) || !matchingWork(after, workAfter)) return -1.0f;
  const int originals = int((uint32_t(after >> 24) - uint32_t(before >> 24)) & kFrameMask);
  const int presents = int((uint32_t(after) - uint32_t(before)) & kFrameMask);
  if (!originals || !presents) return -1.0f;
  const int extra = presents - originals;
  const uint32_t renders = uint32_t(workAfter) - uint32_t(workBefore);
  // The endpoints can land on opposite sides of a render/marker/present. One extra present alone proves nothing.
  if (!renders && extra >= -1 && extra <= 1) return 0.0f;
  if (extra < 3 || renders < 3 || int64_t(renders) < extra - 2 || int64_t(renders) > extra + 2) return -1.0f;
  return float(extra / seconds);
}
struct GameRates {
  float simulations = -1.0f, output = -1.0f, generated = -1.0f;
};
}  // namespace reflexstate
