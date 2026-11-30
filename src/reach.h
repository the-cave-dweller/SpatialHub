/* reach.h — how far the two eyes may go apart with the depth network: the per-eye caps (Samsung's, 12.67 px in front and 9.98
   behind at 3840) times the reach. The rule (v1.12) is 0.3 degrees of parallax at the eyes' distance and never below x1: at
   his distance, 62 to 72 cm, it is always x1. (v1.50) Over a video there is a margin on top, chosen with a slider at the foot
   of the relief's menu and kept in serve.conf (`alcance_margen`, in percent). Rodolfo: «puedes volver a probar un margen
   ligero de alcance? quiero un poco de parallax en mis videos», «un paralaje ligero, como el de windows». Samsung's own
   configuration multiplies what goes past its thresholds by 1.035 in front and 1.129 behind (vcs.angular m(+) and m(-)): a
   tenth more, not a half. The half (x1.44) and the whole degree (x2.88) of v1.12 were too much, with the edges of then */
#pragma once

#include <algorithm>
#include <cmath>

namespace reach {

inline constexpr int kMost = 50;      /* the slider's end: x1.5 */
inline constexpr int kDefault = 15;   /* x1.15: 14.6 px in front and 11.5 behind per eye */

/* the reach at `cm` from the screen with that margin (in percent) */
inline float reachAt(double cm, int margin) {
  const double mm = std::max(300.0, std::min(1500.0, cm * 10.0));
  const double rule = mm * std::tan(0.3 * M_PI / 180.0) / (2.0 * 12.67 * (598.0 / 3840.0));
  return (float)(std::max(1.0, std::min(4.0, rule)) * (1.0 + (double)std::max(0, std::min(kMost, margin)) / 100.0));
}

}  // namespace reach
