// CPU regression for estimated game depth. No camera, model or GPU needed.
#include "upright.h"

#include <cstdio>

int main() {
  int bad = 0;
  for (int n : {256, 392, 518, 770}) {
    const int x = n / 2, y = n / 3, bar = n / 16;
    std::vector<uint8_t> base(size_t(n) * n);
    std::vector<float> guide(base.size());
    for (int row = 0; row < n; ++row) {
      for (int col = 0; col < n; ++col) {
        const int i = row * n + col;
        const bool rail = row >= y && row < y + bar;
        base[i] = rail ? 242 : uint8_t(25 + 200 * row / n);
        guide[i] = rail ? 0.45f : col >= x && col < x + 4 ? (row == y + bar ? 0.64f : 0.96f) : 0.2f;
      }
    }
    auto corrected = base;
    rendimiento::alignUprights(corrected, guide, n);
    const int above = (y - 1) * n + x, below = (y + bar) * n + x;
    if (std::abs(int(corrected[above]) - corrected[below]) > 3 || corrected[(n - 1) * n + x] - corrected[x] > 25) ++bad;
    for (int row = 0; row < n; ++row) {
      if (corrected[row * n + 2] != base[row * n + 2]) ++bad;
      if (row >= y && row < y + bar && corrected[row * n + x] != 242) ++bad;
    }
    for (int pattern = 0; pattern < 5; ++pattern) {
      for (int row = 0; row < n; ++row)
        for (int col = 0; col < n; ++col) {
          const bool value = pattern == 0 ? false : pattern == 1 ? row > y :
                             pattern == 2 ? (row + col) / 13 % 2 : pattern == 3 ? col / 2 % 2 :
                             row > y && row < y + bar && col > x;
          guide[row * n + col] = value ? 0.9f : 0.1f;
        }
      corrected = base;
      rendimiento::alignUprights(corrected, guide, n);
      if (corrected != base) ++bad;
    }
    std::printf("%d: rail, occluded post, flat, horizontal, diagonal, stripes, short mark. Cumulative failures %d\n", n, bad);
  }
  return bad ? 1 : 0;
}
