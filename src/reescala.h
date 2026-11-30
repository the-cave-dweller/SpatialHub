#pragma once
/* reescala.h — (v1.18) the video upscaling.
   Rodolfo: «en videos se puede mostrar una seccion de upscaling en lugar de integraciones?», «recordar la resolucion final
   de preferencia y ajustar cualquier video a ella», «the user might actually want to render the video on a larger one, as
   if it was a game», «or might not want the function at all turned on».

   A video is not drawn at whatever resolution one wants, like a game: the player already stretched it until it filled the
   window, and what the viewer captures measures what the screen does (a 1080p on the 4K monitor arrives at 3840x2160, with
   each video texel made 2x2 pixels by the browser's bilinear filter). Upscaling it here is undoing that stretch and redoing
   it better: the video's texels are recovered (it can be done, and exactly: what the browser painted is a bilinear function
   between its texels' centres), they are brought up to the screen with FidelityFX FSR 1's EASU (AMD, MIT), which follows
   the edges, and sharpened with its RCAS. It goes in the effects chain, first (efectos::kReescalado), so it is valid in 3D
   and in ShaderHub, with generated frames and with the Efectos preview (without it on one side of the line).

   What has to be known is how many pixels each video texel takes (the step `s`): 2 with a 1080p on 4K, 3 with a 720p.
   Nobody says it (neither the capture nor MPRIS), so it is measured on the image: from time to time the viewer brings some
   crops of the source pixel by pixel and here, for each possible step (those of the common video widths and heights), it is
   checked whether the crop FITS «an image stretched bilinearly from a grid of that step»: the grid is fitted to the crop by
   least squares and what is left over is measured. MEASURED on 29 Nov with a game frame of 3840x2160 reduced and stretched
   again: with the true grid 0.16 to 0.21 levels of 255 are left over (the rounding to 8 bits); with the next coarser one,
   0.8 to 0.9; and without stretching (real 4K), 0.7 with the finest and 2.8 with the coarsest.
   Each crop votes for the coarsest grid it fits in, but only if it gives it away (see kEscalon, below). The grid is centred
   on the screen, which is where a player that centres a video of even measures leaves it.

   It is only upscaled with a step of 2 or more: there the recovery is exact (each cell between four texel centres has at
   least 2x2 pixels inside) and the improvement is seen. With less (a 1440p on 4K, a 720p on the 2048 monitor), or if no
   grid fits (the video already goes at the screen's resolution, or the player does not stretch bilinearly), it is left as
   it arrives, without going through anything (the effects chain is not even set up). Here, what does not touch the card, to
   test it on its own: tools/prueba_reescala.cpp */
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace reescala {

/* ---- the settings (serve.conf): `reescalado = si|no` (without the key, si) · `reescalado_final = pantalla|1080|1440|2160`
   · `reescalado_origen = auto|360|480|720|1080` · `reescalado_nitidez = 0..1` ---- */
struct Ajustes {
  /* by default, on (Rodolfo: «el por defecto, que los videos se reescalen automaticamente a la resolucion del monitor, con
     upscaler encendido, que haya boton de apagado pero que no sea por defecto asi»): only `reescalado = no` turns it off.
     That is why what is not upscaled is left AS IT IS, without sharpening: without touching anything, nothing changes */
  bool puesto = true;
  int final = 0;            /* the resolution any video is taken to (its height); 0 = the screen's */
                            /* smaller than the screen: those that already reach it are not touched; larger: it is upscaled
                               to that size */
  int origen = 0;           /* the video's height; 0 = measured by itself */
  float nitidez = 0.5f;
  bool operator==(const Ajustes &o) const { return puesto == o.puesto && final == o.final && origen == o.origen && nitidez == o.nitidez; }
};
inline Ajustes deServeConf(const std::map<std::string, std::string> &sc) {
  Ajustes a;
  auto de = [&](const char *k) {
    const auto it = sc.find(k);
    return it == sc.end() ? std::string() : it->second;
  };
  a.puesto = de("reescalado") != "no";
  const std::string f = de("reescalado_final"), o = de("reescalado_origen"), n = de("reescalado_nitidez");
  const int fv = std::atoi(f.c_str()), ov = std::atoi(o.c_str());
  /* (v1.23) and above the screen, 6K (3240) and 8K (4320): Rodolfo, «tambien quiero poder hacer resoluciones
     superiores, 6k y 8k». It is upscaled to that size and the weave reduces it to the screen */
  a.final = (fv == 1080 || fv == 1440 || fv == 2160 || fv == 3240 || fv == 4320) ? fv : 0;
  a.origen = (ov == 144 || ov == 360 || ov == 480 || ov == 720 || ov == 1080) ? ov : 0;
  if (!n.empty()) a.nitidez = (float)std::max(0.0, std::min(1.0, std::atof(n.c_str())));
  return a;
}

/* the minimum step it is upscaled with (see above) */
/* (v1.23) Rodolfo: «toda resolucion menor a un monitor se debe reescalar». Before, 1.99: only where the recovery is exact.
   With fewer than 2 pixels per texel (a 1440p on 4K: 1.5; a 720p on the 2048 monitor: 1.6) the shader approximates it.
   Below 1.4 almost any image fits the grid and it cannot be said whether it comes stretched, nor would there be anything to
   gain (a 1080p on the 2048 one: 1.07). MEASURED with 1.2 (an 1800p on 4K): that grid took votes from crops of a stretched
   720p and left it without a majority (3.00:5 1.20:4) */
constexpr double kPasoMinimo = 1.4;

/* the common measures of a video: the 16:9 and the 4:3 ones */
struct Medidas {
  int w, h;
};
inline const std::vector<Medidas> &medidasCorrientes() {
  /* (v1.23) and 144p (Rodolfo: «el video actual esta a 144p y me leia 720»): at 15 pixels per texel on 4K it was not among
     the possible ones (it started at 240p and stopped at 12), and the coarsest it fitted was the 720p one, which is
     contained in its own (15 = 5 x 3): the log said «votan 3 · 3.00:3» */
  static const std::vector<Medidas> v = {{256, 144},  {426, 240},  {640, 360},  {854, 480},  {960, 540},   {1024, 576}, {1280, 720}, {1600, 900}, {1920, 1080}, {2560, 1440},
                                         {192, 144},  {320, 240},  {480, 360},  {640, 480},  {768, 576},   {960, 720},  {1024, 768}, {1440, 1080}};
  return v;
}
/* the step with which a player shows a video of those measures on a w x h screen: it fits it whole, without deforming it
   (the same step in width and height: an 854x480 on 3840x2160 goes at 4.4965 and not at 4.5) */
inline double pasoDe(int w, int h, const Medidas &m) { return std::min((double)w / m.w, (double)h / m.h); }
/* the possible steps on a `w` x `h` screen: those of the common measures, from 2 to kPasoMaximo pixels per texel, from the
   coarsest to the finest and without repeating */
constexpr double kPasoMaximo = 20.5;   /* a 4:3 144p on 4K goes at 20; coarser than that does not fit a crop of 64 */
inline std::vector<double> pasosPosibles(int w, int h) {
  std::vector<double> v;
  for (const Medidas &m : medidasCorrientes()) v.push_back(pasoDe(w, h, m));
  std::sort(v.begin(), v.end(), [](double a, double b) { return a > b; });
  std::vector<double> r;
  for (double s : v)
    if (s >= kPasoMinimo && s <= kPasoMaximo && (r.empty() || r.back() / s > 1.0004)) r.push_back(s);
  return r;
}
/* the step of a video of height `alto` (chosen by hand): that of the 16:9 one of that height */
inline double pasoDeAlto(int w, int h, int alto) {
  for (const Medidas &m : medidasCorrientes())
    if (m.h == alto) return pasoDe(w, h, m);   /* the 16:9 ones go first */
  return 0.0;
}

/* ---- the measurement ---- */
constexpr int kLado = 64;        /* each crop, lado x lado pixels of the source, without scaling */
constexpr int kRecortes = 12;

/* one axis of the bilinear operator: pixel i (its centre at x0 + i + 0.5) comes from texels idx[i] and idx[i]+1 of a grid
   of step `s` with a texel edge at `c`; and its least squares fit (the normal equations are tridiagonal: they are left
   factored) */
struct Eje {
  int n = 0, m = 0;
  std::vector<int> idx;
  std::vector<float> f;
  std::vector<double> d, e, cp;   /* the diagonal, the one next to it, and Thomas's part */
};
inline Eje eje(int x0, int n, double c, double s) {
  Eje a;
  a.n = n;
  a.idx.resize((size_t)n), a.f.resize((size_t)n);
  int kmin = 1 << 30, kmax = -(1 << 30);
  std::vector<int> k((size_t)n);
  for (int i = 0; i < n; i++) {
    const double u = (x0 + i + 0.5 - c) / s - 0.5;
    k[(size_t)i] = (int)std::floor(u);
    a.f[(size_t)i] = (float)(u - std::floor(u));
    kmin = std::min(kmin, k[(size_t)i]), kmax = std::max(kmax, k[(size_t)i]);
  }
  a.m = kmax + 2 - kmin;
  a.d.assign((size_t)a.m, 1e-6), a.e.assign((size_t)a.m, 0.0), a.cp.assign((size_t)a.m, 0.0);
  for (int i = 0; i < n; i++) {
    const int j = a.idx[(size_t)i] = k[(size_t)i] - kmin;
    const double w1 = a.f[(size_t)i], w0 = 1.0 - w1;
    a.d[(size_t)j] += w0 * w0, a.d[(size_t)j + 1] += w1 * w1, a.e[(size_t)j] += w0 * w1;
  }
  /* Thomas: the modified diagonal in d, and cp = e / d' */
  for (int j = 0; j < a.m; j++) {
    if (j > 0) a.d[(size_t)j] -= a.e[(size_t)j - 1] * a.cp[(size_t)j - 1];
    a.cp[(size_t)j] = j + 1 < a.m ? a.e[(size_t)j] / a.d[(size_t)j] : 0.0;
  }
  return a;
}
/* t (m) = the fit of p (n, with a jump of `paso` between one and the next) */
inline void ajustar(const Eje &a, const double *p, int paso, double *t) {
  for (int j = 0; j < a.m; j++) t[j] = 0.0;
  for (int i = 0; i < a.n; i++) {
    const int j = a.idx[(size_t)i];
    const double v = p[(size_t)i * (size_t)paso], w1 = a.f[(size_t)i];
    t[j] += (1.0 - w1) * v, t[j + 1] += w1 * v;
  }
  for (int j = 0; j < a.m; j++) {
    if (j > 0) t[j] -= a.e[(size_t)j - 1] * t[j - 1];
    t[j] /= a.d[(size_t)j];
  }
  for (int j = a.m - 2; j >= 0; j--) t[j] -= a.cp[(size_t)j] * t[j + 1];
}

/* what is left over of a crop (grey from 0 to 255, lado x lado, its corner at x0, y0) when fitting it a grid of step `s`
   centred at cx, cy: the average of |crop - what the grid gives|, in levels */
inline double sobra(const float *gris, int lado, int x0, int y0, double cx, double cy, double s) {
  const Eje ax = eje(x0, lado, cx, s), ay = eje(y0, lado, cy, s);
  const size_t n = (size_t)lado;
  std::vector<double> fila(n), u(n * (size_t)ax.m), col(n), t((size_t)ay.m * (size_t)ax.m), tj((size_t)ay.m);
  for (size_t r = 0; r < n; r++) {
    for (size_t i = 0; i < n; i++) fila[i] = gris[r * n + i];
    ajustar(ax, fila.data(), 1, &u[r * (size_t)ax.m]);
  }
  for (int j = 0; j < ax.m; j++) {
    for (size_t r = 0; r < n; r++) col[r] = u[r * (size_t)ax.m + (size_t)j];
    ajustar(ay, col.data(), 1, tj.data());
    for (int l = 0; l < ay.m; l++) t[(size_t)l * (size_t)ax.m + (size_t)j] = tj[(size_t)l];
  }
  double suma = 0.0;
  for (size_t r = 0; r < n; r++) {
    const int l = ay.idx[r];
    const double wy = ay.f[r];
    for (size_t i = 0; i < n; i++) {
      const int j = ax.idx[i];
      const double wx = ax.f[i];
      const double *a = &t[(size_t)l * (size_t)ax.m + (size_t)j], *b = a + ax.m;
      const double v = (a[0] * (1.0 - wx) + a[1] * wx) * (1.0 - wy) + (b[0] * (1.0 - wx) + b[1] * wx) * wy;
      suma += std::fabs(gris[r * n + i] - v);
    }
  }
  return suma / (double)(n * n);
}

/* a crop's detail: how far each pixel is, on average, from the crop's average grey. A smooth one fits any grid and says
   nothing. (At first it was measured from one pixel to the next, and a very stretched video, which changes little from
   pixel to pixel, was left without crops: MEASURED with a 360p and a 480p on 4K, 2 of 12) */
inline double detalle(const float *gris, int lado) {
  const size_t n = (size_t)lado * (size_t)lado;
  double m = 0.0, s = 0.0;
  for (size_t i = 0; i < n; i++) m += gris[i];
  m /= (double)n;
  for (size_t i = 0; i < n; i++) s += std::fabs(gris[i] - m);
  return s / (double)n;
}

constexpr double kCabe = 0.34;        /* what may be left over to say that the crop fits the grid (the rounding gives 0.2) */
constexpr double kDetalleMinimo = 4.0;
/* (29 Nov, with the first real video) A crop only counts if it GIVES the grid AWAY: with the next coarser one at least
   double has to be left over, and more than kEscalon. Rodolfo's log with the upscaling just installed: «medida 1: 8
   recortes con detalle · 9.00:5 6.00:4 4.50:4 … 2.00:8», and the step jumping from 240p to 1080p, to 720p and to 480p every
   few seconds («la pantalla da parpadeos mientras se ve un video, no parece hacer reescalado»). The soft part of a video (a
   blurred background, a face) fits ANY grid, and the rule of «the coarsest the majority fits» ended up with a coarse one at
   random. MEASURED later with frames of real video (tools/prueba_reescala.cpp): on a soft crop 0.35 · 0.32 · 0.28 · … ·
   0.18 are left over from the coarsest to the finest grid, without a step; on one with detail of a stretched 720p, 2.15 ·
   0.17 · 1.56 (the step at its grid, and the next one no longer fits) */
constexpr double kEscalon = 0.55;
constexpr double kMayoria = 0.7;      /* of those that vote, how many have to agree */
constexpr double kNitido = 1.0;       /* a sharp crop: with the coarsest grid more than this is left over */

/* where the crops go in a w x h source: spread over the centre (away from the borders: the player's bar, the subtitles and
   the black bars). `vuelta` shifts them a little from one measurement to the next */
inline void sitios(int w, int h, int vuelta, int *x0, int *y0) {
  static const double fx[4] = {0.22, 0.41, 0.59, 0.78}, fy[3] = {0.30, 0.48, 0.66};
  const int dx = ((vuelta * 37) % 97) - 48, dy = ((vuelta * 53) % 61) - 30;
  for (int k = 0; k < kRecortes; k++) {
    const int x = (int)(w * fx[k % 4]) - kLado / 2 + dx, y = (int)(h * fy[k / 4]) - kLado / 2 + dy;
    x0[k] = std::max(0, std::min(w - kLado, x)), y0[k] = std::max(0, std::min(h - kLado, y));
  }
}

/* one measurement's votes: per step, how many crops give it away; and the sharp crops that fit no grid */
struct Votos {
  std::vector<std::pair<double, int>> porPaso;
  int sinRejilla = 0, nitidos = 0, conDetalle = 0;
  int total() const {
    int n = 0;
    for (const auto &v : porPaso) n += v.second;
    return n;
  }
};

/* one measurement: from the crops (RGBA8, one after another, kLado x kLado each) of a w x h source, the votes. Each crop
   votes for the coarsest grid it fits in, and only if there is a step (see kEscalon). In *dicho, the same as text */
inline Votos votar(const uint8_t *rgba, const int *x0, const int *y0, int w, int h, std::string *dicho = nullptr) {
  const std::vector<double> pasos = pasosPosibles(w, h);
  const size_t px = (size_t)kLado * kLado, np = pasos.size();
  std::vector<float> g(px);
  std::vector<int> votos(np, 0);
  std::vector<double> r(np);
  int conDetalle = 0, nitidos = 0, nitidosSinRejilla = 0, votan = 0;
  for (int k = 0; k < kRecortes && np > 0; k++) {
    const uint8_t *p = rgba + (size_t)k * px * 4;
    /* BT.709's luma, that of 720p videos and above: with the video's matrix, the grey is its luma plane and the colour one
       (at half resolution) does not count */
    for (size_t i = 0; i < px; i++) g[i] = 0.2126f * p[i * 4] + 0.7152f * p[i * 4 + 1] + 0.0722f * p[i * 4 + 2];
    if (detalle(g.data(), kLado) < kDetalleMinimo) continue;
    conDetalle++;
    for (size_t c = 0; c < np; c++) r[c] = sobra(g.data(), kLado, x0[k], y0[k], w * 0.5, h * 0.5, pasos[c]);
    const bool nitido = r[0] >= kNitido;
    nitidos += nitido ? 1 : 0;
    /* the coarsest it fits in */
    size_t c = 0;
    while (c < np && r[c] > kCabe) c++;
    if (c == np) {
      nitidosSinRejilla += nitido ? 1 : 0;
      continue;
    }
    /* two almost equal ones (854 and 853.33 wide): the one that fits best */
    while (c + 1 < np && pasos[c] / pasos[c + 1] < 1.005 && r[c + 1] < r[c]) c++;
    /* the step: the one before (the coarsest that is not almost the same) does not fit by far */
    size_t a = c;
    while (a > 0 && pasos[a - 1] / pasos[c] < 1.005) a--;
    /* (v1.23) if it is the coarsest of all, it is compared with one of double step (which belongs to no video): before,
       such a crop did not vote, and the coarsest of the list could never come out */
    const double antes = a > 0 ? r[a - 1] : sobra(g.data(), kLado, x0[k], y0[k], w * 0.5, h * 0.5, 2.0 * pasos[c]);
    if (antes < kEscalon || antes < 2.0 * std::max(r[c], 0.15)) continue;
    votos[c]++, votan++;
  }
  if (dicho) {
    char t[96];
    std::snprintf(t, sizeof t, "%d con detalle, %d nitidos (%d sin rejilla), votan %d ·", conDetalle, nitidos, nitidosSinRejilla, votan);
    *dicho = t;
    for (size_t c = 0; c < np; c++)
      if (votos[c]) std::snprintf(t, sizeof t, " %.2f:%d", pasos[c], votos[c]), *dicho += t;
  }
  Votos v;
  v.sinRejilla = nitidosSinRejilla, v.nitidos = nitidos, v.conDetalle = conDetalle;
  for (size_t c = 0; c < np; c++)
    if (votos[c]) v.porPaso.push_back({pasos[c], votos[c]});
  return v;
}

/* From measurement to measurement (v1.23, second pass). Rodolfo: «cambios de resolucion no son detectados hasta que se
   reabre el video». The log: with a real video 0, 1 or 2 crops vote per measurement («votan 1 · 3.00:1»), and the earlier
   rule asked in EACH measurement for two votes and a majority: almost all were thrown away (a 720p took 65 s to come out)
   and a change half way did not manage to gather three good measurements in a row. Now the votes ADD UP: the step with
   kVotosParaValer or more and kMayoria of the votes of the last kMedidas measurements is valid. And a change is noticed
   sooner: if in the last two the votes (the same kVotosParaValer and the same majority) are for another step, that one is
   valid from then on and the earlier is forgotten. Not stretched (0): the sharp crops that fit no grid exceed that count
   and double the votes */
constexpr int kMedidas = 6, kVotosParaValer = 3;
struct Historia {
  std::vector<Votos> ultimas;
  double vale = -1.0;
  void nueva() { ultimas.clear(), vale = -1.0; }
  /* the step that comes out of adding the last `n` measurements: -1 if it does not reach */
  double recuento(size_t n) const {
    std::vector<std::pair<double, int>> suma;
    int votos = 0, sinRejilla = 0;
    for (size_t k = ultimas.size() > n ? ultimas.size() - n : 0; k < ultimas.size(); k++) {
      sinRejilla += ultimas[k].sinRejilla;
      for (const auto &v : ultimas[k].porPaso) {
        votos += v.second;
        bool puesto = false;
        for (auto &q : suma)
          if (std::fabs(q.first / v.first - 1.0) < 0.005) q.second += v.second, puesto = true;   /* two almost equal ones: the same */
        if (!puesto) suma.push_back(v);
      }
    }
    if (sinRejilla >= kVotosParaValer + 1 && sinRejilla >= 2 * votos) return 0.0;
    if (votos < kVotosParaValer) return -1.0;
    const auto mejor = std::max_element(suma.begin(), suma.end(), [](const auto &a, const auto &b) { return a.second < b.second; });
    return mejor->second >= (int)std::ceil(kMayoria * votos) ? mejor->first : -1.0;
  }
  void apunta(const Votos &v) {
    ultimas.push_back(v);
    if (ultimas.size() > (size_t)kMedidas) ultimas.erase(ultimas.begin());
    /* the recent one rules if it says something else: the video changed */
    const double reciente = recuento(2);
    if (reciente >= 0.0 && vale >= 0.0 && std::fabs(reciente - vale) > 1e-6) {
      ultimas.erase(ultimas.begin(), ultimas.end() - (long)std::min<size_t>(2, ultimas.size()));
      vale = reciente;
      return;
    }
    const double todo = recuento((size_t)kMedidas);
    if (todo >= 0.0) vale = todo;
  }
  double paso() const { return vale; }
  /* the last measurement does not contradict what holds (no votes for another step, or more for its own): until it does
     not, or while none holds, the viewer measures every second */
  bool estable() const {
    if (vale < 0.0 || ultimas.empty()) return false;
    const Votos &u = ultimas.back();
    int suyos = 0, otros = 0;
    for (const auto &v : u.porPaso) (vale > 0.0 && std::fabs(v.first / vale - 1.0) < 0.005 ? suyos : otros) += v.second;
    if (vale == 0.0) return otros == 0;
    return otros <= suyos && !(u.sinRejilla >= 3 && suyos == 0);
  }
};

/* which video height a step corresponds to, to say it («1080p») */
inline int altoDePaso(int w, int h, double paso) {
  if (!(paso > 0.0)) return 0;
  for (const Medidas &m : medidasCorrientes())
    if (std::fabs(pasoDe(w, h, m) / paso - 1.0) < 0.0004) return m.h;
  return (int)std::lround(std::min((double)h, w * 9.0 / 16.0) / paso);
}

}  // namespace reescala
