/* paso.h — (v1.18) a film's frames, at a fixed pace («Movie Mode»).
   Rodolfo: «quiero que la pantalla muestre 24», and to «¿hago que Movie Mode reparta los cuadros a paso fijo, aunque
   retrase la imagen un cuadro?»: «Sí, a paso fijo».

   The video's frames do not reach the viewer on pace: MEASURED in the service's log on 28 Nov (28 measurements of 5 s with
   YouTube in the browser), the longest gap between two frames is 61 ms as a median, when a film frame is 41.7, and in 15 of
   the 28 there are gaps of more than 50 ms. Showing each frame as soon as it arrives, those jumps are seen.

   Here a clock of our own gives a "tick" every film frame (every T seconds: T comes from cadencia.h and refines itself), and
   the viewer takes the capture's new frame on the tick, not when it arrives. The clock is set half way between arrival and
   arrival (each arrival corrects it a little: if they come early it advances, if late it falls back), so a frame arriving up
   to half a frame before or after its time still comes out on pace. What it costs: the image goes, on average, half a frame
   behind (21 ms at 24) and up to a whole one.
   If nothing has arrived at a tick (the frame is late), that frame comes out as soon as it arrives and the clock goes on with
   its own; if two arrive between two ticks, the last one comes out (the other is lost: without keeping frames there is no
   other way).
   With the monitor at an integer number of refreshes per frame (119.88 Hz with a 23.976 film: exactly five; it is what
   «Movie Mode · 120 Hz» sets) the clock does not run freely: it is ANCHORED to the viewer's loops, which then draws on every
   refresh, and takes a new frame every N exact loops. That way each film frame lasts N refreshes, not one more or less; only
   when the video's clock and the monitor's have drifted a whole refresh apart (every several minutes) does a frame last one
   more or one less.
   Tested on its own with tools/prueba_paso.cpp */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace paso {

/* the film rate nearest to the measured one (the measured one jitters by 1 %): 23.976, 24 or 25; if it is none, the measured
   one */
inline double nominal(double fps) {
  if (fps >= 23.0 && fps < 24.5) return 23.976;   /* everything cadencia.h takes for film (23 to 25.4) falls in one of the two */
  if (fps >= 24.5 && fps <= 25.4) return 25.0;
  return fps;
}
/* how many exact refreshes a frame of that video lasts on a monitor at `hz` (0 if it is not an integer number: 165 Hz with a
   film gives 6.88). 23.976 and 24 are tried, which cannot be told apart by measuring */
inline int refrescosPorCuadro(double fps, double hz) {
  if (!(fps > 1.0) || !(hz > 1.0)) return 0;
  const double n0 = nominal(fps);
  for (double f : {n0, n0 == 23.976 ? 24.0 : n0}) {
    const double r = hz / f;
    const int n = (int)std::lround(r);
    if (n >= 2 && std::fabs(r - n) < 0.0045 * n) return n;
  }
  return 0;
}
/* of the monitor's modes («3840x2160@119.88», with its index) and the current one, the one of the same resolution that
   leaves an integer number of refreshes per frame (the one with more hertz if there are several). -1 if there is none. In
   *hz, its hertz */
inline int modoParaPelicula(const std::vector<std::pair<int, std::string>> &modos, const std::string &ahora, double fps, double *hz = nullptr) {
  const size_t arroba = ahora.find('@');
  if (arroba == std::string::npos) return -1;
  const std::string res = ahora.substr(0, arroba + 1);
  int mejor = -1;
  double mejorHz = 0.0;
  for (const auto &m : modos) {
    if (m.second.rfind(res, 0) != 0) continue;
    const double h = std::atof(m.second.c_str() + res.size());
    if (refrescosPorCuadro(fps, h) > 0 && h > mejorHz) mejor = m.first, mejorHz = h;
  }
  if (hz) *hz = mejorHz;
  return mejor;
}

}  // namespace paso

struct PasoFijo {
  bool activo = false;
  double T = 0.0;          /* what a frame lasts, refined */
  double T0 = 0.0;         /* the starting one (cadencia.h): T does not stray from it by more than 2 % */
  double proximo = -1.0;   /* the next tick */
  bool debe = false;       /* a tick went by without a frame: the one that arrives comes out on the spot */
  bool hayNuevo = false;   /* a frame not yet taken has arrived */
  double ultimaLlegada = -1.0;
  double ultimaToma = -1.0;   /* when the last frame was taken */
  /* anchored to the monitor's refreshes */
  double refresco = 0.0;   /* what a refresh lasts; 0 = the clock runs freely */
  int N = 0;               /* refreshes per frame */
  double fase = 0.0;       /* how far the tick drifts from half a frame after the arrival (smoothed) */
  int resbalones = 0;      /* times a frame lasted a refresh more or less to follow the video */
  /* for the log (measure before assuming): frames that arrived with another one not yet taken (that one is lost), ticks
     without a frame, and the latest the viewer's loop attended a tick */
  int pisados = 0, vacios = 0;
  double tardeMax = 0.0;

  void quitar() { *this = PasoFijo{}; }
  bool anclado() const { return activo && refresco > 0.0; }
  /* it starts (or is brought up to date) with the measured rate and the monitor's hertz */
  void poner(double ahora, double fps, double hz = 0.0) {
    if (!(fps > 1.0)) return;
    const int n = paso::refrescosPorCuadro(fps, hz);
    const double r = n > 0 ? 1.0 / hz : 0.0;
    const double t0 = n > 0 ? n * r : 1.0 / paso::nominal(fps);
    if (!activo || n != N || std::fabs(r - refresco) > 1e-9) {
      const bool hab = hayNuevo;
      *this = PasoFijo{};
      activo = true, T = T0 = t0, refresco = r, N = n, proximo = ahora + 0.5 * T, hayNuevo = hab;
    } else {
      T0 = t0;
      T = n > 0 ? t0 : std::max(0.98 * T0, std::min(1.02 * T0, T));
    }
  }
  /* a new frame of the capture has arrived (not yet taken) */
  void llegada(double ahora) {
    if (!activo) {
      hayNuevo = true;
      return;
    }
    if (hayNuevo) pisados++;
    hayNuevo = true;
    /* after a stop (pause, a jump in the video) it starts again: the tick, half a frame from this arrival */
    if (ultimaLlegada >= 0.0 && ahora - ultimaLlegada > 3.0 * T) proximo = ahora + 0.5 * T, debe = false, fase = 0.0;
    ultimaLlegada = ahora;
    /* what is left until the next tick should be half a frame */
    double falta = proximo + (refresco > 0.0 ? 0.5 * refresco : 0.0) - ahora;
    falta -= T * std::floor(falta / T);              /* to [0, T) */
    const double error = falta - 0.5 * T;            /* > 0: the tick is too far from the arrival */
    if (refresco > 0.0) {
      fase += 0.03 * (error - fase);                 /* anchored: the count is kept and corrected by whole refreshes */
    } else {
      proximo -= 0.06 * error;
      T = std::max(0.98 * T0, std::min(1.02 * T0, T - 0.003 * error));
    }
  }
  /* is the frame there is taken now? (once per viewer loop) */
  bool toca(double ahora) {
    if (!activo) return hayNuevo ? (hayNuevo = false, true) : false;
    bool toque = false;
    if (ahora >= proximo) {
      toque = true;
      tardeMax = std::max(tardeMax, ahora - proximo);
      if (refresco > 0.0) {
        /* the current loop falls right after a refresh: the next tick, N refreshes later (half of margin) */
        proximo = ahora + N * refresco - 0.5 * refresco;
        /* (with slack: the arrivals are seen at whole refreshes, so the count is around +-half a refresh; at 0.6 it came and
           went: MEASURED in the test, 12 slips in 5 minutes where 2 were due) */
        if (fase > 0.8 * refresco) proximo -= refresco, fase -= refresco, resbalones++;
        else if (fase < -0.8 * refresco) proximo += refresco, fase += refresco, resbalones++;
      } else {
        proximo += T;
        if (proximo <= ahora) proximo = ahora + T - std::fmod(ahora - proximo, T);   /* it was far behind: without piling up ticks */
      }
    }
    if (toque) {
      if (hayNuevo) return hayNuevo = false, debe = false, ultimaToma = ahora, true;
      /* nothing to take. If the frame on screen has almost had its time, the one that arrives comes out on the spot; if it has
         just been put (a late one that came out on the spot), it does not: the next one waits for its tick. Without this,
         after a late one all of them came out on the spot (each tick was left without a frame because the previous one had
         already taken it) */
      vacios++;
      if (ultimaToma < 0.0 || ahora - ultimaToma >= 0.75 * T) debe = true;
      return false;
    }
    if (debe && hayNuevo) return hayNuevo = false, debe = false, ultimaToma = ahora, true;
    return false;
  }
};
