/* depth_reduce.h — the game's depth to the map's grid without inventing depths at the edges.
   By areas (as until now), a cell that falls across an edge gets the average of the near object and of what is behind it: a
   depth that belongs to nothing in the scene, and in the weave a strip that moves with neither of the two.
   Here a cell without an edge is still the average by areas, the same numbers as before. A cell WITH an edge (its nearest
   and farthest points differ by more than `jump` of the nearest) takes one of the two sides: the near one if it fills at
   least `nearShare` of the cell, otherwise the far one. A share under a half keeps thin things, which the average was
   chosen for, at the cost of widening near objects by part of a cell.
   It touches nothing of the system. Test: tools/prueba_depth_reduce.cpp */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace depthreduce {

struct Settings {
  float jump = 0.06f;        /* of the nearest point's nearness: from here on there are two surfaces in the cell */
  float nearShare = 0.25f;   /* part of the cell the near side has to fill to take it */
};

/* `depth`: w x h device depths, 0..1. `reversedZ`: near is 1. `out`: side x side device depths, with the same convention */
inline void reduce(const float *depth, size_t w, size_t h, size_t side, bool reversedZ, const Settings &s,
                   std::vector<float> &out) {
  out.assign(side * side, 0.0f);
#ifdef _OPENMP
#pragma omp parallel for schedule(static)
#endif
  for (long yy = 0; yy < (long)side; yy++) {
    const size_t y = (size_t)yy;
    const double ya = (double)y * h / side, yb = (double)(y + 1) * h / side;
    const size_t j0 = (size_t)ya, j1 = std::min((size_t)std::ceil(yb), h);
    for (size_t x = 0; x < side; x++) {
      const double xa = (double)x * w / side, xb = (double)(x + 1) * w / side;
      const size_t i0 = (size_t)xa, i1 = std::min((size_t)std::ceil(xb), w);
      float lo = 2.0f, hi = -1.0f;
      double sum = 0.0, weight = 0.0;
      for (size_t j = j0; j < j1; j++) {
        const double wy = std::min(yb, (double)j + 1) - std::max(ya, (double)j);
        const float *row = depth + j * w;
        for (size_t i = i0; i < i1; i++) {
          const double p = wy * (std::min(xb, (double)i + 1) - std::max(xa, (double)i));
          const float near = reversedZ ? row[i] : 1.0f - row[i];
          lo = std::min(lo, near), hi = std::max(hi, near);
          sum += near * p, weight += p;
        }
      }
      if (weight <= 0.0) continue;
      double value = sum / weight;
      if (hi > 0.0f && hi - lo > s.jump * hi) {
        const float middle = 0.5f * (lo + hi);
        double nearSum = 0.0, nearWeight = 0.0;
        for (size_t j = j0; j < j1; j++) {
          const double wy = std::min(yb, (double)j + 1) - std::max(ya, (double)j);
          const float *row = depth + j * w;
          for (size_t i = i0; i < i1; i++) {
            const float near = reversedZ ? row[i] : 1.0f - row[i];
            if (near < middle) continue;
            const double p = wy * (std::min(xb, (double)i + 1) - std::max(xa, (double)i));
            nearSum += near * p, nearWeight += p;
          }
        }
        const double farWeight = weight - nearWeight;
        if (nearWeight >= s.nearShare * weight || farWeight <= 0.0) value = nearSum / std::max(nearWeight, 1e-12);
        else value = (sum - nearSum) / farWeight;
      }
      out[y * side + x] = (float)(reversedZ ? value : 1.0 - value);
    }
  }
}

}  // namespace depthreduce
