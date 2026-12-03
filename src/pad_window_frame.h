#pragma once

#include <algorithm>

namespace padframe {

struct Rect {
  int x = 0, y = 0, w = 0, h = 0;
  bool operator==(const Rect &other) const { return x == other.x && y == other.y && w == other.w && h == other.h; }
};

struct Layout {
  Rect canvas, window, close;
};

inline Layout layout(Rect window, Rect output, bool closeable) {
  if (window.w <= 0 || window.h <= 0 || output.w <= 0 || output.h <= 0) return {};
  constexpr int border = 2, closeSize = 34, inset = 16;
  const int x = std::max(window.x - border, output.x), y = std::max(window.y - border, output.y);
  const int right = std::min(window.x + window.w + border, output.x + output.w);
  const int bottom = std::min(window.y + window.h + border, output.y + output.h);
  if (right <= x || bottom <= y) return {};
  Layout result;
  result.canvas = {x - output.x, y - output.y, right - x, bottom - y};
  result.window = {window.x - x, window.y - y, window.w, window.h};
  const int closeX = window.x + window.w - inset - closeSize, closeY = window.y + inset;
  if (closeable && closeX >= std::max(x, window.x + inset) && closeY >= y && closeX + closeSize <= right &&
      closeY + closeSize <= std::min(bottom, window.y + window.h - inset))
    result.close = {closeX - x, closeY - y, closeSize, closeSize};
  return result;
}

}  // namespace padframe
