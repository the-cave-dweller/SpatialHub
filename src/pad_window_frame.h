#pragma once

#include <algorithm>

namespace padframe {

constexpr int kOutlinePadding = 2;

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
  Rect canvas, window, titleBar, close, shade;
  bool sameContent(const Layout &other) const {
    return canvas.w == other.canvas.w && canvas.h == other.canvas.h && window == other.window &&
           titleBar == other.titleBar && close == other.close && shade == other.shade;
  }
};

inline Rect clipped(Rect r, Rect bounds) {
  const int x = std::max(r.x, bounds.x), y = std::max(r.y, bounds.y);
  return {x, y, std::max(0, std::min(r.x + r.w, bounds.x + bounds.w) - x),
                std::max(0, std::min(r.y + r.h, bounds.y + bounds.h) - y)};
}

inline Layout layout(Rect window, Rect output, bool closeable, Rect client = {}, bool typing = false, bool clipToOutput = true) {
  if (!window.overlaps(output)) return {};
  if (typing) {
    const Rect shade = clipped(window.contains(client) ? client : window, output);
    if (shade.w <= 0 || shade.h <= 0) return {};
    return {{shade.x - output.x, shade.y - output.y, shade.w, shade.h}, {}, {}, {}, {0, 0, shade.w, shade.h}};
  }
  constexpr int resizeEdge = 5, titleTarget = 56, closeSize = 44, closeMargin = 6, inset = 12;
  const Rect outer{window.x - kOutlinePadding, window.y - kOutlinePadding,
                   window.w + 2 * kOutlinePadding, window.h + 2 * kOutlinePadding};
  const Rect bounds = clipToOutput ? output : outer;
  const Rect canvas = clipped(outer, bounds);
  Rect titleBar, close;
  const int nativeTitle = client.y - window.y - resizeEdge;
  if (window.contains(client) && nativeTitle >= 15 && window.w > 2 * resizeEdge) {
    const int height = std::min(window.h - 2 * resizeEdge, std::max(nativeTitle, titleTarget));
    titleBar = clipped({window.x + resizeEdge, window.y + resizeEdge, window.w - 2 * resizeEdge, height}, bounds);
  }
  if (closeable) {
    const bool inTitleBar = titleBar.w > 2 * closeMargin && titleBar.h >= 24;
    const Rect inside = inTitleBar ? titleBar : clipped({window.x + inset, window.y + inset,
                                                        window.w - 2 * inset, window.h - 2 * inset}, bounds);
    const int height = inTitleBar ? std::min(closeSize, inside.h - 2 * closeMargin) : closeSize;
    const int width = inTitleBar ? std::min(inside.w - 2 * closeMargin, std::clamp(window.w / 4, 110, 168)) : closeSize;
    const Rect button{inside.x + inside.w - width - (inTitleBar ? closeMargin : 0),
                      inside.y + (inTitleBar ? (inside.h - height) / 2 : 0), width, height};
    if (inside.contains(button)) close = button;
  }
  const auto local = [&](Rect r) { return r.w > 0 && r.h > 0 ? Rect{r.x - canvas.x, r.y - canvas.y, r.w, r.h} : Rect{}; };
  return {{canvas.x - output.x, canvas.y - output.y, canvas.w, canvas.h}, local(window), local(titleBar), local(close), {}};
}

}  // namespace padframe
