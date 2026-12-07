/* cursor3d.h — (v1.58) the hub's own cursor: big, cut like a jewel, of the colour the hub has at that moment (blue with the network,
   amber in the performance mode, green with DLSS, the OEM mode's purple, ShaderHub's red), with a ring that opens from its tip when
   the mouse is taken. Rodolfo: «can a bigger cursor be drawn with its color depending on the accent color of the hub?, as I cant see
   when we take the mouse that well», «3d and elegant». Over the lens each eye sees half of the columns: the theme's arrow, 36 px
   high, was a few broken lines. Drawn by hand, pixel by pixel, from the distance to its outline */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace cursor3d {

struct Image {
  int w = 0, h = 0, hotX = 0, hotY = 0;
  std::vector<uint8_t> bgra;   /* premultiplied, as Wayland wants it */
};

inline constexpr double kPulse = 0.75;   /* s the ring lasts */

/* the arrow's outline with a length of 1 and its tip at 0, 0 */
inline const float (&outline())[4][2] {
  static const float p[4][2] = {{0.035f, 0.035f}, {0.30f, 0.965f}, {0.455f, 0.455f}, {0.965f, 0.30f}};
  return p;
}
inline float distance(float x, float y) {
  const auto &p = outline();
  float d = 1e9f;
  bool in = false;
  for (int i = 0, j = 3; i < 4; j = i++) {
    const float ex = p[j][0] - p[i][0], ey = p[j][1] - p[i][1], wx = x - p[i][0], wy = y - p[i][1];
    const float t = std::max(0.0f, std::min(1.0f, (wx * ex + wy * ey) / (ex * ex + ey * ey)));
    const float dx = wx - ex * t, dy = wy - ey * t;
    d = std::min(d, dx * dx + dy * dy);
    if ((p[i][1] > y) != (p[j][1] > y) && x < (p[j][0] - p[i][0]) * (y - p[i][1]) / (p[j][1] - p[i][1]) + p[i][0]) in = !in;
  }
  return (in ? -1.0f : 1.0f) * std::sqrt(d) - 0.035f;   /* with its corners rounded */
}

/* `size`: px of the arrow's length. `pulse`: 0..1 of the ring, < 0 = without it (and a smaller canvas) */
inline Image draw(int size, const float rgb[3], float pulse = -1.0f) {
  Image im;
  const float s = (float)std::max(16, size);
  const int before = (int)std::ceil(s * (pulse >= 0.0f ? 1.18f : 0.22f)), after = (int)std::ceil(s * 1.30f);
  im.w = im.h = ((before + after + 11) / 12) * 12;   /* a multiple of any scale there may be, 1.5 too */
  im.hotX = im.hotY = before;
  im.bgra.assign((size_t)im.w * (size_t)im.h * 4, 0);
  auto step = [](float a, float b, float v) {
    const float t = std::max(0.0f, std::min(1.0f, (v - a) / (b - a)));
    return t * t * (3.0f - 2.0f * t);
  };
  const float ring = pulse >= 0.0f ? 1.0f - (1.0f - pulse) * (1.0f - pulse) * (1.0f - pulse) : 0.0f;
  for (int iy = 0; iy < im.h; iy++)
    for (int ix = 0; ix < im.w; ix++) {
      const float x = ((float)ix + 0.5f - (float)before) / s, y = ((float)iy + 0.5f - (float)before) / s;
      const float d = distance(x, y);
      float c[3] = {0.0f, 0.0f, 0.0f}, a = 0.0f;   /* premultiplied */
      auto over = [&](float r, float g, float b, float k) {
        k = std::max(0.0f, std::min(1.0f, k));
        c[0] = r * k + c[0] * (1.0f - k), c[1] = g * k + c[1] * (1.0f - k), c[2] = b * k + c[2] * (1.0f - k);
        a = k + a * (1.0f - k);
      };
      /* what it drops on the screen below, and its light around it */
      over(0.0f, 0.0f, 0.0f, 0.46f * (1.0f - step(-0.06f, 0.15f, distance(x - 0.055f, y - 0.10f))));
      over(rgb[0], rgb[1], rgb[2], 0.34f * std::exp(-std::max(0.0f, d) * std::max(0.0f, d) / 0.0075f));
      if (pulse >= 0.0f) {
        const float r = std::sqrt(x * x + y * y), at = 0.10f + 1.0f * ring, w = 0.030f + 0.05f * (1.0f - ring);
        const float k = std::exp(-(r - at) * (r - at) / (w * w)) * (1.0f - pulse);
        over(std::min(1.0f, rgb[0] * 0.8f + 0.3f), std::min(1.0f, rgb[1] * 0.8f + 0.3f), std::min(1.0f, rgb[2] * 0.8f + 0.3f), 0.95f * k);
      }
      auto cover = [&](float v) { return std::max(0.0f, std::min(1.0f, 0.5f - v * s)); };
      over(0.03f, 0.035f, 0.05f, 0.94f * cover(d - 0.030f));   /* a dark edge, to stand out from a light image */
      if (const float body = cover(d); body > 0.0f) {
        /* two facets that meet on a ridge from the tip to the notch: the light comes from the upper right */
        const float across = (x - y) * 0.7071f, along = (x + y) * 0.7071f;
        const bool lit = across > 0.0f;
        const float out = std::min(1.0f, std::fabs(across) / 0.46f);   /* 0 on the ridge, 1 on the wing */
        float k = lit ? 1.30f - 0.42f * out : 0.80f - 0.40f * out;
        k += 0.16f * (1.0f - std::min(1.0f, along / 0.9f));   /* brighter towards the tip */
        float p[3];
        for (int q = 0; q < 3; q++) {
          const float v = rgb[q] * k;
          p[q] = v + std::max(0.0f, k - 1.0f) * 0.55f * (1.0f - rgb[q]);   /* what goes over 1 turns towards white */
        }
        /* a gleam across the lit facet, the ridge's edge and the rim */
        const float gleam = lit ? 0.30f * std::exp(-std::pow((along - 0.36f - 0.35f * across) / 0.085f, 2.0f)) : 0.0f;
        const float ridge = 0.85f * std::exp(-across * across / (0.016f * 0.016f)) * (1.0f - step(0.35f, 0.70f, along));
        const float rim = (lit ? 0.75f : 0.30f) * (1.0f - step(0.010f, 0.034f, std::fabs(d + 0.018f)));
        const float white = std::min(1.0f, gleam + ridge + rim);
        for (int q = 0; q < 3; q++) p[q] = std::max(0.0f, std::min(1.0f, p[q] + (1.0f - p[q]) * white));
        over(p[0], p[1], p[2], body);
      }
      uint8_t *o = &im.bgra[((size_t)iy * (size_t)im.w + (size_t)ix) * 4];
      for (int q = 0; q < 3; q++) o[2 - q] = (uint8_t)std::lround(255.0f * std::max(0.0f, std::min(a, c[q])));
      o[3] = (uint8_t)std::lround(255.0f * std::max(0.0f, std::min(1.0f, a)));
    }
  return im;
}

/* (2.0) the controller's pointer (Hud::drawPadPointer's round one) as the mouse's, `cursor_3d = mando` (Rodolfo: «pon visualmente el del
   sistema, el del hub y el del gamepad, para que el usuario elija»): a white disc with the colour's dot in its middle and a soft shadow,
   `size` the hub cursor's (the disc is 0.42 of it), the point in its middle. `pulse` as draw()'s ring */
inline Image drawDot(int size, const float rgb[3], float pulse = -1.0f) {
  Image im;
  const float d = std::max(14.0f, (float)size * 0.42f), r = d * 0.5f;
  const float reach = pulse >= 0.0f ? r * 3.2f : r * 1.5f;
  im.w = im.h = (((int)std::ceil(reach * 2.0f) + 11) / 12) * 12;
  im.hotX = im.hotY = im.w / 2;
  im.bgra.assign((size_t)im.w * (size_t)im.h * 4, 0);
  const float ring = pulse >= 0.0f ? 1.0f - (1.0f - pulse) * (1.0f - pulse) * (1.0f - pulse) : 0.0f;
  for (int iy = 0; iy < im.h; iy++)
    for (int ix = 0; ix < im.w; ix++) {
      const float x = (float)ix + 0.5f - (float)im.hotX, y = (float)iy + 0.5f - (float)im.hotY, q = std::sqrt(x * x + y * y);
      float c[3] = {0.0f, 0.0f, 0.0f}, a = 0.0f;
      auto over = [&](float cr, float cg, float cb, float k) {
        k = std::max(0.0f, std::min(1.0f, k));
        c[0] = cr * k + c[0] * (1.0f - k), c[1] = cg * k + c[1] * (1.0f - k), c[2] = cb * k + c[2] * (1.0f - k);
        a = k + a * (1.0f - k);
      };
      auto disc = [&](float radius) { return std::max(0.0f, std::min(1.0f, radius - q + 0.5f)); };
      over(0.0f, 0.0f, 0.0f, 0.45f * std::max(0.0f, std::min(1.0f, (r * 1.375f - q) / (r * 0.35f))));   /* the shadow */
      if (pulse >= 0.0f) {
        const float at = r * (1.0f + 2.0f * ring), w = r * (0.12f + 0.2f * (1.0f - ring));
        over(std::min(1.0f, rgb[0] * 0.8f + 0.3f), std::min(1.0f, rgb[1] * 0.8f + 0.3f), std::min(1.0f, rgb[2] * 0.8f + 0.3f),
             0.95f * std::exp(-(q - at) * (q - at) / (w * w)) * (1.0f - pulse));
      }
      over(1.0f, 1.0f, 1.0f, 0.96f * disc(r));
      over(rgb[0], rgb[1], rgb[2], disc(r * 0.44f));
      uint8_t *o = &im.bgra[((size_t)iy * (size_t)im.w + (size_t)ix) * 4];
      for (int k = 0; k < 3; k++) o[2 - k] = (uint8_t)std::lround(255.0f * std::max(0.0f, std::min(a, c[k])));
      o[3] = (uint8_t)std::lround(255.0f * std::max(0.0f, std::min(1.0f, a)));
    }
  return im;
}

/* (3.0.58) the controller's pointer over an edge that resizes (panel_window.h arrowFor): a white double arrow with a dark rim and the
   same soft shadow as drawDot, the colour's dot in its middle, the point in its middle. Rodolfo: «que haya ícono al borde para la
   redimensión en todas las direcciones, tanto para cursor de control como el otro». `axis`: 1 left-right, 2 up-down, 3 top-left to
   bottom-right, 4 top-right to bottom-left (panelwindow::Arrow); `size` as drawDot's. `accentBody`: the hub's own cursor (draw's jewel):
   the arrow in the colour with a white middle, where the controller's is white with the colour in its middle */
inline Image drawResize(int size, const float rgb[3], int axis, bool accentBody = false) {
  Image im;
  const float len = std::max(16.0f, (float)size * 0.30f);   /* from the middle to each tip */
  const float shaft = std::max(1.6f, len * 0.13f), head = len * 0.46f, wide = len * 0.40f, rim = std::max(1.2f, len * 0.07f);
  im.w = im.h = (((int)std::ceil((len + 6.0f) * 2.0f) + 11) / 12) * 12;
  im.hotX = im.hotY = im.w / 2;
  im.bgra.assign((size_t)im.w * (size_t)im.h * 4, 0);
  float ux = 1.0f, uy = 0.0f;
  if (axis == 2) ux = 0.0f, uy = 1.0f;
  else if (axis == 3) ux = uy = 0.70710678f;
  else if (axis == 4) ux = 0.70710678f, uy = -0.70710678f;
  const float k = wide / head, kn = std::sqrt(1.0f + k * k);
  for (int iy = 0; iy < im.h; iy++)
    for (int ix = 0; ix < im.w; ix++) {
      const float x = (float)ix + 0.5f - (float)im.hotX, y = (float)iy + 0.5f - (float)im.hotY;
      const float a = std::fabs(x * ux + y * uy), b = std::fabs(-x * uy + y * ux);
      /* the shape's signed distance: the shaft, and a head at each end */
      const float dShaft = std::max(a - (len - head), b - shaft);
      const float dHead = std::max(std::max((len - head) - a, a - len), (b - (len - a) * k) / kn);
      const float d = std::min(dShaft, dHead);
      float c[3] = {0.0f, 0.0f, 0.0f}, al = 0.0f;
      auto over = [&](float cr, float cg, float cb, float q) {
        q = std::max(0.0f, std::min(1.0f, q));
        c[0] = cr * q + c[0] * (1.0f - q), c[1] = cg * q + c[1] * (1.0f - q), c[2] = cb * q + c[2] * (1.0f - q);
        al = q + al * (1.0f - q);
      };
      over(0.0f, 0.0f, 0.0f, 0.40f * std::max(0.0f, std::min(1.0f, (5.0f - d) / 5.0f)));   /* the shadow */
      over(0.08f, 0.09f, 0.11f, 0.85f * (0.5f - (d - rim)));   /* the rim */
      const float body[3] = {accentBody ? 0.25f + 0.75f * rgb[0] : 1.0f, accentBody ? 0.25f + 0.75f * rgb[1] : 1.0f, accentBody ? 0.25f + 0.75f * rgb[2] : 1.0f};
      over(body[0], body[1], body[2], 0.97f * (0.5f - d));
      const float q = std::sqrt(x * x + y * y);
      if (accentBody) over(1.0f, 1.0f, 1.0f, 0.5f - (q - shaft * 0.95f));   /* white, in its middle */
      else over(rgb[0], rgb[1], rgb[2], 0.5f - (q - shaft * 0.95f));       /* the colour, in its middle */
      uint8_t *o = &im.bgra[((size_t)iy * (size_t)im.w + (size_t)ix) * 4];
      for (int n = 0; n < 3; n++) o[2 - n] = (uint8_t)std::lround(255.0f * std::max(0.0f, std::min(al, c[n])));
      o[3] = (uint8_t)std::lround(255.0f * std::max(0.0f, std::min(1.0f, al)));
    }
  return im;
}

/* how big, on a screen that many pixels high: 72 at 4K */
inline int sizeFor(int screenHeight) { return std::max(40, std::min(84, (int)std::lround((double)screenHeight / 30.0))); }

}  // namespace cursor3d
