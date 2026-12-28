/* Edge strips of one KWin window for Full 3D's newly visible pixels. */
#pragma once

#include "desk3d.h"

#include <array>
#include <atomic>
#include <memory>
#include <optional>
#include <cstring>

namespace desk3d {

constexpr int kRevealWidth = 4096, kRevealStripHeight = 128, kRevealStrips = 4, kRevealHz = 15;
constexpr int kRevealHeight = kRevealStripHeight * kRevealStrips;
constexpr int kRevealInside = 48, kShadowReach = 32;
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
  // Keep the full hidden area at native resolution. Use the remaining atlas
  // rows for a clean reference under the visible shadow, including corners.
  const int inside = kRevealInside;
  const int outside = std::clamp(int(kRevealStripHeight / std::max(1.0, scale)) - inside, 12, kShadowReach);
  bool crosses = false;
  for (int axis = 0; axis < 2; ++axis) {
    const int along = 1 - axis;
    const int start = std::max(lo[along], begin[along]), finish = std::min(hi[along], end[along]);
    if (finish - start < 24) continue;
    for (int side = 0; side < 2; ++side) {
      const int edge = side == 0 ? begin[axis] : end[axis];
      if (edge - lo[axis] < 4 || hi[axis] - edge < 4) continue;
      const int a = std::max(lo[axis], edge - (side == 0 ? outside : inside));
      const int b = std::min(hi[axis], edge + (side == 0 ? inside : outside));
      if (b - a < 8) continue;
      const int first = std::max(lo[along], start - outside), last = std::min(hi[along], finish + outside);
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
    // Identity of the *sampled* bytes for this side. Zero means untracked.
    uint64_t version = 0;
    size_t bytes() const { return size_t(width) * height * 4; }
  };
  std::array<Strip, kRevealStrips> strips{};
  std::array<float, 4> front{};
  float depth = 0.0f;
  std::vector<uint8_t> rgba;
};

// Estimate only the high frequencies lost by reducing a strip, not the
// contrast across the whole window. Preserve text, sharp lines and alpha.
enum class StripScale { Native, TwoThirds, Half, Auto };
inline StripScale stripScale(const uint8_t *src, int w, int h, int stride, bool alpha) {
  if (w < 48 || h < 48 || int64_t(w)*h < 96000 || w > kRevealWidth || h > kRevealWidth) return StripScale::Native;
  int peak = 0;
  const int xs = std::max(2, w/48), ys = std::max(2, h/24);
  for (int y=1; y<h; y+=ys) for (int x=1+((y/ys)*13)%xs; x<w; x+=xs) {
    auto p = src + size_t(y)*stride+4*x;
    if (alpha && std::min({p[3],p[-1],p[3-stride],p[-1-stride]}) < 253) return StripScale::Native;
    for (int c=0; c<3; ++c) {
      const int a=p[c], b=p[c-4], d=p[c-stride], e=p[c-stride-4];
      peak=std::max(peak,std::max({a,b,d,e})-std::min({a,b,d,e}));
    }
    if (peak>18) return StripScale::Native;
  }
  return StripScale::TwoThirds;
}

inline uint32_t revealWord(const uint8_t *p) {
  uint32_t v;
  std::memcpy(&v,p,4);
  return v;
}
// 4 unorm channels in one word. The platform supplies BGRA or RGBA.
// Pairwise rounded average has at most one level of error on a box.
inline uint32_t revealMean(uint32_t a, uint32_t b) {
  return (a | b) - (((a ^ b) & 0xfefefefeu) >> 1);
}
template<bool Transpose, bool Half>
inline void shrinkStrip(const uint8_t *src,int stride, int length,int thickness,
                        uint8_t *dst,int dw,int dh,bool bgr,bool alpha) {
  const int along=Transpose ? stride : 4, across=Transpose ? 4 : stride;
  // Box filter for the half-size comparison. At 2/3 select the nearest
  // native centre, then use the linear sampler when projecting the strip.
  size_t col[kRevealWidth];
  for(int x=0;x<dw;++x) col[x]=std::clamp(int((2LL*x+1)*length/(2*dw))-int(Half),0,length-1-int(Half))*size_t(along);
  for (int y=0;y<dh;++y) {
    const int row=std::clamp(int((2LL*y+1)*thickness/(2*dh))-int(Half),0,thickness-1-int(Half));
    auto line=src+size_t(row)*across;
    for (int x=0;x<dw;++x,dst+=4) {
      auto p=line+col[x];
      uint32_t v=revealWord(p);
      if constexpr (Half)
        v=revealMean(revealMean(v,revealWord(p+along)),revealMean(revealWord(p+across),revealWord(p+across+along)));
      if (bgr) v=(v&0xff00ff00u)|((v&0xffu)<<16)|((v>>16)&0xffu);
      if (!alpha) v|=0xff000000u;
      std::memcpy(dst,&v,4);
    }
  }
}

inline bool copyReveal(const RevealTarget &t, const uint8_t *pixels, int w, int h, int stride, uint32_t format,
                       RevealFrame &out, StripScale scale = StripScale::Auto) {
  constexpr uint32_t bgra = 0x34325241u, bgrx = 0x34325258u, rgba = 0x34324241u, rgbx = 0x34324258u;
  const bool bgr = format == bgra || format == bgrx;
  if ((!bgr && format != rgba && format != rgbx) || !pixels || w <= 0 || h <= 0 || stride < w * 4LL ||
      std::abs(w - t.scale * t.rear.w) > 2.0 || std::abs(h - t.scale * t.rear.h) > 2.0) return false;
  // KWin can include an overhanging popup. Reject a differently sized frame instead of stretching it over the window.
  const double sx = (double)w / t.rear.w, sy = (double)h / t.rear.h;
  const bool hasAlpha = format == bgra || format == rgba;
  const double dx = t.screen.w, dy = t.screen.h;
  size_t used = 0;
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
    const auto *start = pixels + size_t(y0)*stride + 4*x0;
    // No resize of a full window. Reduce only while copying a sufficiently
    // large hidden patch from a high-resolution capture.
    const auto mode = scale != StripScale::Auto ? scale :
        int64_t(w)*h >= 6000000 ? stripScale(start,sw,sh,stride,hasAlpha) : StripScale::Native;
    const auto reduced = [mode](int n) {
      return mode==StripScale::Half ? (n+1)/2 : mode==StripScale::TwoThirds ? (2*n+1)/3 : n;
    };
    strip.width = std::min(kRevealWidth, reduced(length));
    strip.height = std::min(kRevealStripHeight, reduced(thickness));
    strip.offset = used;
    used += strip.bytes();
    if (out.rgba.size() < used) out.rgba.resize(used);
    if (mode != StripScale::Native || (strip.width == length && strip.height == thickness)) {
      const auto kernel = vertical ? (mode==StripScale::Half ? shrinkStrip<true,true> : shrinkStrip<true,false>)
                                   : (mode==StripScale::Half ? shrinkStrip<false,true> : shrinkStrip<false,false>);
      kernel(start,stride,length,thickness,out.rgba.data()+strip.offset,strip.width,strip.height,bgr,hasAlpha);
      continue;
    }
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
  out.rgba.resize(used);
  out.front = {(float)((t.front.x - t.screen.x) / dx), (float)((t.front.y - t.screen.y) / dy),
               (float)((t.front.x + t.front.w - t.screen.x) / dx), (float)((t.front.y + t.front.h - t.screen.y) / dy)};
  out.depth = (float)t.depth;
  return !out.rgba.empty();
}

// A capture stream belongs to exactly one target. Only the stream's callback
// writes here. Published pixels stay immutable even while Vulkan is behind.
class RevealPublisher {
 public:
  explicit RevealPublisher(const RevealTarget &target) : target_(target) {}
  const std::shared_ptr<const RevealFrame> &frame() const { return latest_; }

  bool update(const uint8_t *pixels, int w, int h, int stride, uint32_t format) {
    if (!copyReveal(target_, pixels, w, h, stride, format, next_)) {
      if (!latest_) return false;
      latest_.reset();
      return true;
    }
    bool changed = !latest_ || w != width_ || h != height_ || format != format_;
    const bool comparable = !changed;
    for (int i = 0; i < kRevealStrips; ++i) {
      auto &s = next_.strips[i];
      if (comparable) {
        const auto &old = latest_->strips[i];
        if (s.rect == old.rect && s.width == old.width && s.height == old.height &&
            (!s.bytes() || !std::memcmp(next_.rgba.data()+s.offset, latest_->rgba.data()+old.offset, s.bytes()))) {
          s.version = old.version;
          continue;
        }
      }
      // A consumer can skip any number of publications. Compare versions
      // against the last successful submission, never just the last capture.
      static std::atomic<uint64_t> serial{1};
      if (s.bytes()) s.version = serial.fetch_add(1, std::memory_order_relaxed);
      changed = true;
    }
    if (!changed) return false;
    width_ = w;
    height_ = h;
    format_ = format;
    latest_ = std::make_shared<RevealFrame>(std::move(next_));
    return true;
  }
 private:
  const RevealTarget target_;
  int width_ = 0, height_ = 0;
  uint32_t format_ = 0;
  RevealFrame next_;
  std::shared_ptr<const RevealFrame> latest_;
};

}  // namespace desk3d
