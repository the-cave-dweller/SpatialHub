// Correct the height prior only where the image supports a long upright edge.
// A horizontal occluder may break the edge. It must keep its own depth.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace rendimiento {

inline void alignUprights(std::vector<uint8_t> &depth, const std::vector<float> &guide, int side) {
  if (side < 64 || depth.size() != size_t(side) * side || guide.size() != depth.size()) return;
  const int gap = side / 12, minimum = side / 9, radius = std::max(3, side / 34);
  const int minSpan = std::max(4, side / 50), step = minSpan / 2;
  std::vector<uint8_t> weight, corrected;
  std::vector<int> rows;
  int supported = 0;
  // Compute the feather once per map, not for every edge pixel.
  std::vector<float> feather(radius + 2);
  for (int j = 0; j <= radius + 1; ++j) {
    const float t = std::max(0.0f, float(j - 1) / radius);
    feather[j] = 1.0f - t * t * (3.0f - 2.0f * t);
  }
  rows.reserve(side);
  for (int x = 1; x + 2 < side; ++x) {
    // A qualifying span has at least two successive samples on this grid.
    // Skip flat and unstructured columns before walking all their rows.
    float prior = 0;
    int hits = 0;
    for (int y = 0; y < side; y += step) {
      const int i = y * side + x;
      const float edge = guide[i + 1] - guide[i];
      if (std::abs(edge) > 0.075f && prior * edge > 0 && std::abs(prior) > 0.075f) ++hits;
      prior = edge;
    }
    if (hits < std::max(1, minimum / (step * 4))) continue;
    float contrast = 0;
    int sum = 0;
    const auto finish = [&] {
      const int count = int(rows.size());
      if (count >= minimum && count * 3 >= (rows.back() - rows.front() + 1) * 2) {
        // Ease in with edge length and contrast. The strongest support wins,
        // so the two sides of a narrow post never accumulate corrections.
        const float confidence = std::clamp(float(count - minimum) / minimum, 0.0f, 1.0f) *
                                 std::clamp((contrast / count - 0.075f) * 8.0f, 0.0f, 1.0f);
        const float anchor = float(sum) / (2 * count);
        if (confidence > 0.0f) {
          supported += count;
          if (supported >= side * 36) return;
          if (weight.empty()) {
            weight.resize(depth.size());
            corrected = depth;
          }
          for (int y : rows) {
            const int i = y * side + x;
            for (int j = std::max(-x, -radius); j <= std::min(side - 1 - x, radius + 1); ++j) {
              const float w = confidence * feather[j < 0 ? -j : std::max(0, j - 1)];
              const auto strength = uint8_t(255.0f * w);
              if (strength <= weight[i + j]) continue;
              weight[i + j] = strength;
              const float original = depth[i + j];
              corrected[i + j] = uint8_t(original + (anchor - original) * (0.90f * w) + 0.5f);
            }
          }
        }
      }
      rows.clear();
      contrast = 0;
      sum = 0;
    };
    // First collect uninterrupted spans. Compare inside the spans, since an
    // antialiased rail can tint the last row on either side of a gap.
    const auto edgeAt = [&](int y) {
      const int i = y * side + x;
      const float edge = guide[i + 1] - guide[i], strength = std::abs(edge);
      if (strength <= 0.075f || strength < std::abs(guide[i] - guide[i - 1]) ||
          strength <= std::abs(guide[i + 2] - guide[i + 1])) return 0.0f;
      return edge;
    };
    for (int y = 0; y < side;) {
      const int begin = y;
      const float edge = edgeAt(y++);
      if (!edge) continue;
      while (y < side && edgeAt(y) * edge > 0) ++y;
      if (y - begin < minSpan) continue;
      if (!rows.empty()) {
        const int a = (rows.back() - 2) * side + x, b = (begin + 2) * side + x;
        if (begin - rows.back() > gap + 1 || (guide[a + 1] - guide[a]) * edge <= 0 ||
            std::abs(guide[a] - guide[b]) > 0.18f || std::abs(guide[a + 1] - guide[b + 1]) > 0.18f) finish();
      }
      for (int row = begin; row < y; ++row) {
        const int i = row * side + x;
        rows.push_back(row);
        contrast += std::abs(guide[i + 1] - guide[i]);
        sum += depth[i] + depth[i + 1];
      }
    }
    finish();
    // A dense striped texture does not describe separate posts. Bound the
    // work and gradually release the correction before reaching this limit.
    if (supported >= side * 36) return;
  }
  if (supported > side * 20) {
    const float keep = (side * 36 - supported) / (side * 16.0f);
    for (size_t i = 0; i < depth.size(); ++i)
      corrected[i] = uint8_t(depth[i] + keep * (corrected[i] - depth[i]) + 0.5f);
  }
  if (!corrected.empty()) depth.swap(corrected);
}
}  // namespace rendimiento
