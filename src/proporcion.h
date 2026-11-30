/* proporcion.h — (v1.18) the aspect of a side-by-side split video: half or full.
   Rodolfo: «algunos videos, al momento en el que se convierten, el lado a lado se muestra simetrico. Por ejemplo, en un
   circulo se ve completamente redondo, pero despues de la conversion el circulo parece ovalado».

   There are two ways of storing a side-by-side video. In the "half" one (almost all of YouTube) the two images are squashed
   to half their width inside a 16:9 frame, and stretching each half to the screen's width restores their shape: it is what
   the weave has always done. In the "full" one each image is at its own size (two 1920x1080 make a 3840x1080 video, 32:9):
   full screen that video shows black bars above and below, and stretching each half to the full width leaves the image
   twice as wide as it is. MEASURED on 29 Nov with a test frame (a circle in each half) through the viewer: in the full one
   the circle comes out 1202 x 601 points; in the half one, 1202 x 1201.

   Fix: recognise the full kind by its bars and enlarge each view until it fills the screen at its aspect (weave.frag,
   tun11.w = how much; the rows of the player's bar are not enlarged: it stays where it is clicked). The bars are looked for
   carefully, because a dark scene or a title on black are not bars:
     - per row the largest "coverage" seen is kept (the share of its points that are not black), with a slow forgetting: a
       real bar never lights up, and the image ends up filling all its rows;
     - the image is looked for from the centre outwards: rows with over half of their points seen lit. A centred title on
       black (the opening of many videos) does not reach that;
     - outside the image there has to be real black (the half of the bar next to the image: further out the player paints
       its title and controls, and that does not count), similar above and below;
     - the maths: the window's width over the image's height. A 16:9 split in two gives 3.56; a wide film split in two,
       4.78; the half kind gives 1.78 to 2.76 (the same as any film). Full from 2.9;
     - and all of that, steady for 3 s.
   Once the full kind is set, it is removed when the image appears in that inner half of the bars for 1.5 s (another video, or
   they were not bars). Side by side only: there are no top-and-bottom examples.
   Tested alone with tools/prueba_proporcion.cpp */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

struct DetectorProporcion {
  bool completo = false;
  float cuanto = 0.0f;         /* what goes to the shader: 0 = half (nothing); otherwise, how much it is enlarged vertically (up to 2) */
  std::vector<float> visto;    /* per row, the largest coverage seen */
  int seguidas = 0;
  float altoPropuesto = 0.0f;  /* the share of the height the image takes, according to the last analysis */
  int filaDe = 0, filaHasta = 0;
  double dentroDesde = -1.0;

  static constexpr float kNegro = 0.07f;      /* a lit point: above this (0..1) */
  static constexpr float kOlvido = 0.997f;    /* at five analyses per second, half in ~46 s */
  static constexpr float kCompleto = 2.9f;
  static constexpr int kSeguidas = 15;        /* 3 s at five analyses per second */

  void olvidar() { *this = DetectorProporcion{}; }

  /* (v1.18) the share of the height the image takes according to what has been seen so far (1 if there are no equal bars
     above and below), and its rows. For the non-squeezed split videos that do not reach "full" (apretado.h) */
  float altoImagen(int lado, int *de = nullptr, int *hasta = nullptr) const {
    if (de) *de = 0;
    if (hasta) *hasta = lado;
    if (lado < 16 || visto.size() != (size_t)lado) return 1.0f;
    const int medio = lado / 2;
    if (visto[(size_t)medio] < 0.5f) return 1.0f;
    int a = medio, b = medio + 1;
    while (a > 0 && visto[(size_t)a - 1] >= 0.5f) a--;
    while (b < lado && visto[(size_t)b] >= 0.5f) b++;
    const int arriba = a, abajo = lado - b;
    if (arriba < 4 || abajo < 4 || std::abs(arriba - abajo) > std::max(3, lado / 50) || b - a < lado / 4) return 1.0f;
    if (de) *de = a;
    if (hasta) *hasta = b;
    return (float)(b - a) / (float)lado;
  }

  /* one analysis over the whole frame (RGBA of lado x lado; `aspecto`, the window's width over its height).
     true if what has to be set (`cuanto`) changed */
  bool analizar(const uint8_t *rgba, int lado, float aspecto, double ahora) {
    if (lado < 16) return false;
    std::vector<float> c((size_t)lado);
    for (int y = 0; y < lado; y++) {
      int n = 0;
      const uint8_t *p = rgba + (size_t)y * lado * 4;
      for (int x = 0; x < lado; x++, p += 4)
        if (0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2] > kNegro * 255.0f) n++;
      c[(size_t)y] = (float)n / (float)lado;
    }
    if (visto.size() != (size_t)lado) visto.assign((size_t)lado, 0.0f);
    for (int y = 0; y < lado; y++) visto[(size_t)y] = std::max(visto[(size_t)y] * kOlvido, c[(size_t)y]);
    if (completo) {
      /* it is removed if the inner half of the bars fills with image */
      const int arriba = filaDe, abajo = lado - filaHasta;
      const int za = std::max(2, arriba / 2), zb = std::max(2, abajo / 2);
      double s = 0;
      int n = 0;
      for (int y = std::max(0, filaDe - za); y < filaDe - 2; y++) s += c[(size_t)y], n++;
      for (int y = filaHasta + 2; y < std::min(lado, filaHasta + zb); y++) s += c[(size_t)y], n++;
      if (n > 0 && s / n >= 0.3) {
        if (dentroDesde < 0.0) dentroDesde = ahora;
        if (ahora - dentroDesde > 1.5) {
          olvidar();
          return true;
        }
      } else {
        dentroDesde = -1.0;
      }
      return false;
    }
    /* the image, from the centre outwards */
    const int medio = lado / 2;
    auto nada = [&] {
      seguidas = 0;
      return false;
    };
    if (visto[(size_t)medio] < 0.5f) return nada();
    int a = medio, b = medio + 1;
    while (a > 0 && visto[(size_t)a - 1] >= 0.5f) a--;
    while (b < lado && visto[(size_t)b] >= 0.5f) b++;
    const int arriba = a, abajo = lado - b;
    if (arriba < 4 || abajo < 4 || std::abs(arriba - abajo) > std::max(3, lado / 50)) return nada();
    /* real black in the half of each bar next to the image (with two rows of transition: the reduced copy mixes them) */
    for (int y = arriba - arriba / 2; y < arriba - 2; y++)
      if (visto[(size_t)y] > 0.02f) return nada();
    for (int y = b + 2; y < b + abajo / 2; y++)
      if (visto[(size_t)y] > 0.02f) return nada();
    const float alto = (float)(b - a) / (float)lado;
    if (aspecto / alto <= kCompleto) return nada();
    if (seguidas > 0 && std::fabs(alto - altoPropuesto) <= 0.012f) seguidas++;
    else seguidas = 1, altoPropuesto = alto;
    if (seguidas < kSeguidas) return false;
    completo = true, filaDe = a, filaHasta = b, dentroDesde = -1.0;
    cuanto = std::min(2.0f, 1.0f / alto);
    return true;
  }
};
