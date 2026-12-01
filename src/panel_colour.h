/* panel_colour.h — (v1.66) the matrix from sRGB to the panel's own colours, from the primaries of its EDID (bytes 25 to 34).
   With the window in HDR10 each subpixel is driven as it is written (native_out.frag), so each eye's colours have to be converted before
   the weave. Converting to BT.2020, as the desktop does, gave paler colours (Rodolfo: «en el verde como verde más claro, en el azul como
   tirando moradito»): the G90XF does not undo BT.2020, it drives its own primaries. With the panel's, the colours come out as those that were seen
   before, and white stays white. Nothing here knows Vulkan */
#pragma once

#include <cmath>
#include <cstdint>
#include <string>

#include "util.h"

namespace panelcolour {

/* sRGB to BT.2020, by rows: what is used when the EDID does not say the primaries */
constexpr float kToBt2020[9] = {0.6274f, 0.3293f, 0.0433f, 0.0691f, 0.9195f, 0.0114f, 0.0164f, 0.0880f, 0.8956f};

inline void inverse(const double a[9], double o[9]) {
  const double d = a[0] * (a[4] * a[8] - a[5] * a[7]) - a[1] * (a[3] * a[8] - a[5] * a[6]) + a[2] * (a[3] * a[7] - a[4] * a[6]);
  o[0] = (a[4] * a[8] - a[5] * a[7]) / d, o[1] = (a[2] * a[7] - a[1] * a[8]) / d, o[2] = (a[1] * a[5] - a[2] * a[4]) / d;
  o[3] = (a[5] * a[6] - a[3] * a[8]) / d, o[4] = (a[0] * a[8] - a[2] * a[6]) / d, o[5] = (a[2] * a[3] - a[0] * a[5]) / d;
  o[6] = (a[3] * a[7] - a[4] * a[6]) / d, o[7] = (a[1] * a[6] - a[0] * a[7]) / d, o[8] = (a[0] * a[4] - a[1] * a[3]) / d;
}

/* primaries (with D65 as the white) -> XYZ */
inline bool toXyz(double rx, double ry, double gx, double gy, double bx, double by, double o[9]) {
  if (!(ry > 0 && gy > 0 && by > 0)) return false;
  const double p[9] = {rx / ry, gx / gy, bx / by, 1, 1, 1, (1 - rx - ry) / ry, (1 - gx - gy) / gy, (1 - bx - by) / by};
  const double w[3] = {0.3127 / 0.3290, 1.0, (1 - 0.3127 - 0.3290) / 0.3290};
  double pi[9];
  inverse(p, pi);
  for (int c = 0; c < 3; c++) {
    const double s = pi[c * 3] * w[0] + pi[c * 3 + 1] * w[1] + pi[c * 3 + 2] * w[2];
    for (int r = 0; r < 3; r++) o[r * 3 + c] = p[r * 3 + c] * s;
  }
  return true;
}

/* the matrix of an EDID; false = it does not say the primaries, or what it says makes no sense */
inline bool fromEdid(const std::string &edid, float m[9]) {
  if (edid.size() < 128) return false;
  const uint8_t *e = reinterpret_cast<const uint8_t *>(edid.data());
  auto get = [](uint8_t hi, uint8_t lo, int sh) { return (double)(((unsigned)hi << 2) | ((lo >> sh) & 3u)) / 1024.0; };
  double panel[9], srgb[9], inv[9];
  if (!toXyz(get(e[27], e[25], 6), get(e[28], e[25], 4), get(e[29], e[25], 2), get(e[30], e[25], 0), get(e[31], e[26], 6), get(e[32], e[26], 4), panel) ||
      !toXyz(0.640, 0.330, 0.300, 0.600, 0.150, 0.060, srgb))
    return false;
  inverse(panel, inv);
  float t[9];
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 3; j++) {
      const double v = inv[i * 3] * srgb[j] + inv[i * 3 + 1] * srgb[3 + j] + inv[i * 3 + 2] * srgb[6 + j];
      if (!std::isfinite(v) || v < -0.2 || v > 1.3) return false;
      t[i * 3 + j] = (float)v;
    }
  for (int i = 0; i < 9; i++) m[i] = t[i];
  return true;
}

/* that of an output of the desktop ("DP-4") */
inline bool ofOutput(const std::string &name, float m[9]) {
  if (name.empty()) return false;
  for (int i = 0; i < 8; i++) {
    std::string e;
    if (readSmallFile("/sys/class/drm/card" + std::to_string(i) + "-" + name + "/edid", e) && e.size() >= 128) return fromEdid(e, m);
  }
  return false;
}

}  // namespace panelcolour
