#pragma once
#include "attract.h"
#include "vkui.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

// A transient, input-transparent title card on the game output only.
namespace gameintro {
constexpr double duration = 3.8;
inline float clamp01(float x) { return std::clamp(x, 0.f, 1.f); }
inline float ease(float x) { x = clamp01(x); return x*x*(3.f - 2.f*x); }

struct Motion {
  attract::Head head;
  double last = -1, blend = 0;
  float x = 0, y = 0, opacity = 1;
  void update(double t, bool animate, bool seen, const double cm[3]) {
    if (!animate) { x = y = 0; opacity = 1; return; }
    const double dt = std::clamp(t - last, 0., 0.08);
    last = t;
    head.follow(seen, cm[0], cm[1], cm[2], dt);
    blend += ((seen ? 1. : 0.) - blend) * (1. - std::exp(-dt * 9.));
    // A continuous, rounded path through four corner poses if tracking is idle.
    const double phase = 6.283185307 * t / duration;
    x = float(blend * head.x + (1.-blend) * 0.56 * std::tanh(1.8 * std::sin(phase)));
    y = float(blend * head.y - (1.-blend) * 0.56 * std::tanh(1.8 * std::cos(phase)));
    opacity = ease(float(t/0.34)) * ease(float((duration-t)/0.37));
  }
};
struct Cover {
  std::vector<uint8_t> rgba;
  int w = 0, h = 0;
  bool valid() const { return w > 0 && h > 0 && rgba.size() == size_t(w)*h*4; }
};
struct Card {
  int w = 0, h = 0, logicalW = 0, logicalH = 0;
  float cx = 0, cy = 0, cw = 0, ch = 0, paneCenter = 0;
  std::vector<uint32_t> pixels;
  Cover cover;
};
inline uint32_t argb(float r, float g, float b, float a) {
  const float k = 255.f * clamp01(a);
  return (uint32_t(k+.5f)<<24) | (uint32_t(clamp01(r)*k+.5f)<<16) |
         (uint32_t(clamp01(g)*k+.5f)<<8) | uint32_t(clamp01(b)*k+.5f);
}
inline uint32_t over(uint32_t dst, uint32_t src) {
  const unsigned inv = 256 - (src>>24) - ((src>>24)>>7);
  constexpr uint32_t mask = 0x00ff00ff;
  return src + ((((dst & mask)*inv)>>8)&mask) + ((((dst>>8)&mask)*inv)&~mask);
}
inline float rounded(float dx, float dy, float hw, float hh, float radius) {
  const float x = std::abs(dx)-hw+radius, y = std::abs(dy)-hh+radius;
  const float x0 = std::max(0.f,x), y0 = std::max(0.f,y);
  return std::min(0.f,std::max(x,y)) + std::sqrt(x0*x0 + y0*y0)-radius;
}
inline void blitText(Card &c, const Cover &text, int left, int top) {
  if (!text.valid()) return;
  for (int y = std::max(0,-top); y < std::min(text.h,c.h-top); ++y)
    for (int x = std::max(0,-left); x < std::min(text.w,c.w-left); ++x) {
      const auto *p = &text.rgba[4*(y*text.w+x)];
      auto &dst = c.pixels[(y+top)*c.w+x+left];
      // textImage already premultiplies glyph coverage.
      dst = over(dst, (uint32_t(p[3])<<24) | (p[0]<<16) | (p[1]<<8) | p[2]);
    }
}
// Project just the printed rectangle. Its title, mat and soft shadow stay still.
inline void paintCover(const Card &c, uint32_t *out, float turn, float nod) {
  if (!c.cover.valid()) return;
  const auto &im = c.cover;
  const float a = c.cw*.5f, b = c.ch*.5f;
  const float sx = c.cx+turn*a*.045f, sy = c.cy+nod*b*.035f;
  const float yaw = .23f*turn, pitch = .18f*nod;
  const float xcos = std::cos(yaw), ycos = std::cos(pitch), xsin = std::sin(yaw), ysin = std::sin(pitch);
  const float distance = 5.f*b;
  for (int j = std::max(0,int(sy-b*1.16f)); j < std::min(c.h,int(sy+b*1.16f+1)); ++j) {
    for (int i = std::max(0,int(sx-a*1.2f)); i < std::min(c.w,int(sx+a*1.2f+1)); ++i) {
      const float dx = i+.5f-sx, dy = j+.5f-sy;
      const float t = distance/(distance+dx*xsin/xcos-dy*ysin/(xcos*ycos));
      const float y = dy*t/ycos, x = (dx*t-y*xsin*ysin)/xcos;
      const float d = rounded(x,y,a,b,b*.058f);
      if (d >= .5f) continue;
      const float u = std::clamp((x/a+1.f)*.5f*im.w-.5f,0.f,float(im.w-1));
      const float v = std::clamp((y/b+1.f)*.5f*im.h-.5f,0.f,float(im.h-1));
      const int x0 = int(u), y0 = int(v), x1 = std::min(x0+1,im.w-1), y1 = std::min(y0+1,im.h-1);
      auto channel = [&](int k) {
        auto at = [&](int px, int py) { return float(im.rgba[(py*im.w+px)*4+k]); };
        const float l = at(x0,y0) + (at(x1,y0)-at(x0,y0))*(u-x0);
        const float r = at(x0,y1) + (at(x1,y1)-at(x0,y1))*(u-x0);
        return (l+(r-l)*(v-y0))/255.f;
      };
      const float reflection = x/a+y/b*.52f-turn*1.4f-nod*.4f;
      const float shine = .39f*clamp01(1.4f+d) + .135f*ease(1.f-std::abs(reflection)*1.45f)*std::abs(turn);
      auto &p = out[j*c.w+i];
      p = over(p, argb(channel(0)+shine,channel(1)+shine,channel(2)+shine,channel(3)*clamp01(.5f-d)));
    }
  }
}
// A small filtered copy of the jacket colours the glass behind the title.
// Build it once from the local artwork. Never read the desktop or game.
struct Backlight {
  static constexpr int side = 16;
  float samples[side][side][3]{};
  explicit Backlight(const Cover &art) {
    if (!art.valid()) return;
    for (int y=0; y<side; ++y) for (int x=0; x<side; ++x) {
      for (int j=0; j<8; ++j) for (int i=0; i<8; ++i) {
        const int ax = std::clamp(((x*8+3*i-7)*art.w)/(side*8),0,art.w-1);
        const int ay = std::clamp(((y*8+3*j-7)*art.h)/(side*8),0,art.h-1);
        const auto *pixel = &art.rgba[(size_t(ay)*art.w+ax)*4];
        for (int k=0; k<3; ++k) samples[y][x][k] += pixel[k]/(255.f*64);
      }
    }
  }
  float sample(float u, float v, int channel) const {
    const float x = clamp01(u)*(side-1), y = clamp01(v)*(side-1);
    const int i = std::min(side-2,int(x)), j = std::min(side-2,int(y));
    const auto row = [&](int a) {
      return samples[a][i][channel]*(1-(x-i)) + samples[a][i+1][channel]*(x-i);
    };
    return row(j)*(1-(y-j))+row(j+1)*(y-j);
  }
};

// A small controller silhouette with negative space for the pad and buttons.
inline float controller(float x, float y, float scale) {
  const float bend = std::max(0.f,y)*.23f;
  const float body = rounded(std::abs(x)-6.6f-bend,y,5.55f,7.45f,4.2f);
  const float bridge = rounded(x,y+1.5f,7.f,5.7f,2.2f);
  const float cross = std::min(rounded(x+6.7f,y+1.6f,3.f,.8f,.3f),rounded(x+6.7f,y+1.6f,.8f,3.f,.3f));
  const float buttons = std::min(std::hypot(x-5.f,y-.05f),std::hypot(x-8.6f,y+3.1f))-1.17f;
  return clamp01(.5f-scale*std::max(std::min(body,bridge),-std::min(cross,buttons)));
}
inline Card compose(const Cover &art, const std::string &title, int width, int height, bool canScale,
                    const std::string &heading = {}) {
  Card c;
  if (width < 320 || height < 240 || title.empty()) return c;
  float glow[3] = {.28f,.55f,1.f};
  if (art.valid()) attract::coverGlow(art.rgba.data(),art.w,art.h,glow);
  const float size = std::min(width/500.f, std::clamp(height/1080.f,.80f,1.55f));
  c.logicalW = int(494*size);
  c.logicalH = int(230*size);
  const float density = canScale ? 1.5f : 1.f;
  c.w = int(c.logicalW*density+.5f);
  c.h = int(c.logicalH*density+.5f);
  const float s = std::min(c.w/494.f,c.h/230.f);
  c.ch = art.valid() ? s*164.f : 0;
  c.cw = c.ch*2.f/3.f;
  TextLine name;
  name.text = title;
  name.bold = true;
  name.px = s*27.f;
  name.most = 3;
  Cover caption;
  textImage({name}, s*(art.valid() ? 296.f : 390.f), caption.rgba, &caption.w, &caption.h);
  if (!caption.valid()) return {};
  Cover label;
  if (!heading.empty()) {
    TextLine line;
    line.text = heading;
    line.px = 15.f*s;
    line.bold = true;
    for (int k=0; k<3; ++k) line.color[k] = .58f+.42f*glow[k];
    textImage({line}, 251*s, label.rgba, &label.w, &label.h);
  }
  const float gap = art.valid() ? s*24.f : 0;
  const float total = c.cw + gap + std::max({115.f*s,float(caption.w),label.valid() ? label.w+35*s : 0.f}), left = 35*s;
  c.paneCenter = left+total*.5f;
  c.cx = left+c.cw*.5f;
  c.cy = c.h*.5f;
  const float textX = left+c.cw+gap, textY = (c.h-caption.h)*.5f+12*s;
  const float paneW = total+50*s, paneH = std::max(114.f*s,caption.h+63*s);
  const Backlight light(art);
  c.pixels.resize(size_t(c.w)*c.h);
  for (int j=0; j<c.h; ++j) for (int i=0; i<c.w; ++i) {
    const float x = i+.5f, y = j+.5f;
    const float dx = (x-c.cx)/(s*210.f), dy = (y-c.cy)/(s*139.f);
    const float halo = clamp01(1.f-dx*dx-dy*dy);
    const float d = rounded(x-(left+total*.5f), y-c.cy, paneW*.5f, paneH*.5f, 20*s);
    // The jacket extends beyond the glass. Cull only outside both shadows.
    const float shadow = art.valid() ? rounded(x-c.cx,y-c.cy-7*s,c.cw*.5f,c.ch*.5f,c.ch*.035f) : 22*s;
    if (d>=12*s && shadow>=22*s) continue;
    const float u = (x-textX)/(left+total+25*s-textX);
    const float v = (y-c.cy)/paneH+.5f;
    const float edge = clamp01((d+1.3f*s)/s) * (.10f+.36f*clamp01(1.f-v));
    const float sheen = .045f*ease((1.f-v)*.9f)+.05f*ease(1.f-std::abs(u+v*.45f-1.1f)*4.f);
    auto glass = [&](int k) {
      return .016f+.011f*k+edge+sheen+(.25f*halo+.05f)*glow[k]+
             (.10f+.27f*ease(u))*light.sample(u,.16f+.67f*v,k);
    };
    auto color = argb(glass(0),glass(1),glass(2),.94f*clamp01(.5f-d));
    if (d>0) color = over(argb(.01f,.015f,.03f,.23f*ease(1.f-d/(12*s))),color);
    if (shadow<22*s) {
      color = over(color, argb(.01f,.016f,.04f,.50f*ease(1.f-shadow/(22*s))));
    }
    const float bx = (x-textX)/s, by = (y-textY)/s+11.f;
    if (std::abs(by) < 9.f && bx>=0) {
      const float badge = bx < 29.f ? controller(bx-14.f,by,s) : label.valid() ? 0.f :
          clamp01(1.25f-std::abs(by)*s)*ease((bx-34.f)/3.f)*ease(1.f-(bx-36.f)/98.f);
      color = over(color,argb(.42f+.58f*glow[0],.42f+.58f*glow[1],.42f+.58f*glow[2],badge));
    }
    c.pixels[j*c.w+i] = color;
  }
  if (label.valid()) blitText(c,label,int(textX+35*s),int(textY-11*s-label.h*.5f));
  blitText(c,caption,int(textX),int(textY));
  if (art.valid()) {
    if (!heading.empty()) return c; // The dashboard already owns this texture.
    // Keep only one small texture for the few seconds of movement.
    c.cover.w = std::min(512,art.w);
    c.cover.h = std::min(768,art.h);
    c.cover.rgba.resize(size_t(c.cover.w)*c.cover.h*4);
    for (int y=0; y<c.cover.h; ++y) for (int x=0; x<c.cover.w; ++x) {
      const size_t offset = size_t(y*art.h/c.cover.h)*art.w + x*art.w/c.cover.w;
      std::copy_n(art.rgba.data()+offset*4,4,c.cover.rgba.data()+4*(y*c.cover.w+x));
    }
  }
  return c;
}
// Convert the same premultiplied Wayland mat to the HUD's straight RGBA.
inline void preparePlayingPanel(dashboard::Game &game, const std::string &heading) {
  Cover art;
  if (game.pixels) art = {*game.pixels, game.width, game.height};
  const auto card = compose(art, game.name, 1920, 1620, true, heading);
  if (card.pixels.empty()) return;
  auto panel = std::make_shared<dashboard::PlayingPanel>();
  panel->w = card.w;
  panel->h = card.h;
  panel->center = card.paneCenter;
  panel->coverX = card.cx - card.cw*.5f;
  panel->coverY = card.cy - card.ch*.5f;
  panel->coverW = card.cw;
  panel->coverH = card.ch;
  panel->rgba.resize(card.pixels.size()*4);
  for (size_t i=0; i<card.pixels.size(); ++i) {
    const uint32_t pixel = card.pixels[i], alpha = pixel >> 24;
    if (!alpha) continue;
    auto *p = panel->rgba.data()+4*i;
    for (int k=0; k<3; ++k)
      p[k] = std::min(255u, (((pixel >> (16-8*k)) & 255u)*255u + alpha/2)/alpha);
    p[3] = alpha;
  }
  game.panel = std::move(panel);
}
inline void render(const Card &c, uint32_t *out, const Motion &motion) {
  std::copy(c.pixels.begin(),c.pixels.end(),out);
  paintCover(c,out,motion.x,motion.y);
  if (motion.opacity < 1.f) {
    const uint32_t a = uint32_t(motion.opacity*256.f);
    constexpr uint32_t mask = 0x00ff00ff;
    for (size_t i=0; i<c.pixels.size(); ++i) {
      const auto p = out[i];
      out[i] = ((((p&mask)*a)>>8)&mask) | ((((p>>8)&mask)*a)&~mask);
    }
  }
}
} // namespace gameintro
