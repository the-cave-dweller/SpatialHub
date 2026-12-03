// Content association for the v6 depth ring. All coordinates are normalized to
// the same full image as the worker's guide. Nothing here moves either image.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "game_depth_frame.h"

namespace game_depth {

struct EdgeScore {
  float agreement = 0.0f;
  bool comparable = false;
  float support = 0.0f;
};

// Sample both orientations. Each segment contributes at most one depth edge,
// independent of Z direction, contrast and the number of textured pixels.
class EdgeGuide {
  static constexpr int kLines = 12, kSamples = 256, kSegments = 8;
  int count_;
  const float *guide_;
  int side_;
  uint32_t width_, height_;
  CaptureSize capture_;
  std::array<size_t, kSamples> x_, y_;
  std::array<size_t, 2 * kLines> base_;
  float color_[2 * kLines][kSamples];
  bool visible_[2 * kLines][kSamples];

  static size_t center(int i, int count, uint32_t extent) { return (uint64_t(2 * i + 1) * extent) / (2 * count); }

  // Locate one isolated step on the original lattice. Most of its variation
  // must fall on two adjacent intervals; texture and wide ramps abstain.
  template <typename Read> float stepAt(int peak, uint32_t extent, Read read) const {
    const size_t lo = center(peak - 2, count_, extent), hi = center(peak + 1, count_, extent);
    if (hi - lo > 64) return -1.0f;
    float first = read(lo), previous = first, left = 0, biggest = 0, neighbor = 0, total = 0;
    size_t at = lo, beside = lo;
    for (size_t j = lo + 1; j <= hi; ++j) {
      const float value = read(j);
      if (!(value >= 0.0f && value <= 1.0f)) return -1.0f;
      const float jump = std::fabs(value - previous);
      if (jump > biggest) {
        at = j, biggest = jump, neighbor = left, beside = j - 1;
      } else if (j == at + 1 && jump > neighbor) {
        neighbor = jump, beside = j;
      }
      total += jump;
      left = jump;
      previous = value;
    }
    if (total <= 1e-7f || std::fabs(previous - first) < 0.85f * total || biggest + neighbor < 0.85f * total) return -1.0f;
    return (float(at) + (float(beside) - float(at)) * neighbor / (biggest + neighbor)) / extent;
  }

  template <typename Read, typename Visit> bool visitEdges(Read read, Visit visit) const {
    for (int line = 0; line < 2 * kLines; ++line) {
      const bool vertical = line >= kLines;
      const auto &along = vertical ? y_ : x_;
      const size_t base = base_[line];
      float previous = read(base + along[3]);
      if (!(previous >= 0.0f && previous <= 1.0f)) return false;
      for (int seg = 0; seg < kSegments; ++seg) {
        const int begin = 4 + seg * (count_ - 7) / kSegments;
        const int end = 4 + (seg + 1) * (count_ - 7) / kSegments;
        float peak = 0.0f, total = 0.0f;
        int at = begin;
        for (int i = begin; i < end; ++i) {
          const float current = read(base + along[i]);
          if (!(current >= 0.0f && current <= 1.0f)) return false;
          const float jump = std::fabs(current - previous);
          if (jump > peak) peak = jump, at = i;
          total += jump;
          previous = current;
        }
        if (peak <= 1e-7f || peak * (end - begin) < 3.0f * total) continue;
        if (!visit(line, at)) return false;
      }
    }
    return true;
  }

public:
  // The caller checks that side, width and height are at least 64.
  EdgeGuide(const float *guide, int side, uint32_t width, uint32_t height, CaptureSize capture)
      : count_(std::min({uint32_t(kSamples), uint32_t(side), width, height})), guide_(guide), side_(side), width_(width),
        height_(height), capture_(capture) {
    std::array<size_t, kSamples> grid;
    for (int i = 0; i < count_; ++i) {
      grid[i] = center(i, count_, side);
      x_[i] = center(i, count_, width);
      y_[i] = center(i, count_, height) * width;
    }
    for (int line = 0; line < 2 * kLines; ++line) {
      const bool vertical = line >= kLines;
      const int lane = line % kLines;
      const size_t cross = center(lane, kLines, side);
      base_[line] = vertical ? center(cross, side, width) : center(cross, side, height) * width;
      const float *row = guide + (vertical ? cross : cross * side);
      const size_t stride = vertical ? side : 1;
      std::array<float, kSamples> jump;
      float previous = row[grid[0] * stride];
      for (int i = 1; i < count_; ++i) {
        const float current = row[grid[i] * stride];
        jump[i] = std::fabs(current - previous);
        previous = current;
      }
      for (int i = 4; i < count_ - 3; ++i) {
        // Allow sub-sample rasterization differences, discount nearby texture.
        const float edge = std::max(jump[i], 0.5f * std::max(jump[i - 1], jump[i + 1]));
        const float local = 0.25f * (jump[i - 3] + jump[i - 2] + jump[i + 2] + jump[i + 3]);
        color_[line][i] = std::max(0.0f, edge - local - 0.02f) / (edge + 0.06f);
        visible_[line][i] = edge > 0.012f && edge > 1.5f * local + 0.006f;
      }
    }
  }

  template <typename Read> EdgeScore score(Read read) const {
    int edges = 0, visible = 0;
    unsigned regions = 0, matches = 0;
    float sum = 0.0f;
    const bool valid = visitEdges(read, [&](int line, int at) {
      const bool vertical = line >= kLines;
      const int a = 4 * at / count_, b = 4 * (line % kLines) / kLines;
      const unsigned region = 1u << (vertical ? 4 * a + b : 4 * b + a);
      const float agreement = color_[line][at];
      ++edges;
      visible += visible_[line][at];
      regions |= region;
      if (agreement >= 0.5f) matches |= region;
      sum += agreement;
      return true;
    });
    // A lone bright icon or HUD corner cannot establish full-frame timing.
    const auto spread = [](unsigned mask) {
      if (!mask) return false;
      mask &= mask - 1;
      return (mask & (mask - 1)) != 0; // at least three distinct regions
    };
    if (!valid || edges < 8 || !spread(regions)) return {};
    return {spread(matches) ? sum / edges : 0.0f, true, float(visible) / edges};
  }

  // The temporal shortlist is sparse. For sharpness, sweep the selected Z at
  // a finer spacing in both axes and examine every isolated step on each line.
  // A small moving object can disagree even when all the large objects agree.
  bool localized(const float *depth) const {
    constexpr int lines = 64, maxEdges = 1536;
    unsigned witnesses[2]{};
    int inspected = 0;
    for (int axis = 0; axis < 2; ++axis) {
      const bool vertical = axis != 0;
      const auto &along = vertical ? y_ : x_;
      const uint32_t extent = vertical ? height_ : width_, across = vertical ? width_ : height_;
      const float pixels = float(vertical ? capture_.height : capture_.width);
      const float uncertainty = 0.5f * pixels * (1.0f / side_ + 1.0f / extent);
      for (int lane = 0; lane < lines; ++lane) {
        const int cross = int(center(lane, lines, side_));
        const auto depthLine = [&](int row) {
          const size_t c = center(row, side_, across);
          return depth + (vertical ? c : c * width_);
        };
        const auto geometryAt = [&](int row, int at) {
          const float *z = depthLine(row);
          return stepAt(at, extent, [&](size_t j) { return z[j * (vertical ? width_ : 1)]; });
        };
        const auto colorAt = [&](int row, int at) {
          const float *g = guide_ + (vertical ? row : size_t(row) * side_);
          return stepAt(at, side_, [&](size_t j) { return g[j * (vertical ? side_ : 1)]; });
        };
        const float *z = depthLine(cross);
        std::array<float, kSamples> jumps;
        for (int i = 1; i < count_; ++i) jumps[i] = std::fabs(z[along[i]] - z[along[i-1]]);
        for (int i = 4; i < count_ - 3; ++i) {
          const float peak = jumps[i];
          if (peak <= 1e-7f || peak <= jumps[i-1] || peak < jumps[i+1] ||
              peak < jumps[i-2] + jumps[i+2]) continue;
          if (++inspected > maxEdges) return false; // crowded geometry exceeds the validation budget
          const float geometry = geometryAt(cross,i);
          if (geometry < 0) continue;
          const float color = colorAt(cross,i);
          const float error = color < 0 ? pixels : std::fabs(color-geometry)*pixels;
          if (error > 7.0f || error > uncertainty + 0.5f) {
            // At a corner or nearly tangential crossing, a different quantized
            // row can intersect a different surface. Confirm the contradiction
            // on a neighboring row of the same contour before using the veto.
            const int neighbor = cross + 1 < side_ ? cross + 1 : cross - 1;
            const float otherZ = geometryAt(neighbor, i);
            if (otherZ < 0 || std::fabs(otherZ - geometry) * side_ > 1.0f) continue;
            const float otherColor = colorAt(neighbor, i);
            if (otherColor < 0 || (color >= 0 && (otherColor - otherZ) * (color - geometry) > 0 &&
                                  std::fabs(otherColor - otherZ) * pixels > std::min(7.0f, uncertainty + 0.5f)))
              return false;
          } else if (error + uncertainty < 7.0f) {
            witnesses[axis] |= 1u << (4 * lane / lines);
          }
        }
      }
    }
    for (unsigned mask : witnesses)
      if ((mask & (mask - 1)) == 0) return false;
    return true;
  }
};

// All three alternatives need meaningful scene structure. A still image, two
// equally good slots or a weak match always return to newest without confidence.
inline int choose(const std::array<EdgeScore, 3> &scores, int previousLag) {
  int best = 0;
  for (int i = 0; i < 3; ++i) {
    if (!scores[i].comparable) return -1;
    if (scores[i].agreement > scores[best].agreement) best = i;
  }
  const float other = std::max(scores[(best + 1) % 3].agreement, scores[(best + 2) % 3].agreement);
  // An independently moving bright overlay can beat genuine, lower-contrast
  // geometry. Abstain when another slot explains a comparable set of edges.
  const float alternative = std::max(scores[(best + 1) % 3].support, scores[(best + 2) % 3].support);
  if (alternative > 0.40f && alternative + 0.30f >= scores[best].support) return -1;
  for (int i = 0; i < 3; ++i) {
    if (i != best && scores[i].support >= 0.50f && scores[i].support - scores[i].agreement > 0.30f) return -1;
  }
  const float margin = best == previousLag ? 0.10f : 0.15f;
  return scores[best].agreement >= 0.55f && scores[best].agreement - other >= margin ? best : -1;
}
} // namespace game_depth
