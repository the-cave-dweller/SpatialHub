// Separable area average from a game's device depth to the viewer's square grid.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace game_depth {

// A cell touches at most two partial pixels. All interior pixels have unit weight.
// Accumulate the denominator in the same order as the per-pixel calculation.
struct AreaSpan {
  size_t first, last;
  double left = 0.0, right = 0.0, weight = 0.0;

  AreaSpan(size_t i, size_t extent, size_t side) {
    const double a = double(i) * extent / side, b = double(i + 1) * extent / side;
    first = size_t(a);
    last = std::min(size_t(std::ceil(b)), extent) - 1;
    for (size_t k = first; k <= last; ++k) {
      const double p = std::min(b, double(k) + 1) - std::max(a, double(k));
      if (k == first) left = p;
      if (k == last) right = p;
      weight += p;
    }
  }

  float average(const float *src, size_t stride) const {
    double sum = 0.0;
    sum += src[first * stride] * left;
    for (size_t k = first + 1; k < last; ++k) sum += src[k * stride];
    if (last != first) sum += src[last * stride] * right;
    return float(sum / weight);
  }
};

// Source width, height and output side are checked by the game reader.
inline void averageAreas(const float *depth, size_t width, size_t height, size_t side, std::vector<float> &rows,
                         std::vector<float> &out) {
  std::vector<AreaSpan> columns;
  columns.reserve(side);
  for (size_t x = 0; x < side; ++x) columns.emplace_back(x, width, side);

  rows.resize(height * side);
#ifdef _OPENMP
#pragma omp parallel for schedule(static)
#endif
  for (long y = 0; y < long(height); ++y) {
    const float *src = depth + size_t(y) * width;
    for (size_t x = 0; x < side; ++x) rows[size_t(y) * side + x] = columns[x].average(src, 1);
  }

  out.resize(side * side);
#ifdef _OPENMP
#pragma omp parallel for schedule(static)
#endif
  for (long y = 0; y < long(side); ++y) {
    const AreaSpan row(size_t(y), height, side);
    for (size_t x = 0; x < side; ++x) out[size_t(y) * side + x] = row.average(rows.data() + x, side);
  }
}

}  // namespace game_depth
