/* prueba_haz.cpp — (v1.18) ShaderBeam without a card: the maths of src/haz.h and of haz() in shaders/weave.frag, ported to
   C++ as they are, for many refreshes per frame and many greys. It measures:
     - that the light of a whole CRT cycle (in linear) is the gain times the usual one, for each grey and each height of the
       screen: otherwise bands come out (what the original calls "seamless");
     - how much each refresh lights at most (the peak) and over how many refreshes a white is spread;
     - when the game's new frame is taken (fase().cicloNuevo) and the LCD slip with an even number.
   MEASURED (27 Nov): from grey 32/255 up it deviates less than 1 %; below 16/255 light is lost (8/255 at gamma 2.2 gives
   27 % less of very little). It comes from the original: its conversion to sRGB with clamp (meant for gamma 2.4) crushes the
   near blacks. It is left alone: it is ShaderBeam's, and they are barely visible shadows.
   (3.1.2) No longer left alone: at gamma 3 the same pair took greys 16..48 down to 10..40 with the automatic beam, which should
   change nothing (Cyberpunk 2077 darker than the preview). The shader now gets a plain power of the panel's gamma (haz.h,
   gammaDelShader), and so does this test; the old pair is kept here only to show what it did.
   The measurement with the real shader is the dump's (vkview.cpp, medirHaz).

   build and use (off the panel):
     g++ -O2 -std=c++17 -Isrc tools/prueba_haz.cpp -o /tmp/prueba_haz && /tmp/prueba_haz
*/
#include "haz.h"
#include "panel.h"
#include "panel_colour.h"
#include "pantallas.h"
#include "video_profile.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

// The old overlap subtracts nearby floats in the shadows. Allow half of a 16-bit channel step.
constexpr float kChannelErrorLimit = 0.5f / 65535.0f;
// (3.1.2) With a plain power the overlap's float rounding in the near blacks (light ~1e-8) comes back as a visible-looking value
// (its cube root), but it is no light: compared in linear light, which is what the eye adds up, it stays under this.
constexpr float kLightErrorLimit = 1e-6f;

/* ShaderBeam's own sRGB pair (weave.frag before 3.1.2, a positive gamma) */
template <typename T> static T aLinealOriginal(T c, T g) {
  return c > T(0.04045) ? std::pow(c * (T(1) / T(1.055)) + T(0.055) / T(1.055), g) : c * (T(1) / T(12.92));
}
template <typename T> static T aSrgbOriginal(T c, T g) {
  return std::min(std::max(T(0.0031308) * T(12.92), c * T(12.92)), std::pow(c, T(1) / g) * T(1.055) - T(0.055));
}
/* what the shader does now: weave.frag's hazALineal / hazASrgb with the negative gamma haz::gammaDelShader gives */
template <typename T> static T aLineal(T c, T g) {
  const T s = T(haz::gammaDelShader((float)g));
  return std::pow(std::max(c, T(0)), -s);
}
template <typename T> static T aSrgb(T c, T g) {
  const T s = T(haz::gammaDelShader((float)g));
  return std::pow(std::max(c, T(0)), T(-1) / s);
}
/* The original haz() overlap formula, one channel. */
template <typename T> static T haz1(T c, T tube, T n, T raster, T gain, T gamma) {
  const T light = aLineal(std::clamp(c, T(0), T(1)), gamma) * (n * gain);
  if (light <= T(0)) return T(0);
  const T start = raster * n, end = start + T(1);
  T total = 0;
  for (int k = -1; k <= 1; k++) {
    const T pulse = tube * n + T(k) * n;
    total += std::max(T(0), std::min(pulse + light, end) - std::max(pulse, start));
  }
  return std::clamp(aSrgb(total, gamma), T(0), T(1));
}

static float outputGain1(float c, float gain, float gamma) {
  return std::clamp(aSrgb(aLineal(std::clamp(c, 0.0f, 1.0f), gamma) * gain, gamma), 0.0f, 1.0f);
}

using Rgb = std::array<float, 3>;

// The HDR color conversion in weave.frag's toPanel(), applied to one eye before weaving.
static Rgb hdrEyeToPanel(const Rgb &color, const float matrix[9], float amount) {
  Rgb linear, encoded;
  for (int c = 0; c < 3; ++c) linear[c] = std::pow(std::max(color[c], 0.0f), 2.2f);
  for (int c = 0; c < 3; ++c) {
    const float *row = matrix + 3 * c;
    const float mapped = row[0] * linear[0] + row[1] * linear[1] + row[2] * linear[2];
    encoded[c] = std::pow(std::max(linear[c] * (1.0f - amount) + mapped * amount, 0.0f), 1.0f / 2.2f);
  }
  return encoded;
}

int main() {
  const double g = 2.2, ganancia = 0.5;
  int fallos = 0;
  auto check = [&](bool ok, const char *name) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) fallos++;
  };
  haz::Ajustes factory;
  check(!factory.forOutput(false).puesto && factory.forOutput(false).followsOutput(),
        "a fresh fixed-refresh profile is off with automatic CRT ready");
  check(!factory.forOutput(true).puesto, "a fresh VRR profile is off");
  factory.enabledChoice = factory.puesto = true;
  check(factory.forOutput(false).puesto && factory.forOutput(false).followsOutput(),
        "first opt-in uses automatic timing");
  haz::Ajustes saved;
  saved.ganancia = 0.45f;
  check(saved.forOutput(false).ganancia == 0.45f, "saved brightness survives output selection");
  saved.enabledChoice = true;
  check(!saved.forOutput(false).puesto, "saved off overrides an eligible monitor");
  saved.puesto = true;
  saved.automatico = false;
  check(saved.forOutput(false).followsOutput(), "legacy manual timing migrates to automatic CRT");
  saved.timingChoice = true;
  check(saved.forOutput(false).puesto && !saved.forOutput(false).automatico, "saved on and manual mode are kept");
  check(!saved.forOutput(true).puesto && saved.forOutput(false).puesto, "VRR suspends without changing the saved choice");
  check(beamRefreshPolicy("Never") == BeamRefreshPolicy::Fixed && beamRefreshPolicy("incapable") == BeamRefreshPolicy::Fixed,
        "KScreen reports fixed refresh when VRR is disabled or unsupported");
  check(beamRefreshPolicy("Automatic") == BeamRefreshPolicy::Variable && beamRefreshPolicy("Always") == BeamRefreshPolicy::Variable,
        "automatic and always-on VRR suspend CRT Beam");
  check(beamRefreshPolicy("") == BeamRefreshPolicy::Unknown, "unknown VRR policy is not fixed refresh");
  check(videoprofile::matchesBrowserPlayback("Example video - YouTube — Zen", "Example video", "Playing"),
        "the visible browser tab is playing the video");
  check(videoprofile::matchesBrowserPlayback("Example video — Firefox", "Example video", "Paused"),
        "the visible video keeps its effects while paused");
  check(!videoprofile::matchesBrowserPlayback("Browser settings — Zen", "Example video", "Playing"),
        "playback in another tab does not enable effects on a regular page");
  check(!videoprofile::matchesBrowserPlayback("About Example video - Zen", "Example video", "Playing"),
        "a regular page that mentions the playing title does not receive effects");
  check(videoprofile::matchesBrowserPlayback("(2) Example video - YouTube — Zen", "Example video", "Playing"),
        "a notification count does not hide a matching video");
  check(!videoprofile::matchesBrowserPlayback("Example video - YouTube", "Example video", "Stopped"),
        "stopped playback does not enable browser effects");
  check(videoprofile::matchesYoutubePlayback("(2) Example video - YouTube — Zen", "Example video", "Paused"),
        "the paused YouTube tab can seek with a notification count in its title");
  check(!videoprofile::matchesYoutubePlayback("Example video - Part two - YouTube — Zen", "Example video", "Playing"),
        "seeking leaves another YouTube tab with a similar title alone");
  pantallas::Pantalla display;
  check(!pantallas::digitalFlatPanelForBeam(display), "missing EDID is ineligible");
  display.edid.assign(128, '\0');
  check(!pantallas::digitalFlatPanelForBeam(display), "analog EDID is ineligible");
  display.edid[20] = static_cast<char>(0x80);
  display.nombre = "Odyssey G90XF";
  check(pantallas::digitalFlatPanelForBeam(display), "digital Odyssey is eligible");
  display.nombre = "X7149A";
  check(!pantallas::digitalFlatPanelForBeam(display), "Sun CRT is ineligible with a digital adapter");
  {
    constexpr float n = 1.0f;
    bool everyRefresh = true;
    float maxError = 0.0f;
    for (uint64_t refresh = 0; refresh < 11; ++refresh) {
      const haz::Fase phase = haz::fase(refresh, n);
      everyRefresh &= phase.cicloNuevo && phase.raster == 0.0f;
      for (float gain : {haz::kGananciaMin, 0.3f, 0.5f, 0.75f, haz::kGananciaMax})
        for (float gamma : {haz::kGammaMin, 1.8f, factory.gamma, 2.4f, haz::kGammaMax})
          for (int level = -1; level <= 1024; ++level) {
            const float c = level / 1023.0f;
            haz::Ajustes actual = factory;
            actual.puesto = true, actual.ganancia = gain, actual.gamma = gamma;
            const float direct = std::clamp(c, 0.0f, 1.0f) * haz::factorPlano(actual, n);
            maxError = std::max(maxError, std::abs(direct - outputGain1(c, gain, gamma)));
            // Include the scan endpoints and all 64 row centers. A reversed or horizontal scan still lies in [0, 1].
            for (int row = -1; row <= 64; ++row) {
              const float tube = std::clamp((row + 0.5f) / 64.0f, 0.0f, 1.0f);
              const float original = haz1(c, tube, n, phase.raster, gain, gamma);
              maxError = std::max(maxError, std::abs(aLineal(original, gamma) - aLineal(direct, gamma)));
            }
          }
    }
    check(everyRefresh && haz::hzReales(164.98, n) == 164.98, "automatic CRT takes every frame at the fractional output refresh");
    const float white = outputGain1(1.0f, factory.ganancia, factory.gamma);
    std::printf("Automatic CRT: maximum single-precision error in linear light %.3g, default white %.6f\n", (double)maxError, (double)white);
    check(maxError <= kLightErrorLimit, "automatic CRT gain matches the original overlap formula");
    check(std::abs(white - 1.0f) <= 1e-6f, "automatic CRT starts at full white");
  }
  {
    /* (3.1.2) the automatic beam at full gain changes no grey, at any gamma the slider allows; the old pair did (greys 16..48 at 3) */
    float worst = 0.0f, worstOld = 0.0f;
    for (float gamma = haz::kGammaMin; gamma <= haz::kGammaMax + 1e-4f; gamma += 0.05f)
      for (int level = 0; level <= 255; ++level) {
        const float c = level / 255.0f;
        worst = std::max(worst, std::abs(outputGain1(c, haz::kGananciaMax, gamma) - c));
        if (gamma > 2.95f)
          worstOld = std::max(worstOld, std::abs(std::clamp(aSrgbOriginal(aLinealOriginal(c, 3.0f), 3.0f), 0.0f, 1.0f) - c));
      }
    std::printf("Full gain round trip: worst %.3g of a white (ShaderBeam's pair at gamma 3: %.1f/255)\n", (double)worst, (double)worstOld * 255.0);
    check(worst * 255.0f < 0.01f, "the automatic beam at full gain leaves every grey as it is, at every gamma");
    check(worstOld * 255.0f > 10.0f, "ShaderBeam's sRGB pair at gamma 3 crushed the shadows (what 3.1.2 fixes)");
    check(std::abs(haz::aPanel(haz::aLuz(0.3f, 2.7f), 2.7f) - 0.3f) < 1e-6f, "haz.h's light and panel values are inverses");
  }
  {
    /* (3.1.2) what the flat preview takes from the beam: its average over a CRT cycle, in the panel's values */
    haz::Ajustes a;
    check(haz::factorPlano(a, 2.75f) == 1.0f, "no beam leaves the preview alone");
    a.puesto = true, a.modo = haz::Crt, a.ganancia = 1.0f, a.gamma = 3.0f;
    check(std::abs(haz::factorPlano(a, 1.0f) - 1.0f) < 1e-6f, "the beam at full gain leaves the preview alone");
    a.ganancia = 0.5f, a.gamma = 2.2f;
    const float f = haz::factorPlano(a, 2.75f);
    check(std::abs(f - std::pow(0.5f, 1.0f / 2.2f)) < 1e-6f, "the CRT beam's gain reaches the preview in the panel's values");
    /* the shader's average over a whole cycle of refreshes equals what the preview shows, for a mid grey */
    const float n = 3.0f, c = 0.6f;
    float sum = 0.0f;
    for (int k = 0; k < 3; ++k) sum += aLineal(haz1(c, 0.4f, n, (float)k / n, a.ganancia, a.gamma), a.gamma);
    check(std::abs(aSrgb(sum / n, a.gamma) - c * f) < 2e-3f, "the preview's beam factor is the beam's average over its cycle");
    a.modo = haz::BfiSimple;
    check(std::abs(haz::luzMedia(a, 2.0f) - 0.5f) < 1e-6f, "the simple BFI lights one refresh of n");
  }
  {
    // Use the fallback matrix and the production EDID math with synthetic Display P3 primaries.
    std::string edid(128, '\0');
    const unsigned char chromaticity[] = {15, 145, 174, 82, 67, 176, 38, 15, 80, 84};
    std::copy(std::begin(chromaticity), std::end(chromaticity), edid.begin() + 25);
    float panelMatrix[9]{};
    check(panelcolour::fromEdid(edid, panelMatrix), "synthetic HDR panel primaries provide a matrix");
    const Rgb eyes[][2] = {{{1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}},
                           {{1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}},
                           {{1.9f, 0.65f, -0.125f}, {0.04f, 1.65f, 0.025f}}};
    const Rgb leftWeights[] = {{1.0f, 0.35f, 0.0f}, {0.0f, 0.65f, 1.0f}};
    bool sawHighlight = false, sawNegative = false;
    float maxError = 0.0f;
    for (const float *matrix : std::array<const float *, 2>{panelMatrix, panelcolour::kToBt2020})
      for (float amount : {0.5f, 1.0f})
        for (const auto &pair : eyes) {
          const Rgb left = hdrEyeToPanel(pair[0], matrix, amount);
          const Rgb right = hdrEyeToPanel(pair[1], matrix, amount);
          for (const Rgb &weight : leftWeights)
            for (float xt : {0.0f, 0.013f, 0.15f})
              for (int c = 0; c < 3; ++c) {
                const float delta = right[c] - left[c];
                const float correctedLeft = left[c] - xt * delta, correctedRight = right[c] + xt * delta;
                // Match the weave: convert each eye first, then compensate crosstalk and select subpixels.
                const float woven = correctedRight * (1.0f - weight[c]) + correctedLeft * weight[c];
                sawHighlight |= woven > 1.0f;
                sawNegative |= woven < 0.0f;
                for (float gain : {0.5f, haz::kGananciaMax})
                  for (float tube : {0.0f, 0.127f, 0.5f, 0.991f, 1.0f}) {
                    const float original = haz1(woven, tube, 1.0f, 0.0f, gain, factory.gamma);
                    maxError = std::max(maxError, std::abs(original - outputGain1(woven, gain, factory.gamma)));
                  }
              }
        }
    check(sawHighlight && sawNegative, "HDR weave supplies highlights above one and negative channels to CRT Beam");
    std::printf("HDR automatic CRT: maximum single-precision channel error %.3g\n", (double)maxError);
    check(maxError <= kChannelErrorLimit, "automatic CRT matches the original after HDR eye conversion and weaving");
  }
  std::printf("refrescos por cuadro · la luz media de un ciclo / la de siempre (tiene que dar %.2f) · lo que mas se aparta · pico\n", ganancia);
  for (double hzCrt : {55.0, 60.0, 72.0, 82.5, 100.0}) {
    const float N = haz::refrescosPorCrt(165.0, hzCrt);
    /* cycles that end exactly on a refresh (with the slip there are none: many are taken) */
    int ciclos = 1;
    double mejor = 1e9;
    for (int c = 1; c <= 4000; c++) {
      const double d = std::fabs(c * (double)N - std::floor(c * (double)N + 0.5));
      if (d < mejor - 1e-9) mejor = d, ciclos = c;
      if (d < 1e-6) break;
    }
    const int K = (int)std::floor(ciclos * (double)N + 0.5);
    double peor = 0.0, pico = 0.0;
    for (int gris = 32; gris <= 256; gris += 32)
      for (int fila = 0; fila < 64; fila++) {
        const double c = std::min(gris, 255) / 255.0, tubo = (fila + 0.5) / 64.0;
        double suma = 0.0;
        for (int k = 0; k < K; k++) {
          const double v = aLineal(haz1<double>(c, tubo, N, haz::fase((uint64_t)k, N).raster, ganancia, g), g);
          suma += v;
          pico = std::max(pico, v / std::max(1e-9, aLineal(c, g)));
        }
        const double rel = suma / K / aLineal(c, g);
        peor = std::max(peor, std::fabs(rel - ganancia));
      }
    /* the new frame: at the start of each CRT cycle */
    int nuevos = 0;
    for (int k = 0; k < K; k++) nuevos += haz::fase((uint64_t)k, N).cicloNuevo ? 1 : 0;
    const bool bien = peor < 0.01 && nuevos == ciclos;
    fallos += bien ? 0 : 1;
    std::printf("  %5.1f Hz: %.3f refrescos%s · %d refrescos = %d ciclos, %d cuadros nuevos · se aparta %.4f · pico %.2f %s\n", hzCrt,
                (double)N, std::fabs(165.0 / hzCrt - N) > 1e-6 ? " (con el desliz del LCD)" : "", K, ciclos, nuevos, peor, pico,
                bien ? "bien" : "MAL");
  }
  /* the near blacks, just to see them: how far they deviate at 60 Hz */
  {
    const float N = haz::refrescosPorCrt(165.0, 60.0);
    std::printf("los casi negros a 60 Hz (del original, no cuenta como fallo):");
    for (int gris : {4, 8, 16, 24}) {
      double peor = 0.0;
      for (int fila = 0; fila < 64; fila++) {
        const double c = gris / 255.0, tubo = (fila + 0.5) / 64.0;
        double suma = 0.0;
        for (int k = 0; k < 11; k++) suma += aLineal(haz1<double>(c, tubo, N, haz::fase((uint64_t)k, N).raster, ganancia, g), g);
        peor = std::max(peor, std::fabs(suma / 11 / aLineal(c, g) - ganancia));
      }
      std::printf("  %d/255: %.3f", gris, peor);
    }
    std::printf("\n");
  }
  /* a white at 60: over how many consecutive refreshes the same point is lit (what the phosphor spreads) */
  {
    const float N = haz::refrescosPorCrt(165.0, 60.0);
    int encendidos = 0;
    for (int k = 0; k < 11; k++) encendidos += haz1<double>(1.0, 0.5, N, haz::fase((uint64_t)k, N).raster, ganancia, g) > 0.0 ? 1 : 0;
    std::printf("un blanco a media altura, a 60 Hz: encendido en %d de 11 refrescos (4 ciclos)\n", encendidos);
  }
  /* (v1.70) by itself, with a plain power (haz::kExactGamma): the light of a cycle is the usual one times the gain at every grey, the
     near blacks of a film included, and for each gain and each pace */
  {
    const double ge = haz::kExactGamma;
    double worst = 0.0, worstDark = 0.0;
    for (double gan : {0.3, 0.5, 1.0})
      for (double hzCrt : {47.952, 59.94, 71.928, 96.0, 120.0}) {
        const double N = 165.0 / hzCrt;
        const int K = (int)std::floor(400.0 * N + 0.5);
        for (int grey : {1, 2, 4, 8, 16, 32, 64, 128, 192, 255})
          for (int row = 0; row < 24; row++) {
            const double c = grey / 255.0, tube = (row + 0.5) / 24.0, L = std::pow(c, ge) * N * gan;
            double sum = 0.0;
            for (int k = 0; k < K; k++) {
              const double a = std::fmod((double)k, N), b = a + 1.0;
              double r = 0.0;
              for (int j = -1; j <= 1; j++) r += std::max(0.0, std::min(tube * N + j * N + L, b) - std::max(tube * N + j * N, a));
              sum += std::pow(std::clamp(std::pow(r, 1.0 / ge), 0.0, 1.0), ge);
            }
            const double off = std::fabs(sum / K / (std::pow(c, ge) * gan) - 1.0);
            worst = std::max(worst, off);
            if (grey <= 16) worstDark = std::max(worstDark, off);
          }
      }
    std::printf("%s  by itself: the light of a cycle is off by %.4f at most, %.4f in the near blacks (0.44 at a 4/255 with the original's curve)\n", worst < 0.004 ? "bien" : "MAL ",
                worst, worstDark);
    fallos += worst >= 0.004;
  }
  /* (v1.18) the debug view's verdict and the test bars */
  {
    /* (v1.25) with the lost refreshes, the "half way" from 1 to 2 refreshes per frame and the CRT's Hz up to the monitor's */
    struct Caso { const char *que; int modo; double hzPanel, hzCrt, pintados, fuente, perdidos; int espera; };
    const Caso casos[] = {
        {"165 Hz, CRT 60, el visor pinta 164 y llegan 60: bien", haz::Crt, 165, 60, 164, 60, 0, haz::Bien},
        {"75 Hz (el segundo monitor), CRT 60: 1,25 refrescos, a medias", haz::Crt, 75, 60, 75, 60, 0, haz::Parcial},
        {"75 Hz, CRT 37: 2,03 refrescos, bien", haz::Crt, 75, 37, 75, 37, 0, haz::Bien},
        {"165 Hz, CRT 60, el visor solo pinta 97: no va fino", haz::Crt, 165, 60, 97, 60, 0, haz::VisorLento},
        {"165 Hz, CRT 60, llegan 30 cuadros (un video): funciona, pero doble", haz::Crt, 165, 60, 165, 30, 0, haz::FuenteDistinta},
        {"165 Hz, CRT 60, llegan 96 cuadros (el video con cuadros generados): se saltan", haz::Crt, 165, 60, 165, 96, 0, haz::FuenteDistinta},
        {"recien puesta (aun sin medidas): bien", haz::Crt, 165, 60, 0, 0, 0, haz::Bien},
        {"165 Hz, CRT 96 (el video x4): 1,72 refrescos, a medias", haz::Crt, 165, 96, 165, 96, 0, haz::Parcial},
        {"165 Hz, CRT 165: no hace nada", haz::Crt, 165, 165, 165, 165, 0, haz::SinEfecto},
        {"165 Hz, CRT 82: bien", haz::Crt, 165, 82, 165, 82, 0, haz::Bien},
        {"165 Hz, CRT 60, pinta 161 pero pierde 4 refrescos por segundo: destellos", haz::Crt, 165, 60, 161, 60, 4, haz::PierdeRefrescos},
        {"165 Hz, BFI pedido a 84: va a 82,5 (1 de cada 2), bien", haz::BfiSimple, 165, 84, 165, 82, 0, haz::Bien},
        {"165 Hz, BFI pedido a 120: va a 82,5 tambien", haz::BfiSimple, 165, 120, 165, 82, 0, haz::Bien},
        {"165 Hz, BFI pedido a 165: 82,5, que el BFI no baja de 2 refrescos", haz::BfiSimple, 165, 165, 165, 82, 0, haz::Bien},
    };
    for (const Caso &c : casos) {
      const float n = haz::refrescosDe(c.modo, c.hzPanel, c.hzCrt);
      const int v = haz::veredicto(n, c.hzPanel, c.pintados, haz::hzReales(c.hzPanel, n), c.fuente, c.perdidos);
      std::printf("%s veredicto: %s (%.3f refrescos por cuadro, %.1f Hz)\n", v == c.espera ? "bien " : "FALLA", c.que, (double)n,
                  haz::hzReales(c.hzPanel, n));
      if (v != c.espera) fallos++;
    }
    /* the simple BFI: always an integer number of refreshes (with the LCD slip if it is even), and over 2000 refreshes never
       two lit in a row (which is the flash seen at 84 Hz on 165) */
    for (double hzCrt : {30.0, 41.0, 55.0, 60.0, 84.0, 90.0, 120.0, 165.0}) {
      const float n = haz::refrescosDe(haz::BfiSimple, 165.0, hzCrt);
      int seguidos = 0, encendidos = 0;
      bool antes = false;
      for (uint64_t k = 0; k < 2000; k++) {
        const bool e = haz::fase(k, n).cicloNuevo;
        if (e && antes) seguidos++;
        encendidos += e ? 1 : 0, antes = e;
      }
      const bool bien = seguidos == 0 && n >= 2.0f && std::fabs(n - std::floor(n + 0.5f)) < 0.002f;
      std::printf("%s BFI pedido a %.0f Hz sobre 165: %.3f refrescos por cuadro, %d encendidos de 2000 y %d veces dos seguidos\n",
                  bien ? "bien " : "FALLA", hzCrt, (double)n, encendidos, seguidos);
      if (!bien) fallos++;
    }
    {   /* the slider's limit: the monitor's Hz */
      const bool bien = haz::hzTope(165.0) == 165.0f && haz::hzTope(74.97) == 75.0f && haz::hzTope(0.0) == 120.0f && haz::hzTope(239.76) == 240.0f;
      std::printf("%s el tope de los Hz del CRT: 165 a 165 Hz, 75 a 74,97, 240 a 239,76 y 120 sin saber el monitor\n", bien ? "bien " : "FALLA");
      if (!bien) fallos++;
    }
    /* the bars advance one step per cycle and wrap around without a jump (8 bars across: 1/8 of the screen is one wrap) */
    const float a = haz::corrimientoBarras(249.0), b2 = haz::corrimientoBarras(250.0);
    const bool bien = a > 0.99f && b2 < 0.001f && std::fabs(haz::corrimientoBarras(10.0) - 0.04f) < 1e-5f;
    std::printf("%s las barras: %.4f en el ciclo 249 y %.4f en el 250 (una vuelta entera)\n", bien ? "bien " : "FALLA", (double)a, (double)b2);
    if (!bien) fallos++;
  }
  std::printf("%s\n", fallos ? "HAY FALLOS" : "todo bien");
  return fallos ? 1 : 0;
}
