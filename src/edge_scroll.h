/* edge_scroll.h — (v1.72) Juegos' list scrolls by itself with the mouse near its top or its bottom, the faster the nearer, and has no bar.
   Rodolfo: «quita la barra desplazadora del menu de juegos, que el desplazamiento sea ahi por lejania o cercania al borde del raton». (v1.76) And
   the other tabs too, with a button that turns it on and off: «deja todo ya sin scrollbars», «un botoncito que active o desactive el drag por
   puntero». There the zone is narrower and it waits a moment, as what is clicked is in the rows themselves. Alone:
   tools/prueba_edge_scroll.cpp */
#pragma once

#include <algorithm>

namespace edge {

constexpr float kZone = 0.20f, kMostZone = 130.0f;   /* of the list's height, and in points */
constexpr float kFastest = 1100.0f;                   /* points a second, at the edge itself */
constexpr float kNarrow = 0.45f;                      /* the other tabs' zone, of Juegos' */
constexpr double kWait = 0.40;                        /* and how long the mouse has to be in it */
constexpr double kWaitGames = 0.15;                   /* (v1.77) in Juegos, only not to run on passing through to a cover's button */
constexpr double kApproach = 0.60;                    /* (v1.77) past this in the zone, the mouse is scrolling and not on its way to a button */
inline double wait(bool games) { return games ? kWaitGames : kWait; }

/* points a second (negative: up) with the mouse at `y` of a list `h` tall that is scrolled `at` of `most` */
inline float speed(float y, float h, float at, float most, bool narrow = false) {
  if (!(h > 0.0f) || !(most > 0.0f) || y < 0.0f || y > h) return 0.0f;
  const float zone = std::min(kMostZone, kZone * h) * (narrow ? kNarrow : 1.0f);
  if (y < zone && at > 0.0f) {
    const float k = 1.0f - y / zone;
    return -kFastest * k * k;
  }
  if (y > h - zone && at < most) {
    const float k = 1.0f - (h - y) / zone;
    return kFastest * k * k;
  }
  return 0.0f;
}

}  // namespace edge
