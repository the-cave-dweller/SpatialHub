#pragma once

#include <algorithm>
#include <array>
#include <vector>

namespace padframe {

struct Rect {
  int x = 0, y = 0, w = 0, h = 0;
  bool operator==(const Rect &other) const { return x == other.x && y == other.y && w == other.w && h == other.h; }
  bool contains(double px, double py) const { return px >= x && py >= y && px < x + w && py < y + h; }
  bool contains(Rect other) const {
    return other.w > 0 && other.h > 0 && other.x >= x && other.y >= y && other.x + other.w <= x + w && other.y + other.h <= y + h;
  }
  bool overlaps(Rect other) const {
    return w > 0 && h > 0 && other.w > 0 && other.h > 0 &&
           x < other.x + other.w && other.x < x + w && y < other.y + other.h && other.y < y + h;
  }
};

struct Layout {
  Rect canvas, window, titleBar, close;
  bool sameContent(const Layout &other) const {
    return canvas.w == other.canvas.w && canvas.h == other.canvas.h && window == other.window &&
           titleBar == other.titleBar && close == other.close;
  }
};

inline Layout layout(Rect window, Rect output, bool closeable, Rect client = {}, const std::vector<Rect> &occupied = {}) {
  if (!window.overlaps(output)) return {};
  constexpr int border = 2, resizeEdge = 4, closeSize = 30, gap = 7, inset = 16;
  const auto clip = [](Rect r, Rect bounds) {
    const int x = std::max(r.x, bounds.x), y = std::max(r.y, bounds.y);
    return Rect{x, y, std::max(0, std::min(r.x + r.w, bounds.x + bounds.w) - x),
                      std::max(0, std::min(r.y + r.h, bounds.y + bounds.h) - y)};
  };
  Rect canvas = clip({window.x - border, window.y - border, window.w + 2 * border, window.h + 2 * border}, output);
  Rect titleBar, close;
  const int titleHeight = client.y - window.y - resizeEdge;
  if (window.contains(client) && titleHeight >= 16 && window.w > 2 * resizeEdge) {
    titleBar = clip({window.x + resizeEdge, window.y + resizeEdge, window.w - 2 * resizeEdge, titleHeight}, output);
  }
  if (closeable) {
    const int right = window.x + window.w, y = window.y + resizeEdge;
    const std::array<Rect, 3> outside{{{right + gap, y, closeSize, closeSize},
                                      {right - inset - closeSize, window.y - gap - closeSize, closeSize, closeSize},
                                      {window.x - gap - closeSize, y, closeSize, closeSize}}};
    const auto free = std::find_if(outside.begin(), outside.end(), [&](Rect box) {
      return output.contains(box) && !box.overlaps(window) &&
             std::none_of(occupied.begin(), occupied.end(), [&](Rect other) { return box.overlaps(other); });
    });
    if (free != outside.end()) {
      close = *free;
      const int x = std::min(canvas.x, close.x), top = std::min(canvas.y, close.y);
      canvas = {x, top, std::max(canvas.x + canvas.w, close.x + close.w) - x,
                        std::max(canvas.y + canvas.h, close.y + close.h) - top};
    } else {
      const bool inTitleBar = titleBar.w > 0 && titleBar.h >= 16;
      const Rect inside = inTitleBar ? titleBar : clip({window.x + inset, window.y + inset,
                                                       window.w - 2 * inset, window.h - 2 * inset}, output);
      const int size = inTitleBar ? std::min(closeSize, inside.h - 2) : closeSize;
      const Rect fallback{inside.x + inside.w - size - (inTitleBar ? 8 : 0),
                          inside.y + (inTitleBar ? (inside.h - size) / 2 : 0), size, size};
      if (inside.contains(fallback)) close = fallback;
    }
  }
  const auto local = [&](Rect r) { return r.w > 0 && r.h > 0 ? Rect{r.x - canvas.x, r.y - canvas.y, r.w, r.h} : Rect{}; };
  return {{canvas.x - output.x, canvas.y - output.y, canvas.w, canvas.h}, local(window), local(titleBar), local(close)};
}

}  // namespace padframe
