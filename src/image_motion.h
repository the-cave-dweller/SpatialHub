/* image_motion.h — (v1.47) how far the whole image has moved between two small copies (n x n luminance, 0..1). It is for
   knowing whether the camera is panning fast, not for following objects: the gradients are added by columns and by rows, and
   the two profiles are compared with those of the copy before, shifted. A fraction of a millisecond, no network */
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

class ImageMotion {
public:
  /* `dx`, `dy` in cells of the copy; `trust` 0..1 (how alike the profiles are when shifted that much, the lower of the two).
     False the first time and when there is nothing to compare */
  bool step(const std::vector<float> &guide, int n, float &dx, float &dy, float &trust) {
    if (n < 32 || (int)guide.size() != n * n) return false;
    std::vector<float> cols((size_t)n, 0.0f), rows((size_t)n, 0.0f);
    for (int y = 1; y < n - 1; y++)
      for (int x = 1; x < n - 1; x++) {
        const size_t i = (size_t)y * n + x;
        cols[(size_t)x] += std::min(0.25f, std::fabs(guide[i + 1] - guide[i - 1]));
        rows[(size_t)y] += std::min(0.25f, std::fabs(guide[i + (size_t)n] - guide[i - (size_t)n]));
      }
    bool ok = n_ == n;
    if (ok) {
      float tx = 0.0f, ty = 0.0f;
      dx = shiftOf(colsBefore_, cols, n, tx);
      dy = shiftOf(rowsBefore_, rows, n, ty);
      trust = std::min(tx, ty);
    }
    colsBefore_ = std::move(cols), rowsBefore_ = std::move(rows), n_ = n;
    return ok;
  }
  void reset() { n_ = 0; }

private:
  static constexpr int kMax = 32;   /* cells each way */
  /* the shift of `b` that looks most like `a` (positive: `b` has moved to higher coordinates) */
  static float shiftOf(const std::vector<float> &a, const std::vector<float> &b, int n, float &trust) {
    float best = -2.0f, score[2 * kMax + 1];
    int at = 0;
    for (int s = -kMax; s <= kMax; s++) {
      const int from = std::max(0, s), to = std::min(n, n + s);   /* b[x] against a[x - s] */
      double sa = 0, sb = 0, saa = 0, sbb = 0, sab = 0;
      const int m = to - from;
      for (int x = from; x < to; x++) {
        const double p = a[(size_t)(x - s)], q = b[(size_t)x];
        sa += p, sb += q, saa += p * p, sbb += q * q, sab += p * q;
      }
      const double va = saa - sa * sa / m, vb = sbb - sb * sb / m, cov = sab - sa * sb / m;
      const float r = va > 1e-9 && vb > 1e-9 ? (float)(cov / std::sqrt(va * vb)) : -1.0f;
      score[s + kMax] = r;
      if (r > best) best = r, at = s;
    }
    trust = std::max(0.0f, best);
    float sub = 0.0f;
    if (at > -kMax && at < kMax) {
      const float l = score[at - 1 + kMax], c = score[at + kMax], r = score[at + 1 + kMax], d = l - 2.0f * c + r;
      if (d < -1e-6f) sub = 0.5f * (l - r) / d;
      sub = std::max(-0.5f, std::min(0.5f, sub));
    }
    return (float)at + sub;
  }
  std::vector<float> colsBefore_, rowsBefore_;
  int n_ = 0;
};
