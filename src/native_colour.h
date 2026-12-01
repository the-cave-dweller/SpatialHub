/* native_colour.h — (v1.66) drawing in the panel's own colours with the monitor in HDR.
   With HDR (or wide gamut) on, the desktop takes the window for sRGB and converts it to the screen's colours with a matrix: a lit green
   also lights red and blue. In the weave the three subpixels of a point may belong to different eyes, so that matrix leaks one eye's
   image into the other one's, in colour: from the EDID of Rodolfo's G90XF, a lit green lights 26 % of red (linear). Rodolfo, with the
   phase already right: «el rojo oscuro más bien, no es negro», and red in a strip where only blue was lit.
   Windows' session drew in SDR without colour management and saw exactly what it drew.
   Here the last pass undoes it beforehand: what is drawn are the panel's subpixels, and it is given as BT.2020 light in PQ, which the monitor
   takes back to the same subpixels. The primaries are those of its EDID. Nothing here knows Vulkan, except the metadata */
#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

#include "util.h"

namespace nativecolour {

struct Colour {
  bool ok = false;
  double rx = 0, ry = 0, gx = 0, gy = 0, bx = 0, by = 0;   /* the panel's primaries, CIE x y */
  float m[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};                /* panel -> BT.2020, by rows, for a white of D65 in both */
};

struct V3 { double v[3]; };

inline void inverse(const double a[9], double o[9]) {
  const double d = a[0] * (a[4] * a[8] - a[5] * a[7]) - a[1] * (a[3] * a[8] - a[5] * a[6]) + a[2] * (a[3] * a[7] - a[4] * a[6]);
  o[0] = (a[4] * a[8] - a[5] * a[7]) / d, o[1] = (a[2] * a[7] - a[1] * a[8]) / d, o[2] = (a[1] * a[5] - a[2] * a[4]) / d;
  o[3] = (a[5] * a[6] - a[3] * a[8]) / d, o[4] = (a[0] * a[8] - a[2] * a[6]) / d, o[5] = (a[2] * a[3] - a[0] * a[5]) / d;
  o[6] = (a[3] * a[7] - a[4] * a[6]) / d, o[7] = (a[1] * a[6] - a[0] * a[7]) / d, o[8] = (a[0] * a[4] - a[1] * a[3]) / d;
}
inline void mul(const double a[9], const double b[9], double o[9]) {
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 3; j++) o[i * 3 + j] = a[i * 3] * b[j] + a[i * 3 + 1] * b[3 + j] + a[i * 3 + 2] * b[6 + j];
}

/* primaries (with D65 as the white) -> XYZ */
inline bool toXyz(double rx, double ry, double gx, double gy, double bx, double by, double o[9]) {
  if (!(ry > 0 && gy > 0 && by > 0)) return false;
  double p[9] = {rx / ry, gx / gy, bx / by, 1, 1, 1, (1 - rx - ry) / ry, (1 - gx - gy) / gy, (1 - bx - by) / by};
  const double w[3] = {0.3127 / 0.3290, 1.0, (1 - 0.3127 - 0.3290) / 0.3290};
  double pi[9];
  inverse(p, pi);
  double s[3];
  for (int i = 0; i < 3; i++) s[i] = pi[i * 3] * w[0] + pi[i * 3 + 1] * w[1] + pi[i * 3 + 2] * w[2];
  for (int i = 0; i < 9; i++) o[i] = p[i] * s[i % 3];
  return true;
}

/* the primaries of an EDID (bytes 25 to 34 of its first block) and the matrix they give */
inline Colour fromEdid(const std::string &edid) {
  Colour c;
  if (edid.size() < 128) return c;
  const uint8_t *e = reinterpret_cast<const uint8_t *>(edid.data());
  const uint8_t lo1 = e[25], lo2 = e[26];
  auto get = [](uint8_t hi, uint8_t lo, int sh) { return (double)(((unsigned)hi << 2) | ((lo >> sh) & 3u)) / 1024.0; };
  c.rx = get(e[27], lo1, 6), c.ry = get(e[28], lo1, 4), c.gx = get(e[29], lo1, 2), c.gy = get(e[30], lo1, 0);
  c.bx = get(e[31], lo2, 6), c.by = get(e[32], lo2, 4);
  double panel[9], bt[9], inv[9], t[9];
  if (!toXyz(c.rx, c.ry, c.gx, c.gy, c.bx, c.by, panel) || !toXyz(0.708, 0.292, 0.170, 0.797, 0.131, 0.046, bt)) return c;
  inverse(bt, inv);
  mul(inv, panel, t);
  /* the panel is inside BT.2020, within a hair; what is not is not to be trusted */
  for (int i = 0; i < 9; i++) {
    if (!std::isfinite(t[i]) || t[i] < -0.03 || t[i] > 1.2) return c;
    c.m[i] = (float)t[i];   /* (a small negative one, where the panel is a hair outside BT.2020: the pass cuts it) */
  }
  c.ok = true;
  return c;
}

/* that of the connector that carries the EDID text (`conectorConEdid`), empty = none */
inline Colour ofConnector(const std::string &edidText) {
  Colour c;
  const std::string name = conectorConEdid(edidText);
  if (name.empty()) return c;
  /* card?-NAME: the first card that has it */
  for (int i = 0; i < 8; i++) {
    std::string e;
    if (readSmallFile("/sys/class/drm/card" + std::to_string(i) + "-" + name + "/edid", e) && e.size() >= 128) return fromEdid(e);
  }
  return c;
}

}  // namespace nativecolour
