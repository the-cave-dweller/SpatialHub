/* recuadro.h — (v1.18) the box the player paints over a split video when hovering its time bar.
   Rodolfo: «la barra de reproduccion que juntaste para que parezca una barra individual, al momento en el que haces
   el desplazamiento entre los tiempos, el cuadro se ve mal, se ve como incorrecto».

   When the mouse hovers the time bar (or drags it) YouTube shows, above the bar and where the mouse is, a thumbnail of the
   video with its time. That thumbnail falls in ONE of the frame's two halves and above the bar's rows (barra.h). MEASURED on
   29 Nov with two captures of the player passed through the viewer: with the thumbnail in the right half, the bar's strip
   stayed at the bottom 10.9 % and the thumbnail came out in the 3D area, stretched to double and in a single eye; with it in
   the left one, the bar detector took its rows for the bar (the bottom 26 % in 2D) and only the light points of the
   thumbnail were drawn, in pieces (the strip's "controls" are what shines and stands out, and a thumbnail is a photo).

   Fix: find that box and tell the weave (weave.frag, tun14). There it is removed from both views (where one half carries it
   on top, what the other one shows is put) and drawn as it is, in its place and for both eyes. And before looking for the
   bar's rows it is erased from the frame (limpiar), so that they do not pass for the bar.

   How it is found, on the small copy of the whole frame (518 x 518), in its lower part: by cells of 6 x 6 points, whether
   the two halves match there with some shift (up to 12 % of the half's width, as in barra.h); the thumbnail is a frame of
   the video, so all the boxes of its shape and size just above the bar are tried and the one fullest of cells that do not
   match and best surrounded by video that does is taken; the half that carries it is the one with an edge on its four sides,
   and those edges refine it. (Blobs of cells and pairs of standing edges were tried before: with real video the blob merged
   with what the video brings out of the screen, and the thumbnail itself is full of edges.)
   Tested on its own with tools/prueba_recuadro.cpp */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

struct Recuadro {
  bool hay = false;
  float x0 = 0, y0 = 0, x1 = 0, y1 = 0;   /* in the window, from 0 to 1 (and from the top) */
};

struct DetectorRecuadro {
  Recuadro puesto;
  int faltas = 0;

  void olvidar() { *this = DetectorRecuadro{}; }

  /* this frame's box (RGBA of lado x lado, the whole frame as seen on screen), without memory.
     (v1.18, second pass) Rodolfo, with the first one already installed: «sigue esto medio roto». MEASURED on 29 Nov with
     five captures of the player at its scale (2560 x 1440 CSS points): the earlier finder (what does not match between the
     two halves) got 2 of 5 right, and in one it overshot 3.5 % to the left. A video with a lot of separation between its
     two images («Edge of Space») does not match over half the screen, with or without a thumbnail, so that way is not
     possible. Now what the thumbnail has of its own is looked for:
       - a FRAME: four straight and closed edges (standing on the left and right, lying above and below), each one with an
         edge along 82 % of its length, of a thumbnail's size and shape and with its foot between 84 and 93.5 % of the height
         (just above the time bar);
       - that it is NOT also in the other half (a frame of the video itself appears in both, shifted what the video
         separates);
       - and that inside it is a small split video: its left half resembles the right one.
     MEASURED: the five new captures and the two earlier ones, in their place within +-0.5 %; in 76 frames of split video
     without a sign, none (with the frame alone 12 came out; the place and the other half remove them) */
  static Recuadro buscar(const uint8_t *rgba, int lado, float aspecto = 16.0f / 9.0f) {
    Recuadro nada;
    if (lado < 64) return nada;
    const int S = lado, M = lado / 2;
    const int ya = (int)(S * 0.55f), yb = (int)(S * 0.97f), H = yb - ya;
    const float T = 14.0f, kCubre = 0.82f;
    std::vector<float> g((size_t)H * S);
    for (int y = 0; y < H; y++) {
      const uint8_t *p = rgba + (size_t)(y + ya) * S * 4;
      float *d = &g[(size_t)y * S];
      for (int x = 0; x < S; x++, p += 4) d[x] = 0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2];
    }
    /* where there is a standing edge (or in the next column: the small copy leaves it one point away) and where a lying one */
    std::vector<uint8_t> bv((size_t)H * S, 0), bh((size_t)H * S, 0);
    for (int y = 0; y < H; y++)
      for (int x = 1; x < S - 1; x++)
        if (std::fabs(g[(size_t)y * S + x + 1] - g[(size_t)y * S + x - 1]) > T)
          bv[(size_t)y * S + x - 1] = bv[(size_t)y * S + x] = bv[(size_t)y * S + x + 1] = 1;
    for (int y = 1; y < H - 1; y++)
      for (int x = 0; x < S; x++)
        if (std::fabs(g[(size_t)(y + 1) * S + x] - g[(size_t)(y - 1) * S + x]) > T)
          bh[(size_t)(y - 1) * S + x] = bh[(size_t)y * S + x] = bh[(size_t)(y + 1) * S + x] = 1;
    /* sums: cv[y][x] = standing edges of column x up to row y; ch[y][x] = lying ones of row y up to column x */
    std::vector<int> cv((size_t)(H + 1) * S, 0), ch((size_t)H * (S + 1), 0);
    for (int y = 0; y < H; y++)
      for (int x = 0; x < S; x++) {
        cv[(size_t)(y + 1) * S + x] = cv[(size_t)y * S + x] + bv[(size_t)y * S + x];
        ch[(size_t)y * (S + 1) + x + 1] = ch[(size_t)y * (S + 1) + x] + bh[(size_t)y * S + x];
      }
    auto dePie = [&](int x, int y0, int y1) { return (float)(cv[(size_t)y1 * S + x] - cv[(size_t)y0 * S + x]) / (float)(y1 - y0); };
    auto tumbado = [&](int y, int x0, int x1) { return (float)(ch[(size_t)y * (S + 1) + x1] - ch[(size_t)y * (S + 1) + x0]) / (float)(x1 - x0); };
    float mejor = 0.0f;
    int mx0 = 0, my0 = 0, mx1 = 0, my1 = 0;
    std::vector<int> cs;
    for (int h = (int)(S * 0.055f); h < (int)(S * 0.15f); h++)
      for (int y0 = 2; y0 + h < H - 2; y0++) {
        const int y1 = y0 + h;
        if (y1 + ya < (int)(0.84f * S) || y1 + ya > (int)(0.935f * S)) continue;
        /* the columns with a standing edge over the whole height; consecutive ones are one */
        cs.clear();
        int desde = -1, ultima = -10, suma = 0, n = 0;
        for (int x = 1; x < S - 1; x++) {
          if (dePie(x, y0, y1) < kCubre) continue;
          if (x - ultima > 2) {
            if (n > 0) cs.push_back(suma / n);
            desde = x, suma = 0, n = 0;
          }
          suma += x, n++, ultima = x;
        }
        (void)desde;
        if (n > 0) cs.push_back(suma / n);
        for (size_t i = 0; i < cs.size(); i++)
          for (size_t j = i + 1; j < cs.size(); j++) {
            const int x0 = cs[i], x1 = cs[j], w = x1 - x0;
            if (w < (int)(0.06f * S)) continue;
            if (w > (int)(0.21f * S)) break;
            const float forma = (float)w / (float)h * aspecto;
            if (forma < 1.3f || forma > 2.7f) continue;
            const float arriba = tumbado(y0, x0, x1), abajo = tumbado(y1, x0, x1);
            if (arriba < kCubre || abajo < kCubre) continue;
            const float nota = std::min(std::min(dePie(x0, y0, y1), dePie(x1, y0, y1)), std::min(arriba, abajo)) + 0.001f * (float)w;
            if (nota > mejor) mejor = nota, mx0 = x0, my0 = y0, mx1 = x1, my1 = y1;
          }
      }
    if (mejor <= 0.0f) return nada;
    /* the same frame in the other half? Then it is the video's image */
    {
      float otra = 0.0f;
      const int corre = std::max(2, (int)(M * 0.12f));
      for (int d : {M, -M})
        for (int sft = -corre; sft <= corre; sft++) {
          const int xa = mx0 + d + sft, xb = mx1 + d + sft;
          if (xa < 1 || xb >= S - 1) continue;
          otra = std::max(otra, std::min(std::min(dePie(xa, my0, my1), dePie(xb, my0, my1)), std::min(tumbado(my0, xa, xb), tumbado(my1, xa, xb))));
        }
      if (otra >= 0.6f) return nada;
    }
    /* inside, a small split one: the left half resembles the right one (if there is image to compare) */
    {
      const int ix0 = mx0 + 2, ix1 = mx1 - 1, iy0 = my0 + 2, iy1 = my1 - 1, an = ix1 - ix0, al = iy1 - iy0, w = an / 2;
      if (w >= 8 && al >= 8) {
        double s1 = 0, s2 = 0;
        for (int y = iy0; y < iy1; y++)
          for (int x = ix0; x < ix1; x++) s1 += g[(size_t)y * S + x], s2 += (double)g[(size_t)y * S + x] * g[(size_t)y * S + x];
        const double nn = (double)an * al, desv = std::sqrt(std::max(0.0, s2 / nn - (s1 / nn) * (s1 / nn)));
        if (desv >= 6.0) {
          double mejorC = -1.0;
          for (int sft = -3; sft <= 3; sft++) {
            const int d0 = an - w + sft;
            if (d0 < 0 || d0 + w > an) continue;
            double sa = 0, sb = 0, saa = 0, sbb = 0, sab = 0;
            for (int y = iy0; y < iy1; y++)
              for (int x = 0; x < w; x++) {
                const double a = g[(size_t)y * S + ix0 + x], b = g[(size_t)y * S + ix0 + d0 + x];
                sa += a, sb += b, saa += a * a, sbb += b * b, sab += a * b;
              }
            const double k = (double)w * al, va = saa - sa * sa / k, vb = sbb - sb * sb / k;
            if (va > 1e-3 && vb > 1e-3) mejorC = std::max(mejorC, (sab - sa * sb / k) / std::sqrt(va * vb));
          }
          if (mejorC < 0.35) return nada;
        }
      }
    }
    Recuadro r;
    r.hay = true;
    r.x0 = (float)mx0 / (float)S, r.x1 = (float)(mx1 + 1) / (float)S;
    r.y0 = (float)(my0 + ya) / (float)S, r.y1 = (float)(my1 + ya + 1) / (float)S;
    return r;
  }

  /* an analysis with memory: it appears as soon as it is seen and is removed after four analyses without seeing it (v1.18,
     second pass: it was two, and in Rodolfo's log it came and went several times per second) */
  Recuadro analizar(const uint8_t *rgba, int lado) {
    const Recuadro r = buscar(rgba, lado);
    if (r.hay) {
      puesto = r, faltas = 0;
    } else if (puesto.hay && ++faltas >= 4) {
      puesto = Recuadro{}, faltas = 0;
    }
    return puesto;
  }

  /* the frame without the box: where one half carries it, the other one's content is copied (to look for the bar's rows
     afterwards) */
  static void limpiar(std::vector<uint8_t> &rgba, int lado, const Recuadro &r) {
    if (!r.hay) return;
    const int mitad = lado / 2;
    const int x0 = std::max(0, (int)(r.x0 * lado)), x1 = std::min(lado, (int)std::ceil(r.x1 * lado));
    const int y0 = std::max(0, (int)(r.y0 * lado)), y1 = std::min(lado, (int)std::ceil(r.y1 * lado));
    for (int y = y0; y < y1; y++)
      for (int x = x0; x < x1; x++) {
        const int o = x < mitad ? x + mitad : x - mitad;
        if (o < 0 || o >= lado) continue;
        for (int c = 0; c < 4; c++) rgba[((size_t)y * lado + x) * 4 + c] = rgba[((size_t)y * lado + o) * 4 + c];
      }
  }
};
