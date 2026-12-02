/* barra.cpp — see barra.h. */
#include "barra.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace {
/* the areas where a player paints its controls: the bottom quarter and the strip at the top */
constexpr float kZonaAbajo = 0.74f;    /* from here downwards */
constexpr float kZonaArriba = 0.16f;   /* from here upwards */
constexpr float kCentroIni = 0.32f, kCentroFin = 0.68f;
constexpr float kUmbralMin = 12.0f;    /* levels of 255. MEASURED: 22 clean scenes give up to 11; the bar, from 26 up */
constexpr float kNoDividido = 22.0f;   /* if the centre measures more than this, there are not two images */
constexpr int kFilasMin = 4;           /* a lone row is not a bar */
/* Margin over the first painted row. At the bottom it is generous on purpose: the progress bar goes right above the
   buttons, and when it is almost full (or almost empty) its two halves are equal and it is not detected by itself (MEASURED
   with the bar at 97 %: the strip came out at 4.9 % and the bar was left outside, at 5.5 % of the edge). */
constexpr float kMargenAbajo = 0.03f, kMargenArriba = 0.018f;
constexpr double kSoltar = 0.6;        /* seconds without seeing it to remove the strip */
constexpr double kDosVeces = 0.5;      /* the two times needed to set it, within this time */
constexpr int kRadio = 5;              /* half box of each row's smoothing */

/* A smoothed row (the three colours) of the half that starts at x0. The box is wide on purpose (2 * kRadio + 1 points of the
   small copy, some 80 screen pixels): the small copy takes one point in every seven without averaging, so fine detail (a
   subtitle that already comes in the video) comes out different in each half depending on where the sample falls. MEASURED
   with a box of 5: a clean frame with two subtitle lines gave 9..14 levels in 18 rows, the same as a bar. What the player
   paints are wide stretches that are in one half and not in the other: that survives the box; fine detail does not.
   It goes in colour and not only in luminance (v0.82): the part of the progress bar already watched is red and what is left
   is grey, and over a dark video both have almost the same luminance. */
void filaSuave(const uint8_t *fila, int x0, int n, std::vector<float> &sal) {
  static thread_local std::vector<float> ac;
  sal.resize((size_t)n * 3u);
  ac.resize((size_t)n + 1u);
  for (int c = 0; c < 3; c++) {
    ac[0] = 0.0f;
    for (int x = 0; x < n; x++) ac[(size_t)x + 1u] = ac[(size_t)x] + (float)fila[(size_t)(x0 + x) * 4u + (size_t)c];
    for (int x = 0; x < n; x++) {
      const int p = std::max(0, x - kRadio), q = std::min(n, x + kRadio + 1);
      sal[(size_t)x * 3u + (size_t)c] = (ac[(size_t)q] - ac[(size_t)p]) / (float)(q - p);
    }
  }
}

/* A row's residue: how much the two halves differ once matched PIECE BY PIECE. Each piece (an eighth of the half) looks for
   its own shift, because in a real split video the depth is not the same along the row: what is in front shifts more than
   the background. With a single shift for the whole row, a scene with something near at the bottom (MEASURED: a frame with a
   microphone in the foreground) gave 19 levels in 18 rows and was taken for the player's bar. What the player paints matches
   with no shift: it is in one half and not in the other. */
float residuoFila(const uint8_t *fila, int w) {
  const int mitad = w / 2;
  /* Depth shifts one half against the other. Up to v0.89 up to 3 % of the half's width was searched (18 mm on this panel).
     MEASURED in Rodolfo's sessions of 25/11 (19:03 to 19:05): those videos separate what is nearest by 29, 35 and 58 mm,
     that is from 5 to 10 %; those pieces matched with no shift, the row gave 68 levels of residue and was taken for the
     player's bar: the strip stayed on while the near object was on screen («a veces se quedaba el corte»). Now up to 12 %
     is searched (72 mm). */
  const int D = std::max(3, mitad * 12 / 100);
  /* Pieces of a sixteenth of the half (an eighth before): where a near object ends and the background begins, the piece that
     catches both does not match whole with any shift, and the shorter the piece the less that rest weighs. MEASURED with an
     object at 30..58 mm in the top or bottom area: 9..11 levels with pieces of an eighth (the threshold is 12), see below
     with those of a sixteenth. */
  const int trozo = std::max(8, mitad / 16);
  static thread_local std::vector<float> izq, der;
  filaSuave(fila, 0, mitad, izq);
  filaSuave(fila, mitad, mitad, der);
  float total = 0.0f;
  int cuenta = 0;
  auto suma = [&](int x0, int x1, int d) {
    float s = 0.0f;
    const float *a = izq.data() + (size_t)x0 * 3u, *q = der.data() + (size_t)(x0 + d) * 3u;
    for (int k = 0; k < (x1 - x0) * 3; k++) s += std::fabs(a[k] - q[k]);
    return s;
  };
  /* the pieces cover the whole half; next to the edges the shift is trimmed on the side it would leave by (a margin equal to
     the maximum shift used to be left unlooked at) */
  for (int x0 = 0; x0 < mitad; x0 += trozo) {
    const int x1 = std::min(mitad, x0 + trozo);
    const int dMin = std::max(-D, -x0), dMax = std::min(D, mitad - x1);
    /* two by two and then refine at the sides of the best: the rows go smoothed with an eleven-point box, so the residue
       changes slowly with the shift */
    float mejor = 1e9f;
    int dMejor = 0;
    for (int d = dMin; d <= dMax; d += 2) {
      const float s = suma(x0, x1, d);
      if (s < mejor) mejor = s, dMejor = d;
    }
    for (int d : {dMejor - 1, dMejor + 1})
      if (d >= dMin && d <= dMax) mejor = std::min(mejor, suma(x0, x1, d));
    total += mejor;
    cuenta += x1 - x0;
  }
  return total / (3.0f * (float)std::max(1, cuenta));
}
}  // namespace

std::vector<float> residuoPorFila(const uint8_t *rgba, int w, int h, int cadaCentro) {
  std::vector<float> r((size_t)std::max(0, h), -1.0f);
  if (!rgba || w < 32 || h < 32) return r;
  const int finArriba = (int)std::lround(kZonaArriba * (float)h), iniAbajo = (int)std::lround(kZonaAbajo * (float)h);
  const int cIni = (int)std::lround(kCentroIni * (float)h), cFin = (int)std::lround(kCentroFin * (float)h);
  for (int y = 0; y < h; y++) {
    const bool zona = y < finArriba || y >= iniAbajo;
    const bool centro = y >= cIni && y < cFin && (cadaCentro <= 1 || (y - cIni) % cadaCentro == 0);
    if (!zona && !centro) continue;
    r[(size_t)y] = residuoFila(rgba + (size_t)y * (size_t)w * 4u, w);
  }
  return r;
}

bool sideBySideCentreMatches(const uint8_t *rgba, int width, int height) {
  if (!rgba || width < 32 || height < 32) return false;
  const int top = (int)std::lround(kCentroIni * height), bottom = (int)std::lround(kCentroFin * height);
  float residuals[9];
  for (int i = 0; i < 9; ++i) {
    const int row = top + (bottom - top) * i / 9;
    residuals[i] = residuoFila(rgba + (size_t)row * (size_t)width * 4u, width);
  }
  std::nth_element(residuals, residuals + 4, residuals + 9);
  return residuals[4] <= kNoDividido;
}

Separacion medirSeparacion(const uint8_t *rgba, int w, int h) {
  Separacion sal;
  if (!rgba || w < 64 || h < 64) return sal;
  const int mitad = w / 2;
  /* luminance of the two halves, with a box of 3 so that a lone point does not rule */
  std::vector<float> izq((size_t)mitad * (size_t)h), der((size_t)mitad * (size_t)h);
  for (int y = 0; y < h; y++) {
    const uint8_t *fila = rgba + (size_t)y * (size_t)w * 4u;
    for (int lado = 0; lado < 2; lado++) {
      float *d = (lado ? der.data() : izq.data()) + (size_t)y * (size_t)mitad;
      const uint8_t *f = fila + (size_t)(lado ? mitad : 0) * 4u;
      for (int x = 0; x < mitad; x++) {
        float sum = 0.0f;
        int n = 0;
        for (int k = -1; k <= 1; k++) {
          const int q = x + k;
          if (q < 0 || q >= mitad) continue;
          const uint8_t *p = f + (size_t)q * 4u;
          sum += 0.25f * (float)p[0] + 0.5f * (float)p[1] + 0.25f * (float)p[2];
          n++;
        }
        d[x] = sum / (float)n;
      }
    }
  }
  /* blocks of 16 x 16 points of the left image, searched in the right one up to 10 % of the width on each side (on the
     panel, almost 6 cm: the worst Rodolfo measured was 4). One row in every two is looked at. Only blocks with texture
     count (a smooth sky matches with any shift) and whose best shift wins clearly. The black bars above and below have no
     texture and drop out by themselves. */
  const int lado = 16, S = std::max(4, mitad / 10);
  std::vector<float> vistos;
  std::vector<float> coste((size_t)(2 * S + 1));
  for (int y0 = 0; y0 + lado <= h; y0 += lado)
    for (int x0 = S; x0 + lado <= mitad - S; x0 += lado) {
      float dibujo = 0.0f;
      for (int y = y0; y < y0 + lado; y += 2) {
        const float *a = izq.data() + (size_t)y * (size_t)mitad + (size_t)x0;
        for (int x = 1; x < lado; x++) dibujo += std::fabs(a[x] - a[x - 1]);
      }
      dibujo /= (float)((lado / 2) * (lado - 1));
      if (dibujo < 2.5f) continue;
      float mejor = 1e30f, total = 0.0f;
      int dMejor = 0;
      for (int d = -S; d <= S; d++) {
        float c = 0.0f;
        for (int y = y0; y < y0 + lado; y += 2) {
          const float *a = izq.data() + (size_t)y * (size_t)mitad + (size_t)x0;
          const float *b = der.data() + (size_t)y * (size_t)mitad + (size_t)(x0 + d);
          for (int x = 0; x < lado; x++) c += std::fabs(a[x] - b[x]);
        }
        coste[(size_t)(d + S)] = c;
        total += c;
        if (c < mejor) mejor = c, dMejor = d;
      }
      const float medio = total / (float)(2 * S + 1);
      /* it wins clearly: well below the average cost, and really alike (less than 6 levels of difference per point) */
      if (mejor > 0.55f * medio || mejor / (float)((lado / 2) * lado) > 6.0f) continue;
      /* refined below the point with the parabola of the three costs */
      float fino = (float)dMejor;
      if (dMejor > -S && dMejor < S) {
        const float c0 = coste[(size_t)(dMejor + S - 1)], c1 = mejor, c2 = coste[(size_t)(dMejor + S + 1)];
        const float den = c0 - 2.0f * c1 + c2;
        if (den > 1e-3f) fino += 0.5f * (c0 - c2) / den;
      }
      /* what is at x in the left one is at x + d in the right one: in front of the screen the left eye's image lies to the
         right of the right eye's, that is d negative */
      vistos.push_back(-fino / (float)mitad);
    }
  sal.bloques = (int)vistos.size();
  if (vistos.size() < 12) return sal;
  std::sort(vistos.begin(), vistos.end());
  auto pct = [&](float p) { return vistos[(size_t)std::min((float)(vistos.size() - 1), p * (float)vistos.size())]; };
  sal.normal = pct(0.50f);
  /* the nearest and the farthest: the third from each end, not a percentile. An object that stands out may take few blocks
     (MEASURED: one of 200 x 1000 points at 1 cm did not reach 5 % of the blocks and percentile 95 said 0.0 mm), and with the
     third one two false matches are forgiven. */
  sal.cerca = vistos[vistos.size() - 3];
  sal.lejos = vistos[2];
  sal.valida = true;
  return sal;
}

void DetectorBarra::olvidar() {
  abajo_ = Zona{};
  arriba_ = Zona{};
  puesta_ = Filas2D{};
}

Filas2D DetectorBarra::analizar(const uint8_t *rgba, int w, int h, double ahora, Medida *m) {
  Medida med;
  const std::vector<float> r = residuoPorFila(rgba, w, h, 4);
  if (r.empty()) {
    if (m) *m = med;
    return puesta_;
  }
  const int finArriba = (int)std::lround(kZonaArriba * (float)h), iniAbajo = (int)std::lround(kZonaAbajo * (float)h);
  const int cIni = (int)std::lround(kCentroIni * (float)h), cFin = (int)std::lround(kCentroFin * (float)h);
  std::vector<float> centro;
  for (int y = cIni; y < cFin; y++)
    if (r[(size_t)y] >= 0.0f) centro.push_back(r[(size_t)y]);
  if (!centro.empty()) {
    std::nth_element(centro.begin(), centro.begin() + (long)(centro.size() / 2), centro.end());
    med.centro = centro[centro.size() / 2];
  }
  med.umbral = std::max(kUmbralMin, 3.0f * med.centro + 3.0f);
  med.dividido = med.centro <= kNoDividido;

  /* the first painted row of each area: it has to be accompanied (one more among the five that follow it towards the
     screen's edge) */
  auto acompanada = [&](int y, int paso) {
    int n = 0;
    for (int k = 0; k < 6; k++) {
      const int q = y + k * paso;
      if (q < 0 || q >= h) break;
      if (r[(size_t)q] > med.umbral) n++;
    }
    return n >= 2;
  };
  float extAbajo = 0.0f, extArriba = 0.0f;
  bool sigueAbajo = false, sigueArriba = false;
  if (med.dividido) {
    /* at the bottom: from the area towards the edge. `en` counts what falls inside the strip already set */
    const int bandaAbajo = h - (int)std::lround(abajo_.extension * (float)h);
    int primera = -1, en = 0, enFuertes = 0;
    for (int y = iniAbajo; y < h; y++) {
      const float v = r[(size_t)y];
      med.maxAbajo = std::max(med.maxAbajo, v);
      if (v <= med.umbral) continue;
      med.filasAbajo++;
      if (v > 2.0f * med.umbral) med.fuertesAbajo++;
      if (y >= bandaAbajo) {
        en++;
        if (v > 2.0f * med.umbral) enFuertes++;
      }
      if (primera < 0 && acompanada(y, 1)) primera = y;
    }
    if ((med.filasAbajo >= kFilasMin || med.fuertesAbajo >= 2) && primera >= 0)
      extAbajo = std::min(1.0f - kZonaAbajo, (float)(h - primera) / (float)h + kMargenAbajo);
    sigueAbajo = en >= 2 || enFuertes >= 1;

    const int bandaArriba = (int)std::lround(arriba_.extension * (float)h);
    int ultima = -1;
    en = 0, enFuertes = 0;
    for (int y = finArriba - 1; y >= 0; y--) {
      const float v = r[(size_t)y];
      med.maxArriba = std::max(med.maxArriba, v);
      if (v <= med.umbral) continue;
      med.filasArriba++;
      if (v > 2.0f * med.umbral) med.fuertesArriba++;
      if (y < bandaArriba) {
        en++;
        if (v > 2.0f * med.umbral) enFuertes++;
      }
      if (ultima < 0 && acompanada(y, -1)) ultima = y;
    }
    if ((med.filasArriba >= kFilasMin || med.fuertesArriba >= 2) && ultima >= 0)
      extArriba = std::min(kZonaArriba, (float)(ultima + 1) / (float)h + kMargenArriba);
    sigueArriba = en >= 2 || enFuertes >= 1;
  }

  auto llevar = [&](Zona &z, float ext, bool sigue) {
    if (ext > 0.0f) {
      if (z.previa >= 0.0 && ahora - z.previa <= kDosVeces) z.puesta = true;
      z.previa = ahora;
      z.ultima = ahora;
      /* while it lasts it keeps the largest: otherwise, the strip's edge moves with each analysis */
      z.extension = std::max(z.extension, ext);
    } else if (z.puesta && sigue) {
      z.ultima = ahora;   /* not enough to set it again, but it is still there: it is not removed */
    } else if (z.ultima < 0.0 || ahora - z.ultima > kSoltar) {
      z.puesta = false;
      z.extension = 0.0f;
      z.previa = -1.0;
    }
    return z.puesta ? z.extension : 0.0f;
  };
  puesta_.abajo = llevar(abajo_, extAbajo, sigueAbajo);
  puesta_.arriba = llevar(arriba_, extArriba, sigueArriba);
  if (m) *m = med;
  return puesta_;
}
