/* tipovideo.h — the kind of video (normal, split side by side or top and bottom), looking at the image. Used by the viewer
   with `--detectar` (vkview.cpp); apart here, without Vulkan, to test it on its own: tools/prueba_tipo.cpp

   In a split video the two halves are almost the same image, shifted a few points horizontally (the parallax); in a normal
   one they look nothing alike. Two things are looked at, on the small frame already read for the network (reduced to half):
   the likeness of the image and that of the detail (the image minus its blurred version), with the right half shifted up to
   6 points. With the image alone, a landscape (sky above and ground below in both halves) looked split; with the detail
   alone, a dark film got close to a 3D one of soft detail. MEASURED 26 Nov with three side by side 3D videos and three
   normal ones from YouTube (windows of 3 s, 5 samples per second): the 3D ones give image 0.77-0.99 and detail 0.27-0.83;
   the normal ones, image up to 0.86 with detail up to 0.03 (landscape) or detail up to 0.21 with image up to 0.50 (film).
   Rule: split if image > 0.65 AND detail > 0.12 (18 of 18 windows in the 3D ones, 0 of 18 in the normal ones). Top and
   bottom, the same with the upper and lower halves (no measured examples yet). A window is decided with 3 s that have image
   (not black); at 8 s at most.

   (v1.18) It is no longer looked at only once. Rodolfo: «Analiza a fondo porque no se activa siempre en videos sbs 3d, en
   ocasiones falla». Before, it was decided with the first window and not looked at again: if those 3 s fell on an ad, on
   the video's opening (a 2D title across the whole width) or on a hard scene, the video stayed «normal» to the end.
   MEASURED on 29 Nov with four split YouTube videos and one normal (the same rule, windows of 3 s spread over the video,
   and thirteen of its frames through this very detector inside the viewer):
     - an ad before the video: image 0.06 · detail 0.02;
     - the 2D opening of a compilation (its first 4.5 s): image -0.17 · detail 0.07; from there, 0.98 · 0.76;
     - split scenes the rule does not see (a lot of fine texture with a lot of depth, things that come out of the screen): 3
       of 36 windows in one compilation and 8 of 61 in another, isolated, with image 0.35-0.82 and detail 0.06-0.26; in a
       trailer and in an anime, none of 29 and of 47;
     - the normal video (landscapes): none of 71 windows, with image up to 0.81 and detail up to 0.09: the thresholds cannot
       be lowered, the hard scenes and the landscapes overlap.
   Now: the first window decides as before (if it comes out split, it is switched at 3 s). If it comes out normal, looking
   goes on, more slowly (two samples per second) and more carefully, because there are many windows along a film: it is
   switched with a clear window (image > 0.80 AND detail > 0.25: far from everything normal measured) or with two windows in
   a row that pass the rule. And looking stops as soon as somebody else changes the mode (the user, with the pill or a key):
   what the user chooses is not argued with.
   As the whole video is now looked at, what used to be a 3 s risk is one of hours: that is why black bars are removed from
   the comparison (see medir()). On 73 loose frames of four split videos and 105 of seven normal ones (landscapes,
   animation, interview, trailer with bars, 4:3 music video, split-screen game), the rule gives 61 of 73 and 1 of 105: the
   one left is a top and bottom split-screen game (0.66 · 0.42), which frame by frame cannot be told from a split video.
   Comparing piece by piece (each with its shift) was also tried: it recovered seven of the hard split ones, but that same
   split-screen game also passed as side by side (its two players carry the same sign in the same place). It was not put in */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

struct DetectorTipo {
  bool activo = false, decidido = false;
  bool vigilando = false;   /* (v1.18) the first window came out normal: looking goes on */
  int previo = 0;           /* (v1.18) what the previous window said while watching (0, 2 or 4) */
  int ventanas = 0;         /* (v1.18) the closed windows */
  double desde = -1.0, ultima = -1.0;
  std::vector<float> lumLR, detLR, lumTB, detTB;

  static constexpr double kVentana = 3.0, kTope = 8.0;   /* a window: 3 s with image; 8 s at most */
  static constexpr double kCadaVigilando = 0.45;         /* watching: one sample every half second (with slack) */
  static constexpr size_t kMinimas = 5;                  /* samples with image to close a window at 3 s */

  static float ncc(const std::vector<float> &a, const std::vector<float> &b, int w, int ax, int bx, int ay, int by, int ancho,
                   int alto) {
    double sa = 0, sb = 0, saa = 0, sbb = 0, sab = 0;
    const int n = ancho * alto;
    for (int y = 0; y < alto; y++)
      for (int x = 0; x < ancho; x++) {
        const double va = a[(size_t)(ay + y) * w + ax + x], vb = b[(size_t)(by + y) * w + bx + x];
        sa += va, sb += vb, saa += va * va, sbb += vb * vb, sab += va * vb;
      }
    const double ca = saa - sa * sa / n, cb = sbb - sb * sb / n, cab = sab - sa * sb / n;
    return (ca > 1e-9 && cb > 1e-9) ? (float)(cab / std::sqrt(ca * cb)) : 0.0f;
  }
  /* the best likeness between two rectangles of `img` (width `w`) of the same size, with the second one shifted horizontally
     up to `d` */
  static float mejor(const std::vector<float> &img, int w, int ax, int ay, int bx, int by, int ancho, int alto, int d) {
    float m = -1.0f;
    for (int dx = -d; dx <= d; dx++) {
      const int a0 = dx >= 0 ? ax + dx : ax, b0 = dx >= 0 ? bx : bx - dx, an = ancho - std::abs(dx);
      m = std::max(m, ncc(img, img, w, a0, b0, ay, by, an, alto));
    }
    return m;
  }
  /* what a frame measures (RGBA of sz x sz): the likeness of image and of detail, side by side and top and bottom.
     false = almost without image (black, a fade): it does not count */
  static bool medir(const uint8_t *rgba, int sz, float &iLR, float &dLR, float &iTB, float &dTB) {
    const int n = sz / 2;
    std::vector<float> g((size_t)n * n), b((size_t)n * n), t((size_t)n * n), h((size_t)n * n);
    for (int y = 0; y < n; y++)
      for (int x = 0; x < n; x++) {
        float s = 0.0f;
        for (int k = 0; k < 4; k++) {
          const uint8_t *p = rgba + ((size_t)(2 * y + (k >> 1)) * sz + (size_t)(2 * x + (k & 1))) * 4;
          s += 0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2];
        }
        g[(size_t)y * n + x] = s / (4.0f * 255.0f);
      }
    /* the blur: [1 4 6 4 1] / 16 in both directions, twice */
    auto pasa = [&](const std::vector<float> &de, std::vector<float> &a, bool horizontal) {
      static const float k[5] = {1 / 16.f, 4 / 16.f, 6 / 16.f, 4 / 16.f, 1 / 16.f};
      for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
          float s = 0.0f;
          for (int j = -2; j <= 2; j++) {
            const int xx = horizontal ? std::max(0, std::min(n - 1, x + j)) : x, yy = horizontal ? y : std::max(0, std::min(n - 1, y + j));
            s += k[j + 2] * de[(size_t)yy * n + xx];
          }
          a[(size_t)y * n + x] = s;
        }
    };
    pasa(g, t, true), pasa(t, b, false), pasa(b, t, true), pasa(t, b, false);
    for (size_t i = 0; i < h.size(); i++) h[i] = g[i] - b[i];
    /* with little image (black, a fade) the sample does not count */
    auto desv = [&](int x0, int ancho) {
      double s = 0, ss = 0;
      for (int y = 0; y < n; y++)
        for (int x = x0; x < x0 + ancho; x++) s += g[(size_t)y * n + x], ss += (double)g[(size_t)y * n + x] * g[(size_t)y * n + x];
      const double m = s / (ancho * n);
      return std::sqrt(std::max(0.0, ss / (ancho * n) - m * m));
    };
    const int mitad = n / 2;
    if (std::min(desv(0, mitad), desv(mitad, mitad)) <= 0.03) return false;
    /* (v1.18) the black bars, out of the comparison. A film with bars above and below has the same bar edge in both side by
       side halves, and a 4:3 one with bars on the sides has it in both top and bottom halves: that edge matches by itself,
       with any shift. MEASURED on 29 Nov with loose frames of normal videos: a 4:3 music video gave, top and bottom, image
       0.66 · detail 0.66 (it passed the rule: it would have been set to «top and bottom»), and without its bars 0.37 ·
       0.04; a trailer with bars, side by side 0.63 · 0.46. For side by side only the black rows above and below are removed
       (both halves share them); for top and bottom, only the columns on the sides. Not the others: in a split one each half
       carries its own */
    auto negra = [&](int k, bool fila) {
      double s = 0;
      float mx = 0.0f;
      for (int j = 0; j < n; j++) {
        const float v = fila ? g[(size_t)k * n + j] : g[(size_t)j * n + k];
        s += v, mx = std::max(mx, v);
      }
      return s / n < 0.035 && mx < 0.10f;
    };
    auto banda = [&](bool fila, int &de, int &hasta) {
      de = 0, hasta = n;
      while (de < n * 2 / 5 && negra(de, fila)) de++;
      while (hasta > n * 3 / 5 && negra(hasta - 1, fila)) hasta--;
      if (de > 0) de += 3;          /* the blur mixes the bar with the image in its three neighbouring points */
      if (hasta < n) hasta -= 3;
    };
    int y0, y1, x0, x1;
    banda(true, y0, y1), banda(false, x0, x1);
    iLR = mejor(g, n, 0, y0, mitad, y0, mitad, y1 - y0, 6);
    dLR = mejor(h, n, 0, y0, mitad, y0, mitad, y1 - y0, 6);
    iTB = mejor(g, n, x0, 0, x0, mitad, x1 - x0, mitad, 6);
    dTB = mejor(h, n, x0, 0, x0, mitad, x1 - x0, mitad, 6);
    return true;
  }
  /* the rule: 0 normal · 2 side by side · 4 top and bottom */
  static int regla(float iLR, float dLR, float iTB, float dTB) {
    return (iLR > 0.65f && dLR > 0.12f) ? 2 : ((iTB > 0.65f && dTB > 0.12f) ? 4 : 0);
  }
  /* a clear window: far from everything normal measured (image up to 0.86 with detail up to 0.09; detail up to 0.35 with
     image up to 0.50) */
  static bool clara(int tipo, float iLR, float dLR, float iTB, float dTB) {
    return tipo == 2 ? (iLR > 0.80f && dLR > 0.25f) : (tipo == 4 && iTB > 0.80f && dTB > 0.25f);
  }
  /* (v1.18) somebody else changed the mode (the user): no more looking */
  void parar() { decidido = true; }

  /* one sample; true if it has to switch to `tipo` (2 side by side, 4 top and bottom). After a true there is no more
     looking */
  bool muestra(const uint8_t *rgba, int sz, double ahora, int &tipo) {
    if (!activo || decidido) return false;
    if (vigilando && ultima >= 0.0 && ahora - ultima < kCadaVigilando) return false;
    ultima = ahora;
    if (desde < 0.0) desde = ahora;
    float iLR0 = 0, dLR0 = 0, iTB0 = 0, dTB0 = 0;
    if (medir(rgba, sz, iLR0, dLR0, iTB0, dTB0)) lumLR.push_back(iLR0), detLR.push_back(dLR0), lumTB.push_back(iTB0), detTB.push_back(dTB0);
    const bool bastan = ahora - desde >= kVentana && lumLR.size() >= kMinimas;
    if (!bastan && ahora - desde < kTope) return false;
    /* the window closes */
    auto mediana = [](std::vector<float> v) {
      if (v.empty()) return 0.0f;
      std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
      return v[v.size() / 2];
    };
    const float iLR = mediana(lumLR), dLR = mediana(detLR), iTB = mediana(lumTB), dTB = mediana(detTB);
    const size_t muestras = lumLR.size();
    const double dura = ahora - desde;
    const int v = regla(iLR, dLR, iTB, dTB);
    lumLR.clear(), detLR.clear(), lumTB.clear(), detTB.clear();
    desde = -1.0;
    ventanas++;
    auto nombre = [](int t) { return t == 2 ? "video dividido lado a lado" : t == 4 ? "video dividido arriba y abajo" : "video normal"; };
    if (!vigilando) {
      /* the first window: as always */
      std::printf("[tipo] %s en %.1f s (%zu muestras con imagen): lado a lado imagen %.2f detalle %.2f · arriba/abajo imagen %.2f "
                  "detalle %.2f%s\n",
                  nombre(v), dura, muestras, iLR, dLR, iTB, dTB, v == 0 ? " · se sigue mirando por si cambia" : "");
      std::fflush(stdout);
      if (v != 0) {
        decidido = true, tipo = v;
        return true;
      }
      vigilando = true, previo = 0;
      return false;
    }
    /* watching. A window almost without image neither counts nor breaks the streak */
    if (muestras < 3) return false;
    const bool ya = v != 0 && (clara(v, iLR, dLR, iTB, dTB) || v == previo);
    if (v != 0 || previo != 0) {   /* it is only said when something moves: a normal film does not fill the log */
      std::printf("[tipo] ventana %d (%.1f s, %zu muestras): %s · lado a lado imagen %.2f detalle %.2f · arriba/abajo imagen %.2f detalle "
                  "%.2f · %s\n",
                  ventanas, dura, muestras, nombre(v), iLR, dLR, iTB, dTB,
                  ya ? "se cambia" : v != 0 ? "se confirma con la siguiente" : "no se confirmo");
      std::fflush(stdout);
    }
    if (ya) {
      decidido = true, tipo = v;
      return true;
    }
    previo = v;
    return false;
  }
};
