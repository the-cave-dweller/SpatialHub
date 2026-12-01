/* hoyos.cpp — see hoyos.h. The filling is done in each eye's destination map, not in the colour. It is cheap because the
   lens's shift goes by columns: the holes are horizontal, so spreading is one row at a time and so is filling. That avoids
   a two-dimensional push-pull pyramid (which is what Samsung's inpaint.push/pull does) and two more textures on the card. */
#include "hoyos.h"
#include "util.h"   /* entornoOdyssey: the environment variable is valid with the new name and with the old one */

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

bool hoyosActivo() {
  static const bool activo = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_HOYOS");
    return !e || e[0] != '0';
  }();
  return activo;
}

namespace {

uint8_t aByte(float v) {
  if (v <= 0.0f) return 0;
  if (v >= 255.0f) return 255;
  return (uint8_t)(v + 0.5f);
}

/* Fills the holes of a row: between two valid points it interpolates weighting by distance (a two-point hole stays almost
   at the nearest neighbour's value), and where only one side is valid it replicates. It is the equivalent, cut down to one
   dimension, of inpaint.push/pull. */
void rellenarFila(float *v, uint8_t *ok, int n) {
  int i = 0;
  while (i < n) {
    if (ok[i]) { i++; continue; }
    int b = i;
    while (b < n && !ok[b]) b++;           /* first valid one to the right */
    const int a = i - 1;                   /* last valid one to the left */
    if (a >= 0 && b < n) {
      const float va = v[a], vb = v[b];
      const float span = (float)(b - a);
      for (int k = a + 1; k < b; k++) {
        const float t = (float)(k - a) / span;
        v[k] = va * (1.0f - t) + vb * t;
        ok[k] = 2;
      }
    } else if (a >= 0) {
      for (int k = a + 1; k < b; k++) { v[k] = v[a]; ok[k] = 2; }
    } else if (b < n) {
      for (int k = i; k < b; k++) { v[k] = v[b]; ok[k] = 2; }
    }
    /* a whole row without any valid point stays as it was: there is nothing to make up */
    i = b > i ? b : i + 1;
  }
}

}  // namespace

int rellenarVistas(const uint8_t *mapa, int n, float ganMapPx, float plano, uint8_t *rg, int *hoyos) {
  if (!mapa || !rg || n < 2) return 0;
  const size_t plane = (size_t)n * (size_t)n;
  /* An eye's shift does not exceed the official limit (+12.67 screen points out of 3840), which on a 518 map is 1.7 points:
     two cells per spread point are plenty. The +1 of slack is for maps of another size. */
  const float tope = 0.0035f * (float)n + 1.0f;
  /* The three buffers stay between frames: allocating them every frame cost a megabyte and a half per map upload. If the
     map's size changes, they are taken again. */
  static std::vector<float> val;
  static std::vector<uint8_t> ok, salida;
  if (val.size() != plane) { val.resize(plane); ok.resize(plane); salida.resize(plane); }
  int rellenos = 0;

  for (int ojo = 0; ojo < 2; ojo++) {
    const float signo = ojo ? -1.0f : 1.0f;   /* left eye: the content goes to the right */
    std::fill(val.begin(), val.end(), 0.0f);
    std::fill(ok.begin(), ok.end(), (uint8_t)0);

    /* Spread the map at its destination. As the shift is only horizontal, each point writes in its own row: it can go in
       threads by rows without two threads stepping on the same cell. */
#ifdef _OPENMP
#pragma omp parallel for schedule(static)
#endif
    for (int y = 0; y < n; y++) {
      for (int x = 0; x < n; x++) {
        const size_t p = (size_t)y * (size_t)n + (size_t)x;
        const float d = (float)mapa[p];
        float s = (d / 255.0f - plano) * ganMapPx;
        if (s > tope) s = tope;
        if (s < -tope) s = -tope;
        const int x0 = (int)std::floor((float)x + signo * s);
        for (int k = 0; k < 2; k++) {
          const int xx = x0 + k;
          if (xx < 0 || xx >= n) continue;
          const size_t idx = (size_t)y * (size_t)n + (size_t)xx;
          /* The nearest surface wins: if an object's edge and the background fall on the same destination spot, the object
             rules. Without this guard the background climbed over the edge there and the border came out smeared. */
          if (!ok[idx] || d > val[idx]) { val[idx] = d; ok[idx] = 1; }
        }
      }
    }

    int faltan = 0;
#ifdef _OPENMP
#pragma omp parallel for schedule(static) reduction(+:faltan)
#endif
    for (int y = 0; y < n; y++) {
      float *v = val.data() + (size_t)y * (size_t)n;
      uint8_t *o = ok.data() + (size_t)y * (size_t)n;
      uint8_t *q = salida.data() + (size_t)y * (size_t)n;
      for (int x = 0; x < n; x++) {
        if (!o[x]) faltan++;
        else q[x] = aByte(v[x]);
      }
      rellenarFila(v, o, n);
      for (int x = 0; x < n; x++)
        if (o[x] == 2) q[x] = aByte(v[x]);
    }
    for (size_t i = 0; i < plane; i++) rg[2 * i + (size_t)ojo] = salida[i];
    rellenos += faltan;
  }
  if (hoyos) *hoyos = rellenos;
  return rellenos;
}
