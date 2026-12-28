/* rendimiento.h — the three presets of performance mode (experimental branch, 26 Nov).
   MEASURED with `spatialhub depthmap` without a network on three frames (person, ship, balloon), with Pop-out at 50 and
   `relieve = 2,00`: with gain and limits multiplied by the same factor, 43-57 % of the frame was squashed against the
   limits (relief of flat cut-outs). With the limits above the gain almost nothing is squashed and the separation between
   the eyes grows:
     soft:    gain x0.75 · limits x2    -> ~3 % squashed, 28 px (p95) / 32 px (max) between the eyes
     medium:  gain x1    · limits x2.75 -> ~3 % squashed, 38 / 43 px
     intense: gain x1.5  · limits x2.75 -> ~20 % squashed, 42-46 / 47-52 px
   All below the ~98 px already measured as uncomfortable (v0.6x). The blend rises with the preset: more image = somewhat
   more shape (correlation with the network 0.06 -> 0.09) and little more flicker (0.41 -> 0.46 out of 255, the network
   1.43). */
#pragma once

#include <cmath>

namespace rendimiento {

struct Preajuste {
  float mezcla;     /* 0 = floor .. 1 = image cues */
  float ganancia;   /* multiplies the relief gain */
  float topes;      /* multiplies the per-eye limits (+12.67 / -9.98 px) */
  float paralaje;   /* multiplies the head parallax */
};

inline constexpr Preajuste kPreajustes[3] = {
    {0.25f, 0.75f, 2.0f, 1.5f},    /* soft */
    {0.35f, 1.0f, 2.75f, 2.0f},    /* medium: the default */
    {0.50f, 1.5f, 2.75f, 3.0f},    /* intense */
};
inline constexpr int kDeFabrica = 1;

// Height cue shared by the converter and the desktop depth diagnostics.
inline float groundDepth(float height) { return 0.10f + 0.90f * std::pow(height, 1.3f); }

/* In performance mode the pill has neither Depth nor Pop-out, and the global `relieve` does not count either: the
   separation is set only by these four values. The base is the gain the presets were measured with (Pop-out 50 with
   `relieve = 2,00`), and the screen plane is the automatic one (the subject, the peak of the map), the same `spatialhub depthmap` gave when measuring them. */
inline constexpr float kGananciaBase = (0.00104f + 0.5f * 0.00972f) * 2.0f;

/* the four sliders of the lightning menu: from where to where and at which step they are rounded */
struct Rango {
  float lo, hi, paso;
};
inline constexpr Rango kRangos[4] = {
    {0.0f, 1.0f, 0.01f},    /* blend: 0 % floor .. 100 % image */
    {0.5f, 2.0f, 0.05f},    /* relief strength */
    {1.0f, 4.0f, 0.05f},    /* relief reach (the limits) */
    {1.0f, 4.0f, 0.1f},     /* head parallax */
};
inline float ajusta(int k, float v) {
  const Rango &r = kRangos[k];
  v = std::round(v / r.paso) * r.paso;
  return v < r.lo ? r.lo : (v > r.hi ? r.hi : v);
}

/* which of the three it is (by its four numbers); -1 if the values are hand-set */
inline int cual(float mezcla, float ganancia, float topes, float paralaje) {
  for (int k = 0; k < 3; k++) {
    const Preajuste &p = kPreajustes[k];
    if (std::fabs(mezcla - p.mezcla) < 0.02f && std::fabs(ganancia - p.ganancia) < 0.02f &&
        std::fabs(topes - p.topes) < 0.02f && std::fabs(paralaje - p.paralaje) < 0.02f)
      return k;
  }
  return -1;
}

}  // namespace rendimiento
