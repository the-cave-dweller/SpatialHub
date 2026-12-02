/* A strip of one KWin window for Full 3D's newly visible pixels. */
#pragma once

#include "desk3d.h"

#include <array>
#include <optional>

namespace desk3d {

constexpr int kRevealWidth = 4096, kRevealHeight = 128, kRevealHz = 15;
constexpr double kRevealSettle = 0.18;

struct RevealTarget {
  Window rear, front;
  Display screen;
  double scale = 1.0, depth = 0.0;
  std::array<int, 4> strip{};   // Left, top, right, bottom in logical desktop coordinates.
  bool vertical = false;

  unsigned captureHz() const {
    // The compositor reads a full window into memory. Budget about 96 MB/s before cropping.
    constexpr double pixelsPerSecond = 24'000'000.0;
    const double pixels = std::max(1.0, scale * scale * rear.w * rear.h);
    return (unsigned)std::clamp(pixelsPerSecond / pixels, 1.0, (double)kRevealHz);
  }

  bool operator==(const RevealTarget &o) const {
    return rear == o.rear && front == o.front && screen.x == o.screen.x && screen.y == o.screen.y &&
           screen.w == o.screen.w && screen.h == o.screen.h && scale == o.scale && depth == o.depth &&
           strip == o.strip && vertical == o.vertical;
  }
  bool operator!=(const RevealTarget &o) const { return !(*this == o); }
};

inline std::optional<RevealTarget> revealTarget(const std::vector<Window> &stack, const Display &screen,
                                                const Depths &depths, double scale) {
  if (screen.w <= 0 || screen.h <= 0 || scale <= 0.0) return {};
  const Window *front = nullptr, *rear = nullptr;
  for (auto it = stack.rbegin(); it != stack.rend(); ++it) {
    if (it->above) continue;
    if (front) { rear = &*it; break; }
    front = &*it;
  }
  if (!rear) return {};
  const auto near = depths.now.find(rear->uuid), cover = depths.now.find(front->uuid);
  if (near == depths.now.end() || cover == depths.now.end() || cover->second - near->second < 0.02) return {};
  const int lo[] = {std::max(rear->x, screen.x), std::max(rear->y, screen.y)};
  const int hi[] = {std::min(rear->x + rear->w, screen.x + screen.w), std::min(rear->y + rear->h, screen.y + screen.h)};
  const int begin[] = {front->x, front->y}, end[] = {front->x + front->w, front->y + front->h};
  RevealTarget out{*rear, *front, screen, scale, near->second};
  int best = 23;
  for (int axis = 0; axis < 2; ++axis) {
    const int along = 1 - axis;
    const int start = std::max(lo[along], begin[along]), finish = std::min(hi[along], end[along]);
    if (finish - start <= best) continue;
    for (int edge : {begin[axis], end[axis]}) {
      if (edge - lo[axis] < 4 || hi[axis] - edge < 4) continue;
      constexpr int inside = 48, outside = 12;
      const int a = std::max(lo[axis], edge - (edge == begin[axis] ? outside : inside));
      const int b = std::min(hi[axis], edge + (edge == begin[axis] ? inside : outside));
      if (b - a < 8) continue;
      out.vertical = axis == 0;
      out.strip = out.vertical ? std::array<int, 4>{a, start, b, finish} : std::array<int, 4>{start, a, finish, b};
      best = finish - start;
      break;
    }
  }
  return best > 23 ? std::optional<RevealTarget>(std::move(out)) : std::nullopt;
}

struct RevealFrame {
  std::array<float, 4> rect{}, front{}, sample{};
  int width = 0, height = 0;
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
  const int x0 = std::clamp((int)std::floor((t.strip[0] - t.rear.x) * sx), 0, w);
  const int y0 = std::clamp((int)std::floor((t.strip[1] - t.rear.y) * sy), 0, h);
  const int x1 = std::clamp((int)std::ceil((t.strip[2] - t.rear.x) * sx), 0, w);
  const int y1 = std::clamp((int)std::ceil((t.strip[3] - t.rear.y) * sy), 0, h);
  const int sw = x1 - x0, sh = y1 - y0;
  if (sw < 2 || sh < 2) return false;
  const int length = t.vertical ? sh : sw, thickness = t.vertical ? sw : sh;
  out.width = std::min(kRevealWidth, length);
  out.height = std::min(kRevealHeight, thickness);
  out.rgba.resize((size_t)out.width * out.height * 4);
  const bool hasAlpha = format == bgra || format == rgba;
  for (int y = 0; y < out.height; ++y) {
    const int shortAt = (int)((y + 0.5) * thickness / out.height);
    for (int x = 0; x < out.width; ++x) {
      const int longAt = (int)((x + 0.5) * length / out.width);
      const int inX = x0 + (t.vertical ? shortAt : longAt), inY = y0 + (t.vertical ? longAt : shortAt);
      const uint8_t *src = pixels + (size_t)inY * stride + 4 * inX;
      uint8_t *dst = out.rgba.data() + ((size_t)y * out.width + x) * 4;
      dst[0] = src[bgr ? 2 : 0], dst[1] = src[1], dst[2] = src[bgr ? 0 : 2], dst[3] = hasAlpha ? src[3] : 255;
    }
  }
  const double dx = t.screen.w, dy = t.screen.h;
  out.rect = {(float)((t.rear.x - t.screen.x + x0 / sx) / dx), (float)((t.rear.y - t.screen.y + y0 / sy) / dy),
              (float)(sw / sx / dx), (float)(sh / sy / dy)};
  out.front = {(float)((t.front.x - t.screen.x) / dx), (float)((t.front.y - t.screen.y) / dy),
               (float)((t.front.x + t.front.w - t.screen.x) / dx), (float)((t.front.y + t.front.h - t.screen.y) / dy)};
  out.sample = {(float)t.depth, (float)out.width / kRevealWidth, (float)out.height / kRevealHeight, t.vertical ? 1.0f : 0.0f};
  return true;
}

}  // namespace desk3d
