#pragma once
/* haz.h — (v1.18) ShaderBeam in the 3D viewer: the "Blur Busters CRT Beam Simulator" on every panel refresh.
   Rodolfo, pointing at https://github.com/mausimus/ShaderBeam: «create this one too».

   ShaderBeam (mausimus, MIT) is a Windows program that captures the desktop and repaints it full screen on every refresh of
   the monitor with Mark Rejhon's (Blur Busters) and Timothy Lottes's CRT beam simulator (MIT 2024), or with a simple BFI
   (one refresh with the image and the rest black). An LCD or OLED panel keeps each frame still for its whole time (sample
   and hold) and the eye, which follows what moves, sees it smeared: at 60 frames, 16.7 ms of trail. The simulator lights on
   each refresh only the band the beam would be crossing and spreads what does not fit (the bright pixels) over the
   following refreshes: much less trail, at the cost of brightness.

   It is not a ReShade effect: effects run once per game frame and this has to run once per panel refresh (2.75 refreshes
   per frame with a game at 60 on the G90XF at 165 Hz). That is why it is in the weave (shaders/weave.frag, haz()), which
   the viewer already presents at the panel's pace (FIFO), and not in the effect chain.
   From ShaderBeam it takes: both modes, the gain against blur, the gamma, the scan direction, the slip against LCD
   retention (only when the refreshes per frame are an even integer, as its "Auto" does) and changing the frame only at the
   start of each CRT refresh (its NewInputRequired). Its "frame-ahead" mode: the three frames the shader reads are the same
   one, the last. Not taken: its capture (here the image is already in the viewer), the slow motion, the benchmark or the
   use of a second card.

   The settings go with the effects' (efectos.h: all.conf or the game's), with these keys:
     shaderbeam = si|no   shaderbeam.modo = crt|bfi   shaderbeam.hz = 60   shaderbeam.ganancia = 1.0
     shaderbeam.gamma = 2.2   shaderbeam.barrido = 1 (0 none, 1 top→bottom, 2 bottom→top, 3 left→right, 4 right→left)
     shaderbeam.auto = si|no (match the active output refresh; `si` without a line)
     shaderbeam.timing = output|manual|bfi (an intentional choice with the new automatic mode)
     shaderbeam.monitor = si|no (legacy setting, kept for older versions) */
#include <cmath>
#include <cstdint>

namespace haz {

enum Modo { Apagado = 0, Crt = 1, BfiSimple = 2 };

constexpr float kGananciaMin = 0.1f, kGananciaMax = 1.0f;

struct Ajustes {
  bool puesto = false;      /* its switch in the Effects tab */
  bool enabledChoice = false;  /* the profile contains a ShaderBeam switch value */
  bool timingChoice = false;
  int modo = Crt;           /* Crt or BfiSimple */
  float hz = 60.0f;         /* the Hz of the simulated CRT: the game's frames per second */
  float ganancia = kGananciaMax;    /* ShaderBeam's "Gain vs Blur": 1 = the usual brightness (the bright pixels without less trail) */
  float gamma = 2.2f;       /* the panel's: if it does not match, moving horizontal bands come out */
  int barrido = 1;          /* from top to bottom */
  bool depura = false;      /* the debug view (below): `shaderbeam.depura = si` */
  bool automatico = true;
  bool monitor = true;
  bool bfiAuto = true;
  bool automaticBfi() const { return modo == BfiSimple && bfiAuto; }
  bool automaticTiming() const { return followsOutput() || automaticBfi(); }
  bool followsOutput() const { return automatico && modo == Crt; }
  Ajustes forOutput(bool variableRefresh) const {
    Ajustes result = *this;
    // A fixed-refresh display can run the beam, but does not opt its user in.
    result.puesto = enabledChoice && puesto && !variableRefresh;
    if (!timingChoice) {
      result.modo = Crt;
      result.automatico = true;
    }
    return result;
  }
  // The source-cadence scheduler is disabled. Automatic CRT now uses the fixed-rate path.
  bool porSiSolo() const { return false; }
  bool operator==(const Ajustes &o) const {
    return puesto == o.puesto && modo == o.modo && hz == o.hz && ganancia == o.ganancia && gamma == o.gamma &&
           barrido == o.barrido && depura == o.depura && automatico == o.automatico && bfiAuto == o.bfiAuto && monitor == o.monitor;
  }
  bool operator!=(const Ajustes &o) const { return !(*this == o); }
};

/* the limits of the sliders and of what is read from the file. (v1.25) The CRT's Hz no longer stop at 120 (Rodolfo:
   «eleva los frames maximos del beam a los del monitor que lo corra, porque asi no funciona bien»: with the video at 96
   frames because of frame generation, or a game above 120, the CRT could not go at the frames that arrive and each one was
   lit at the wrong time). The file accepts up to kHzMax and the slider reaches the monitor's Hz (hzTope) */
constexpr float kExactGamma = 2.2f;
constexpr float kHzMin = 30.0f, kHzMax = 500.0f, kGammaMin = 1.5f, kGammaMax = 3.0f;
inline float topar(float v, float a, float b) { return std::isfinite(v) ? (v < a ? a : (v > b ? b : v)) : a; }

/* (3.1.2) The beam's light and its way back to the panel's values: a plain power of the panel's gamma, for every gamma. Rodolfo,
   Cyberpunk 2077 with its own effects (shaderbeam.gamma = 3.00): «el juego se ve más oscuro y con más sombra que en el preview». The
   shader used ShaderBeam's sRGB pair (weave.frag, hazALineal / hazASrgb with a positive gamma), whose clamp is only an inverse near
   gamma 2.4: with the automatic beam (one refresh per frame, gain 1, so nothing should change) it took greys 16/255 and 24/255 to
   10, 32 to 16.5 and 48 to 40; at 2.2, grey 10 to 5. A plain power comes back exactly, and is how the desktop and native_out.frag
   read the window (v1.70). The shader gets it as a negative gamma */
inline float gammaDelShader(float gamma) { return -topar(gamma, kGammaMin, kGammaMax); }
inline float aLuz(float c, float gamma) { return std::pow(c > 0.0f ? c : 0.0f, gamma); }
inline float aPanel(float luz, float gamma) { return std::pow(luz > 0.0f ? luz : 0.0f, 1.0f / gamma); }

/* (3.1.2) The light the beam leaves over a whole CRT cycle against the usual one (linear): what the eye sums, so what a flat preview
   has to show (VkWeave::pintarVista). The CRT beam spreads gain × the light ("seamless", tools/prueba_haz.cpp); the simple BFI lights
   one refresh of `n`. 1 with the beam off */
inline float luzMedia(const Ajustes &a, float n) {
  if (!a.puesto || a.modo == Apagado) return 1.0f;
  if (a.modo == BfiSimple) return n > 1.0f ? 1.0f / n : 1.0f;
  return topar(a.ganancia, kGananciaMin, kGananciaMax);
}
/* the same in the panel's values, the factor a flat picture takes */
inline float factorPlano(const Ajustes &a, float n) { return aPanel(luzMedia(a, n), topar(a.gamma, kGammaMin, kGammaMax)); }
/* how far the slider of the CRT's Hz goes: the Hz of the monitor running the viewer (120 if unknown) */
inline float hzTope(double hzPanel) {
  if (!(hzPanel >= 50.0)) return 120.0f;
  return topar((float)std::floor(hzPanel + 0.5), 60.0f, kHzMax);
}

/* panel refreshes per CRT refresh (the shader's FRAMES_PER_HZ; it does not have to be an integer). On an LCD (the G90XF is
   one) with an EVEN integer, the lit refresh always coincides with the same polarity of the panel's inversion and leaves the
   image burnt in: ShaderBeam adds 0.001 ("LCD Anti-retention", Auto) and the pattern slowly slips. With 165/60 = 2.75 it is
   not needed; with 82.5 Hz (2 refreshes) it is */
inline float refrescosPorCrt(double hzPanel, double hzCrt) {
  if (!(hzPanel > 0.0) || !(hzCrt > 0.0)) return 1.0f;
  double n = hzPanel / hzCrt;
  if (n < 1.0) n = 1.0;
  const double r = std::floor(n + 0.5);
  if (std::fabs(n - r) < 1e-4 && ((long long)r % 2) == 0) n = r + 0.001;
  return (float)n;
}

// The slider saved whole Hz. For an odd panel rate the two nearest
// integers can straddle the half-rate by 0.5 Hz. Recover the exact divisor
// there (e.g. 82/83 on 164.975), leaving fractional/custom rates intact.
inline double manualCrt(double panel, double requested) {
  if (!(panel >= 60 && panel <= 1000 && requested >= kHzMin && requested <= kHzMax)) return requested;
  const int periods = (int)std::round(panel / requested);
  if (periods < 2) return requested;
  const double exact = panel / periods;
  const double tolerance = std::abs(requested - std::round(requested)) < 1e-5 ? 0.55 : 0.025;
  return std::abs(exact - requested) <= tolerance ? exact : requested;
}
inline bool wholeScan(float n) {
  return n >= 2.0f && std::abs(n - std::round(n)) < 0.002f;
}

/* (v1.25) The refreshes per frame of each mode. The CRT beam is fine with any number (it spreads the light). The simple
   BFI is not: it is one lit refresh and the rest black, and with a non-integer the count slips (MEASURED in the 29 Nov log:
   at 84 Hz on 165, 1.964 refreshes per frame, two lit in a row come out every 55 refreshes, a flash three times per second;
   at 120 Hz, 1.375, the cadence is lit-black-lit-lit and it flickers at 45 Hz). So the BFI always goes to the nearest
   integer divisor of the panel's Hz, from 2 up: at 165 Hz, 82.5 (1 in 2), 55 (1 in 3), 41.25... */
inline float refrescosDe(int modo, double hzPanel, double hzCrt) {
  if (modo != BfiSimple) return refrescosPorCrt(hzPanel, hzCrt);
  if (!(hzPanel > 0.0) || !(hzCrt > 0.0)) return 2.0f;
  double r = std::floor(hzPanel / hzCrt + 0.5);
  if (r < 2.0) r = 2.0;
  return refrescosPorCrt(hzPanel, hzPanel / r);
}
/* the Hz it really runs at (the panel's divided by its refreshes per frame): in the BFI they are not the slider's */
inline double hzReales(double hzPanel, float n) { return n > 0.0f && hzPanel > 0.0 ? hzPanel / (double)n : 0.0; }

/* what the shader needs for panel refresh number `k` (counted since it was turned on), as ShaderBeam computes it in
   CRTBeamSimulatorShader::Render: in doubles, because with floats fmod and floor fail on some stray frame (its note:
   "frame 3910") */
struct Fase {
  float raster = 0.0f;      /* where the beam is, from 0 (top) to 1 */
  double ciclo = 0.0;       /* the CRT refresh it is in (crtHzCounter) */
  bool cicloNuevo = true;   /* this refresh starts a CRT one: that is when the game's new frame is taken */
};
inline Fase fase(uint64_t k, float n) {
  Fase f;
  const double N = n > 0.0f ? (double)n : 1.0;
  const double x = (double)k;
  f.raster = (float)(std::fmod(x, N) / N);
  f.ciclo = std::floor(x / N);
  f.cicloNuevo = k == 0 || std::floor((x - 1.0) / N) != f.ciclo;
  return f;
}

// The 0.001 LCD polarity slip occasionally needs three refreshes for one
// picture. Use steady half light for that group instead of two blacks in a row.
inline float automaticBfiLight(uint64_t k, float n, float depth) {
  if (n <= 1.0f) return 1.0f - 0.5f * depth;
  const auto f = fase(k, n);
  const double start = std::ceil(f.ciclo * double(n));
  if (std::ceil((f.ciclo + 1.0) * double(n)) - start > 2.0) return 1.0f - 0.5f * depth;
  return f.cicloNuevo ? 1.0f : 1.0f - depth;
}

/* The debug view (Rodolfo: «crea un modo de vista de depuracion de shaderbeam en su seccion, que haga mas claro si
   funciona o no, en todos los modos»). With it on, the shader splits the screen along a line: without the beam to its left
   and with it to its right, and across both runs a band of white bars that advance one step per CRT refresh (the same as a
   game at those frames): followed with the eye, they look smeared on the left and thin on the right. And the interface
   shows a box with the figures and a verdict, which is this */
constexpr double kPasoBarras = 0.004;   /* how far the bars advance per CRT refresh, in screen widths (15 px out of 3840) */
inline float corrimientoBarras(double ciclo) { return (float)(ciclo * kPasoBarras - std::floor(ciclo * kPasoBarras)); }

/* (v1.25) Rodolfo: «la vista de depuracion en shaderbeam se ve mal». Among other things the verdict said «No funciona» with
   fewer than two refreshes per frame, and that is not true of the CRT beam: from 1 to 2 it removes trail, less of it (each
   point stays lit at least a whole panel refresh, 1/n of the frame). Now that is "half way", and only with the CRT at the
   panel's Hz (one refresh per frame) does it do nothing. And the refreshes really lost are counted (the viewer's frames
   taking over a refresh and a half): with one or two per second the average painted does not fall below 93 % and the verdict
   said «Funciona» while the flashes were visible */
enum Veredicto {
  Bien = 0,
  SinEfecto = 1,         /* one panel refresh per CRT one: there is no refresh to leave dark */
  VisorLento = 2,        /* the viewer does not paint every panel refresh: the beam skips bands and flickers */
  FuenteDistinta = 3,    /* it works, but the frames that arrive are not the CRT's Hz */
  Parcial = 4,           /* between one and two refreshes per frame: it removes trail, but less than with two or more */
  PierdeRefrescos = 5,   /* stray refreshes are lost (the compositor or the viewer): each one is a flash */
};
/* `n`: panel refreshes per CRT refresh · `pintados`: those the viewer presented per second (0 = not known yet) · `hzCrt`:
   the Hz it really runs at (hzReales) · `fuente`: new frames per second that arrive (0 = unknown) · `perdidos`: refreshes
   lost per second (frames of over a refresh and a half) */
inline Veredicto veredicto(float n, double hzPanel, double pintados, double hzCrt, double fuente, double perdidos = 0.0) {
  if (n < 1.05f) return SinEfecto;
  if (hzPanel > 0.0 && pintados > 0.0 && pintados < 0.93 * hzPanel) return VisorLento;
  if (perdidos >= 1.5) return PierdeRefrescos;
  if (n < 1.9f) return Parcial;
  if (hzCrt > 0.0 && fuente > 5.0 && (fuente < 0.88 * hzCrt || fuente > 1.12 * hzCrt)) return FuenteDistinta;
  return Bien;
}
/* the least a point stays lit, in parts of the CRT frame: one panel refresh (the trail left, against the usual one, which
   is the whole frame) */
inline double estelaMinima(float n) { return n > 1.0f ? 1.0 / (double)n : 1.0; }

/* (v1.25) where the debug view goes: the line (without the beam to its left, with it to its right) and the band of test
   bars, in parts of the screen. The line is dragged from the panel; without it, at mid screen */
struct Zona {
  float x = 0.0f, y = 0.0f, w = 1.0f, h = 1.0f;   /* the gap the panel leaves (the whole screen without it) */
  float raya = 0.5f;                               /* from 0 to 1 on the screen */
  bool operator==(const Zona &o) const { return x == o.x && y == o.y && w == o.w && h == o.h && raya == o.raya; }
  bool operator!=(const Zona &o) const { return !(*this == o); }
  /* the band of bars: thin, so that it covers little of the image; below it, at the bottom left, goes the box */
  float bandaY0() const { return y + h * 0.60f; }
  float bandaY1() const { return y + h * 0.655f; }
};

}  // namespace haz
