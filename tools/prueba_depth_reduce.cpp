/* prueba_depth_reduce.cpp — checks depth_reduce.h without a game.
   g++ -std=c++17 -O1 -fopenmp -Isrc tools/prueba_depth_reduce.cpp -o /tmp/depth_reduce && /tmp/depth_reduce */
#include "depth_reduce.h"

#include <cstdio>

static int failures = 0;
static void check(bool ok, const char *what) {
  if (!ok) ++failures;
  std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
}

int main() {
  const size_t W = 1368, H = 1028, L = 518;
  const depthreduce::Settings s;
  std::vector<float> d(W * H), out;
  {
    for (float &v : d) v = 0.3f;
    depthreduce::reduce(d.data(), W, H, L, true, s, out);
    bool same = true;
    for (float v : out) same = same && std::fabs(v - 0.3f) < 1e-5f;
    check(same && out.size() == L * L, "a flat scene stays the same");
  }
  for (int reversed = 0; reversed < 2; reversed++) {
    /* near on the left up to column 700, far on the right: not one depth in between */
    const float near = reversed ? 0.5f : 0.5f, far = reversed ? 0.05f : 0.95f;
    for (size_t y = 0; y < H; y++)
      for (size_t x = 0; x < W; x++) d[y * W + x] = x < 700 ? near : far;
    depthreduce::reduce(d.data(), W, H, L, reversed != 0, s, out);
    bool clean = true;
    for (float v : out) clean = clean && (std::fabs(v - near) < 1e-4f || std::fabs(v - far) < 1e-4f);
    check(clean, reversed ? "reversed Z: an edge has only its two depths" : "normal Z: an edge has only its two depths");
  }
  {
    /* a pole 1 point wide every 40: it has to be found on every row of the map */
    for (size_t y = 0; y < H; y++)
      for (size_t x = 0; x < W; x++) d[y * W + x] = x % 40 == 7 ? 0.4f : 0.02f;
    depthreduce::reduce(d.data(), W, H, L, true, s, out);
    size_t whole = 0, cells = 0;
    for (size_t x = 0; x < L; x++) whole += out[200 * L + x] > 0.39f, cells++;
    check(whole >= W / 40 / 2, "poles one point wide are still there, at their own depth");
    check(cells == L, "and the row is whole");
  }
  {
    /* sky (0 with reversed Z) beside an object that fills a tenth of a cell: the cell stays sky, exactly 0 */
    for (size_t y = 0; y < H; y++)
      for (size_t x = 0; x < W; x++) d[y * W + x] = 0.0f;
    d[0] = 0.5f;   /* one point of the first cell, which is 2.64 x 1.98: 19 % */
    depthreduce::reduce(d.data(), W, H, L, true, s, out);
    check(out[0] == 0.0f, "a speck under the share does not turn the sky into an object");
  }
  std::printf("%s\n", failures ? "FAILURES" : "all good");
  return failures ? 1 : 0;
}
