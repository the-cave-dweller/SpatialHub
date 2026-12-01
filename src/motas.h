/* motas.h — (v1.32) removes the specks from the game's depth. Rodolfo, with Stray: «pero salen estos cuadros», «igual».
   MEASURED with the map saved from that session (Ctrl+Shift+9): the depth the layer delivers carries isolated points, 1 to
   8 map points in size and up to 12 times nearer than their surroundings (507 single-point ones in one frame). The edge
   refinement takes them for objects and each one shows up as a displaced block. Where they come from is not known.
   This is an area opening: every nearness peak covering fewer than `area` points is lowered to the level at which it joins
   its surroundings. A post one point wide covers dozens and is left alone; a speck touching a post ends up at the level of
   the post. Level-ordered union-find (nearest first), 8-connected */
#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

namespace motas {

/* one zone of the map, in place */
inline void clean(float *v, int width, int height, int area) {
  const int n = width * height;
  constexpr int kNiv = 1024;
  std::vector<uint16_t> q((size_t)n);
  std::vector<int> cuenta((size_t)kNiv + 1, 0), orden((size_t)n), padre((size_t)n, -1), tam((size_t)n, 0);
  for (int i = 0; i < n; i++) {
    const float x = v[(size_t)i];
    q[(size_t)i] = (uint16_t)(!(x > 0.0f) ? 0 : x >= 1.0f ? kNiv - 1 : (int)(x * (float)(kNiv - 1)));
    cuenta[(size_t)(kNiv - 1 - q[(size_t)i]) + 1]++;
  }
  for (int k = 1; k <= kNiv; k++) cuenta[(size_t)k] += cuenta[(size_t)k - 1];
  for (int i = 0; i < n; i++) orden[(size_t)cuenta[(size_t)(kNiv - 1 - q[(size_t)i])]++] = i;   /* nearest first */
  auto raiz = [&](int x) {
    int r = x;
    while (padre[(size_t)r] != r) r = padre[(size_t)r];
    while (padre[(size_t)x] != r) {
      const int s = padre[(size_t)x];
      padre[(size_t)x] = r, x = s;
    }
    return r;
  };
  /* (Meijster and Wilkinson) the root of a set is always its last point: the farthest one. A set that has already reached
     `area` stops growing downwards: its level stays */
  for (int k = 0; k < n; k++) {
    const int p = orden[(size_t)k];
    padre[(size_t)p] = p, tam[(size_t)p] = 1;
    const int x = p % width, y = p / width;
    for (int dy = -1; dy <= 1; dy++)
      for (int dx = -1; dx <= 1; dx++) {
        const int a = x + dx, b = y + dy;
        if ((!dx && !dy) || a < 0 || b < 0 || a >= width || b >= height) continue;
        const int w = b * width + a;
        if (padre[(size_t)w] < 0) continue;   /* farther away: not yet */
        const int r = raiz(w);
        if (r == p) continue;
        if (tam[(size_t)r] < area || q[(size_t)r] == q[(size_t)p]) {
          padre[(size_t)r] = p;
          tam[(size_t)p] = std::min(area, tam[(size_t)p] + tam[(size_t)r]);
        } else {
          tam[(size_t)p] = area;
        }
      }
  }
  /* farthest first, every point takes the level of its root; those that do not drop keep their exact value */
  for (int k = n - 1; k >= 0; k--) {
    const int p = orden[(size_t)k], s = padre[(size_t)p];
    if (s == p) continue;
    q[(size_t)p] = std::min(q[(size_t)p], q[(size_t)s]);
    v[(size_t)p] = std::min(v[(size_t)p], (float)(q[(size_t)p] + 1) / (float)(kNiv - 1));
  }
}


inline void quitar(std::vector<float> &v, int lado, int area) {
  const int n = lado * lado;
  if (area < 2 || lado < 3 || (int)v.size() != n) return;
  /* (v1.47) in four horizontal bands at once, with a margin of `area` rows: a peak of fewer than `area` points cannot look
     farther than that, so the result is the same as on the whole map. MEASURED: 6 ms of the 9 that reading a game's depth took */
  constexpr int kBands = 4;
  const int margin = area + 1;
  if (lado < kBands * margin) {
    clean(v.data(), lado, lado, area);
    return;
  }
  std::vector<std::vector<float>> zones((size_t)kBands);
  int from[kBands], first[kBands], last[kBands];
  for (int b = 0; b < kBands; b++) {
    first[b] = lado * b / kBands, last[b] = lado * (b + 1) / kBands;
    from[b] = std::max(0, first[b] - margin);
    const int to = std::min(lado, last[b] + margin);
    zones[(size_t)b].assign(v.begin() + (long)from[b] * lado, v.begin() + (long)to * lado);
  }
#pragma omp parallel for schedule(static)
  for (int b = 0; b < kBands; b++) {
    std::vector<float> &z = zones[(size_t)b];
    clean(z.data(), lado, (int)(z.size() / (size_t)lado), area);
  }
  for (int b = 0; b < kBands; b++)
    std::copy(zones[(size_t)b].begin() + (long)(first[b] - from[b]) * lado, zones[(size_t)b].begin() + (long)(last[b] - from[b]) * lado,
              v.begin() + (long)first[b] * lado);
}

}  // namespace motas
