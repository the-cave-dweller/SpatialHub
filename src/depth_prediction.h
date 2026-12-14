#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace depth_prediction {

// Set bits: the compiler builtin with GCC and Clang, a loop with MSVC.
inline int setBits(unsigned v) {
#if defined(__GNUC__) || defined(__clang__)
  return __builtin_popcount(v);
#else
  int n = 0;
  for (; v; v &= v - 1) ++n;
  return n;
#endif
}
// Identity of the native map actually selected from the game's ring buffer.
struct Source {
  uint64_t newest = 0, chosen = 0, readNs = 0, profile = 0;
  int pid = 0, width = 0, height = 0, format = 0, origin = 0;
};

class Predictor {
  enum Reason { Uncertain, Still, Moving };
  struct Motion {
    float dx = 0, confidence = 0;
    int good = 0, agree = 0;
    Reason reason = Uncertain;
  };
  static constexpr int W = 256, H = 40, R = 12;
  using Grid = std::array<float, W * H>;
  struct Vote {
    float dx, score;
    int band, col;
  };
  Grid previous{}, next{}, work{};
  Source prior{};
  int lastShift = 0;
  float period = 0, lastMotion = 0;
  bool have = false;
  void sample(const float *map, int n) {
    for (int y = 0; y < H; ++y) {
      const int cy = std::min(n - 2, (2 * y + 1) * n / (2 * H));
      for (int x = 0; x < W; ++x) {
        const int cx = std::min(n - 2, (2 * x + 1) * n / (2 * W));
        const float *p = map + cy * n + cx;
        work[y * W + x] = .25f * (p[0] + p[1] + p[n] + p[n + 1]);
      }
      for (int x = 1; x < W - 1; ++x)
        next[y * W + x] =
            std::clamp(work[y * W + x + 1] - work[y * W + x - 1], -.18f, .18f);
    }
  }
  Motion match() const {
    Motion m;
    std::array<Vote, 32> votes{};
    for (int band = 0; band < 8; ++band)
      for (int col = 0; col < 4; ++col) {
        const int x0 = R + 2 + col * (W - 2 * R - 4) / 4,
                  x1 = R + 2 + (col + 1) * (W - 2 * R - 4) / 4;
        std::array<float, 2 * R + 1> scores{};
        int support = 0;
        float e = 0;
        for (int y = 5 * band; y < 5 * band + 5; ++y)
          for (int x = x0; x < x1; ++x) {
            float g = previous[y * W + x];
            e += g * g;
            support += std::fabs(g) > .012f;
          }
        if (support < 7 || e < .006f)
          continue;
        for (int d = -R; d <= R; ++d) {
          float sum = 0, en = 0;
          for (int y = 5 * band; y < 5 * band + 5; ++y)
            for (int x = x0; x < x1; ++x) {
              float g = next[y * W + x + d];
              sum += previous[y * W + x] * g;
              en += g * g;
            }
          scores[d + R] = en > .001f ? sum / std::sqrt(e * en) : 0;
        }
        int i = int(std::max_element(scores.begin(), scores.end()) -
                    scores.begin());
        float best = scores[i], runner = -1;
        for (int j = 0; j < 2 * R + 1; ++j)
          if (std::abs(i - j) > 2)
            runner = std::max(runner, scores[j]);
        if (i == 0 || i == 2 * R || best < .62f || best - runner < .075f)
          continue;
        float curve = 2 * best - scores[i - 1] - scores[i + 1];
        float sub =
            curve > .001f
                ? std::clamp(.5f * (scores[i + 1] - scores[i - 1]) / curve,
                             -.5f, .5f)
                : 0.f;
        votes[m.good++] = {i - R + sub, best, band, col};
      }
    if (m.good < 4)
      return m;
    std::sort(votes.begin(), votes.begin() + m.good,
              [](const auto &a, const auto &b) { return a.dx < b.dx; });
    float median = .5f * (votes[(m.good - 1) / 2].dx + votes[m.good / 2].dx);
    unsigned bands = 0, cols = 0;
    float total = 0;
    for (int k = 0; k < m.good; ++k) {
      const auto v = votes[k];
      if (std::fabs(v.dx - median) > 1.15f)
        continue;
      ++m.agree;
      bands |= 1u << v.band;
      cols |= 1u << v.col;
      m.dx += v.score * v.dx;
      total += v.score;
    }
    if (m.agree < 4 || 5 * m.agree < 3 * m.good ||
        setBits(bands) < 3 || setBits(cols) < 2) {
      m.dx = 0;
      return m;
    }
    m.dx /= total;
    m.confidence = (total / m.agree) * (float(m.agree) / m.good);
    if (m.confidence < .49f) {
      m.dx = 0;
      return m;
    }
    m.reason = std::fabs(m.dx) < .26f ? Still : Moving;
    return m;
  }

public:
  void reset() {
    have = false;
    period = 0;
    lastShift = 0;
    lastMotion = 0;
  }

  int estimate(const std::vector<float> &map, int n, const Source &id,
               bool cut) {
    if (n < 64 || map.size() != size_t(n) * n || id.chosen == 0) {
      reset();
      return 0;
    }
    const bool same = have && id.pid == prior.pid && id.width == prior.width &&
                      id.height == prior.height && id.format == prior.format &&
                      id.origin == prior.origin &&
                      id.profile == prior.profile &&
                      id.readNs >= prior.readNs && id.chosen >= prior.chosen &&
                      id.newest >= prior.newest;
    if (cut || !same)
      reset();
    if (have && id.chosen == prior.chosen) {
      if (id.readNs - prior.readNs < 45000000)
        return lastShift;
      reset();
      return 0;
    }
    sample(map.data(), n);
    int shift = 0;
    if (have) {
      const float elapsed = float(double(id.readNs - prior.readNs) * 1e-6);
      const auto delta = id.chosen - prior.chosen,
                 available = id.newest - prior.newest;
      if (available && elapsed / available >= 2 && elapsed / available <= 100) {
        const float observed = elapsed / available;
        period = period > 0 ? .65f * period + .35f * observed : observed;
      }
      const float dt = period > 0 ? period * delta : elapsed;
      if (elapsed >= 2 && elapsed <= 110 && dt >= 2 && dt <= 110 &&
          delta <= 10) {
        const Motion motion = match();
        if (motion.reason == Moving) {
          if (lastMotion * motion.dx >= -.20f) {
            const int limit = std::max(1, int(n * .016f));
            shift = std::clamp(int(std::lround(motion.dx * n / W *
                                               std::min(15.f / dt, 1.75f))),
                               -limit, limit);
          }
          lastMotion = motion.dx;
        } else
          lastMotion = 0;
      } else {
        lastMotion = 0;
        period = 0;
      }
    }
    std::swap(previous, next);
    have = true;
    prior = id;
    lastShift = shift;
    return shift;
  }
};

inline void shiftRows(std::vector<uint8_t> &map, int width, int height,
                      int shift) {
  if (!shift || width < 2 || height < 1 || map.size() != size_t(width) * height)
    return;
  shift = std::clamp(shift, 1 - width, width - 1);
  for (int y = 0; y < height; ++y) {
    auto row = map.begin() + size_t(y) * width;
    if (shift > 0) {
      std::move_backward(row, row + width - shift, row + width);
      std::fill_n(row, shift, row[shift]);
    } else {
      std::move(row - shift, row + width, row);
      std::fill(row + width + shift, row + width, row[width + shift - 1]);
    }
  }
}
} // namespace depth_prediction
