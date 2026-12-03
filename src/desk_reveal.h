/* Edge strips of one KWin window for Full 3D's newly visible pixels. */
#pragma once

#include "desk3d.h"

#include <array>
#include <optional>

namespace desk3d {

constexpr int kRevealWidth = 4096, kRevealStripHeight = 128, kRevealStrips = 4, kRevealHz = 15;
constexpr int kRevealHeight = kRevealStripHeight * kRevealStrips;
constexpr double kRevealSettle = 0.18;

struct RevealTarget {
  Window rear, front;
  Display screen;
  double scale = 1.0, depth = 0.0;
  // The left, right, top and bottom edges of the front window, clipped to the rear window.
  std::array<std::array<int, 4>, kRevealStrips> strips{};

  unsigned captureHz() const {
    // The compositor reads a full window into memory. Budget about 96 MB/s before cropping.
    constexpr double pixelsPerSecond = 24'000'000.0;
    const double pixels = std::max(1.0, scale * scale * rear.w * rear.h);
    return (unsigned)std::clamp(pixelsPerSecond / pixels, 1.0, (double)kRevealHz);
  }

  bool operator==(const RevealTarget &o) const {
    return rear == o.rear && front == o.front && screen.x == o.screen.x && screen.y == o.screen.y &&
           screen.w == o.screen.w && screen.h == o.screen.h && scale == o.scale && depth == o.depth &&
           strips == o.strips;
  }
  bool operator!=(const RevealTarget &o) const { return !(*this == o); }
};

inline std::optional<RevealTarget> revealPair(const Window &rear, const Window &front, const Display &screen,
                                              double depth, double scale) {
  const int lo[] = {std::max(rear.x, screen.x), std::max(rear.y, screen.y)};
  const int hi[] = {std::min(rear.x + rear.w, screen.x + screen.w), std::min(rear.y + rear.h, screen.y + screen.h)};
  const int begin[] = {front.x, front.y}, end[] = {front.x + front.w, front.y + front.h};
  RevealTarget out{rear, front, screen, scale, depth};
  bool crosses = false;
  for (int axis = 0; axis < 2; ++axis) {
    const int along = 1 - axis;
    const int start = std::max(lo[along], begin[along]), finish = std::min(hi[along], end[along]);
    if (finish - start < 24) continue;
    for (int side = 0; side < 2; ++side) {
      const int edge = side == 0 ? begin[axis] : end[axis];
      if (edge - lo[axis] < 4 || hi[axis] - edge < 4) continue;
      constexpr int inside = 48, outside = 12;
      const int a = std::max(lo[axis], edge - (side == 0 ? outside : inside));
      const int b = std::min(hi[axis], edge + (side == 0 ? inside : outside));
      if (b - a < 8) continue;
      const int first = std::max(lo[along], start - 4), last = std::min(hi[along], finish + 4);
      out.strips[axis * 2 + side] = axis == 0 ? std::array<int, 4>{a, first, b, last} : std::array<int, 4>{first, a, last, b};
      crosses = true;
    }
  }
  return crosses ? std::optional<RevealTarget>(std::move(out)) : std::nullopt;
}

inline double visibleRevealEdge(const RevealTarget &target, const std::vector<Window> &stack, size_t rear) {
  double total = 0.0;
  const Window &front = target.front;
  const int outside[] = {front.x - 3, front.x + front.w + 2, front.y - 3, front.y + front.h + 2};
  for (int side = 0; side < kRevealStrips; ++side) {
    const auto &strip = target.strips[side];
    const bool vertical = side < 2;
    const int along = vertical ? 1 : 0, length = strip[along + 2] - strip[along];
    if (length <= 0) continue;
    for (int sample = 0; sample < 4; ++sample) {
      const int center = strip[along] + (2 * sample + 1) * length / 8;
      const int x = vertical ? outside[side] : center, y = vertical ? center : outside[side];
      const bool covered = std::any_of(stack.begin() + rear + 1, stack.end(), [&](const Window &w) {
        return x >= w.x && x < w.x + w.w && y >= w.y && y < w.y + w.h;
      });
      if (!covered) total += length / 4.0;
    }
  }
  return total;
}

inline std::optional<RevealTarget> revealTarget(const std::vector<Window> &stack, const Display &screen,
                                                const Depths &depths, double scale, bool searchDeeper = false) {
  if (screen.w <= 0 || screen.h <= 0 || scale <= 0.0) return {};
  std::optional<RevealTarget> best;
  double bestScore = 0.0;
  for (size_t front = stack.size(); front-- > 0;) {
    if (stack[front].above) continue;
    const auto cover = depths.now.find(stack[front].uuid);
    for (size_t rear = front; rear-- > 0;) {
      if (stack[rear].above) continue;
      const auto behind = depths.now.find(stack[rear].uuid);
      const double gap = cover != depths.now.end() && behind != depths.now.end() ? cover->second - behind->second : 0.0;
      auto candidate = gap >= 0.02 ? revealPair(stack[rear], stack[front], screen, behind->second, scale) : std::nullopt;
      if (!searchDeeper) return candidate;
      if (!candidate) continue;
      const double score = gap * visibleRevealEdge(*candidate, stack, rear);
      if (score > bestScore) bestScore = score, best = std::move(candidate);
    }
  }
  return best;
}

inline std::optional<RevealTarget> revealTargetForBackdrop(const std::vector<Window> &stack, const Display &screen,
                                                           const Depths &depths, double scale, int backdrop) {
  auto target = revealTarget(stack, screen, depths, scale, !videoBackdrop(backdrop));
  // Keep the inexpensive top pair when usable. Search the rest only when a conventional video would lose the repair.
  if (!target && backdrop == kMoving) return revealTarget(stack, screen, depths, scale, true);
  return target;
}

struct RevealFrame {
  struct Strip {
    std::array<float, 4> rect{};
    int width = 0, height = 0;
    size_t offset = 0;
  };
  std::array<Strip, kRevealStrips> strips{};
  std::array<float, 4> front{};
  float depth = 0.0f;
  std::vector<uint8_t> rgba;
};

inline bool copyReveal(const RevealTarget &t, const uint8_t *pixels, int w, int h, int stride, uint32_t format,
                       RevealFrame &out) {
  constexpr uint32_t bgra = 0x34325241u, bgrx = 0x34325258u, rgba = 0x34324241u, rgbx = 0x34324258u;
  const bool bgr = format == bgra || format == bgrx;
  if ((!bgr && format != rgba && format != rgbx) || !pixels || w <= 0 || h <= 0 || stride < w * 4 ||
      std::abs(w - t.scale * t.rear.w) > 2.0 || std::abs(h - t.scale * t.rear.h) > 2.0) return false;
  // KWin can include an overhanging popup. Reject a differently sized frame instead of stretching it over the window.
  const double sx = (double)w / t.rear.w, sy = (double)h / t.rear.h;
  const bool hasAlpha = format == bgra || format == rgba;
  const double dx = t.screen.w, dy = t.screen.h;
  out.rgba.clear();
  out.strips = {};
  for (int i = 0; i < kRevealStrips; ++i) {
    const auto &r = t.strips[i];
    if (r[0] >= r[2] || r[1] >= r[3]) continue;
    const int x0 = std::clamp((int)std::floor((r[0] - t.rear.x) * sx), 0, w);
    const int y0 = std::clamp((int)std::floor((r[1] - t.rear.y) * sy), 0, h);
    const int x1 = std::clamp((int)std::ceil((r[2] - t.rear.x) * sx), 0, w);
    const int y1 = std::clamp((int)std::ceil((r[3] - t.rear.y) * sy), 0, h);
    const int sw = x1 - x0, sh = y1 - y0;
    if (sw < 2 || sh < 2) continue;
    const bool vertical = i < 2;
    const int length = vertical ? sh : sw, thickness = vertical ? sw : sh;
    auto &strip = out.strips[i];
    strip.rect = {(float)((t.rear.x - t.screen.x + x0 / sx) / dx), (float)((t.rear.y - t.screen.y + y0 / sy) / dy),
                  (float)(sw / sx / dx), (float)(sh / sy / dy)};
    strip.width = std::min(kRevealWidth, length);
    strip.height = std::min(kRevealStripHeight, thickness);
    strip.offset = out.rgba.size();
    out.rgba.resize(strip.offset + (size_t)strip.width * strip.height * 4);
    for (int y = 0; y < strip.height; ++y) {
      const int shortAt = (int)((y + 0.5) * thickness / strip.height);
      for (int x = 0; x < strip.width; ++x) {
        const int longAt = (int)((x + 0.5) * length / strip.width);
        const int inX = x0 + (vertical ? shortAt : longAt), inY = y0 + (vertical ? longAt : shortAt);
        const uint8_t *src = pixels + (size_t)inY * stride + 4 * inX;
        uint8_t *dst = out.rgba.data() + strip.offset + ((size_t)y * strip.width + x) * 4;
        dst[0] = src[bgr ? 2 : 0], dst[1] = src[1], dst[2] = src[bgr ? 0 : 2], dst[3] = hasAlpha ? src[3] : 255;
      }
    }
  }
  out.front = {(float)((t.front.x - t.screen.x) / dx), (float)((t.front.y - t.screen.y) / dy),
               (float)((t.front.x + t.front.w - t.screen.x) / dx), (float)((t.front.y + t.front.h - t.screen.y) / dy)};
  out.depth = (float)t.depth;
  return !out.rgba.empty();
}

}  // namespace desk3d
