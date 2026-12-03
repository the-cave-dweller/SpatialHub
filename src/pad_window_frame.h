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
  Rect canvas, window, close, shade, previewHeader;
  Adjustment adjustment = Adjustment::Hidden;
  Rect placementHint;
  Control focus = Control::None;
  bool fullCanvas = false;
  bool preview() const { return adjustment == Adjustment::Move || adjustment == Adjustment::MoveAndResize; }
  Rect gripTarget() const {
    if (adjustment != Adjustment::Available || !close.w) return {};
    const Rect grip{close.x - 52, close.y, 44, close.h};
    // The close button already fits the canvas. Only the left edge can clip the grip next to it.
    return grip.x >= 0 && window.contains(grip) ? grip : Rect{};
  }
  Rect grip() const { return focus == Control::None ? Rect{} : gripTarget(); }
  Control controlAt(double x, double y) const {
    if (close.contains(x, y)) return Control::Close;
    if (grip().contains(x, y)) return Control::Grip;
    return Control::None;
  }
  bool sameContent(const Layout &other) const {
    return canvas.w == other.canvas.w && canvas.h == other.canvas.h && window == other.window &&
           close == other.close && shade == other.shade && previewHeader == other.previewHeader &&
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
    return {{shade.x - output.x, shade.y - output.y, shade.w, shade.h}, {}, {}, {0, 0, shade.w, shade.h}};
  }
  constexpr int closeSize = 44, inset = 12;
  const Rect outer{window.x - kOutlinePadding, window.y - kOutlinePadding,
                   window.w + 2 * kOutlinePadding, window.h + 2 * kOutlinePadding};
  const Rect bounds = clipToOutput ? output : outer;
  const Rect canvas = clipped(outer, bounds);
  Rect close;
  if (closeable) {
    const Rect inside = clipped({window.x + inset, window.y + inset, window.w - 2 * inset, window.h - 2 * inset}, bounds);
    const Rect button{inside.x + inside.w - closeSize, inside.y, closeSize, closeSize};
    if (inside.contains(button)) close = button;
  }
  const auto local = [&](Rect r) { return r.w > 0 && r.h > 0 ? Rect{r.x - canvas.x, r.y - canvas.y, r.w, r.h} : Rect{}; };
  Layout frame{{canvas.x - output.x, canvas.y - output.y, canvas.w, canvas.h}, local(window), local(close)};
  frame.fullCanvas = canvas == outer;
  return frame;
}

inline Layout previewLayout(Rect window, Rect output, bool resize) {
  auto frame = layout(window, output, false);
  constexpr int inset = 5, height = 56;
  frame.previewHeader = clipped({frame.window.x + inset, frame.window.y + inset, frame.window.w - 2 * inset,
                                 std::min(height, frame.window.h - 2 * inset)},
                                {0, 0, frame.canvas.w, frame.canvas.h});
  frame.adjustment = resize ? Adjustment::MoveAndResize : Adjustment::Move;
  return frame;
}

}  // namespace padframe
