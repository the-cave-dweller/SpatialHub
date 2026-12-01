/* apretado.h — (v1.18) are the two images of a split video squeezed to half their width, or at their own size?
   Rodolfo, with «Край космоса (VR Версия) - Edge of Space (VR Edition)» full screen: «y este ovalado».

   That video is 1280x664: two 640x664 images NOT squeezed (those for cardboard viewers, where each eye looks at its half of
   the screen as it is), and stretching each one to the full width makes the Earth come out twice as wide. It lacks the bars
   of the 32:9 "full" kind (proporcion.h): it fills the frame like any half SBS, so the frame's shape does not tell them
   apart. Two clues, and a manual way out:

   1. The video's title (the one the browser publishes through MPRIS). «Full SBS», «FSBS», «VR», «Cardboard»: not squeezed.
      «Half SBS», «HSBS»: squeezed. The first one that says something rules; VR180 and 360 do not count (they are something
      else).
   2. The image itself. Squeezing an image to half its width makes its left-to-right changes twice as sharp as the
      top-to-bottom ones. MEASURED on 29 Nov with 208 frames from 11 YouTube videos, read as here (reduced without
      distortion or filtering): the ratio between both (in logarithm) averages -0.31 to +0.21 in what is not squeezed (this
      video: -0.37) and +0.30 to +0.49 in three real half SBS; frame by frame it separates 85 %. But it is not enough alone:
      a video with many horizontal lines gives -0.31 not squeezed and -0.04 squeezed, the same as another one not squeezed.
      So, without a title saying so, only what stays well below what a squeezed one would give is taken as "not squeezed"
      (average below -0.2 with twelve scenes), and with a title the image only serves to contradict it (average clearly above
      +0.235). Samples count when the scene has changed (or every 5 s): ten frames of the same shot are one.
   3. By hand: clicking «Dividido» again (vkview.cpp) goes from automatic to "not squeezed" and to "squeezed".
   Tested alone with tools/prueba_apretado.cpp */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace apretado {

/* what the title says: +1 not squeezed · -1 squeezed · 0 nothing */
inline int pistaDelTitulo(const std::string &titulo) {
  std::string t = " ";
  for (unsigned char c : titulo) {
    if (c >= 0x80 || std::isalnum(c)) t.push_back((char)(c < 0x80 ? std::tolower(c) : c));
    else if (t.back() != ' ') t.push_back(' ');
  }
  if (t.back() != ' ') t.push_back(' ');
  auto hay = [&](const char *que) { return t.find(que) != std::string::npos; };
  if (hay(" half sbs ") || hay(" hsbs ") || hay(" h sbs ") || hay(" half side by side ") || hay(" halfsbs ")) return -1;
  if (hay(" full sbs ") || hay(" fsbs ") || hay(" f sbs ") || hay(" full side by side ") || hay(" fullsbs ")) return 1;
  if (hay(" vr180 ") || hay(" vr 180 ") || hay(" 360 ") || hay(" vr360 ") || hay(" 180 ")) return 0;
  if (hay(" vr ") || hay(" cardboard ") || hay(" vr box ") || hay(" vrbox ")) return 1;
  return 0;
}

struct Medida {
  bool vale = false;
  float lr = 0.0f;         /* log(horizontal changes / vertical changes) */
  float oblicuos = 0.5f;   /* of the oblique edges, the share that is more horizontal than vertical */
  float firma[48] = {};    /* the scene, as 8 x 6 averages */
};

/* a measurement over the piece [x0,x1) x [y0,y1) of an RGBA with `ancho` points per row, read WITHOUT distortion */
inline Medida medir(const uint8_t *rgba, int ancho, int x0, int x1, int y0, int y1) {
  Medida m;
  const int w = x1 - x0, h = y1 - y0;
  if (w < 48 || h < 48) return m;
  std::vector<float> l((size_t)w * h), s((size_t)w * h);
  for (int y = 0; y < h; y++) {
    const uint8_t *p = rgba + ((size_t)(y0 + y) * ancho + x0) * 4;
    for (int x = 0; x < w; x++, p += 4) l[(size_t)y * w + x] = 0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2];
  }
  for (int by = 0; by < 6; by++)
    for (int bx = 0; bx < 8; bx++) {
      double suma = 0;
      int n = 0;
      for (int y = by * h / 6; y < (by + 1) * h / 6; y += 2)
        for (int x = bx * w / 8; x < (bx + 1) * w / 8; x += 2) suma += l[(size_t)y * w + x], n++;
      m.firma[by * 8 + bx] = n ? (float)(suma / n) : 0.0f;
    }
  /* a 3x3 smoothing: the compression noise goes out */
  for (int y = 1; y < h - 1; y++)
    for (int x = 1; x < w - 1; x++) {
      const float *c = &l[(size_t)y * w + x];
      s[(size_t)y * w + x] = (c[-w - 1] + c[-w] + c[-w + 1] + c[-1] + c[0] + c[1] + c[w - 1] + c[w] + c[w + 1]) / 9.0f;
    }
  double sx = 0, sy = 0;
  std::vector<int> cuenta(512, 0);
  std::vector<float> gxs, gys;
  gxs.reserve((size_t)w * h), gys.reserve((size_t)w * h);
  for (int y = 2; y < h - 2; y++)
    for (int x = 2; x < w - 2; x++) {
      const float gx = std::fabs(s[(size_t)y * w + x + 1] - s[(size_t)y * w + x - 1]);
      const float gy = std::fabs(s[(size_t)(y + 1) * w + x] - s[(size_t)(y - 1) * w + x]);
      sx += gx, sy += gy;
      gxs.push_back(gx), gys.push_back(gy);
      cuenta[std::min(511, (int)std::hypot(gx, gy))]++;
    }
  const size_t n = gxs.size();
  if (n < 1000) return m;
  /* a smooth or dark scene says nothing */
  if ((sx + sy) / (double)n < 1.6) return m;
  m.lr = (float)std::log(std::max(1e-6, sx) / std::max(1e-6, sy));
  /* the edges: the 20 % with the most change (and at least 6 levels) */
  int umbral = 511;
  for (size_t ac = 0; umbral > 6; umbral--) {
    ac += (size_t)cuenta[(size_t)umbral];
    if (ac >= n / 5) break;
  }
  size_t ob = 0, hor = 0;
  for (size_t i = 0; i < n; i++) {
    if (std::hypot(gxs[i], gys[i]) < (float)umbral) continue;
    const float a = gxs[i] + 0.5f, b = gys[i] + 0.5f;
    if (a > 4.0f * b || b > 4.0f * a) continue;   /* neither horizons nor posts: only the oblique */
    ob++;
    if (a > b) hor++;
  }
  m.oblicuos = ob > 200 ? (float)hor / (float)ob : 0.5f;
  m.vale = true;
  return m;
}

}  // namespace apretado

struct DetectorApretado {
  int estado = 0;   /* 0 = undecided (stays as always: squeezed) · 1 = squeezed · 2 = not squeezed */
  int pista = 0;    /* what the title says */
  std::deque<float> lr, ob;
  float firma[48] = {};
  bool hayFirma = false;
  double ultima = -1.0;
  float media = 0.0f, oblicuos = 0.5f;   /* the last thing computed, for the log */

  static constexpr size_t kVentana = 24;
  static constexpr float kMedio = 0.235f;   /* half way between what a squeezed one gives (+0.47) and what one that is not does (0) */

  void olvidar() { *this = DetectorApretado{}; }

  /* the title has changed (another video): what was measured no longer counts. true if the state changed */
  bool titulo(const std::string &t) {
    const int antes = estado;
    lr.clear(), ob.clear(), hayFirma = false, ultima = -1.0;
    pista = apretado::pistaDelTitulo(t);
    estado = pista > 0 ? 2 : pista < 0 ? 1 : 0;
    return estado != antes;
  }

  /* one measurement; true if the state changed */
  bool muestra(const apretado::Medida &m, double ahora) {
    if (!m.vale) return false;
    if (hayFirma) {
      double d = 0;
      for (int i = 0; i < 48; i++) d += std::fabs(m.firma[i] - firma[i]);
      d /= 48.0;
      /* the same shot: it is not a new sample (except every 5 s, for single-scene videos) */
      if (ahora - ultima < 1.2 || (d < 6.0 && ahora - ultima < 5.0)) return false;
    }
    std::copy(m.firma, m.firma + 48, firma), hayFirma = true, ultima = ahora;
    lr.push_back(m.lr), ob.push_back(m.oblicuos);
    while (lr.size() > kVentana) lr.pop_front(), ob.pop_front();
    return decidir();
  }

  bool decidir() {
    const int antes = estado;
    const size_t n = lr.size();
    if (n > 0) {
      double s = 0, ss = 0, f = 0;
      for (size_t i = 0; i < n; i++) s += lr[i], ss += (double)lr[i] * lr[i], f += ob[i];
      const double m = s / n, desv = std::max(0.2, std::sqrt(std::max(0.0, ss / n - m * m))), se = desv / std::sqrt((double)n);
      media = (float)m, oblicuos = (float)(f / n);
      const bool claroApretado = n >= 8 && m - 2.5 * se > kMedio;
      const bool claroSin = n >= 12 && m < -0.2 && m + 3.0 * se < -0.02 && f / n < 0.5;
      if (pista < 0) estado = 1;
      else if (pista > 0) estado = claroApretado ? 1 : 2;
      else if (claroSin) estado = 2;
      else if (claroApretado) estado = 1;
    } else {
      estado = pista > 0 ? 2 : pista < 0 ? 1 : estado;
    }
    return estado != antes;
  }
};
