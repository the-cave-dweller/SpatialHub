/* prueba_euro.cpp — the tracking filter without a camera (v0.60).
   Simulates a head at 60 cm with the detection's noise and passes it through what HeadTracker::publish does: median of
   three and then the filter (the earlier exponential, alpha 0.35 per frame, or today's One-Euro). It measures two things:
     - at rest: how much the filtered pose jitters, and that translated into cycles of the weave's phase
       (at 60 cm: 5.239/60 = 0.087 cycles per cm of x at the centre; 5.239*30/60^2 = 0.044 cycles per cm of z at the edge,
       30 cm from the centre). The eye that must see black has +-0.04 of margin.
     - in motion: how far the filtered pose lags when the head moves at 20 cm/s.
   The noise: measured on the panel on 25 Nov with the face still at 60 cm, the camera gives z with +-30 mm of spread from
   frame to frame; x jitters less, but the transform to the panel passes part of z to it. Here x with 0.8 cm and z with 3 cm
   of deviation (Gaussian), plus 3 % of frames with a jerk of up to 6 cm.

   build and use (off the panel):
     g++ -O2 -std=c++17 -Isrc tools/prueba_euro.cpp -o /tmp/euro && /tmp/euro [minCorte] [beta]
*/
#include "track.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

struct Resultado {
  double sdX = 0, sdZ = 0, faseCentro = 0, faseBorde = 0, retraso = 0;
};

static Resultado correr(bool euro, double minCorte, double beta) {
  std::mt19937 gen(12345);   /* the same sequence for both filters */
  std::normal_distribution<double> rx(0.0, 0.8), rz(0.0, 3.0);
  std::uniform_real_distribution<double> u(0.0, 1.0);
  const double fps = 60.0, dt = 1.0 / fps;
  FiltroEuro f[2];
  for (FiltroEuro &e : f) { e.minCorte = minCorte; e.beta = beta; }
  std::vector<double> hx, hz;
  double lx = 0, lz = 0;
  bool listo = false;
  std::vector<double> qx, qz;
  double retraso = 0;
  /* 0-5 s still at (0, 60); 5-6 s moving in x at 20 cm/s; 6-8 s still at (20, 60) */
  for (int n = 0; n < (int)(8 * fps); n++) {
    const double t = n * dt;
    const double verdadX = t < 5 ? 0 : (t < 6 ? 20 * (t - 5) : 20);
    const double verdadZ = 60;
    double ox = verdadX + rx(gen), oz = verdadZ + rz(gen);
    if (u(gen) < 0.03) { ox += (u(gen) - 0.5) * 12; oz += (u(gen) - 0.5) * 12; }
    hx.push_back(ox);
    hz.push_back(oz);
    if (hx.size() > 3) { hx.erase(hx.begin()); hz.erase(hz.begin()); }
    std::vector<double> sx = hx, sz = hz;
    std::sort(sx.begin(), sx.end());
    std::sort(sz.begin(), sz.end());
    const double mx = sx[sx.size() / 2], mz = sz[sz.size() / 2];
    if (euro) {
      lx = f[0].paso(mx, t);
      lz = f[1].paso(mz, t);
    } else {
      lx = listo ? lx + (mx - lx) * 0.35 : mx;
      lz = listo ? lz + (mz - lz) * 0.35 : mz;
    }
    listo = true;
    if (t > 1 && t < 5) { qx.push_back(lx); qz.push_back(lz); }
    if (t >= 5 && t < 6.5) retraso = std::max(retraso, std::fabs(verdadX - lx));
  }
  auto sd = [](const std::vector<double> &v) {
    double m = 0, s = 0;
    for (double a : v) m += a;
    m /= v.size();
    for (double a : v) s += (a - m) * (a - m);
    return std::sqrt(s / v.size());
  };
  Resultado r;
  r.sdX = sd(qx);
  r.sdZ = sd(qz);
  r.faseCentro = r.sdX * 5.239 / 60.0;
  r.faseBorde = std::hypot(r.sdX * 5.239 / 60.0, r.sdZ * 5.239 * 30.0 / 3600.0);
  r.retraso = retraso;
  return r;
}

int main(int argc, char **argv) {
  const double minCorte = argc > 1 ? std::atof(argv[1]) : 0.6;
  const double beta = argc > 2 ? std::atof(argv[2]) : 0.01;
  const Resultado a = correr(false, minCorte, beta), b = correr(true, minCorte, beta);
  std::printf("                        temblor quieto (desv.)     fase que tiembla (ciclos)   retraso max a 20 cm/s\n");
  std::printf("exponencial alfa 0,35   x %.2f cm   z %.2f cm      centro %.3f  borde %.3f      %.1f cm\n", a.sdX, a.sdZ,
              a.faseCentro, a.faseBorde, a.retraso);
  std::printf("One-Euro %.2f / %.2f     x %.2f cm   z %.2f cm      centro %.3f  borde %.3f      %.1f cm\n", minCorte, beta,
              b.sdX, b.sdZ, b.faseCentro, b.faseBorde, b.retraso);
  std::printf("margen del ojo que debe ver negro: +-0,04 ciclos\n");
  return 0;
}
