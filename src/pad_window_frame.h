#pragma once

#include <algorithm>
#include <cmath>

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

enum class Adjustment { Hidden, Available, Move, MoveAndResize };
enum class Control { None, Grip, Close };

inline Control selectControl(Control current, bool towardClose, bool closeable) {
  if (current == Control::None || !towardClose) return Control::Grip;
  return closeable ? Control::Close : Control::Grip;
}

struct Layout {
  Rect canvas, window, titleBar, close, shade, titleContour;
  Adjustment adjustment = Adjustment::Hidden;
  Rect placementHint;
  Control focus = Control::None;
  bool fullCanvas = false;
  bool preview() const { return adjustment == Adjustment::Move || adjustment == Adjustment::MoveAndResize; }
  Rect gripTarget() const {
    if (adjustment != Adjustment::Available) return {};
    if (!titleBar.w) {
      const Rect grip{close.x - 52, close.y, 44, close.h};
      return close.w && window.contains(grip) && Rect{0, 0, canvas.w, canvas.h}.contains(grip) ? grip : Rect{};
    }
    const int right = close.w > 0 ? close.x : titleBar.x + titleBar.w;
    const int x = titleBar.x + 8;
    const int height = std::min(40, titleBar.h);
    return height >= 18 && right - x >= 58 ? Rect{x, titleBar.y + (titleBar.h - height) / 2, 44, height} : Rect{};
  }
  Rect grip() const { return titleBar.w || focus != Control::None ? gripTarget() : Rect{}; }
  Rect closeInput() const {
    if (!titleBar.contains(close)) return close;
    return {close.x, titleBar.y, titleBar.x + titleBar.w - close.x, titleBar.h};
  }
  Control controlAt(double x, double y) const {
    if (close.contains(x, y)) return Control::Close;
    if (grip().contains(x, y)) return Control::Grip;
    return Control::None;
  }
  bool sameContent(const Layout &other) const {
    return canvas.w == other.canvas.w && canvas.h == other.canvas.h && window == other.window &&
           titleBar == other.titleBar && close == other.close && shade == other.shade && titleContour == other.titleContour &&
           adjustment == other.adjustment && placementHint == other.placementHint && focus == other.focus;
  }
};

inline Rect clipped(Rect r, Rect bounds) {
  const int x = std::max(r.x, bounds.x), y = std::max(r.y, bounds.y);
  return {x, y, std::max(0, std::min(r.x + r.w, bounds.x + bounds.w) - x),
                std::max(0, std::min(r.y + r.h, bounds.y + bounds.h) - y)};
}

inline Rect placementHint(const Layout &frame) {
  const Rect visible = clipped(frame.window, {0, 0, frame.canvas.w, frame.canvas.h});
  if (visible.w < 164 || visible.h < 84) return {};
  const int width = std::min(340, visible.w - 24);
  return {visible.x + (visible.w - width) / 2, visible.y + visible.h - 54, width, 40};
}

inline Rect adjustPlacement(Rect window, Rect output, int dx, int dy, int dw, int dh) {
  if (!(dx || dy || dw || dh) || output.w <= 0 || output.h <= 0) return window;
  if (dw) window.w = std::clamp(window.w + dw, std::min({160, window.w, output.w}), output.w);
  if (dh) window.h = std::clamp(window.h + dh, std::min({96, window.h, output.h}), output.h);
  window.x = std::clamp(window.x + dx, output.x, output.x + std::max(0, output.w - window.w));
  window.y = std::clamp(window.y + dy, output.y, output.y + std::max(0, output.h - window.h));
  return window;
}

inline Layout layout(Rect window, Rect output, bool closeable, Rect client = {}, bool typing = false, bool clipToOutput = true) {
  if (!window.overlaps(output)) return {};
  if (typing) {
    const Rect shade = clipped(window.contains(client) ? client : window, output);
    if (shade.w <= 0 || shade.h <= 0) return {};
    return {{shade.x - output.x, shade.y - output.y, shade.w, shade.h}, {}, {}, {}, {0, 0, shade.w, shade.h}};
  }
  constexpr int resizeEdge = 5, closeSize = 44, closeMargin = 6, inset = 12;
  constexpr int contourHeight = 56;
  Rect outer{window.x - kOutlinePadding, window.y - kOutlinePadding,
             window.w + 2 * kOutlinePadding, window.h + 2 * kOutlinePadding};
  Rect title, titleBar, titleContour;
  const int nativeTitle = client.y - window.y - resizeEdge;
  if (window.contains(client) && nativeTitle >= 15 && window.w > 2 * resizeEdge) {
    const int height = std::min(window.h - 2 * resizeEdge, nativeTitle);
    title = {window.x + resizeEdge, window.y + resizeEdge, window.w - 2 * resizeEdge, height};
    titleBar = clipToOutput ? clipped(title, output) : title;
    if (titleBar.w > 0 && titleBar.h > 0) {
      // Extend the decoration above the window so no part reaches into its client.
      const int extra = std::max(0, contourHeight - height);
      titleContour = {title.x, title.y - extra, title.w, height + extra};
      if (titleContour.y < outer.y) {
        outer.h += outer.y - titleContour.y;
        outer.y = titleContour.y;
      }
    }
  }
  const Rect bounds = clipToOutput ? output : outer;
  const Rect canvas = clipped(outer, bounds);
  titleContour = clipped(titleContour, bounds);
  const bool inTitleBar = titleBar.w > 2 * closeMargin && titleBar.h >= 24;
  Rect close;
  if (closeable && (inTitleBar || !title.w)) {
    const Rect inside = inTitleBar ? titleBar : clipped({window.x + inset, window.y + inset,
                                                        window.w - 2 * inset, window.h - 2 * inset}, bounds);
    const int height = inTitleBar ? std::min(closeSize, inside.h - 4) : closeSize;
    const int width = inTitleBar ? std::min(inside.w - 2 * closeMargin, std::clamp(window.w / 4, 110, 168)) : closeSize;
    const Rect button{inside.x + inside.w - width - (inTitleBar ? closeMargin : 0),
                      inside.y + (inTitleBar ? (inside.h - height) / 2 : 0), width, height};
    if (inside.contains(button)) close = button;
  }
  const auto local = [&](Rect r) { return r.w > 0 && r.h > 0 ? Rect{r.x - canvas.x, r.y - canvas.y, r.w, r.h} : Rect{}; };
  Layout frame{{canvas.x - output.x, canvas.y - output.y, canvas.w, canvas.h},
               local(window), local(titleBar), local(close), {}, local(titleContour)};
  frame.fullCanvas = canvas == outer;
  return frame;
}

}  // namespace padframe
