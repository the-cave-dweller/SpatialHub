/* edge_scroll.h — (v1.72) Juegos' list scrolls by itself with the mouse near its top or its bottom, the faster the nearer, and has no bar.
   Rodolfo: «quita la barra desplazadora del menu de juegos, que el desplazamiento sea ahi por lejania o cercania al borde del raton». Alone:
   tools/prueba_edge_scroll.cpp */
#pragma once

#include <algorithm>

namespace edge {

constexpr float kZone = 0.20f, kMostZone = 130.0f;   /* of the list's height, and in points */
constexpr float kFastest = 1100.0f;                   /* points a second, at the edge itself */

/* points a second (negative: up) with the mouse at `y` of a list `h` tall that is scrolled `at` of `most` */
inline float speed(float y, float h, float at, float most) {
  if (!(h > 0.0f) || !(most > 0.0f) || y < 0.0f || y > h) return 0.0f;
  const float zone = std::min(kMostZone, kZone * h);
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
