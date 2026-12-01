/* cadencia.h — (v1.18) at how many frames per second the incoming video runs, and whether that is a film's pace.
   Rodolfo: «Cuando detectes que un video va a 24 cuadros por segundo, significa que es una pelicula. Quiero que
   automaticamente añadas al hub un boton que diga Movie Mode, para que [...] pongas todo el visor a los 24 frames,
   igual que la pelicula».

   What is known of the video is when each new capture frame arrives. The compositor sends them when the window changes,
   which with a full screen video is when the video changes frame; but they do not arrive at an exact pace (they follow the
   monitor's refresh: at 165 Hz, a film frame lasts 6 or 7 refreshes), sometimes one is lost and sometimes an extra one
   arrives (the mouse, a notification). So the frames of one second are not counted: the last seconds are taken, the usual
   time between arrivals is looked at (the median), one that arrives much earlier is an extra and one that takes twice or
   three times as long counts for two or three; the frames per second are the frames counted over the time they took. Film
   is from 23 to 25.4 (23.976, 24 and 25), with most frames on pace, sustained 3 s to turn on and another 3 to turn off.
   Tested alone with tools/prueba_cadencia.cpp */
#pragma once

#include <algorithm>
#include <cmath>
#include <deque>
#include <vector>

struct Cadencia {
  std::deque<double> llegadas;   /* when each new frame arrived, the last kVentana seconds */
  double fps = 0.0;              /* 0 = not known yet */
  double alPaso = 0.0;           /* the share of frames that arrive on pace */
  bool pelicula = false;
  double desde = -1.0;           /* since when the measurement has been saying the opposite of `pelicula` */
  double mirado = -1.0;

  static constexpr double kVentana = 5.0;

  void olvidar() { *this = Cadencia{}; }
  /* a new video frame arrives */
  void cuadro(double ahora) {
    llegadas.push_back(ahora);
    while (!llegadas.empty() && ahora - llegadas.front() > kVentana) llegadas.pop_front();
  }
  /* the count is redone (twice per second is enough); true if `pelicula` changed */
  bool mirar(double ahora) {
    if (mirado >= 0.0 && ahora - mirado < 0.5) return false;
    mirado = ahora;
    while (!llegadas.empty() && ahora - llegadas.front() > kVentana) llegadas.pop_front();
    fps = 0.0, alPaso = 0.0;
    if (llegadas.size() >= 40 && llegadas.back() - llegadas.front() >= 3.0) {
      /* (v1.18, second pass, with Movie Mode at a fixed pace) The arrivals are fitted to a COMB of fixed period: each one
         falls on the nearest tooth (the next one, or two or three further if frames were lost; the same one, if it is an
         extra frame, which does not count), and the comb is corrected 30 % towards each arrival. The period comes from the
         fit itself (first the average interval, and two more passes with the refined one). More than four teeth is a stall:
         it starts over and that stretch does not count. "On pace": the arrivals within 0.35 periods of their tooth.
         It used to count interval by interval from the median, with "one frame" up to 1.7 medians: with the jumpy arrivals
         of a real capture, two frames very close together (20 and 45 ms) counted as one. MEASURED in the separate
         compositor with jumps of +-12 ms: a 23.976 video came out at times as 23.4 or 22.6, the button went away and the
         fixed-pace clock ran slow (114 frames out of 120 every 5 s). Counting by intervals cannot be fixed (other limits
         were tried: either it broke film at 59.94 Hz, or it counted too many or too few): against the comb each arrival
         deviates only by its own jump, not by the sum of two */
      double per = (llegadas.back() - llegadas.front()) / (double)(llegadas.size() - 1);
      double cuadros = 0.0, tiempo = 0.0;
      double buenos = 0.0, vistos = 0.0;
      for (int vuelta = 0; vuelta < 3 && per > 0.0; vuelta++) {
        cuadros = tiempo = buenos = vistos = 0.0;
        double e = llegadas.front(), ini = e;   /* the tooth it is on, and where the stretch without stalls began */
        for (size_t k = 1; k < llegadas.size(); k++) {
          const double n = std::round((llegadas[k] - e) / per);
          if (n < 1.0) continue;
          if (n > 4.0) {
            tiempo += e - ini;
            ini = e = llegadas[k];
            continue;
          }
          const double diente = e + n * per, error = llegadas[k] - diente;
          cuadros += n, vistos += 1.0;
          if (std::fabs(error) <= 0.35 * per) buenos += 1.0;
          e = diente + 0.3 * error;
        }
        tiempo += e - ini;
        if (cuadros > 0.0 && tiempo > 0.0) per = tiempo / cuadros;
      }
      if (tiempo > 0.0 && vistos > 0) fps = cuadros / tiempo, alPaso = (double)buenos / (double)vistos;
    }
    const bool ahoraSi = fps >= 23.0 && fps <= 25.4 && alPaso >= 0.75;
    if (ahoraSi == pelicula) {
      desde = -1.0;
      return false;
    }
    if (desde < 0.0) desde = ahora;
    if (ahora - desde < 3.0) return false;
    pelicula = ahoraSi, desde = -1.0;
    return true;
  }
};
