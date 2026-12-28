/* desk_see_through.h — what is seen through a translucent window in Full 3D.

   Full 3D shifts one picture, the screen as KWin composed it, and each point has one depth. Behind a translucent window the
   desktop's icons take the window's depth, and an icon that crosses the window's edge splits in two. KWin blends the encoded
   values, so of the picture `a - (1 - alpha) * c` is the window alone, with `c` the desktop's own window (wallpaper and
   icons). MEASURED on 2026-12-21 in a separate KWin 6.8.4: less than 0.4/255 rms of the icons left, with the application's
   alpha, the window's opacity and both; window streams bring both in their alpha, and premultiplied colour. The weave moves
   that share to the desktop's depth, which only needs `c` and 1 - alpha: this header makes the map.

   The equation does not hold where KWin blurs what is behind (it would leave a negative ghost), where another window is in
   between or where a colour conversion comes after the blend. So it is CHECKED, by tiles, on pictures of the three streams,
   and only the tiles where the desktop's detail is in the screen with the expected strength are corrected.

   Pure. Test: tools/prueba_desk3d.cpp */
#pragma once

#include "desk3d.h"

#include <cstring>
#include <memory>

namespace desk3d {

constexpr int kSeeTile = 32;            /* side of a tile, in points of the map */
constexpr uint8_t kSeeOpaque = 253;     /* reserve shares 0..2 for coverage, including an opaque frame */
constexpr uint8_t kSeeBlocked = 0, kSeeBare = 1, kSeeSingle = 2;
constexpr double kSeeShare = 0.004;     /* less than this part of a window is its rounded corners */
constexpr int kSeeStep = 2;              /* how far apart are the two points whose step is compared */
constexpr double kSeeDetail = 150.0;     /* the desktop's steps squared, added up over a tile: with less the rounding is over 0.08 of the gain */
constexpr int kSeeWindows = 4;

/* a picture of a stream, B G R A with premultiplied colour, shrunk with a box filter */
struct SeePicture {
  int w = 0, h = 0;
  std::vector<uint8_t> px;
  bool valid() const { return w > 0 && h > 0 && px.size() == (size_t)w * h * 4; }
};

/* `format`: the capture's fourcc, B G R x or R G B x in memory (capture.cpp gives both kinds, with alpha or not, one name) */
inline bool seePicture(const uint8_t *px, int w, int h, int stride, uint32_t format, int k, SeePicture &out) {
  constexpr uint32_t bgra = 0x34325241u, bgrx = 0x34325258u, rgba = 0x34324241u, rgbx = 0x34324258u;
  const bool bgr = format == bgra || format == bgrx;
  if ((!bgr && format != rgba && format != rgbx) || !px || k < 1 || w < k || h < k || stride < w * 4) return false;
  out.w = w / k, out.h = h / k;
  out.px.resize((size_t)out.w * out.h * 4);
  const int r = bgr ? 2 : 0, b = bgr ? 0 : 2, round = k * k / 2, area = k * k;
  for (int y = 0; y < out.h; ++y) {
    uint8_t *dst = &out.px[(size_t)y * out.w * 4];
    if (k == 1 && bgr) {
      std::memcpy(dst, px + (size_t)y * stride, (size_t)out.w * 4);
      continue;
    }
    for (int x = 0; x < out.w; ++x, dst += 4) {
      int sum[4] = {round, round, round, round};
      for (int j = 0; j < k; ++j) {
        const uint8_t *src = px + (size_t)(y * k + j) * stride + (size_t)x * k * 4;
        for (int i = 0; i < k; ++i, src += 4) sum[0] += src[b], sum[1] += src[1], sum[2] += src[r], sum[3] += src[3];
      }
      for (int c = 0; c < 4; ++c) dst[c] = (uint8_t)(sum[c] / area);
    }
  }
  return true;
}

// One small video sample fits in a single upload beside the ordinary desktop.
// Keep the native aspect, including the last row/column of an odd-sized output.
struct SeeVideoPicture {
  SeePicture image;
  double at = 0.0;
  std::shared_ptr<const SeePicture> soft;
};
struct SeeVideo {
  std::shared_ptr<const SeeVideoPicture> latest;   // atomic_load/store, single producer
};
// Read straight from the borrowed PipeWire image. Its rows can have padding and
// its byte order need not match our BGRA texture. Keep no pointer past the callback.
inline SeePicture videoSample(const uint8_t *px, int w, int h, int stride, uint32_t format) {
  const bool bgr = format == 0x34325241u || format == 0x34325258u;
  if (!px || w <= 0 || h <= 0 || stride < 4LL*w ||
      (!bgr && format != 0x34324241u && format != 0x34324258u)) return {};
  const double ratio = std::max({1.0, w / 960.0, h / 540.0});
  SeePicture out;
  out.w = std::max(1, int(std::lround(w / ratio)));
  out.h = std::max(1, int(std::lround(h / ratio)));
  out.px.resize((size_t)out.w * out.h * 4);
  const bool filter = ratio >= 2.0;
  // At 4K this is an exact 4:1 reduction. Hoist division out of the inner loop.
  int columns[960];
  for (int x = 0; x < out.w; ++x)
    columns[x] = int((2LL*x+1)*w/(2*out.w) - int(filter))*4;
  for (int y = 0; y < out.h; ++y) {
    const int sy = int((2LL*y+1)*h/(2*out.h)) - int(filter);
    const uint8_t *line = px + (size_t)sy*stride;
    uint8_t *q = &out.px[(size_t)y*out.w*4];
    for (int x = 0; x < out.w; ++x, q += 4) {
      const uint8_t *a = line + columns[x];
      if (!filter) std::memcpy(q, a, 4);
      else {
        const uint8_t *b = a + stride;
        for (int c = 0; c < 4; ++c) q[c] = (uint8_t)((a[c]+a[c+4]+b[c]+b[c+4]+2)/4);
      }
      if (!bgr) std::swap(q[0],q[2]);
    }
  }
  return out;
}
inline SeePicture videoSample(const SeePicture &src) {
  return src.valid() ? videoSample(src.px.data(), src.w, src.h, src.w*4, 0x34325241u) : SeePicture{};
}

// Only for glass: match the aspect and sample identical cells in the native
// desktop and the small video feed. 160x90 is 57,600 bytes even at 4K.
// This runs on the capture side on a new picture, never per eye or refresh.
inline std::shared_ptr<const SeePicture> glassSample(const SeePicture &src) {
  if (!src.valid()) return {};
  const double scale = std::max({1.0, src.w/160.0, src.h/90.0});
  auto out = std::make_shared<SeePicture>();
  out->w = std::max(1, int(std::lround(src.w/scale)));
  out->h = std::max(1, int(std::lround(src.h/scale)));
  out->px.resize(size_t(out->w)*out->h*4);
  // A stratified 4x4 grid keeps work bounded, including on an ultrawide.
  int x4[160*4];
  for (int x=0; x<out->w*4; ++x) x4[x] = int((2LL*x+1)*src.w/(8*out->w))*4;
  for (int y=0; y<out->h; ++y) {
    const uint8_t *rows[4];
    for (int i=0; i<4; ++i) rows[i] = src.px.data()+((8LL*y+2*i+1)*src.h/(8*out->h))*src.w*4;
    for (int x=0; x<out->w; ++x) {
      int sum[3] = {8,8,8};
      for (const auto *row : rows)
        for (int i=0; i<4; ++i) {
          const auto *p = row+x4[4*x+i];
          for (int c=0; c<3; ++c) sum[c] += p[c];
        }
      auto *dst = out->px.data()+4*(y*out->w+x);
      for (int c=0; c<3; ++c) dst[c] = uint8_t(sum[c]/16);
      dst[3] = 255;
    }
  }
  // Prefilter once at low resolution. The fourth channel carries the
  // local colour range AFTER blur, so aliasing a small bright dot does
  // not turn an entire uniform surface into a moving patch.
  const int w = out->w, h = out->h;
  auto &pix = out->px;
  const auto low = pix;
  for (int y=0; y<h; ++y) {
    const int up = y ? -4*w : 0, down = y+1<h ? 4*w : 0;
    for (int x=0; x<w; ++x) {
      const int left = x ? -4 : 0, right = x+1<w ? 4 : 0;
      for (int c=0; c<3; ++c) {
        const int i = 4*(y*w+x)+c;
        const auto row = [&](int d) { return low[i+d+left]+2*low[i+d]+low[i+d+right]; };
        pix[i] = uint8_t((row(up)+2*row(0)+row(down)+8)/16);
      }
    }
  }
  for (int y=0; y<h; ++y) {
    const int up = y ? -4*w : 0, down = y+1<h ? 4*w : 0;
    for (int x=0; x<w; ++x) {
      const int left = x ? -4 : 0, right = x+1<w ? 4 : 0;
      int range = 0;
      for (int c=0; c<3; ++c) {
        const auto *p = &pix[4*(y*w+x)+c];
        const auto lo = std::min({p[0],p[left],p[right],p[up],p[down]});
        const auto hi = std::max({p[0],p[left],p[right],p[up],p[down]});
        range = std::max(range,int(hi)-lo);
      }
      const float t = std::clamp((range-10)/24.0f,0.0f,1.0f);
      pix[4*(y*w+x)+3] = uint8_t(t*t*(3-2*t)*255+0.5f);
    }
  }
  return out;
}

// Reserve one of every sixteen R codes for 16 levels of glass. Sharp alpha
// needs at most one count of adjustment, with 0/1/2 and pure 255 unchanged.
// Both render passes and the window-local drag mask use the same encoding.
inline uint8_t seeCoverage(int part, bool soft) {
  if (soft) return uint8_t(4+16*std::clamp((part-4)/8,0,15));
  return uint8_t(part+((part & 15)==4));
}

// Retry only a missing first frame. A still Plasma desktop can legitimately
// send one picture and then stay quiet for the whole session.
struct DesktopStartup {
  double due = 0;
  int failures = 0;
  bool expired(double now, double opened, bool received) const {
    return !received && now - opened >= 3.0;
  }
  void defer(double now) {
    due = now + std::min(30, 1 << std::min(failures, 5));
    if (failures < 6) ++failures;
  }
};

// Keep the sharp reference at 2 Hz while motion is present. If playback stops
// between references, ask once for the actual final desktop, including icons.
struct SeeSampleClock {
  double fullAt = -1, latestAt = -1;
  bool native(double t, bool moving) const {
    return !moving || fullAt < 0 || t - fullAt >= 0.499;
  }
  void note(double t, bool full) {
    latestAt = t;
    if (full) fullAt = t;
  }
  bool needsFinal(double t) const { return latestAt > fullAt && t - latestAt > 0.65; }
};

/* the part of a window that lets something be seen */
inline double seeThroughShare(const SeePicture &p) {
  if (!p.valid()) return 0.0;
  size_t open = 0;
  for (size_t k = 3; k < p.px.size(); k += 4) open += p.px[k] < kSeeOpaque;
  return (double)open / ((double)p.w * p.h);
}
inline bool sameAlpha(const SeePicture &a, const SeePicture &b) {
  if (a.w != b.w || a.h != b.h || a.px.size() != b.px.size()) return false;
  for (size_t k = 3; k < a.px.size(); k += 4)
    if (std::abs(a.px[k] - b.px[k]) > 1) return false;
  return true;
}

// Fractional scale can round each side of a panel independently. Make
// the alpha cover the exact physical endpoints used for seeOwners. A 1-2
// pixel mismatch is not a reason to leave a stale bottom or right row.
inline bool fitPanel(SeePicture &p, const Window &v, const Display &screen,int w,int h) {
  if (!p.valid() || screen.w<=0 || screen.h<=0) return false;
  const auto span = [](int pos,int length,int pixels,int logical) {
    return int(std::lround(double(pos+length)*pixels/logical)-std::lround(double(pos)*pixels/logical));
  };
  const int pw=span(v.x-screen.x,v.w,w,screen.w), ph=span(v.y-screen.y,v.h,h,screen.h);
  if (pw<=0 || ph<=0 || std::abs(pw-p.w)>2 || std::abs(ph-p.h)>2) return false;
  if (pw==p.w && ph==p.h) return true;
  SeePicture aligned{pw,ph,std::vector<uint8_t>(size_t(pw)*ph*4)};
  std::vector<int> columns(pw);
  for(int x=0;x<pw;++x) columns[x]=int((2LL*x+1)*p.w/(2*pw))*4;
  for(int y=0;y<ph;++y) {
    const auto *src=p.px.data()+size_t((2LL*y+1)*p.h/(2*ph))*p.w*4;
    auto *dst=aligned.px.data()+size_t(y)*pw*4;
    if(pw==p.w) std::memcpy(dst,src,size_t(pw)*4);
    else for(int x=0;x<pw;++x) std::memcpy(dst+x*4,src+columns[x],4);
  }
  p=std::move(aligned);
  return true;
}

// A detached decoration can have only a few transparent rows. It can be
// smaller than kSeeShare and split between two tiles with <100 samples each.
// Locate a narrow opening bounded by solid material, not a corner or shadow.
struct TitleGap {
  int start = 0, end = 0;
  bool contains(int y) const { return y >= start && y < end; }
};
inline TitleGap titleGap(const SeePicture &p, bool floatingGuest = false) {
  if (!p.valid() || p.w < 96 || p.h < 36) return {};
  const int last = std::min(p.h - 1, 240), left = p.w / 10, right = p.w - left;
  int top = -1, solid = 0;
  // The edge of a detached decoration can have a one- or two-row
  // antialiased/shadowed transition at fractional scale. Require an actual
  // opening first, then include only intermediate rows with a denser edge.
  const auto strength = [&](int y) {
    int sum = 0;
    for (int x = left; x < right; x += 4) sum += p.px[((size_t)y*p.w+x)*4+3];
    return sum / ((right-left+3)/4);
  };
  const auto edge = [&](int y, int step) {
    for (int n = 0; n < 2 && y+step >= 0 && y+step < p.h; ++n) {
      const int a = strength(y);
      if (a > 200 || strength(y+step) <= a+12) break;
      y += step;
    }
    return y;
  };
  for (int y = 0; y <= last; ++y) {
    int open = 0, dense = 0;
    for (int x = left; x < right; x += 4) {
      const auto a = p.px[((size_t)y * p.w + x)*4+3];
      // A Plasma preset can leave only 30% opacity on BOTH sides of
      // the opening. Require a clear core, not another tinted band.
      open += a <= (floatingGuest ? 32 : 112);
      dense += a >= (floatingGuest ? 64 : 136);
    }
    const int samples = (right - left + 3) / 4;
    if (open * 5 >= samples * 4 && y >= 8 && solid >= 5) {
      if (top < 0) top = y;
      continue;
    }
    if (top >= 0) {
      if (y - top <= 32 && dense * 5 >= samples * 3)
        return {edge(top-1, -1)+1, edge(y, 1)};
      if (y - top > 32 || (y > top + 1 && open == 0)) top = -1, solid = 0;
    }
    if (dense * 5 >= samples * 3) ++solid;
    else if (top < 0 && !open) solid = 0;
  }
  return {};
}

/* What was found in each tile of a window. Text that scrolls between the three pictures can spoil a check, and blur spoils
   them all: a good check is believed at once, and it takes two bad ones in a row to take it back. */
struct SeeVerdict {
  static constexpr int8_t kUnknown = -100;
  int cols = 0, rows = 0;
  std::vector<int8_t> score;
  std::vector<uint8_t> soft;
  void fit(int w, int h) {
    const int c = (w + kSeeTile - 1) / kSeeTile, r = (h + kSeeTile - 1) / kSeeTile;
    if (c == cols && r == rows) return;
    cols = c, rows = r, score.assign((size_t)c * r, kUnknown);
    soft.assign(score.size(), 0);
  }
  void tell(int tile, bool good, bool lowPass = false) {
    if (soft.size() != score.size()) soft.assign(score.size(), 0);
    auto &b = soft[(size_t)tile];
    b = lowPass ? uint8_t(std::min(2, b+1)) : 0;
    int8_t &s = score[(size_t)tile];
    if (good) s = 2;
    else s = s == kUnknown ? 0 : (int8_t)std::max(0, s - 1);
  }
  int count(bool good) const {
    return (int)std::count_if(score.begin(), score.end(), [&](int8_t s) { return s != kUnknown && (s > 0) == good; });
  }
  /* which tiles are corrected: a tile with nothing behind to judge by takes the answer of the nearest one that had it */
  std::vector<uint8_t> usable(bool glass = false, bool localOnly = false) const {
    std::vector<uint8_t> out(score.size(), 0);
    std::vector<int> queue;
    std::vector<uint8_t> known(score.size(), 0);
    for (size_t i = 0; i < score.size(); ++i)
      if (score[i] != kUnknown) known[i] = 1, out[i] = score[i] > 0 ? 1 :
          glass && i < soft.size() && soft[i] >= 2 ? 2 : 0, queue.push_back((int)i);
    // Do not extrapolate a verified title or glass tile throughout an
    // untested Windows client. Leave a single tile of slack for motion.
    const size_t measured = queue.size();
    for (size_t at = 0; at < queue.size(); ++at) {
      if (at >= measured && (localOnly || out[queue[at]] == 2)) continue;
      const int i = queue[at], x = i % cols, y = i / cols;
      const int next[4][2] = {{x - 1, y}, {x + 1, y}, {x, y - 1}, {x, y + 1}};
      for (const auto &n : next) {
        if (n[0] < 0 || n[1] < 0 || n[0] >= cols || n[1] >= rows) continue;
        const size_t j = (size_t)n[1] * cols + n[0];
        if (known[j]) continue;
        known[j] = 1, out[j] = out[(size_t)i], queue.push_back((int)j);
      }
    }
    return out;
  }
};

/* Who is over the desktop at each point: 0 nobody, 1 + its place in the stack when it is alone, 255 when there are several or
   something that is not looked through (a panel, a menu). What is seen through two windows is not the desktop alone. */
inline std::vector<uint8_t> seeOwners(const std::vector<Window> &stack, const std::vector<Window> &blocked, const Display &screen, int w, int h,
                                       bool allowFixed = false) {
  std::vector<uint8_t> out((size_t)std::max(0, w) * (size_t)std::max(0, h), 0);
  if (out.empty() || screen.w <= 0 || screen.h <= 0) return out;
  const auto stamp = [&](const Window &v, uint8_t id) {
    if (v.w <= 0 || v.h <= 0) return;
    // Round the two endpoints separately, just like the origin of the captured window.
    const auto edge = [id](double p, int limit, bool end) {
      const double v = id != 255 ? std::round(p) : end ? std::ceil(p - 1e-6) : std::floor(p + 1e-6);
      return std::clamp((int)v, 0, limit);
    };
    const int x0 = edge((double)(v.x - screen.x) * w / screen.w, w, false);
    const int x1 = edge((double)(v.x + v.w - screen.x) * w / screen.w, w, true);
    const int y0 = edge((double)(v.y - screen.y) * h / screen.h, h, false);
    const int y1 = edge((double)(v.y + v.h - screen.y) * h / screen.h, h, true);
    for (int y = y0; y < y1; ++y)
      for (uint8_t *p = &out[(size_t)y * w] + x0, *end = p + std::max(0, x1 - x0); p < end; ++p) *p = *p || id == 255 ? 255 : id;
  };
  for (size_t i = 0; i < stack.size(); ++i) stamp(stack[i], (!allowFixed && stack[i].above) || stack[i].flat || stack[i].dodges || i >= 254 ? 255 : (uint8_t)(i + 1));
  for (const Window &v : blocked) stamp(v, 255);
  return out;
}

/* A gap can expose the desktop even if the window itself is fully opaque. Skip the stream when
   only blocked surfaces touch the desktop, or the desktop is completely covered. */
inline bool hasDesktopEdge(const std::vector<uint8_t> &owners, int w, int h) {
  if (w <= 0 || h <= 0 || owners.size() != (size_t)w * h) return false;
  const auto edge = [](uint8_t a, uint8_t b) { return (a == 0) != (b == 0) && a != 255 && b != 255; };
  for (int y = 0; y < h; ++y) {
    const uint8_t *line = owners.data() + (size_t)y * w;
    for (int x = 0; x < w; ++x)
      if ((x && edge(line[x - 1], line[x])) || (y && edge(line[x - w], line[x]))) return true;
  }
  return false;
}

/* where a window's picture starts in the map */
inline std::array<int, 2> seeOrigin(const Window &v, const Display &screen, int w, int h) {
  return {(int)std::lround((double)(v.x - screen.x) * w / screen.w), (int)std::lround((double)(v.y - screen.y) * h / screen.h)};
}

/* The check: in each tile where only this window (`id`) is over the desktop, how much of the desktop's detail is in what the
   screen has besides the window. 1 = blended as it is; 0 = blurred, or it is not the desktop. The detail is the step between
   two points close by where the window lets the same through. Taking each point on its own, a blurred window passed at its
   letters and where its transparency changes: there the desktop's part does change, blurred or not (seen at 4K, with the
   water's texture embossed over the blur). A smooth slope passed as well, since blur leaves it as it was. */
inline void judgeSeeThrough(const SeePicture &screen, const SeePicture &desktop, const SeePicture &window, std::array<int, 2> at,
                            const std::vector<uint8_t> &owners, uint8_t id, SeeVerdict &verdict,
                            const std::vector<uint8_t> &moving = {}, TitleGap gap = {}, bool guest = false) {
  verdict.fit(window.w, window.h);
  if (!screen.valid() || !desktop.valid() || !window.valid() || screen.w != desktop.w || screen.h != desktop.h ||
      owners.size() != (size_t)screen.w * screen.h || (!moving.empty() && moving.size() != owners.size())) return;
  struct Point { double left = 0, wanted = 0, light = 0; int alpha = -1; };
  const auto light = [](const uint8_t *p) { return 0.114 * p[0] + 0.587 * p[1] + 0.299 * p[2]; };
  std::vector<Point> points((size_t)kSeeTile * kSeeTile);
  for (int tile = 0; tile < verdict.cols * verdict.rows; ++tile) {
    const int tx = tile % verdict.cols * kSeeTile, ty = tile / verdict.cols * kSeeTile;
    double n = 0, r = 0, e = 0;
    int videoPixels = 0;
    for (int y = 0; y < kSeeTile; ++y)
      for (int x = 0; x < kSeeTile; ++x) {
        Point &q = points[(size_t)y * kSeeTile + x];
        q.alpha = -1;
        const int wx = tx + x, wy = ty + y, sx = wx + at[0], sy = wy + at[1];
        if (gap.contains(wy) || wx >= window.w || wy >= window.h || sx < 0 || sy < 0 || sx >= screen.w || sy >= screen.h) continue;
        const size_t s = (size_t)sy * screen.w + sx;
        const uint8_t *b = &window.px[((size_t)wy * window.w + wx) * 4];
        if (owners[s] != id || b[3] >= kSeeOpaque) continue;
        if (!moving.empty() && moving[s]) { ++videoPixels; continue; }
        q.alpha = b[3], q.light = light(&desktop.px[s * 4]);
        q.left = light(&screen.px[s * 4]) - light(b), q.wanted = (255 - b[3]) / 255.0 * q.light;
        n += 1, r += q.left, e += q.wanted;
      }
    if (n < 100 || (guest && videoPixels >= 36)) {
      // No usable stationary detail on a video wallpaper. Compare low
      // frequencies only. Two independent consistent views are required
      // and can authorize only a blurred delta, never sharp reconstruction.
      if (videoPixels >= 36) {
        int samples=0, close=0;
        double residual=0;
        for(int y=ty+1;y<std::min(ty+kSeeTile,window.h);y+=3) {
          const int sy=y+at[1];
          if (gap.contains(y)||sy<0||sy>=screen.h) continue;
          for(int x=tx+1;x<std::min(tx+kSeeTile,window.w);x+=3) {
            const int sx=x+at[0];
            if(sx<0||sx>=screen.w) continue;
            size_t index=size_t(sy)*screen.w+sx;
            const auto *pixel=window.px.data()+4*(size_t(y)*window.w+x);
            if(!moving[index] || owners[index]!=id || pixel[3]<24 || pixel[3]>235) continue;
            double d=light(&screen.px[4*index])-light(pixel)-(255-pixel[3])/255.0*light(&desktop.px[4*index]);
            residual+=d;
            ++samples;
            close+=std::abs(d)<15;
          }
        }
        // A still icon in a corner must not classify the moving part of
        // the same Windows pane as sharp. Require local video evidence.
        if(samples>=36) {
          verdict.tell(tile,false,close*4>=samples*3 && std::abs(residual)<6*samples);
          continue;
        }
      }
      if (n < 100) continue;
    }
    double ee = 0, re = 0;
    for (int y = 0; y < kSeeTile; ++y)
      for (int x = 0; x < kSeeTile; ++x) {
        const Point &q = points[(size_t)y * kSeeTile + x];
        if (q.alpha < 0) continue;
        for (const int next : {x + kSeeStep < kSeeTile ? kSeeStep : 0, y + kSeeStep < kSeeTile ? kSeeStep * kSeeTile : 0}) {
          const Point &o = points[(size_t)y * kSeeTile + x + next];
          if (!next || o.alpha < 0 || std::abs(o.alpha - q.alpha) > 1) continue;
          const double step = (255 - q.alpha) / 255.0 * (o.light - q.light);
          ee += step * step, re += step * (o.left - q.left);
        }
      }
    if (ee < kSeeDetail) {
      // Flat video frames cannot prove sharp detail. In integrated windows
      // compare native, premultiplied glass against the observed desktop.
      // Two agreements can authorize only a blurred motion delta. Reject
      // errors of opposite signs even if they cancel in the mean.
      if (guest) {
        int samples=0, close=0;
        double residual=0;
        for (const auto &q:points) if (q.alpha>=24 && q.alpha<=235) {
          const double d=q.left-q.wanted;
          residual+=d;
          close+=std::abs(d)<9;
          ++samples;
        }
        if (samples>=100)
          verdict.tell(tile,false,close*5>=samples*4 && std::abs(residual)<4*samples);
      }
      continue;
    }
    // Blur keeps a tile's mean luminance but suppresses fine texture.
    // Require two consistent measurements. A failed check alone is not glass.
    const double gain = re/ee, bias = std::fabs(r-e)/n;
    verdict.tell(tile, std::fabs(gain-1.0) < 0.25 && bias < 4.0,
                 gain >= -0.18 && gain <= 0.48 && bias < 7.0);
  }
}

/* Plasma can play a movie under stationary icons. A desktop-wide timeout made the icons
   switch planes every time the stream reopened. Exclude just the pixels changing in RGB.
   A pixel must settle for two seconds before reuse. Ignore padding/alpha and small codec noise.
   The clock is in tenths of a second, so a late capture cannot count as several observations. */
struct SeeMotion {
  static constexpr double kStill = 2.0;
  static constexpr uint8_t kHold = 20;
  static constexpr uint8_t kMovingBit = 128;   // G below it always fits: kBackdropNear is 0.36
  static_assert(kBackdropNear * 255.0 + 0.5 < kMovingBit);
  std::vector<uint8_t> moving;
  double opened = 0, last = 0;
  size_t count = 0;

  void start(double t, size_t size) {
    opened = last = t;
    moving.assign(size, 0);
    count = 0;
  }
  bool shown(double t) const { return t - opened >= kStill; }
  void update(double t, const SeePicture &old, const SeePicture &now) {
    if (!now.valid() || !old.valid() || now.w != old.w || now.h != old.h || moving.size() != now.px.size() / 4) {
      start(t, now.px.size() / 4);
      return;
    }
    const int elapsed = std::clamp(int(std::floor((t - opened) * 10) - std::floor((last - opened) * 10)), 0, int(kHold));
    last = t;
    count = 0;
    for (size_t i = 0; i < moving.size(); ++i) {
      const uint8_t *a = &old.px[4*i], *b = &now.px[4*i];
      const int diff = std::max({std::abs(a[0] - b[0]), std::abs(a[1] - b[1]), std::abs(a[2] - b[2])});
      moving[i] = diff > 6 ? kHold : (uint8_t)std::max(0, int(moving[i]) - elapsed);
      count += moving[i] != 0;
    }
  }
  // PipeWire sends no more frames when the desktop is still.
  bool settle(double t) {
    if (!count || t - last < kStill) return false;
    std::fill(moving.begin(), moving.end(), 0);
    count = 0;
    return true;
  }
};

/* one translucent window, ready to be painted */
struct SeeWindow {
  uint8_t id = 0;   /* as in seeOwners */
  std::array<int, 2> at{};
  const SeePicture *picture = nullptr;
  std::vector<uint8_t> usable;
  int cols = 0;
  bool focused = false;
  TitleGap gap{};
  bool dock = false, guest = false;
};

// Material confidence, in window coordinates. A 32 px failed measurement
// between two pieces of the same translucent material should not leave a
// stationary square inside a moving tint. Never invent a sharp share here.
struct GlassField {
  int cols = 0, rows = 0;
  std::vector<uint8_t> cover, interior, repairedRows;
  int bridges = 0;

  explicit GlassField(const SeeWindow &v) {
    if (!v.picture || !v.picture->valid() || v.cols <= 0 ||
        std::find(v.usable.begin(),v.usable.end(),2) == v.usable.end()) return;
    const auto &pic = *v.picture;
    cols = v.cols;
    rows = (pic.h+kSeeTile-1)/kSeeTile;
    if (v.usable.size() < size_t(cols)*rows) { cols = rows = 0; return; }
    cover.resize(size_t(cols)*rows);
    repairedRows.resize(rows);
    // Compare premultiplied tint AND opacity, excluding text, buttons and
    // the clear opening. Only sample candidates flanked on opposite sides.
    const auto material = [&](int i) {
      const int x0 = i%cols*kSeeTile, y0 = i/cols*kSeeTile;
      std::array<int,4> sum{};
      int n=0;
      for (int y=y0+2; y<std::min(y0+kSeeTile,pic.h); y+=4) {
        if (v.gap.contains(y)) continue;
        for (int x=x0+2; x<std::min(x0+kSeeTile,pic.w); x+=4) {
          const auto *p = &pic.px[4*(size_t(y)*pic.w+x)];
          if (p[3]<8 || p[3]>=kSeeOpaque) continue;
          for (int c=0;c<4;++c) sum[c]+=p[c];
          ++n;
        }
      }
      if (n<6) return std::array<int,4>{};
      for (int &a:sum) a=(a+n/2)/n;
      return sum;
    };
    for (int y=0; y<rows; ++y) for (int x=0; x<cols; ++x) {
      const int i=y*cols+x;
      if (v.usable[i]==2) { cover[i]=1; continue; }
      if (v.usable[i]!=0) continue; // keep a verified sharp tile intact
      // Read the original evidence only. A repaired tile cannot justify
      // another repair further along this row or column.
      const bool across=x && x+1<cols && v.usable[i-1]==2 && v.usable[i+1]==2;
      const bool along=y && y+1<rows && v.usable[i-cols]==2 && v.usable[i+cols]==2;
      if (!across && !along) continue;
      const auto centre=material(i);
      const auto matches=[&](int other) {
        const auto m=material(other);
        if (!m[3] || std::abs(m[3]-centre[3])>12) return false;
        for (int c=0;c<3;++c) if (std::abs(m[c]-centre[c])>9) return false;
        return true;
      };
      if (centre[3] && ((across && matches(i-1) && matches(i+1)) ||
                        (along && matches(i-cols) && matches(i+cols)))) {
        cover[i]=1;
        ++bridges;
        repairedRows[y]=1;
      }
    }
    // The weight is constant in most tiles. Calculate it per pixel only
    // near a boundary. Empty rows are skipped even with repairs elsewhere.
    interior=cover;
    for (int y=0; y<rows; ++y) for (int x=0; x<cols; ++x) {
      int i=y*cols+x;
      if (cover[i]) continue;
      for (int dy=std::max(y-1,0);dy<=std::min(y+1,rows-1);++dy)
        for (int dx=std::max(x-1,0);dx<=std::min(x+1,cols-1);++dx)
          interior[dy*cols+dx]=0;
    }
  }

  // Interpolate confidence between tile centres, never alpha or colour.
  // Half confidence at an unsupported boundary fades to zero on the
  // supported side. There is no extension over a control or outside glass.
  int share(int x,int y,size_t tile,int amount) const {
    if (tile>=cover.size() || !cover[tile]) return 0;
    if (interior[tile]) return amount;
    const int i=int(tile);
    const int fx=2*(x%kSeeTile)+1-kSeeTile, fy=2*(y%kSeeTile)+1-kSeeTile;
    const int rx=fx<0 ? (x<kSeeTile ? 0 : -1) : (x/kSeeTile+1<cols ? 1 : 0);
    const int ry=fy<0 ? (y<kSeeTile ? 0 : -cols) : (y/kSeeTile+1<rows ? cols : 0);
    if (cover[i+rx] && cover[i+ry] && cover[i+rx+ry]) return amount;
    constexpr int d=2*kSeeTile;
    const int a=std::abs(fx), b=std::abs(fy);
    const int weighted=(d-b)*(d-a+a*cover[i+rx])+b*((d-a)*cover[i+ry]+a*cover[i+rx+ry]);
    // All interior shares saturate at 128 in seeCoverage. Apply the fade
    // to the representable range to keep the ramp smooth even at low alpha.
    constexpr int half=d*d/2, span=d*d*3/8;
    const int gain=std::clamp(weighted-half,0,span);
    return (std::min(128,amount)*gain+span/2)/span;
  }
};

// A window may cover another application rather than the desktop. Recover
// only low frequencies already visible through its glass. The colour of the
// foreground is premultiplied. No extra capture of the lower app is needed.
// Each coarse cell must be wholly enclosed by one ordered pair of surfaces.
struct UnderGlass {
  int W=0,H=0;
  struct Cell { uint8_t front=0,back=0; };
  std::vector<Cell> cells;
  std::shared_ptr<const SeePicture> image;
  void measure(const SeePicture &screen,const Display &display,const std::vector<Window> &stack,
               const std::vector<Window> &blocked,const std::map<std::string,double> &levels,
               const std::vector<SeeWindow> &windows) {
    cells.clear(); image.reset();
    const int w=screen.w,h=screen.h;
    const double scale=std::max({1.0,w/160.0,h/90.0});
    W=std::max(1,int(std::lround(w/scale)));
    H=std::max(1,int(std::lround(h/scale)));
    if (!screen.valid() || w<2*W || h<2*H || stack.size()<2 || stack.size()>254 ||
        display.w<=0 || display.h<=0 || windows.empty()) return;
    struct Box { int l,t,r,b,id; double z; };
    std::vector<Box> boxes;
    const auto add=[&](const Window &v,int id,double z) {
      if (v.w<=0 || v.h<=0) return;
      boxes.push_back({int(std::floor(double(v.x-display.x)*w/display.w)),int(std::floor(double(v.y-display.y)*h/display.h)),
        int(std::ceil(double(v.x+v.w-display.x)*w/display.w)),int(std::ceil(double(v.y+v.h-display.y)*h/display.h)),id,z});
    };
    std::array<const SeeWindow*,256> lookup{};
    for (const auto &v:windows) if (v.picture && v.picture->valid()) lookup[v.id]=&v;
    for (const auto &b:blocked) add(b,0,0);
    for (int i=int(stack.size())-1;i>=0;--i) {
      auto &a=stack[i];
      auto d=levels.find(a.uuid);
      const auto z=a.above ? kPlane : d==levels.end()?0:d->second;
      add(a,a.flat || a.dodges || !z ? 0 : i+1,z);
    }
    cells.resize(W*H);
    auto out=std::make_shared<SeePicture>();
    out->w=W; out->h=H; out->px.resize(4*W*H);
    int count=0;
    for(int y=0;y<H;++y) for(int x=0;x<W;++x) {
      int l=x*w/W,r=(x+1)*w/W,t=y*h/H,b=(y+1)*h/H;
      const Box *front=nullptr,*rear=nullptr;
      for (const auto &box:boxes) {
        if (box.r<=l || box.b<=t || box.l>=r || box.t>=b) continue;
        if (!box.id || box.l>l || box.r<r || box.t>t || box.b<b) break;
        if (front) { rear=&box; break; }
        if (!lookup[box.id]) break;
        front=&box;
      }
      if (!rear || front->z-rear->z<.02 || stack[rear->id-1].above) continue;
      const auto &v=*lookup[front->id];
      const auto &p=*v.picture;
      const int x0=l-v.at[0],y0=t-v.at[1];
      if (x0<0 || y0<0 || x0+r-l>p.w || y0+b-t>p.h) continue;
      int sum[3]{},weight=0,valid=0,invalid=0;
      for(int j=0;j<4;++j) for(int i=0;i<4;++i) {
        int sx=l+(2*i+1)*(r-l)/8,sy=t+(2*j+1)*(b-t)/8;
        const auto *a=p.px.data()+4*(size_t(sy-v.at[1])*p.w+sx-v.at[0]);
        if (v.gap.contains(sy-v.at[1]) || a[3]<24 || a[3]>235) continue;
        const auto *s=screen.px.data()+4*(size_t(sy)*w+sx);
        int share=255-a[3];
        bool ok=true;
        for(int k=0;k<3;++k) if (s[k]+4<a[k] || s[k]>a[k]+share+4) ok=false;
        if (!ok) { ++invalid; continue; }
        for(int k=0;k<3;++k) sum[k]+=std::clamp(s[k]-a[k],0,share);
        weight+=share; ++valid;
      }
      if (valid<8 || invalid>1 || weight<256) continue;
      int idx=y*W+x;
      cells[idx]={uint8_t(front->id),uint8_t(rear->id)};
      for(int k=0;k<3;++k) out->px[4*idx+k]=uint8_t((sum[k]*255+weight/2)/weight);
      out->px[4*idx+3]=uint8_t(std::lround(rear->z*255));
      ++count;
    }
    if (count) image=std::move(out);
  }

  // R remains blocked. Only G values between the relief and motion bit
  // encode an overlap. Preserve the real per-pixel opacity around controls.
  size_t paint(const std::vector<SeeWindow> &windows,int w,int h,std::vector<uint8_t> &rg) const {
    if (!image || cells.size()!=size_t(W)*H || rg.size()<size_t(w)*h*2) return 0;
    std::array<const SeeWindow*,256> lookup{};
    for (const auto &v:windows) if(v.picture && v.picture->valid()) lookup[v.id]=&v;
    size_t count=0;
    for(int y=1;y<H-1;++y) for(int x=1;x<W-1;++x) {
      int i=y*W+x;
      auto &a=cells[i];
      if (!a.front || !lookup[a.front]) continue;
      bool uniform=true;
      for (int j:{i-W-1,i-W,i-W+1,i-1,i+1,i+W-1,i+W,i+W+1})
        if (cells[j].front!=a.front || cells[j].back!=a.back) uniform=false;
      if (!uniform) continue;
      const auto &v=*lookup[a.front];
      const auto &p=*v.picture;
      int l=x*w/W,r=(x+1)*w/W,t=y*h/H,b=(y+1)*h/H;
      if (l<v.at[0] || t<v.at[1] || r>v.at[0]+p.w || b>v.at[1]+p.h) continue;
      for(int sy=t;sy<b;++sy) {
        if(v.gap.contains(sy-v.at[1])) continue;
        const auto *alpha=p.px.data()+4*(size_t(sy-v.at[1])*p.w+l-v.at[0])+3;
        auto *m=rg.data()+2*(size_t(sy)*w+l);
        for(int sx=l;sx<r;++sx,alpha+=4,m+=2) {
          if(m[0]!=kSeeBlocked || *alpha<24 || *alpha>235) continue;
          m[1]=uint8_t(93+std::min(34,(255-*alpha+3)/7));
          ++count;
        }
      }
    }
    return count;
  }
};

/* The desktop's own window, at the screen's full size, B G R A. `from`..`to`: the rows that changed since `previous`. */
struct SeeBackdrop {
  int from = 0, to = 0;
  uint64_t serial = 0, previous = 0;
  SeePicture picture;
};

/* RG8. R = 0 blocked, 1 bare desktop, 2 one window without verified transparency, 3..255
   verified share. Read coverage unfiltered in both shaders. G is the desktop's depth, even under a window. */
struct SeeThroughFrame {
  std::shared_ptr<const SeeBackdrop> backdrop;
  std::shared_ptr<SeeVideo> video;
  std::shared_ptr<const SeePicture> soft;
  size_t softCount = 0, tintCount = 0, rimCount = 0;
  std::shared_ptr<const SeePicture> under;
  size_t underCount = 0;
  int w = 0, h = 0;
  uint64_t mapSerial = 0; // independent of video and either glass image
  double seen = 0.0;   /* part of the screen that is corrected */
  std::vector<uint8_t> rg;
  // Optional rows of local coverage, two horizontal samples per RG texel.
  // A source point previously behind another window must be usable when
  // uncovered. Only the destination's original owners decide occlusion.
  size_t localCount = 0, dockCount = 0, guestCount = 0, guestGap = 0;
  int gapRows = 0;
  std::array<float,4> slit{}; // focused gap, native half-open coords in the anchor frame
  size_t rearPixels = 0, guestSoft = 0;
  unsigned glassBridges = 0;
  int uploadRows() const { return w > 0 ? (int)(rg.size() / (2u * w)) : 0; }
};

inline void paintSeeThrough(const std::vector<uint8_t> &owners, const std::vector<SeeWindow> &windows, int w, int h,
                            const std::vector<uint8_t> *ground, int gw, int gh, SeeThroughFrame &out,
                            const std::vector<uint8_t> &moving = {}) {
  out.w = w, out.h = h, out.seen = 0.0, out.localCount = 0, out.gapRows = 0, out.mapSerial=0;
  out.dockCount = out.guestCount = out.guestGap = out.softCount = 0;
  out.soft.reset();
  out.tintCount = out.rimCount = out.underCount = 0;
  out.under.reset();
  out.slit = {}, out.rearPixels = out.guestSoft = out.glassBridges = 0;
  out.rg.assign((size_t)w * h * 2, 0);
  if (w <= 0 || h <= 0 || owners.size() != (size_t)w * h || (!moving.empty() && moving.size() != owners.size())) return;
  const bool relief = ground && gw > 0 && gh > 0 && ground->size() == (size_t)gw * gh;
  const uint8_t plain = (uint8_t)std::lround(255.0 * kWallpaper);
  for (int y = 0; y < h; ++y) {
    const uint8_t *line = relief ? &(*ground)[(size_t)(y * gh / h) * gw] : nullptr;
    for (int x = 0; x < w; ++x) {
      const size_t i = (size_t)y * w + x;
      out.rg[2 * i] = !owners[i] ? kSeeBare : owners[i] == 255 ? kSeeBlocked : kSeeSingle;
      out.rg[2 * i + 1] = (line ? line[x * gw / w] : plain) | ((!moving.empty() && moving[i]) ? SeeMotion::kMovingBit : 0);
    }
  }
  size_t corrected = 0;
  for (const SeeWindow &v : windows) {
    if (!v.picture || !v.picture->valid() || v.cols <= 0) continue;
    const SeePicture &p = *v.picture;
    const GlassField glass(v);
    out.glassBridges += glass.bridges;
    uint8_t *local = nullptr;
    if (v.focused) {
      // Stop at the last useful tile or transparent title row. Always
      // reserve the final RG row for geometry, outside the alpha region.
      int last = v.gap.end;
      for (size_t i=v.usable.size(); i-- > 0;)
        if (v.usable[i]) { last = std::max(last, int(i/v.cols + 1)*kSeeTile); break; }
      const int rows = (std::min({h,p.h,last}) + 1)/2;
      out.rg.resize((size_t)w * (h + rows + 1) * 2, 0);
      local = out.rg.data() + (size_t)w * h * 2;
      out.gapRows = v.gap.end - v.gap.start;
    }
    const int x0 = local ? 0 : std::max(0, -v.at[0]), x1 = std::min(p.w, std::max(local ? w : 0, w - v.at[0]));
    const int y0 = local ? 0 : std::max(0, -v.at[1]);
    const int visibleRows = std::max(0,h-v.at[1]);
    const int localRows = local ? 2*(out.uploadRows()-h-1) : 0;
    const int y1 = std::min(p.h, std::max(localRows, visibleRows));
    for (int y = y0; y < y1; ++y) {
      const bool gap = v.gap.contains(y);
      const size_t first = size_t(y/kSeeTile)*v.cols;
      if (!gap && !v.dock && (glass.repairedRows.empty() || !glass.repairedRows[y/kSeeTile]) &&
          (first >= v.usable.size() ||
          std::none_of(v.usable.begin()+first, v.usable.begin()+std::min(v.usable.size(),first+v.cols),
                       [](uint8_t state){return state != 0;}))) continue;
      for (int x = x0; x < x1; ++x) {
        const uint8_t alpha = p.px[((size_t)y * p.w + x) * 4 + 3];
        if (alpha >= kSeeOpaque) continue;
        const size_t tile = (size_t)(y / kSeeTile) * v.cols + x / kSeeTile;
        // The opening is independent of blur on the title bar. Respect the
        // exact alpha of its pixels. Never expand it to the surrounding tile.
        const uint8_t kind = tile<v.usable.size() ? v.usable[tile] : 0;
        // A floating panel includes an exterior gutter. Its weak black
        // shadow has desktop detail even when the adjacent material is frosted.
        const auto *pixel=&p.px[((size_t)y*p.w+x)*4];
        const bool rim = v.dock && alpha<=18 && (!alpha ||
                         (std::max({pixel[0],pixel[1],pixel[2]})<=3 &&
                          std::min({x,y,p.w-1-x,p.h-1-y})<24));
        const bool soft = !gap && !rim && alpha && kind!=1 && !glass.cover.empty();
        int amount = 255-alpha;
        if (soft) {
          amount = glass.share(x,y,tile,amount);
          if (amount<4) continue;
        } else if (!(gap && alpha<=200) && !rim && !kind) continue;
        const uint8_t part = seeCoverage(amount,soft);
        if (soft && local && x < w && y < localRows && y < h) ++out.softCount;
        if (local && x < w && y < localRows && y < h) local[(size_t)y*w + x] = part, ++out.localCount;
        const int sx = x + v.at[0], sy = y + v.at[1];
        if (sx < 0 || sy < 0 || sx >= w || sy >= h) continue;
        const size_t s = (size_t)sy * w + sx;
        if (owners[s] != v.id) continue;
        // An empty margin needs no borrowed colour. It stays on the desktop
        // plane even if no fresh low-resolution motion sample is available.
        if (!out.video && !moving.empty() && moving[s] && !(rim && !alpha)) continue;
        if (rim) ++out.rimCount;
        if (kind==1 && !gap && alpha>=24) ++out.tintCount;
        // A transparent margin in a real dock has no UI at this pixel.
        // Let depth refinement take it back to the actual desktop.
        out.rg[s * 2] = v.dock && !alpha ? kSeeBare : part;
        ++corrected;
        if (soft && !local) ++out.softCount;
        if (v.dock) ++out.dockCount;
        if (v.guest) ++out.guestCount, out.guestGap += gap, out.guestSoft += soft;
      }
    }
  }
  out.seen = (double)corrected / ((double)w * h);
}

// Conservative vertical bound of buscaVista. With uncapped projection use
// the general path everywhere. Include the texel snapped at a bilinear cut.
inline std::array<int,2> slitBand(const std::array<float,4> &gap, const std::array<float,8> &drag,
                                  int height, float vertical, float nearPx, float farPx) {
  if (gap[2]<=gap[0] || gap[3]<=gap[1] || height<=0) return {};
  if (!(nearPx>0 && farPx>0)) return {0,height};
  const float dy = drag[2]>drag[0] ? drag[5]-drag[1] : 0;
  const float pad = std::ceil(std::abs(vertical)*std::max(nearPx,farPx))+2;
  if (!(pad<height)) return {0,height};
  return {std::clamp(int(std::floor(gap[1]+dy-pad)),0,height),
          std::clamp(int(std::ceil(gap[3]+dy+pad)),0,height)};
}

// Only the title opening ever queries this list. Reuse the composited source
// for visible detail and the existing reveal strip for hidden rows. One row
// of geometry in RG8 avoids a new capture or a second full-size owner map.
// Entries are front to back. A zero depth is a stop, including menu shadows.
inline void prepareSlit(const std::vector<Window> &stack, const std::vector<Window> &blocked, const Display &screen,
                        const std::map<std::string,double> &levels, const std::vector<SeeWindow> &windows,
                        SeeThroughFrame &out) {
  const int w = out.w, h = out.h;
  if (out.gapRows <= 0 || !out.localCount || screen.w <= 0 || screen.h <= 0 ||
      w < 8 || w > 65535 || h <= 0 || h > 65535 || out.uploadRows() <= h || out.slit[2] > out.slit[0]) return;
  const auto v = std::find_if(windows.begin(), windows.end(), [](const auto &x){ return x.focused; });
  if (v == windows.end() || !v->picture || !v->id || v->id > stack.size() || v->gap.start < 0 ||
      v->gap.start > 255 || v->gap.end > std::min({h,v->picture->h,2*(out.uploadRows()-h-1)})) return;
  const size_t top = v->id - 1;
  const auto front = levels.find(stack[top].uuid);
  if (!stack[top].active || front == levels.end()) return;
  std::vector<uint8_t> table(2*w);
  int n = 0;
  bool rear = false;
  const auto add = [&](const Window &win, double depth) {
    if (win.w <= 0 || win.h <= 0) return;
    const auto edge = [](double p, int limit, bool last) {
      return std::clamp(int(last ? std::ceil(p) : std::floor(p)),0,limit);
    };
    const int x0 = edge(double(win.x-screen.x)*w/screen.w,w,false);
    const int y0 = edge(double(win.y-screen.y)*h/screen.h,h,false);
    const int x1 = edge(double(win.x+win.w-screen.x)*w/screen.w,w,true);
    const int y1 = edge(double(win.y+win.h-screen.y)*h/screen.h,h,true);
    if (x0 >= x1 || y0 >= y1 || n >= 32 || 1 + 5*(n+1) > w) return;
    auto p = table.data()+2+10*n++;
    for (int a : {x0,y0,x1,y1}) *p++ = uint8_t(a), *p++ = uint8_t(a>>8);
    *p = uint8_t(std::lround(255.0*std::clamp(depth,0.0,1.0)));
    rear |= *p != 0;
  };
  for (const auto &b : blocked) add(b,0);
  for (size_t i=stack.size(); i-- > 0;) {
    if (i == top) continue;
    const auto &a = stack[i];
    const auto d = levels.find(a.uuid);
    add(a, i < top && !a.flat && !a.dodges && !a.above && d != levels.end() &&
           d->second+0.02 <= front->second ? d->second : 0.0);
  }
  if (!rear) return;
  const int l=v->at[0], r=l+std::min(w,v->picture->w), t=v->at[1]+v->gap.start, b=v->at[1]+v->gap.end;
  out.slit = {float(l),float(t),float(r),float(b)};
  table[0] = uint8_t(n), table[1] = uint8_t(v->gap.start);
  for (int y=std::max(t,0); y<std::min(h,b); ++y) {
    const auto *local = out.rg.data()+size_t(w)*2*h+size_t(y-v->at[1])*w;
    for (int x=std::max(0,l); x<std::min(w,r); ++x) {
      if (local[x-l] < 55 || out.rg[2*(size_t(w)*y+x)] != kSeeBlocked) continue;
      for (int k=0; k<n; ++k) {
        const auto *p=table.data()+2+10*k;
        const auto edge=[&](int a) { return int(p[2*a]) + 256*p[2*a+1]; };
        if (x<edge(0) || y<edge(1) || x>=edge(2) || y>=edge(3)) continue;
        out.rearPixels += p[8] != 0;
        break;
      }
    }
  }
  std::copy(table.begin(), table.end(), out.rg.end()-2*w);
}

}  // namespace desk3d
