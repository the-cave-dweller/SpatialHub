// Keep input, submitted pictures and compositor confirmations in separate domains.
#pragma once
#include <algorithm>
#include <cmath>

namespace videofps {
struct Pictures {
  float original = 0, generated = 0;
  bool confirmed = false;
  float total() const { return original + generated; }
};

inline Pictures count(bool generating, float incoming, float submitted, float interpolated,
                      float visibleOriginal = -1, float visibleGenerated = -1) {
  if (visibleOriginal >= 0 && visibleGenerated >= 0)
    return {visibleOriginal, visibleGenerated, true};
  if (!generating) return {std::max(0.f, incoming), 0, false};
  const float shown = std::max(0.f, submitted);
  const float made = std::clamp(interpolated, 0.f, shown);
  return {shown - made, made, false};
}

// Round the total once. Rounding both parts independently can add or lose one FPS.
inline long roundedGenerated(float total, float original) {
  return std::max(0L, std::lround(total) - std::lround(original));
}
} // namespace videofps
