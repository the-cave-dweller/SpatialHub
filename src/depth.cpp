/* depth.cpp — minimal wrapper of the depth model. It is all in here so that the rest of the program does not depend on ONNX
   Runtime: if the project is built without the library, init() gives notice and the converter is simply not available. */
#include "depth.h"
#include "hud_mask.h"
#include "profjuego.h"
#include "rendimiento.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <limits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <unordered_map>
#ifdef _OPENMP
#include <omp.h>
#endif
#ifdef _WIN32
/* Windows (docs/PORT-WINDOWS.md, M-C): the same converter. ONNX Runtime is loaded at run time (ortLoaded below), the cards
   come from DXGI, the network's own process is a CreateProcessW child sharing a section and two events */
#include <windows.h>
#include <dxgi1_4.h>
#include <filesystem>
#define ORT_API_MANUAL_INIT
#else
#include <dlfcn.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <sys/syscall.h>
#endif
#include <thread>

/* (v1.16) util.h without ONNX Runtime too (entornoOdyssey, rutaRedNuestra): without it, it did not build without the
   network */
#include "util.h"
#ifdef HAVE_ORT
#include <onnxruntime_cxx_api.h>
#include "net_process.h"
#elif defined(__GNUC__)
/* (v1.16) without ONNX Runtime, the network's helpers (the pyramid, the guided filter, the memory) are left unused */
#pragma GCC diagnostic ignored "-Wunused-function"
#endif

namespace {

/* The model's normal path, the one the installer and the console notice use. The pill's 1 / 2 button uses the same
   convention to know where "the native one" is. */
std::string defaultModelPath() { return rutaRedNuestra(); }

/* seconds with one decimal, for the log */
std::string secondsText(double s) {
  char t[32];
  std::snprintf(t, sizeof t, "%.1f", s);
  return t;
}

/* where a path's file name starts: Windows also takes the backslash */
#ifdef _WIN32
constexpr const char *kPathSeparators = "/\\";
#else
constexpr const char *kPathSeparators = "/";
#endif

/* the file's size in bytes, or -1 when it is not there. On Windows the path is UTF-8 (stat would read it in the ANSI code
   page) */
long long fileBytes(const std::string &path) {
#ifdef _WIN32
  std::error_code ec;
  const auto n = std::filesystem::file_size(std::filesystem::u8path(path), ec);
  return ec ? -1 : (long long)n;
#else
  struct stat sb {};
  return ::stat(path.c_str(), &sb) == 0 ? (long long)sb.st_size : -1;
#endif
}

/* How much free memory it takes to open a network on the graphics card, and how much cushion is left between what
   nvidia-smi announces and what is really left when the session claims its context. Measured on 24 Nov at 04:02 with
   tools/prueba_idayvuelta.cpp, without taking the panel: Samsung's network takes 678 MB of graphics memory (card 0 went
   from 1667 to 989 MB free) and the native one some 400. On releasing a session not all of it comes back: some 300 MB stay
   of the CUDA and cuDNN context the process already paid for, and that is what has to be taken into account.
   With the old number (1100 + 450 = a fixed 1550) button 1 almost never gave Samsung's back: with 1291 MB free we asked for
   1550, it did not open, and on going back even the network that had been running went to the CPU (179 ms per map instead
   of 16). The cushion is moved with ODYSSEYVK_COLCHON (MB) in case an abort because of a full card is ever seen. */
const long kSamsungMiB = 700;   /* what mde_* / disp_* take on the card (measured 678) */
const long kNativaMiB = 480;    /* what depth_anything_v2_small takes (measured some 400) */
const long kColchonMiB = 300;   /* what the browser or the compositor may ask for in between */
/* (v1.16) the video network (small Video Depth Anything, 32 frames of 504 x 280 at once): MEASURED on the RTX 5080 with
   ONNX Runtime 1.29, 2844 MiB the whole process; without CUDA's context (some 570 of the 1052 with the native one),
   ~2300 */
const long kVideoMiB = 2300;

/* Samsung's network is the one called mde_* or disp_* (Depth Anything's is called something else). It only opens on the
   graphics card: trying it on the CPU hangs, measured on 24 Nov with mde_large.onnx more than 4 minutes burning CPU without
   getting to create the session, and in the viewer it ended in an abort (the process's core went up with the panel in 3D
   mode and without video). The native one does go on the CPU: 1 s to open and 190 ms per map. */
bool esRedDeSamsung(const std::string &ruta) {
  const size_t p2 = ruta.find_last_of(kPathSeparators);
  std::string b = p2 == std::string::npos ? ruta : ruta.substr(p2 + 1);
  for (char &c : b)
    c = (char)std::tolower((unsigned char)c);
  return b.rfind("mde_", 0) == 0 || b.rfind("disp_", 0) == 0;
}

/* What nvidia-smi has to announce as free to open THIS network on the card: what Samsung's or the native network takes,
   plus the cushion. Each network is its own world, that is why the name is looked at. */
long requisitoMiB(const std::string &ruta) {
  long colchon = kColchonMiB;
  if (const char *c = entornoOdyssey("ODYSSEYVK_COLCHON")) {   /* in case the card is very full */
    const long v = std::atol(c);
    if (v >= 0 && v <= 2000) colchon = v;
  }
  return (esRedDeSamsung(ruta) ? kSamsungMiB : (esRedDeVideo(ruta) ? kVideoMiB : kNativaMiB)) + colchon;
}

/* Bilinear sampling over the source image (RGBA, first row at the top), to planar ow x oh. */
void sampleBilinearWH(const uint8_t *src, int w, int h, float *dstPlanar, int ow, int oh) {
  const int sz = ow;
  const float sx = (float)w / (float)ow, sy = (float)h / (float)oh;
  const size_t plane = (size_t)ow * (size_t)oh;
  for (int y = 0; y < oh; y++) {
    float fy = ((float)y + 0.5f) * sy - 0.5f;
    if (fy < 0.0f) fy = 0.0f;
    if (fy > (float)(h - 1)) fy = (float)(h - 1);
    const int y0 = (int)fy, y1 = y0 + 1 < h ? y0 + 1 : y0;
    const float wy = fy - (float)y0;
    for (int x = 0; x < sz; x++) {
      float fx = ((float)x + 0.5f) * sx - 0.5f;
      if (fx < 0.0f) fx = 0.0f;
      if (fx > (float)(w - 1)) fx = (float)(w - 1);
      const int x0 = (int)fx, x1 = x0 + 1 < w ? x0 + 1 : x0;
      const float wx = fx - (float)x0;
      const uint8_t *p00 = src + ((size_t)y0 * (size_t)w + (size_t)x0) * 4;
      const uint8_t *p01 = src + ((size_t)y0 * (size_t)w + (size_t)x1) * 4;
      const uint8_t *p10 = src + ((size_t)y1 * (size_t)w + (size_t)x0) * 4;
      const uint8_t *p11 = src + ((size_t)y1 * (size_t)w + (size_t)x1) * 4;
      const size_t o = (size_t)y * (size_t)sz + (size_t)x;
      for (int c = 0; c < 3; c++) {
        const float a = p00[c] * (1.0f - wx) + p01[c] * wx;
        const float b = p10[c] * (1.0f - wx) + p11[c] * wx;
        const float v = (a * (1.0f - wy) + b * wy) / 255.0f;
        dstPlanar[(size_t)c * plane + o] = v;
      }
    }
  }
}

/* a plane of floats from ow x oh to dw x dh, bilinear (the network's output to the map's size) */
void remuestrea(const float *src, int ow, int oh, float *dst, int dw, int dh) {
  for (int y = 0; y < dh; y++) {
    float fy = ((float)y + 0.5f) * (float)oh / (float)dh - 0.5f;
    fy = fy < 0.0f ? 0.0f : (fy > (float)(oh - 1) ? (float)(oh - 1) : fy);
    const int y0 = (int)fy, y1 = y0 + 1 < oh ? y0 + 1 : y0;
    const float wy = fy - (float)y0;
    for (int x = 0; x < dw; x++) {
      float fx = ((float)x + 0.5f) * (float)ow / (float)dw - 0.5f;
      fx = fx < 0.0f ? 0.0f : (fx > (float)(ow - 1) ? (float)(ow - 1) : fx);
      const int x0 = (int)fx, x1 = x0 + 1 < ow ? x0 + 1 : x0;
      const float wx = fx - (float)x0;
      const float a = src[(size_t)y0 * ow + x0] * (1.0f - wx) + src[(size_t)y0 * ow + x1] * wx;
      const float b = src[(size_t)y1 * ow + x0] * (1.0f - wx) + src[(size_t)y1 * ow + x1] * wx;
      dst[(size_t)y * dw + x] = a * (1.0f - wy) + b * wy;
    }
  }
}

/* Average over a square window of radius r, with a separable pass (sliding sum): what the guided filter needs, and it comes
   cheap at 518 x
   518. */
void caja(const float *entra, float *temp, float *sale, int n, int r) {
  const float inv = 1.0f / (float)(2 * r + 1);
#ifdef _OPENMP
#pragma omp parallel for schedule(static)
#endif
  for (int y = 0; y < n; y++) {                      /* rows */
    const float *fila = entra + (size_t)y * n;
    float *o = temp + (size_t)y * n;
    float suma = 0.0f;
    for (int x = -r; x <= r; x++) suma += fila[x < 0 ? 0 : (x >= n ? n - 1 : x)];
    for (int x = 0; x < n; x++) {
      o[x] = suma * inv;
      const int fuera = x - r, nuevo = x + r + 1;
      suma -= fila[fuera < 0 ? 0 : fuera];
      suma += fila[nuevo >= n ? n - 1 : nuevo];
    }
  }
#ifdef _OPENMP
#pragma omp parallel for schedule(static)
#endif
  for (int x = 0; x < n; x++) {                      /* columns */
    float suma = 0.0f;
    for (int y = -r; y <= r; y++) suma += temp[(size_t)(y < 0 ? 0 : (y >= n ? n - 1 : y)) * n + x];
    for (int y = 0; y < n; y++) {
      sale[(size_t)y * n + x] = suma * inv;
      const int viejo = y - r, nuevo = y + r + 1;
      suma -= temp[(size_t)(viejo < 0 ? 0 : viejo) * n + x];
      suma += temp[(size_t)(nuevo >= n ? n - 1 : nuevo) * n + x];
    }
  }
}

/* Guided filter (He et al., 2010): it smooths the depth map but stopping at the picture's edges. It is the one Samsung's
   program uses (radius 8, epsilon 0.04) and it is what keeps the relief from eating objects' edges or making them
   tremble. */
void filtroGuiado(const float *guia, const float *prof, float *fuera, int n, int r, float eps,
                  float *trabajo) {
  const size_t plane = (size_t)n * (size_t)n;
  float *mI = trabajo, *mP = trabajo + plane, *cII = trabajo + 2 * plane, *cIP = trabajo + 3 * plane,
        *a = trabajo + 4 * plane, *b = trabajo + 5 * plane, *iia = trabajo + 6 * plane,
        *ipa = trabajo + 7 * plane, *aux = trabajo + 8 * plane;
  /* the products guide x guide and guide x depth live in their own slot: that way one does not have to be copied over the
     other and the two boxes above can overlap in the threads */
  caja(guia, aux, mI, n, r);
  caja(prof, aux, mP, n, r);
  /* careful: the pass row (aux) can never be the same buffer as the box's input, because the sliding sum writes ahead of
     where it still reads. */
  for (size_t i = 0; i < plane; i++) iia[i] = guia[i] * guia[i];
  caja(iia, aux, cII, n, r);
  for (size_t i = 0; i < plane; i++) ipa[i] = guia[i] * prof[i];
  caja(ipa, aux, cIP, n, r);
  for (size_t i = 0; i < plane; i++) {
    const float var = cII[i] - mI[i] * mI[i];
    const float aa = (cIP[i] - mI[i] * mP[i]) / (var + eps);
    a[i] = aa;
    b[i] = mP[i] - aa * mI[i];
  }
  float *mA = mI, *mB = mP;              /* reuse slots: the averages are no longer needed */
  caja(a, aux, mA, n, r);
  caja(b, aux, mB, n, r);
  for (size_t i = 0; i < plane; i++) fuera[i] = mA[i] * guia[i] + mB[i];
}

/* Dilate what is near by a few points: after smoothing, objects shrink and the edge is left shifted inwards. Radius 3
   points at 518 wide, which is what Samsung's figure (0.006) amounts to. */
void dilatar(float *mapa, float *aux, int n, int r) {
#ifdef _OPENMP
#pragma omp parallel for schedule(static)
#endif
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) {
      float m = mapa[(size_t)y * n + x];
      for (int k = -r; k <= r; k++) {
        const int xx = x + k;
        if (xx < 0 || xx >= n) continue;
        const float v = mapa[(size_t)y * n + (size_t)xx];
        if (v > m) m = v;
      }
      aux[(size_t)y * n + x] = m;
    }
#ifdef _OPENMP
#pragma omp parallel for schedule(static)
#endif
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) {
      float m = aux[(size_t)y * n + x];
      for (int k = -r; k <= r; k++) {
        const int yy = y + k;
        if (yy < 0 || yy >= n) continue;
        const float v = aux[(size_t)yy * n + (size_t)x];
        if (v > m) m = v;
      }
      mapa[(size_t)y * n + x] = m;
    }
}

}  // namespace
/* --- the two planes --------------------------------------------------------------- Here it is looked at whether the frame
   really has two depth groups (a background and a foreground) and, if so, each group gets a value of its own: the image
   goes from being one wavy sheet to being two sheets with their parallax, which is how the Nintendo 3DS solves it (the
   content brings two layers and the screen only scales, with a fixed budget per eye).

   The cut comes from the histogram itself with the Otsu test: the point that leaves the two groups most separated from each
   other is looked for. There is no hand-written threshold and no learning the frame by heart, and tomorrow it serves the
   same on `degraph`'s crop or on another network, it only looks at the numbers already in the map. */
Planos buscarPlanos(const float *mapa, int n) {
  Planos p;
  const int NB = 32;
  if (!mapa || n <= 0) return p;
  float hist[NB] = {0.0f};
  for (int i = 0; i < n; i++) {
    const float v = mapa[i] < 0.0f ? 0.0f : (mapa[i] > 1.0f ? 1.0f : mapa[i]);
    hist[(int)(v * 31.99f)] += 1.0f;
  }
  double total = 0.0, mediaTot = 0.0;
  for (int i = 0; i < NB; i++) {
    total += hist[i];
    mediaTot += hist[i] * ((double)i + 0.5);
  }
  if (total <= 0.0) return p;
  mediaTot /= total;
  int corte = -1;
  double mejor = -1.0, acumP = 0.0, acumM = 0.0;
  for (int t = 0; t < NB - 1; t++) {
    acumP += hist[t] / total;
    if (acumP <= 0.0) continue;
    acumM += hist[t] * ((double)t + 0.5) / total;
    const double detras = 1.0 - acumP;
    if (detras <= 0.0) break;
    const double m0 = acumM / acumP;
    const double m1 = (mediaTot - acumM) / detras;
    const double gan = acumP * detras * (m0 - m1) * (m0 - m1);
    if (gan > mejor) { mejor = gan; corte = t; }
  }
  if (corte < 0) return p;
  /* Each sheet's value is the group's AVERAGE, not its peak: the peak jumps with the network's noise and the average holds
     when the frame breathes. */
  double nA = 0.0, sA = 0.0, nB = 0.0, sB = 0.0;
  for (int i = 0; i < NB; i++) {
    if (hist[i] <= 0.0f) continue;
    if (i <= corte) { nA += hist[i]; sA += hist[i] * ((double)i + 0.5); }
    else { nB += hist[i]; sB += hist[i] * ((double)i + 0.5); }
  }
  if (nA <= 0.0 || nB <= 0.0) return p;
  p.fondo = (float)((sA / nA) / (double)NB);
  p.frente = (float)((sB / nB) / (double)NB);
  p.fraccion = (float)(nB / total);
  /* A flat shot or a corridor also give a cut, but with the two sheets next to each other or with one of them eating almost
     the whole frame there are not two planes to show: better to touch nothing. */
  if (p.frente - p.fondo < 0.15f || p.fraccion < 0.06f || p.fraccion > 0.94f) return p;
  p.valido = true;
  return p;
}

/* Bring each point closer to its sheet's value with the strength `dureza` (0 = leave the map as it is, 1 = flat sheets).
   Between one and the other it does not cut sharply: it crosses in a smooth strip, because a slash at the edge of the
   cutout is seen and, on top of that, that border is the one that flickers when the network's map trembles. Returns the
   part of the frame that falls in the front sheet.

   `muestras` >= 1 changes only the crossing: instead of a continuous ramp between the two sheets there are steps, with one
   intermediate sample for each requested «muestras» (1 = back, middle, front). Each sample has its PLATEAU, which is what
   looks solid in the image's centre, and going from one to the next is still done with the usual smoothing but in a narrow
   strip (`ancho`), which is what keeps the edge without a slash and without flicker when the network's map breathes. With 0
   it is exactly the earlier continuous ramp. */
float aplicarPlanos(float *mapa, int n, const Planos &p, float dureza, int muestras) {
  if (!mapa || !p.valido || dureza <= 0.0f || p.frente <= p.fondo || n <= 0) return 0.0f;
  float margen = (p.frente - p.fondo) * 0.33f;
  if (margen > 0.05f) margen = 0.05f;
  const float a = p.fondo + margen, b = p.frente - margen;
  const float medio = 0.5f * (p.fondo + p.frente);
  /* levels = the two sheets plus the intermediate samples (3 with one sample, 5 with three) */
  const int niveles = muestras >= 1 ? (muestras > 3 ? 5 : muestras + 2) : 0;
  const float ancho = 0.18f;   /* half width of the crossing between samples, in units of a jump */
  const float escala = (float)(niveles - 1);
  int delante = 0;
#ifdef _OPENMP
#pragma omp parallel for schedule(static) reduction(+:delante)
#endif
  for (int i = 0; i < n; i++) {
    float t;
    if (b <= a) {
      t = mapa[i] > medio ? 1.0f : 0.0f;   /* sheets very close together: there is no strip to cross in */
    } else {
      t = (mapa[i] - a) / (b - a);
      t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
      t = t * t * (3.0f - 2.0f * t);       /* the usual smoothing, without jumps at the edge */
    }
    if (niveles >= 3) {
      /* from the continuous smoothing to the step: which stretch I am in and how much I have covered */
      const float q = t * escala;
      float j = std::floor(q);
      if (j > escala - 1.0f) j = escala - 1.0f;   /* the last level is reached with t = 1 */
      const float f = q - j;
      float s = (f - 0.5f) / ancho + 0.5f;
      s = s < 0.0f ? 0.0f : (s > 1.0f ? 1.0f : s);
      s = s * s * (3.0f - 2.0f * s);
      t = (j + s) / escala;
    }
    if (t > 0.5f) delante++;
    const float lamina = p.fondo + (p.frente - p.fondo) * t;
    mapa[i] += (lamina - mapa[i]) * dureza;
  }
  return (float)delante / (float)n;
}


#ifdef HAVE_ORT
namespace {
struct OrtImpl {
  Ort::Env env;
  Ort::SessionOptions so{};
  Ort::Session *ses = nullptr;
  Ort::AllocatorWithDefaultOptions alloc;
  std::string inN, outN;   /* names of the input and the output, copied: they live as long as we do */
  std::vector<float> in;
  /* (v1.16) the video network: how many frames it looks at at once (0 = a one-frame network) and its window, the last
     frames already normalised one after another (the current one, the last) */
  int ventana = 0;
  std::vector<float> hist;
  OrtImpl() : env(ORT_LOGGING_LEVEL_ERROR, "odysseyvk") {}
  ~OrtImpl() { delete ses; }
};

/* (3.2.40) The network in a process of its own (net_process.h): this side. The worker has the session; the frame is written
   straight into the memory both map and the map is read from there */
struct NetRemote {
#ifdef _WIN32
  long pid = -1;
  HANDLE process = nullptr;
  HANDLE goEvent = nullptr, answerEvent = nullptr;   /* «look at the mailbox», each way (netproc::Mailbox) */
  HANDLE section = nullptr;       /* the shared memory, reserved at netproc::kWindowsSectionBytes */
#else
  pid_t pid = -1;
  int ctl = -1;                   /* our end of the control socket */
#endif
  netproc::Header *h = nullptr;   /* the start of `base` once the worker is ready */
  uint8_t *base = nullptr;
  uint64_t bytes = 0;
  int window = 0;
  std::vector<float> frame;       /* a video network: the current frame, before it goes into the window */
  std::atomic<bool> gone{false};  /* the worker ended or stopped answering: nothing more is asked of it */

  float *input() const { return (float *)(base + netproc::inputOffset()); }
  const float *output() const { return (const float *)(base + netproc::outputOffset(h->inW, h->inH, h->window)); }
  /* where the current frame is written: the input itself, or `frame` with a window */
  float *current() { return window ? frame.data() : input(); }
  size_t frameFloats() const { return (size_t)3 * (size_t)h->inW * (size_t)h->inH; }

  /* one map: «go», and the answer within `timeoutMs`. False with `err`: this run failed (the session lives), or the worker is
     gone */
  bool run(int timeoutMs, std::string *err) {
    if (gone) {
      if (err) *err = "the network's process is gone";
      return false;
    }
    char answer = 0;
    bool heard = false;
#ifdef _WIN32
    netproc::Mailbox *box = netproc::mailbox(h);
    box->toWorker.store(netproc::kGo);
    if (SetEvent(goEvent)) {
      HANDLE waits[2] = {answerEvent, process};
      heard = WaitForMultipleObjects(2, waits, FALSE, (DWORD)(timeoutMs < 0 ? 0 : timeoutMs)) == WAIT_OBJECT_0;
      if (heard) answer = (char)box->toViewer.load();
    }
    if (!heard) {
      gone = true;
      if (process) TerminateProcess(process, 1);
#else
    const char go = netproc::kGo;
    if (::send(ctl, &go, 1, MSG_NOSIGNAL) == 1) {
      pollfd p{ctl, POLLIN, 0};
      int r;
      do r = ::poll(&p, 1, timeoutMs);
      while (r < 0 && errno == EINTR);
      heard = r > 0 && ::recv(ctl, &answer, 1, 0) == 1;
    }
    if (!heard) {
      gone = true;
      if (pid > 0) ::kill(pid, SIGKILL);
#endif
      if (err) *err = "the network's process stopped answering (pid " + std::to_string((long)pid) + "): the converter is left without it";
      return false;
    }
    if (answer == netproc::kError) {
      if (err) *err = netproc::get(h->error, sizeof h->error);
      return false;
    }
    if (answer != netproc::kDone || !netproc::answerOk(*h)) {
      if (err) *err = "the network's process answered something that is not a map";
      return false;
    }
    return true;
  }

#ifdef _WIN32
  /* tells the worker to end, waits for it a moment and takes it away if it stays */
  void stop() {
    if (process) {
      if (h && goEvent) netproc::mailbox(h)->toWorker.store(netproc::kStop), SetEvent(goEvent);
      if (WaitForSingleObject(process, 1500) != WAIT_OBJECT_0) TerminateProcess(process, 1), WaitForSingleObject(process, 5000);
      CloseHandle(process), process = nullptr;
      pid = -1;
    }
    for (HANDLE *k : {&goEvent, &answerEvent, &section})
      if (*k) CloseHandle(*k), *k = nullptr;
    if (void *view = base ? (void *)base : (void *)h) UnmapViewOfFile(view);
    base = nullptr, h = nullptr;
  }
#else
  /* lets go of the socket (the worker ends at that), waits for it a moment and takes it away if it stays */
  void stop() {
    if (ctl >= 0) ::close(ctl), ctl = -1;
    if (pid > 0) {
      int st = 0;
      bool reaped = false;
      for (int i = 0; i < 150 && !reaped; i++) {
        const pid_t r = ::waitpid(pid, &st, WNOHANG);
        reaped = r == pid || (r < 0 && errno != EINTR);
        if (!reaped) ::usleep(10000);
      }
      if (!reaped) ::kill(pid, SIGKILL), ::waitpid(pid, &st, 0);
      pid = -1;
    }
    if (base) ::munmap(base, bytes), base = nullptr, h = nullptr;
    else if (h) ::munmap(h, netproc::kHeaderBytes), h = nullptr;
  }
#endif
  ~NetRemote() { stop(); }
};

#ifdef _WIN32
/* ---------------- Windows: text, folders and ONNX Runtime loaded at run time ---------------- */
std::wstring wideFromUtf8(const std::string &s) {
  if (s.empty()) return std::wstring();
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w((size_t)(n > 0 ? n : 0), L'\0');
  if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
  return w;
}
std::string utf8FromWide(const std::wstring &w) {
  if (w.empty()) return std::string();
  const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s((size_t)(n > 0 ? n : 0), '\0');
  if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
  return s;
}
std::wstring environmentWide(const wchar_t *name) {
  std::wstring v(32768, L'\0');
  const DWORD n = GetEnvironmentVariableW(name, &v[0], (DWORD)v.size());
  v.resize(n > 0 && n < v.size() ? n : 0);
  return v;
}
/* this program's own file and its folder */
std::wstring programFile() {
  std::wstring p(512, L'\0');
  for (;;) {
    const DWORD n = GetModuleFileNameW(nullptr, &p[0], (DWORD)p.size());
    if (n == 0) return std::wstring();
    if (n < p.size()) return p.substr(0, n);
    p.resize(p.size() * 2);
  }
}
std::wstring programFolder() {
  const std::wstring f = programFile();
  const size_t k = f.find_last_of(L"\\/");
  return k == std::wstring::npos ? std::wstring(L".") : f.substr(0, k);
}

/* NVIDIA's driver library (nvcuda.dll, from System32): the machine can run CUDA. Kept loaded, as libcuda on Linux */
HMODULE cudaDriver() {
  static HMODULE lib = LoadLibraryExW(L"nvcuda.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  return lib;
}
template <class F> F cudaSymbol(const char *name) {
  return cudaDriver() ? reinterpret_cast<F>(reinterpret_cast<void *>(GetProcAddress(cudaDriver(), name))) : nullptr;
}
/* the cards CUDA sees, by the same calls tarjetasCuda() starts with (it is empty exactly when this is 0): none under GPU-PV,
   or with a driver that cannot start CUDA */
int cudaDevices() {
  const auto init = cudaSymbol<int (*)(unsigned)>("cuInit");
  const auto count = cudaSymbol<int (*)(int *)>("cuDeviceGetCount");
  const bool uuid = cudaSymbol<void *>("cuDeviceGetUuid_v2") || cudaSymbol<void *>("cuDeviceGetUuid");
  int n = 0;
  if (!init || !count || !cudaSymbol<void *>("cuDeviceGet") || !uuid || init(0) != 0 || count(&n) != 0) return 0;
  return n > 0 ? n : 0;
}

/* Where a CUDA build of ONNX Runtime finds what its CUDA provider needs, which Linux preloads with RTLD_GLOBAL: cuDNN 9
   (CUDNN_PATH, or its installer's %ProgramFiles%\NVIDIA\CUDNN\v9.*\bin\<CUDA version>) and the CUDA runtime (CUDA_PATH\bin,
   or bin\x64 since CUDA 13). They go first in this process's PATH, which the provider's own DLL searches when ONNX Runtime
   loads it; nothing outside this process changes */
void addCudaFoldersToPath(const std::wstring &ortFolder) {
  namespace fs = std::filesystem;
  std::vector<std::wstring> dirs{ortFolder};
  std::error_code ec;
  auto findCudnn = [&](const fs::path &root) {
    if (root.empty() || !fs::is_directory(root, ec)) return;
    std::vector<fs::path> found;
    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
      if (it.depth() > 4) {
        it.disable_recursion_pending();
        continue;
      }
      if (it->path().filename() == L"cudnn64_9.dll") found.push_back(it->path().parent_path());
    }
    std::sort(found.begin(), found.end());   /* the newest cuDNN and CUDA folders sort last */
    if (!found.empty()) dirs.push_back(found.back().wstring());
  };
  findCudnn(environmentWide(L"CUDNN_PATH"));
  const std::wstring programs = environmentWide(L"ProgramFiles");
  if (!programs.empty()) findCudnn(fs::path(programs) / L"NVIDIA" / L"CUDNN");
  const std::wstring cuda = environmentWide(L"CUDA_PATH");
  if (!cuda.empty())
    for (const wchar_t *sub : {L"bin\\x64", L"bin"})
      if (fs::is_directory(fs::path(cuda) / sub, ec)) dirs.push_back((fs::path(cuda) / sub).wstring());
  std::wstring path = environmentWide(L"PATH"), front;
  for (const std::wstring &d : dirs) {
    if (d.empty() || path.find(d) != std::wstring::npos) continue;
    front += d + L";";
    std::printf("[conversor] CUDA libraries searched in %s\n", utf8FromWide(d).c_str());
  }
  if (!front.empty()) SetEnvironmentVariableW(L"PATH", (front + path).c_str());
  std::fflush(stdout);
}

/* Which onnxruntime.dll this process uses, loaded once: SPATIALHUB_ORT_DIR (a folder) if it is set; else, on a machine with
   NVIDIA's driver, a CUDA build the user put in `onnxruntime-cuda\` beside the program (Microsoft ships CUDA and DirectML in
   separate builds); else the DirectML build beside the program, which cmake/platform-windows.cmake puts there with its
   DirectML.dll (beside the program, so that the old one in System32 is never the one loaded). Without any, the converter is not
   available, as on Linux without the library. The headers are ONNX Runtime 1.24's: an older DLL is passed over. The CUDA build
   has no DirectML, so it is taken only when its CUDA provider will work: CUDA sees a card and onnxruntime_providers_cuda.dll
   loads with what it needs (cuDNN, the CUDA runtime); otherwise the DirectML build is tried, keeping CUDA > DML > CPU */
bool ortLoaded(std::string *why) {
  static std::once_flag once;
  static bool loaded = false;
  static std::string said;
  std::call_once(once, [] {
    namespace fs = std::filesystem;
    const std::wstring here = programFolder();
    std::vector<std::wstring> candidates;
    const std::wstring asked = environmentWide(L"SPATIALHUB_ORT_DIR");
    if (!asked.empty()) candidates.push_back(asked + L"\\onnxruntime.dll");
    const std::wstring cudaBuild = here + L"\\onnxruntime-cuda\\onnxruntime.dll";
    if (cudaDriver()) candidates.push_back(cudaBuild);
    candidates.push_back(here + L"\\onnxruntime.dll");
    for (const std::wstring &file : candidates) {
      std::error_code ec;
      if (!fs::is_regular_file(file, ec)) continue;
      const std::wstring folder = fs::path(file).parent_path().wstring();
      if (folder != here) addCudaFoldersToPath(folder);
      if (file == cudaBuild) {
        std::string unusable;
        const std::wstring provider = folder + L"\\onnxruntime_providers_cuda.dll";
        if (cudaDevices() <= 0) {
          unusable = "CUDA sees no card (cuInit or cuDeviceGetCount failed, as under GPU-PV)";
        } else if (HMODULE p = LoadLibraryExW(provider.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH)) {
          (void)p;   /* kept loaded: ONNX Runtime takes the same module when the CUDA provider is added */
        } else {
          unusable = utf8FromWide(provider) + " did not load (error " + std::to_string(GetLastError()) +
                     "; cuDNN 9 or the CUDA runtime missing?)";
        }
        if (!unusable.empty()) {
          said += (said.empty() ? "" : "; ") + utf8FromWide(file) + " passed over: " + unusable;
          std::printf("[conversor] the CUDA build %s is passed over: %s; the DirectML build is tried\n", utf8FromWide(file).c_str(),
                      unusable.c_str());
          std::fflush(stdout);
          continue;
        }
      }
      HMODULE lib = LoadLibraryExW(file.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
      if (!lib) {
        said += (said.empty() ? "" : "; ") + utf8FromWide(file) + " did not load (error " + std::to_string(GetLastError()) + ")";
        continue;
      }
      using GetBase = decltype(&OrtGetApiBase);
      const GetBase getBase = reinterpret_cast<GetBase>(reinterpret_cast<void *>(GetProcAddress(lib, "OrtGetApiBase")));
      const OrtApiBase *base = getBase ? getBase() : nullptr;
      const OrtApi *api = base ? base->GetApi(ORT_API_VERSION) : nullptr;
      if (!api) {
        said += (said.empty() ? "" : "; ") + utf8FromWide(file) + " is older than ONNX Runtime 1.24 (" +
                (base ? base->GetVersionString() : "no OrtGetApiBase") + ")";
        FreeLibrary(lib);
        continue;
      }
      Ort::InitApi(api);
      loaded = true;
      std::printf("[conversor] ONNX Runtime %s from %s\n", base->GetVersionString(), utf8FromWide(file).c_str());
      std::fflush(stdout);
      return;
    }
    if (said.empty()) said = "there is no onnxruntime.dll beside the program (" + utf8FromWide(here) + ")";
  });
  if (!loaded && why) *why = said;
  return loaded;
}

/* the first entry of dml_provider_factory.h's OrtDmlApi (whose header needs DirectML.h and d3d12.h): DirectML on adapter
   `device_id`, IDXGIFactory::EnumAdapters' order */
struct DmlApiFirstEntry {
  OrtStatusPtr(ORT_API_CALL *appendDml)(OrtSessionOptions *options, int device_id) NO_EXCEPTION;
};
void appendDirectMl(Ort::SessionOptions &so, int adapter) {
  try {
    so.AppendExecutionProvider("DML", {{"device_id", std::to_string(adapter)}});
  } catch (const Ort::Exception &) {   /* a build that does not take it by name: the provider's own table */
    const void *table = nullptr;
    Ort::ThrowOnError(Ort::GetApi().GetExecutionProviderApi("DML", ORT_API_VERSION, &table));
    if (!table) throw std::runtime_error("this ONNX Runtime has no DirectML");
    Ort::ThrowOnError(static_cast<const DmlApiFirstEntry *>(table)->appendDml(so, adapter));
  }
}
#endif
bool g_netWorker = false;  /* this process IS a network's: its own networks open here */
bool g_netRefused = false;  /* a worker of this process said no to a network: the next ones open in a worker too (net_process.h) */
}  // namespace
#endif

/* ONNX Runtime's messages come with build paths and whole C++ templates. For the log the concrete failure is enough: "CUDA
   failure 101: invalid device ordinal" or the first line of the rest. */
static std::string resumenOrt(const std::string &m) {
  size_t k = m.find("CUDA failure");
  std::string salida;
  if (k != std::string::npos) {
    size_t fin = m.find(" ; ", k);
    salida = m.substr(k, fin == std::string::npos ? std::string::npos : fin - k);
  } else {
    size_t fin = m.find('\n');
    salida = m.substr(0, fin == std::string::npos ? std::string::npos : fin);
  }
  if (salida.size() > 220)
    salida = salida.substr(0, 220) + "...";
  return salida;
}

#ifdef HAVE_ORT
/* How much free memory is left on each card, by the number CUDA gives them (the one ONNX Runtime gets). (v1.16, from Noa3's
   PR #2) nvidia-smi numbers them by their PCI bus and CUDA, by default, from the fastest to the slowest (and only those
   CUDA_VISIBLE_DEVICES lets be seen): they are matched by their UUID. Asking libcuda for the UUID creates no context and
   needs no SDK to build. MEASURED on Rodolfo's computer (27 Nov): CUDA 0 = the 4090 and 1 = the 5080, the same as
   nvidia-smi; on other computers with two cards it does not have to be. Without libcuda or without nvidia-smi, empty:
   nothing is looked at. It serves not to open the network where it does not fit: with the card bursting the session blows
   up. */
/* (v1.16) a card by the number its engine (CUDA or HIP) gives it: `id`, its UUID (NVIDIA) or its PCI address (AMD) */
struct TarjetaGpu {
  std::string id, nombre;
  long libreMiB = -1, totalMiB = -1;
};
#ifdef _WIN32
/* (Windows) The cards by DXGI, in IDXGIFactory::EnumAdapters' order, which is DirectML's device_id. The free memory is what
   QueryVideoMemoryInfo says this process may still take on the card (its budget less its own use: the budget already shrinks
   with what the other processes hold), where Linux asks nvidia-smi. A software adapter (WARP) keeps its place with no id:
   nothing chooses it. `luids`, when asked, gets each one's LUID to match CUDA's numbers against */
static std::vector<TarjetaGpu> tarjetasDxgi(std::vector<LUID> *luids = nullptr) {
  std::vector<TarjetaGpu> tarjetas;
  static HMODULE lib = LoadLibraryExW(L"dxgi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  using Create = HRESULT(WINAPI *)(REFIID, void **);
  const Create create = lib ? reinterpret_cast<Create>(reinterpret_cast<void *>(GetProcAddress(lib, "CreateDXGIFactory1"))) : nullptr;
  IDXGIFactory1 *factory = nullptr;
  if (!create || FAILED(create(__uuidof(IDXGIFactory1), (void **)&factory)) || !factory) return tarjetas;
  IDXGIAdapter1 *a = nullptr;
  for (UINT i = 0; factory->EnumAdapters1(i, &a) != DXGI_ERROR_NOT_FOUND; ++i) {
    TarjetaGpu t;
    DXGI_ADAPTER_DESC1 d{};
    if (a && SUCCEEDED(a->GetDesc1(&d))) {
      if (luids) luids->push_back(d.AdapterLuid);
      if (!(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
        char id[40];
        std::snprintf(id, sizeof id, "luid-%08lx-%08lx", (unsigned long)d.AdapterLuid.HighPart, (unsigned long)d.AdapterLuid.LowPart);
        t.id = id;
        std::string n = strTrim(utf8FromWide(d.Description));
        for (const char *q : {"NVIDIA GeForce ", "NVIDIA ", "AMD Radeon(TM) ", "AMD "})
          if (n.rfind(q, 0) == 0) {
            n = n.substr(std::strlen(q));
            break;
          }
        t.nombre = n;
        t.totalMiB = (long)(d.DedicatedVideoMemory >> 20);
        IDXGIAdapter3 *a3 = nullptr;
        DXGI_QUERY_VIDEO_MEMORY_INFO m{};
        if (SUCCEEDED(a->QueryInterface(__uuidof(IDXGIAdapter3), (void **)&a3)) && a3) {
          if (SUCCEEDED(a3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &m)))
            t.libreMiB = (long)((m.Budget > m.CurrentUsage ? m.Budget - m.CurrentUsage : 0) >> 20);
          a3->Release();
        }
      }
    } else if (luids) {
      luids->push_back(LUID{});
    }
    tarjetas.push_back(t);
    if (a) a->Release(), a = nullptr;
  }
  factory->Release();
  return tarjetas;
}

/* (Windows) The same as Linux's by CUDA's numbers: the UUID from nvcuda.dll (the same «gpu-…» nvidia-smi prints), the memory
   and the name from DXGI's card with the same LUID. Without NVIDIA's driver, empty */
static std::vector<TarjetaGpu> tarjetasCuda() {
  std::vector<TarjetaGpu> tarjetas;
  struct Uuid { unsigned char bytes[16]; };
  const auto init = cudaSymbol<int (*)(unsigned)>("cuInit");
  const auto count = cudaSymbol<int (*)(int *)>("cuDeviceGetCount");
  const auto device = cudaSymbol<int (*)(int *, int)>("cuDeviceGet");
  auto uuid = cudaSymbol<int (*)(Uuid *, int)>("cuDeviceGetUuid_v2");
  if (!uuid) uuid = cudaSymbol<int (*)(Uuid *, int)>("cuDeviceGetUuid");
  const auto luidOf = cudaSymbol<int (*)(char *, unsigned *, int)>("cuDeviceGetLuid");
  int n = 0;
  if (!init || !count || !device || !uuid || init(0) != 0 || count(&n) != 0 || n <= 0) return tarjetas;
  std::vector<LUID> luids;
  const std::vector<TarjetaGpu> dxgi = tarjetasDxgi(&luids);
  tarjetas.resize((size_t)n);
  for (int i = 0; i < n; ++i) {
    int d = 0;
    Uuid u{};
    if (device(&d, i) != 0 || uuid(&u, d) != 0) continue;
    std::string id = "gpu-";
    static constexpr char hex[] = "0123456789abcdef";
    for (int k = 0; k < 16; ++k) {
      if (k == 4 || k == 6 || k == 8 || k == 10) id += '-';
      id += hex[u.bytes[k] >> 4];
      id += hex[u.bytes[k] & 15];
    }
    tarjetas[(size_t)i].id = id;
    char l[8] = {};
    unsigned mask = 0;
    if (!luidOf || luidOf(l, &mask, d) != 0) continue;
    LUID luid{};
    std::memcpy(&luid, l, sizeof luid);
    for (size_t k = 0; k < luids.size() && k < dxgi.size(); ++k)
      if (luids[k].LowPart == luid.LowPart && luids[k].HighPart == luid.HighPart) {
        tarjetas[(size_t)i].nombre = dxgi[k].nombre;
        tarjetas[(size_t)i].libreMiB = dxgi[k].libreMiB;
        tarjetas[(size_t)i].totalMiB = dxgi[k].totalMiB;
      }
  }
  return tarjetas;
}

/* (Windows) as on Linux (below): card `gpu` as CUDA's current one in this thread before the CUDA provider is added */
static void tarjetaActualCuda(int gpu) {
  static void *retenidos[64] = {};
  if (gpu < 0 || gpu >= 64) return;
  const auto init = cudaSymbol<int (*)(unsigned)>("cuInit");
  const auto disp = cudaSymbol<int (*)(int *, int)>("cuDeviceGet");
  const auto retener = cudaSymbol<int (*)(void **, int)>("cuDevicePrimaryCtxRetain");
  const auto poner = cudaSymbol<int (*)(void *)>("cuCtxSetCurrent");
  if (!init || !disp || !retener || !poner || init(0) != 0) return;
  int d = 0;
  if (!retenidos[gpu] && (disp(&d, gpu) != 0 || retener(&retenidos[gpu], d) != 0)) {
    retenidos[gpu] = nullptr;
    return;
  }
  poner(retenidos[gpu]);
}
#else
static std::vector<TarjetaGpu> tarjetasCuda() {
  std::vector<TarjetaGpu> tarjetas;
  void *lib = dlopen("libcuda.so.1", RTLD_NOW | RTLD_LOCAL);
  if (!lib) return tarjetas;
  struct Uuid { unsigned char bytes[16]; };
  auto init = (int (*)(unsigned))dlsym(lib, "cuInit");
  auto cuenta = (int (*)(int *))dlsym(lib, "cuDeviceGetCount");
  auto disp = (int (*)(int *, int))dlsym(lib, "cuDeviceGet");
  auto uuid = (int (*)(Uuid *, int))dlsym(lib, "cuDeviceGetUuid_v2");
  if (!uuid) uuid = (int (*)(Uuid *, int))dlsym(lib, "cuDeviceGetUuid");
  int n = 0;
  if (init && cuenta && disp && uuid && init(0) == 0 && cuenta(&n) == 0 && n > 0) {
    tarjetas.resize((size_t)n);
    for (int i = 0; i < n; ++i) {
      int d = 0;
      Uuid u{};
      if (disp(&d, i) != 0 || uuid(&u, d) != 0) continue;
      std::string id = "gpu-";
      static constexpr char hex[] = "0123456789abcdef";
      for (int k = 0; k < 16; ++k) {
        if (k == 4 || k == 6 || k == 8 || k == 10) id += '-';
        id += hex[u.bytes[k] >> 4];
        id += hex[u.bytes[k] & 15];
      }
      tarjetas[(size_t)i].id = id;
    }
  }
  dlclose(lib);
  if (tarjetas.empty()) return tarjetas;
  /* (v1.18) with its total memory and its name, for the network's measured card (DepthNet::candidatas) */
  FILE *p = popen("nvidia-smi --query-gpu=uuid,memory.free,memory.total,name --format=csv,noheader,nounits 2>/dev/null", "r");
  if (!p) return tarjetas;
  char linea[256];
  while (std::fgets(linea, sizeof linea, p)) {
    char id[96], nombre[128] = {0};
    long ml = -1, mt = -1;
    const int campos = std::sscanf(linea, " %95[^,], %ld, %ld, %127[^\n]", id, &ml, &mt, nombre);
    if (campos < 2 || ml < 0) continue;
    const std::string clave = strLower(strTrim(id));
    for (TarjetaGpu &t : tarjetas)
      if (t.id == clave) {
        t.libreMiB = ml;
        if (campos >= 3) t.totalMiB = mt;
        if (campos >= 4) {
          std::string n = strTrim(nombre);
          for (const char *q : {"NVIDIA GeForce ", "NVIDIA "})
            if (n.rfind(q, 0) == 0) {
              n = n.substr(std::strlen(q));
              break;
            }
          t.nombre = n;
        }
      }
  }
  pclose(p);
  return tarjetas;
}

/* (v1.16) Leaves card `gpu` as CUDA's current one in this thread (its primary context, through libcuda) before adding CUDA
   to the session. MEASURED on 27 Nov with onnxruntime-cuda 1.29: on adding CUDA, the plugin makes a test cudaMalloc (to see
   whether the kernels have to be compiled on the fly) on the thread's current card, which without this is 0 even if
   device_id says another: each process with the network on CUDA 1 was also left with 386 MiB on the 4090. With 1 set
   beforehand, nothing is left on 0 and on 1 it stays the same (636 MiB the V2 way, 666 the old one). Through libcuda and
   not libcudart: it is valid whatever CUDA ONNX Runtime was built with. The library is not released and the context is
   retained once per card: it is the same one ONNX Runtime uses and it lives as long as the process */
static void tarjetaActualCuda(int gpu) {
  static void *lib = dlopen("libcuda.so.1", RTLD_NOW | RTLD_LOCAL);
  static void *retenidos[64] = {};
  if (!lib || gpu < 0 || gpu >= 64) return;
  auto init = (int (*)(unsigned))dlsym(lib, "cuInit");
  auto disp = (int (*)(int *, int))dlsym(lib, "cuDeviceGet");
  auto retener = (int (*)(void **, int))dlsym(lib, "cuDevicePrimaryCtxRetain");
  auto poner = (int (*)(void *))dlsym(lib, "cuCtxSetCurrent");
  if (!init || !disp || !retener || !poner || init(0) != 0) return;
  int d = 0;
  if (!retenidos[gpu] && (disp(&d, gpu) != 0 || retener(&retenidos[gpu], d) != 0)) {
    retenidos[gpu] = nullptr;
    return;   /* if it could not be done (full card), everything goes on as before and the session will say its own */
  }
  poner(retenidos[gpu]);
}

/* (v1.16) the same with AMD (ROCm): MIGraphX's engine gets HIP's number, which does not have to follow the order of
   /sys/class/drm (and may count the processor's integrated graphics). libamdhip64 is asked for each one's PCI address and
   it is matched with what amdgpu says in sysfs (memory, name). The library is not released: HIP starts threads of its own
   and MIGraphX's engine uses it all the same. Without ROCm installed, empty: nothing is looked at. Not tested with a real
   AMD card (on Rodolfo's computer there is only the integrated one, and without ROCm) */
static bool mismaPci(const std::string &a, const std::string &b) {
  unsigned d1 = 0, b1 = 0, s1 = 0, f1 = 0, d2 = 0, b2 = 0, s2 = 0, f2 = 0;
  return std::sscanf(a.c_str(), "%x:%x:%x.%x", &d1, &b1, &s1, &f1) == 4 && std::sscanf(b.c_str(), "%x:%x:%x.%x", &d2, &b2, &s2, &f2) == 4 &&
         d1 == d2 && b1 == b2 && s1 == s2 && f1 == f2;
}
static std::vector<TarjetaGpu> tarjetasHip() {
  std::vector<TarjetaGpu> tarjetas;
  static void *lib = [] {
    for (const char *n : {"libamdhip64.so", "libamdhip64.so.7", "libamdhip64.so.6", "/opt/rocm/lib/libamdhip64.so"})
      if (void *l = dlopen(n, RTLD_NOW | RTLD_LOCAL)) return l;
    return (void *)nullptr;
  }();
  if (!lib) return tarjetas;
  auto cuenta = (int (*)(int *))dlsym(lib, "hipGetDeviceCount");
  auto bus = (int (*)(char *, int, int))dlsym(lib, "hipDeviceGetPCIBusId");
  int n = 0;
  if (!cuenta || !bus || cuenta(&n) != 0 || n <= 0) return tarjetas;
  const std::vector<TarjetaAmd> amd = tarjetasAmd();
  for (int i = 0; i < n; ++i) {
    TarjetaGpu t;
    char pci[64] = {};
    if (bus(pci, (int)sizeof pci, i) == 0) {
      t.id = strLower(pci);
      for (const TarjetaAmd &a : amd)
        if (mismaPci(a.pci, t.id)) {
          t.nombre = a.nombre, t.totalMiB = a.totalMiB;
          if (a.totalMiB >= 0 && a.usadaMiB >= 0) t.libreMiB = a.totalMiB - a.usadaMiB;
        }
    }
    tarjetas.push_back(t);
  }
  return tarjetas;
}
#endif  // _WIN32
#endif

/* How much system memory is available (MemAvailable of /proc/meminfo; on Windows, GlobalMemoryStatusEx's available
   physical memory). With the CPU ahead the network takes a few hundred megabytes; if main memory is almost full creating the
   session blows up inside ONNX Runtime and cannot be caught with try/catch. */
static long ramDisponibleMiB() {
#ifdef _WIN32
  MEMORYSTATUSEX m{};
  m.dwLength = sizeof m;
  return GlobalMemoryStatusEx(&m) ? (long)(m.ullAvailPhys >> 20) : -1;
#else
  std::ifstream in("/proc/meminfo");
  std::string k;
  long mib = -1;
  while (in >> k) {
    if (k == "MemAvailable:") {
      in >> mib;
      break;
    }
    std::getline(in, k);
  }
  return mib;
#endif
}

/* (3.2.36) see depth.h */
static std::vector<int> g_keptOff;
void DepthNet::keepOff(const std::vector<int> &gpus) { g_keptOff = gpus; }
bool DepthNet::keptOff(int gpu) { return std::find(g_keptOff.begin(), g_keptOff.end(), gpu) != g_keptOff.end(); }

/* (3.2.40) see depth.h and net_process.h */
static std::vector<int> g_ownProcess;
void DepthNet::ownProcessOn(const std::vector<int> &gpus) { g_ownProcess = gpus; }
bool DepthNet::ownProcessFor(int gpu) { return std::find(g_ownProcess.begin(), g_ownProcess.end(), gpu) != g_ownProcess.end(); }
long DepthNet::workerPid() const {
#ifdef HAVE_ORT
  return remote_ ? (long)static_cast<NetRemote *>(remote_)->pid : 0;
#else
  return 0;
#endif
}
bool DepthNet::canOpenAgain() const {
  if (!quemada_ || imageOnly_) return true;
#ifdef HAVE_ORT
  const char *said = std::getenv("SPATIALHUB_NET_PROCESS");
  return !g_netWorker && !(said && said[0] == '0');
#else
  return false;
#endif
}
bool DepthNet::workerGone() const {
#ifdef HAVE_ORT
  return remote_ && static_cast<NetRemote *>(remote_)->gone.load();
#else
  return false;
#endif
}

#ifdef HAVE_ORT
#ifdef _WIN32
/* (Windows) The same two processes as on Linux (below), with what Windows has: the shared memory is a section reserved at
   netproc::kWindowsSectionBytes and committed as far as the worker needs (a section cannot grow as the memfd does), the socket's
   bytes go in netproc::Mailbox with an event each way, and the worker is this same program started by CreateProcessW with only
   those handles and the log's inherited (PROC_THREAD_ATTRIBUTE_HANDLE_LIST, as posix_spawn's closefrom). The model's path goes
   in the header, so that a path outside the ANSI code page reaches it whole. The worker ends when the viewer does: it waits on
   the viewer's process handle */
namespace {
/* an inheritable copy of `h` for the child, or null */
HANDLE inheritable(HANDLE h) {
  HANDLE copy = nullptr;
  if (!h || h == INVALID_HANDLE_VALUE) return nullptr;
  return DuplicateHandle(GetCurrentProcess(), h, GetCurrentProcess(), &copy, 0, TRUE, DUPLICATE_SAME_ACCESS) ? copy : nullptr;
}
std::string handleText(HANDLE h) { return std::to_string((unsigned long long)(uintptr_t)h); }
HANDLE handleFrom(const std::string &t) { return (HANDLE)(uintptr_t)std::strtoull(t.c_str(), nullptr, 10); }
/* what the end of a process says: its exit code, or the exception that ended it */
std::string endText(HANDLE process) {
  DWORD code = 0;
  if (!GetExitCodeProcess(process, &code)) return "it ended";
  char t[96];
  if (code >= 0xC0000000u) std::snprintf(t, sizeof t, "it was ended by exception 0x%08lx", (unsigned long)code);
  else std::snprintf(t, sizeof t, "it ended with status %lu", (unsigned long)code);
  return t;
}
/* the committed bytes from `view` on: what the worker made of the reserved section, as fstat's size on Linux */
uint64_t committedFrom(const void *view) {
  MEMORY_BASIC_INFORMATION m{};
  if (!VirtualQuery(view, &m, sizeof m) || m.State != MEM_COMMIT) return 0;
  return (uint64_t)m.RegionSize - (uint64_t)((const uint8_t *)view - (const uint8_t *)m.BaseAddress);
}
}  // namespace

bool DepthNet::initRemote(const std::string &path, int gpu, const char *why, std::string *err, bool *started) {
  *started = false;
  const uint64_t reserve = netproc::kWindowsSectionBytes;
  HANDLE section = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE | SEC_RESERVE, (DWORD)(reserve >> 32),
                                      (DWORD)(reserve & 0xffffffffu), nullptr);
  HANDLE go = CreateEventW(nullptr, FALSE, FALSE, nullptr), answer = CreateEventW(nullptr, FALSE, FALSE, nullptr);
  void *view = section ? MapViewOfFile(section, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, netproc::kHeaderBytes) : nullptr;
  if (view && !VirtualAlloc(view, netproc::kHeaderBytes, MEM_COMMIT, PAGE_READWRITE)) UnmapViewOfFile(view), view = nullptr;
  auto letGo = [&] {
    if (view) UnmapViewOfFile(view);
    for (HANDLE k : {section, go, answer})
      if (k) CloseHandle(k);
  };
  if (!view || !go || !answer) {
    letGo();
    return false;
  }
  netproc::Header *h = (netproc::Header *)view;
  h->magic = netproc::kMagic, h->version = netproc::kVersion, h->state = netproc::kStarting;
  netproc::put(h->model, sizeof h->model, path);
  netproc::mailbox(h)->toWorker.store(0), netproc::mailbox(h)->toViewer.store(0);
  /* the child's copies: the three objects, this process (to know when it ends) and the log */
  HANDLE self = nullptr;
  DuplicateHandle(GetCurrentProcess(), GetCurrentProcess(), GetCurrentProcess(), &self, SYNCHRONIZE, TRUE, 0);
  HANDLE childSection = inheritable(section), childGo = inheritable(go), childAnswer = inheritable(answer);
  HANDLE out = inheritable(GetStdHandle(STD_OUTPUT_HANDLE)), errh = inheritable(GetStdHandle(STD_ERROR_HANDLE));
  std::vector<HANDLE> passed;
  for (HANDLE k : {childSection, childGo, childAnswer, self, out, errh})
    if (k) passed.push_back(k);
  auto closeChildCopies = [&] {
    for (HANDLE k : passed) CloseHandle(k);
  };
  if (!childSection || !childGo || !childAnswer || !self) {
    closeChildCopies();
    letGo();
    return false;
  }
  std::string off;
  for (int g : g_keptOff) off += (off.empty() ? "" : ",") + std::to_string(g);
  std::wstring line = L"\"" + programFile() + L"\" net-worker --ctl " +
                      wideFromUtf8(handleText(childGo) + "," + handleText(childAnswer) + "," + handleText(self)) + L" --mem " +
                      wideFromUtf8(handleText(childSection)) + L" --gpu " + std::to_wstring(gpu);
  if (!off.empty()) line += L" --keep-off " + wideFromUtf8(off);
  SIZE_T attrBytes = 0;
  InitializeProcThreadAttributeList(nullptr, 1, 0, &attrBytes);
  std::vector<uint8_t> attrMem(attrBytes);
  auto *attrs = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attrMem.data());
  bool attrsOk = attrBytes && InitializeProcThreadAttributeList(attrs, 1, 0, &attrBytes) &&
                 UpdateProcThreadAttribute(attrs, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, passed.data(), passed.size() * sizeof(HANDLE),
                                           nullptr, nullptr);
  STARTUPINFOEXW si{};
  si.StartupInfo.cb = sizeof si;
  si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  si.StartupInfo.hStdInput = nullptr, si.StartupInfo.hStdOutput = out, si.StartupInfo.hStdError = errh;
  si.lpAttributeList = attrsOk ? attrs : nullptr;
  PROCESS_INFORMATION pi{};
  std::fflush(stdout), std::fflush(stderr);   /* the worker writes to the same log */
  const BOOL made = attrsOk && CreateProcessW(nullptr, &line[0], nullptr, nullptr, TRUE, EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW,
                                              nullptr, nullptr, &si.StartupInfo, &pi);
  const DWORD madeErr = made ? 0 : GetLastError();
  if (attrsOk) DeleteProcThreadAttributeList(attrs);
  closeChildCopies();
  if (!made) {
    std::printf("[conversor] the network's own process could not be started (error %lu)\n", (unsigned long)madeErr);
    letGo();
    return false;
  }
  CloseHandle(pi.hThread);
  *started = true;
  NetRemote *rm = new NetRemote;
  rm->pid = (long)pi.dwProcessId, rm->process = pi.hProcess, rm->goEvent = go, rm->answerEvent = answer, rm->section = section;
  rm->h = h;
  /* its session: as long as it takes (DirectML and a new card prepare the network the first time), while that process lives */
  const auto t0 = std::chrono::steady_clock::now();
  char said = 0;
  std::string ended;
  for (;;) {
    HANDLE waits[2] = {answer, pi.hProcess};
    const DWORD r = WaitForMultipleObjects(2, waits, FALSE, 250);
    if (r == WAIT_OBJECT_0) {
      said = (char)netproc::mailbox(h)->toViewer.load();
      break;
    }
    if (r == WAIT_OBJECT_0 + 1) {
      /* what it said on its way out, if it got to say it */
      if (WaitForSingleObject(answer, 0) == WAIT_OBJECT_0) said = (char)netproc::mailbox(h)->toViewer.load();
      if (said) break;
      ended = endText(pi.hProcess) + " before its session was open";
      break;
    }
    if (r == WAIT_FAILED) {
      ended = "it could not be waited for";
      break;
    }
    if (std::chrono::steady_clock::now() - t0 > std::chrono::minutes(15)) {
      ended = "its session was not open after 15 minutes";
      break;
    }
  }
  if (said != netproc::kIsReady || !netproc::readyHeaderOk(*h, reserve)) {
    std::string text = netproc::get(h->error, sizeof h->error);
    if (text.empty()) text = !ended.empty() ? "the network's process: " + ended : "the network's process answered with a header that is not one";
    if (err) *err = text;
    delete rm;   /* tells it to end, takes it away if it stays, lets go of the section */
    return false;
  }
  const uint64_t total = h->total;
  void *whole = MapViewOfFile(section, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, (SIZE_T)total);
  if (!whole || committedFrom(whole) < total) {
    if (whole) UnmapViewOfFile(whole);
    if (err) *err = "the memory shared with the network's process could not be mapped";
    delete rm;
    return false;
  }
  UnmapViewOfFile(view);
  rm->base = (uint8_t *)whole, rm->bytes = total, rm->h = (netproc::Header *)whole;
  rm->window = rm->h->window;
  if (rm->window) rm->frame.assign(rm->frameFloats(), 0.0f);
  remote_ = rm;
  if (rm->h->gpu >= 0) gpu_ = rm->h->gpu;
  dev_ = netproc::get(rm->h->device, sizeof rm->h->device);
  inW_ = rm->h->inW, inH_ = rm->h->inH;
  ventana_ = rm->window, ventanaN_ = 0;
  ruta_ = netproc::get(rm->h->model, sizeof rm->h->model);
  if (ruta_.empty() || ruta_.size() + 1 >= sizeof rm->h->model) ruta_ = path;
  ready_ = true;
  std::printf("[conversor] the network runs in a process of its own (pid %ld): %s\n", rm->pid, why);
  std::fflush(stdout);
  return true;
}

/* the network's process itself (see depth.h; on Windows `--ctl GO,ANSWER,VIEWER --mem SECTION`, handle numbers) */
int DepthNet::workerMain(int argc, char **argv) {
  HANDLE go = nullptr, answer = nullptr, viewer = nullptr, section = nullptr;
  int gpu = 0;
  std::string model;
  std::vector<int> off;
  for (int i = 0; i + 1 < argc; i += 2) {
    const std::string a = argv[i], v = argv[i + 1];
    if (a == "--ctl") {
      const size_t c1 = v.find(','), c2 = c1 == std::string::npos ? c1 : v.find(',', c1 + 1);
      if (c2 != std::string::npos)
        go = handleFrom(v.substr(0, c1)), answer = handleFrom(v.substr(c1 + 1, c2 - c1 - 1)), viewer = handleFrom(v.substr(c2 + 1));
    } else if (a == "--mem") section = handleFrom(v);
    else if (a == "--model") model = v;
    else if (a == "--gpu") gpu = std::atoi(v.c_str());
    else if (a == "--keep-off") {
      for (size_t k = 0; k < v.size();) {
        off.push_back(std::atoi(v.c_str() + k));
        const size_t c = v.find(',', k);
        if (c == std::string::npos) break;
        k = c + 1;
      }
    }
  }
  netproc::Header *h = go && answer && viewer && section
                           ? (netproc::Header *)MapViewOfFile(section, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, netproc::kHeaderBytes)
                           : nullptr;
  if (!h || committedFrom(h) < netproc::kHeaderBytes) {
    std::fprintf(stderr, "net-worker is started by the viewer, with the network it is to run\n");
    return 2;
  }
  /* It ends as soon as the viewer is gone, wherever it is (opening the session or inside a run), as the socket's watcher on
     Linux */
  std::thread([viewer] {
    WaitForSingleObject(viewer, INFINITE);
    std::fflush(stdout), std::fflush(stderr);
    _exit(0);
  }).detach();
  if (h->magic != netproc::kMagic || h->version != netproc::kVersion) return 2;
  if (model.empty()) model = netproc::get(h->model, sizeof h->model);
  if (model.empty()) return 2;
  g_netWorker = true;
  keepOff(off);
  netproc::Mailbox *box = netproc::mailbox(h);
  auto say = [&](char what) {
    box->toViewer.store(what);
    return SetEvent(answer) != 0;
  };
  auto noSession = [&](const std::string &whyNot) {
    netproc::put(h->error, sizeof h->error, whyNot);
    h->state = netproc::kFailed;
    std::fflush(stdout), std::fflush(stderr);
    say(netproc::kNoSession);
    return 1;
  };
  DepthNet net;
  net.setFollowNoNetworkEnv(false);
  std::string err;
  if (!net.init(model, &err, gpu)) return noSession(err.empty() ? "the network did not open" : err);
  OrtImpl *im = (OrtImpl *)net.impl_;
  const int inW = net.inW_, inH = net.inH_, window = im ? im->ventana : 0;
  if (!im || !netproc::plausible(inW, inH, window)) return noSession("the network opened with an input this build does not carry between processes");
  const char *inN = im->inN.c_str(), *outN = im->outN.c_str();
  Ort::MemoryInfo cpu = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
  std::vector<int64_t> shape{1, 3, inH, inW};
  if (window) shape = {1, window, 3, inH, inW};
  uint64_t outCap = 0;
  try {
    std::vector<float> &probe = window ? im->hist : im->in;
    Ort::Value tin = Ort::Value::CreateTensor<float>(cpu, probe.data(), probe.size(), shape.data(), shape.size());
    std::vector<Ort::Value> outs = im->ses->Run(Ort::RunOptions{nullptr}, &inN, &tin, 1, &outN, 1);
    outCap = netproc::outputFor(inW, inH, window, outs[0].GetTensorTypeAndShapeInfo().GetElementCount());
  } catch (const std::exception &e) {
    return noSession("the network did not run, in a process of its own: " + resumenOrt(e.what()));
  }
  if (!outCap) return noSession("the network answers more than this build carries between processes");
  const uint64_t total = netproc::totalBytes(inW, inH, window, outCap);
  if (total > netproc::kWindowsSectionBytes) return noSession("the network needs more memory between processes than this build reserves");
  uint8_t *base = (uint8_t *)MapViewOfFile(section, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, (SIZE_T)total);
  if (!base || !VirtualAlloc(base, (SIZE_T)total, MEM_COMMIT, PAGE_READWRITE)) return noSession("no memory to share the frames with the viewer");
  UnmapViewOfFile(h);
  h = (netproc::Header *)base;
  box = netproc::mailbox(h);
  h->gpu = net.dev_ == "CPU" ? -1 : net.gpu_;
  h->inW = inW, h->inH = inH, h->window = window;
  h->inFloats = netproc::inputFloats(inW, inH, window), h->outCapacity = outCap, h->total = total;
  netproc::put(h->device, sizeof h->device, net.dev_);
  netproc::put(h->model, sizeof h->model, net.ruta_);
  h->error[0] = 0;
  std::vector<float>().swap(im->in), std::vector<float>().swap(im->hist);
  float *input = (float *)(base + netproc::inputOffset());
  float *output = (float *)(base + netproc::outputOffset(inW, inH, window));
  h->state = netproc::kReady;
  std::fflush(stdout), std::fflush(stderr);
  if (!say(netproc::kIsReady)) return 0;
  for (;;) {
    if (WaitForSingleObject(go, INFINITE) != WAIT_OBJECT_0) break;
    const char what = (char)box->toWorker.load();
    if (what == netproc::kStop) break;   /* the viewer let go */
    if (what != netproc::kGo) continue;
    char reply = netproc::kDone;
    try {
      Ort::Value tin = Ort::Value::CreateTensor<float>(cpu, input, (size_t)h->inFloats, shape.data(), shape.size());
      std::vector<Ort::Value> outs = im->ses->Run(Ort::RunOptions{nullptr}, &inN, &tin, 1, &outN, 1);
      auto info = outs[0].GetTensorTypeAndShapeInfo();
      const size_t n = info.GetElementCount();
      const std::vector<int64_t> shp = info.GetShape();
      if (n == 0 || n > h->outCapacity || shp.size() > 8) throw std::runtime_error("the network answered " + std::to_string(n) + " values: more than fit");
      std::memcpy(output, outs[0].GetTensorData<float>(), n * sizeof(float));
      h->outFloats = n, h->outDims = (int32_t)shp.size();
      for (size_t i = 0; i < shp.size(); i++) h->outShape[i] = shp[i];
    } catch (const std::exception &e) {
      netproc::put(h->error, sizeof h->error, std::string("the network failed: ") + resumenOrt(e.what()));
      reply = netproc::kError;
    }
    if (!say(reply)) break;
  }
  return 0;
}
#else
extern char **environ;

/* Starts the network's process for `path` on card `gpu` and waits until its session is open. True: the network is ready
   there. False with `*started`: that process said why the network does not open (`err`), and no session of THIS process was
   touched, so another network may still be tried. False without it: the process could not even be started */
bool DepthNet::initRemote(const std::string &path, int gpu, const char *why, std::string *err, bool *started) {
  *started = false;
  int sv[2] = {-1, -1};
  if (::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sv) != 0) return false;
  const int mem = ::memfd_create("spatialhub-net", MFD_CLOEXEC);
  netproc::Header *h = mem >= 0 && ::ftruncate(mem, (off_t)netproc::kHeaderBytes) == 0
                           ? (netproc::Header *)::mmap(nullptr, netproc::kHeaderBytes, PROT_READ | PROT_WRITE, MAP_SHARED, mem, 0)
                           : (netproc::Header *)MAP_FAILED;
  /* the child's ends, above every number the spawn's actions write: they become its 3 and 4 */
  const int childCtl = ::fcntl(sv[1], F_DUPFD_CLOEXEC, 64), childMem = mem >= 0 ? ::fcntl(mem, F_DUPFD_CLOEXEC, 64) : -1;
  auto letGo = [&] {
    for (int fd : {sv[0], sv[1], mem, childCtl, childMem})
      if (fd >= 0) ::close(fd);
    if (h != MAP_FAILED) ::munmap(h, netproc::kHeaderBytes);
  };
  if (h == MAP_FAILED || childCtl < 0 || childMem < 0) {
    letGo();
    return false;
  }
  h->magic = netproc::kMagic, h->version = netproc::kVersion, h->state = netproc::kStarting;
  std::string off;
  for (int g : g_keptOff) off += (off.empty() ? "" : ",") + std::to_string(g);
  const std::string gpuText = std::to_string(gpu);
  std::vector<const char *> args = {"spatialhub", "net-worker", "--ctl", "3", "--mem", "4", "--model", path.c_str(), "--gpu", gpuText.c_str()};
  if (!off.empty()) args.push_back("--keep-off"), args.push_back(off.c_str());
  args.push_back(nullptr);
  posix_spawn_file_actions_t fa;
  posix_spawn_file_actions_init(&fa);
  posix_spawn_file_actions_adddup2(&fa, childCtl, 3);
  posix_spawn_file_actions_adddup2(&fa, childMem, 4);
#if defined(__GLIBC__) && __GLIBC_PREREQ(2, 34)
  posix_spawn_file_actions_addclosefrom_np(&fa, 5);   /* nothing else of the viewer's (its display, its devices) stays open there */
#endif
  /* and it starts with no signal blocked or ignored, whatever this thread has */
  posix_spawnattr_t at;
  posix_spawnattr_init(&at);
  sigset_t none, all;
  sigemptyset(&none), sigfillset(&all);
  posix_spawnattr_setsigmask(&at, &none);
  posix_spawnattr_setsigdefault(&at, &all);
  posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);
  pid_t pid = -1;
  std::fflush(stdout), std::fflush(stderr);   /* the worker writes to the same log */
  const int rc = ::posix_spawn(&pid, "/proc/self/exe", &fa, &at, const_cast<char *const *>(args.data()), environ);
  posix_spawnattr_destroy(&at);
  posix_spawn_file_actions_destroy(&fa);
  ::close(sv[1]), sv[1] = -1;
  ::close(childCtl), ::close(childMem);
  if (rc != 0 || pid <= 0) {
    std::printf("[conversor] the network's own process could not be started (%s)\n", std::strerror(rc));
    ::close(sv[0]), ::close(mem), ::munmap(h, netproc::kHeaderBytes);
    return false;
  }
  *started = true;
  NetRemote *rm = new NetRemote;
  rm->pid = pid, rm->ctl = sv[0], rm->h = h;
  /* its session: as long as it takes (an AMD card compiles the network on opening it), while that process lives */
  const auto t0 = std::chrono::steady_clock::now();
  char said = 0;
  std::string ended;
  for (;;) {
    pollfd p{rm->ctl, POLLIN, 0};
    const int r = ::poll(&p, 1, 250);
    if (r > 0) {
      if (::recv(rm->ctl, &said, 1, 0) == 1) break;
      /* (3.2.42) its end closed: it died. Its status names how (an abort inside the engine is signal 6), so it is waited for */
      said = 0, ended = "it ended before its session was open";
      int st = 0;
      for (int i = 0; i < 100; i++) {
        const pid_t w = ::waitpid(pid, &st, WNOHANG);
        if (w == pid) {
          rm->pid = -1;
          ended = WIFSIGNALED(st) ? "it was ended by signal " + std::to_string(WTERMSIG(st)) + " while opening its session"
                                  : "it ended with status " + std::to_string(WEXITSTATUS(st)) + " before its session was open";
          break;
        }
        if (w < 0 && errno != EINTR) break;
        ::usleep(10000);
      }
      break;
    }
    int st = 0;
    if (::waitpid(pid, &st, WNOHANG) == pid) {
      rm->pid = -1;
      /* what it said on its way out, if it got to say it */
      pollfd last{rm->ctl, POLLIN, 0};
      if (::poll(&last, 1, 0) > 0 && ::recv(rm->ctl, &said, 1, 0) == 1) break;
      ended = WIFSIGNALED(st) ? "it was ended by signal " + std::to_string(WTERMSIG(st)) + " while opening its session"
                              : "it ended with status " + std::to_string(WEXITSTATUS(st)) + " before its session was open";
      break;
    }
    if (std::chrono::steady_clock::now() - t0 > std::chrono::minutes(15)) {
      ended = "its session was not open after 15 minutes";
      break;
    }
  }
  struct stat sb {};
  if (said != netproc::kIsReady || ::fstat(mem, &sb) != 0 || !netproc::readyHeaderOk(*h, (uint64_t)sb.st_size)) {
    std::string text = netproc::get(h->error, sizeof h->error);
    if (text.empty()) text = !ended.empty() ? "the network's process: " + ended : "the network's process answered with a header that is not one";
    if (err) *err = text;
    ::close(mem);
    delete rm;   /* lets go of the socket, takes the process away if it stays */
    return false;
  }
  const uint64_t total = h->total;
  void *whole = ::mmap(nullptr, total, PROT_READ | PROT_WRITE, MAP_SHARED, mem, 0);
  ::close(mem);
  if (whole == MAP_FAILED) {
    if (err) *err = "the memory shared with the network's process could not be mapped";
    delete rm;
    return false;
  }
  ::munmap(h, netproc::kHeaderBytes);
  rm->base = (uint8_t *)whole, rm->bytes = total, rm->h = (netproc::Header *)whole;
  rm->window = rm->h->window;
  if (rm->window) rm->frame.assign(rm->frameFloats(), 0.0f);
  remote_ = rm;
  if (rm->h->gpu >= 0) gpu_ = rm->h->gpu;   /* it may have moved by itself (no room on the card asked for) */
  dev_ = netproc::get(rm->h->device, sizeof rm->h->device);
  inW_ = rm->h->inW, inH_ = rm->h->inH;
  ventana_ = rm->window, ventanaN_ = 0;
  /* the file it opened: the one asked for, or the FP32 one it went to on the CPU. A path too long for the header was cut:
     then the one asked for stands */
  ruta_ = netproc::get(rm->h->model, sizeof rm->h->model);
  if (ruta_.empty() || ruta_.size() + 1 >= sizeof rm->h->model) ruta_ = path;
  ready_ = true;
  std::printf("[conversor] the network runs in a process of its own (pid %ld): %s\n", (long)pid, why);
  std::fflush(stdout);
  return true;
}

/* the network's process itself (see depth.h) */
int DepthNet::workerMain(int argc, char **argv) {
  int ctl = -1, mem = -1, gpu = 0;
  std::string model;
  std::vector<int> off;
  for (int i = 0; i + 1 < argc; i += 2) {
    const std::string a = argv[i], v = argv[i + 1];
    if (a == "--ctl") ctl = std::atoi(v.c_str());
    else if (a == "--mem") mem = std::atoi(v.c_str());
    else if (a == "--model") model = v;
    else if (a == "--gpu") gpu = std::atoi(v.c_str());
    else if (a == "--keep-off") {
      for (size_t k = 0; k < v.size();) {
        off.push_back(std::atoi(v.c_str() + k));
        const size_t c = v.find(',', k);
        if (c == std::string::npos) break;
        k = c + 1;
      }
    }
  }
  struct stat sb {};
  if (ctl < 0 || mem < 0 || model.empty() || ::fstat(mem, &sb) != 0 || (uint64_t)sb.st_size < netproc::kHeaderBytes) {
    std::fprintf(stderr, "net-worker is started by the viewer, with the network it is to run\n");
    return 2;
  }
  ::signal(SIGPIPE, SIG_IGN);
  ::prctl(PR_SET_NAME, "spatialhub-net");
  /* (3.2.42) nothing it starts (nvidia-smi, the engine's own children) keeps the viewer's two ends open */
  ::fcntl(ctl, F_SETFD, FD_CLOEXEC), ::fcntl(mem, F_SETFD, FD_CLOEXEC);
#if !(defined(__GLIBC__) && __GLIBC_PREREQ(2, 34)) && defined(SYS_close_range)
  ::syscall(SYS_close_range, 5u, ~0u, 0u);   /* the spawn could not close the viewer's other descriptors: done here */
#endif
  /* (3.2.42) It ends as soon as the viewer is gone, wherever it is: opening the session or inside a run, where it does not
     read the socket (the review: a viewer killed while the worker hung in ONNX Runtime left it holding the card for ever).
     A thread that waits for the socket's other end to close, on any thread of the viewer's */
  std::thread([ctl] {
    for (;;) {
      pollfd p{ctl, POLLRDHUP, 0};
      const int r = ::poll(&p, 1, -1);
      if (r < 0 && errno == EINTR) continue;
      if (r < 0 || (p.revents & (POLLHUP | POLLRDHUP | POLLERR | POLLNVAL))) {
        std::fflush(stdout), std::fflush(stderr);   /* its last lines still reach the viewer's log */
        _exit(0);
      }
    }
  }).detach();
  g_netWorker = true;
  keepOff(off);
  netproc::Header *h = (netproc::Header *)::mmap(nullptr, netproc::kHeaderBytes, PROT_READ | PROT_WRITE, MAP_SHARED, mem, 0);
  if (h == MAP_FAILED || h->magic != netproc::kMagic || h->version != netproc::kVersion) return 2;
  auto say = [&](char what) { return ::send(ctl, &what, 1, MSG_NOSIGNAL) == 1; };
  auto noSession = [&](const std::string &why) {
    netproc::put(h->error, sizeof h->error, why);
    h->state = netproc::kFailed;
    std::fflush(stdout), std::fflush(stderr);
    say(netproc::kNoSession);
    return 1;
  };
  DepthNet net;
  net.setFollowNoNetworkEnv(false);   /* the viewer asked for a network: its performance mode never comes here */
  std::string err;
  if (!net.init(model, &err, gpu)) return noSession(err.empty() ? "the network did not open" : err);
  OrtImpl *im = (OrtImpl *)net.impl_;
  const int inW = net.inW_, inH = net.inH_, window = im ? im->ventana : 0;
  if (!im || !netproc::plausible(inW, inH, window)) return noSession("the network opened with an input this build does not carry between processes");
  const char *inN = im->inN.c_str(), *outN = im->outN.c_str();
  Ort::MemoryInfo cpu = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
  std::vector<int64_t> shape{1, 3, inH, inW};
  if (window) shape = {1, window, 3, inH, inW};
  /* (3.2.42) how large its answer is, from one run: the output area is made to fit it (a network that answers larger than its
     input opens in the viewer's process as well) */
  uint64_t outCap = 0;
  try {
    std::vector<float> &probe = window ? im->hist : im->in;
    Ort::Value tin = Ort::Value::CreateTensor<float>(cpu, probe.data(), probe.size(), shape.data(), shape.size());
    std::vector<Ort::Value> outs = im->ses->Run(Ort::RunOptions{nullptr}, &inN, &tin, 1, &outN, 1);
    outCap = netproc::outputFor(inW, inH, window, outs[0].GetTensorTypeAndShapeInfo().GetElementCount());
  } catch (const std::exception &e) {
    return noSession("the network did not run, in a process of its own: " + resumenOrt(e.what()));
  }
  if (!outCap) return noSession("the network answers more than this build carries between processes");
  const uint64_t total = netproc::totalBytes(inW, inH, window, outCap);
  uint8_t *base = ::ftruncate(mem, (off_t)total) == 0 ? (uint8_t *)::mmap(nullptr, total, PROT_READ | PROT_WRITE, MAP_SHARED, mem, 0) : (uint8_t *)MAP_FAILED;
  if (base == MAP_FAILED) return noSession("no memory to share the frames with the viewer");
  ::munmap(h, netproc::kHeaderBytes);
  h = (netproc::Header *)base;
  h->gpu = net.dev_ == "CPU" ? -1 : net.gpu_;
  h->inW = inW, h->inH = inH, h->window = window;
  h->inFloats = netproc::inputFloats(inW, inH, window), h->outCapacity = outCap, h->total = total;
  netproc::put(h->device, sizeof h->device, net.dev_);
  netproc::put(h->model, sizeof h->model, net.ruta_);
  h->error[0] = 0;
  std::vector<float>().swap(im->in), std::vector<float>().swap(im->hist);   /* the input lives in the shared memory from here on */
  float *input = (float *)(base + netproc::inputOffset());
  float *output = (float *)(base + netproc::outputOffset(inW, inH, window));
  h->state = netproc::kReady;
  std::fflush(stdout), std::fflush(stderr);
  if (!say(netproc::kIsReady)) return 0;   /* the viewer is gone already */
  for (;;) {
    char what = 0;
    const ssize_t r = ::recv(ctl, &what, 1, 0);
    if (r < 0 && errno == EINTR) continue;
    if (r != 1) break;   /* the viewer let go, or is gone */
    if (what != netproc::kGo) continue;
    char answer = netproc::kDone;
    try {
      Ort::Value tin = Ort::Value::CreateTensor<float>(cpu, input, (size_t)h->inFloats, shape.data(), shape.size());
      std::vector<Ort::Value> outs = im->ses->Run(Ort::RunOptions{nullptr}, &inN, &tin, 1, &outN, 1);
      auto info = outs[0].GetTensorTypeAndShapeInfo();
      const size_t n = info.GetElementCount();
      const std::vector<int64_t> shp = info.GetShape();
      if (n == 0 || n > h->outCapacity || shp.size() > 8) throw std::runtime_error("the network answered " + std::to_string(n) + " values: more than fit");
      std::memcpy(output, outs[0].GetTensorData<float>(), n * sizeof(float));
      h->outFloats = n, h->outDims = (int32_t)shp.size();
      for (size_t i = 0; i < shp.size(); i++) h->outShape[i] = shp[i];
    } catch (const std::exception &e) {
      netproc::put(h->error, sizeof h->error, std::string("el modelo fallo: ") + resumenOrt(e.what()));
      answer = netproc::kError;
    }
    if (!say(answer)) break;
  }
  return 0;
}
#endif  // _WIN32
#else
int DepthNet::workerMain(int, char **) {
  std::fprintf(stderr, "this build has no ONNX Runtime: there is no network to run\n");
  return 2;
}
#endif

bool DepthNet::init(const std::string &model, std::string *err, int gpu) {
  /* (3.2.42) after a failed session this process opens no other; a process of its own still may (below, netproc::AfterBurn) */
  const bool burnt = quemada_ && !imageOnly_;
  auto burntText = [&] {
    if (err)
      *err = "ONNX Runtime ya fallo al abrir una sesion en este proceso: no se vuelve a intentar "
             "(abortaria por dentro y el visor se iria arriba)";
    return false;
  };
#ifndef HAVE_ORT
  if (burnt) return burntText();
#endif
  std::string path = model.empty() ? defaultModelPath() : model;   /* (v1.16) on the CPU it may go to the FP32 one */
  gpu_ = gpu < 0 ? 0 : gpu;
  if (const char *lim = entornoOdyssey("ODYSSEYVK_LIMPIEZA"))   /* 0 leaves the raw map: to compare */
    limpieza_ = lim[0] != '0';
  if (const char *dl = entornoOdyssey("ODYSSEYVK_DILATAR"))    /* workshop: radius of the dilation (0..6) */
    setDilatar(std::atoi(dl));
  /* the experimental branch: the map's size, the network's input and the drag limit */
  if (const char *m = entornoOdyssey("ODYSSEYVK_MAPA")) {
    const int v = std::atoi(m);
    if (v >= 224 && v <= 1400) sz_ = (v / 14) * 14;
  }
  /* the network's input is a separate thing from the map: by default the square of 518 it was trained with. MEASURED (26
     Nov, RTX 4090, onnxruntime-cuda): the CUDA plugin fails in the first block's Softmax with inputs of more than ~1700
     patches (770x770 = 3025 and 1022x574 = 2993 fail; 770x434 = 1705 opens); on the CPU the same inputs are fine. */
  inW_ = inH_ = 518;
  /* (v1.16) the video one, at 504 x 280 (16:9, 14 at a time): MEASURED on the RTX 5080, 123 ms per map with its 32 frames;
     at 518 x 518, 269 ms (it does not reach 6 maps per second) */
  if (esRedDeVideo(model.empty() ? defaultModelPath() : model)) inW_ = 504, inH_ = 280;
  if (const char *e = entornoOdyssey("ODYSSEYVK_RED_ENTRADA")) {
    int w = 0, h = 0;
    if (std::sscanf(e, "%dx%d", &w, &h) == 2 && w >= 224 && h >= 224 && w <= 1400 && h <= 1400) {
      inW_ = (w / 14) * 14;   /* the network works by patches of 14 */
      inH_ = (h / 14) * 14;
    }
  }
  const char *gameInput = std::getenv("SPATIALHUB_GAME_DEPTH_INPUT");
  reducedGameInput_ = gameInput && std::strcmp(gameInput, "392") == 0;
  if (reducedGameInput_ && !esRedDeVideo(path)) inW_ = inH_ = 392;
  if (const char *t = entornoOdyssey("ODYSSEYVK_TOPE_ARRASTRE")) topeArrastre_ = t[0] == '1' || t[0] == 's';
  sinRed_ = 0;
  if (imageOnly_) {
    sinRed_ = 2;
    mezcla_.store(rendimiento::kPreajustes[rendimiento::kDeFabrica].mezcla);
  } else if (const char *e = followNoNetworkEnv_ ? entornoOdyssey("ODYSSEYVK_SIN_RED") : nullptr) {
    const std::string v = e;
    if (v == "suelo") sinRed_ = 1, mezcla_.store(0.0f);
    else if (v == "imagen" || v == "1" || v == "si") sinRed_ = 2, mezcla_.store(0.35f);
  }
  if (const char *m = entornoOdyssey("ODYSSEYVK_SIN_RED_MEZCLA")) {
    std::string t = m;
    for (char &c : t)
      if (c == ',') c = '.';
    const float v = (float)std::atof(t.c_str());
    if (v >= 0.0f && v <= 1.0f) mezcla_.store(v);
  }
#ifdef HAVE_ORT
  if (sinRed_) {
    // The image estimator only needs the sampled RGB planes.
    imageInput_.resize((size_t)3 * sz_ * sz_);
    inW_ = inH_ = sz_;
    ventana_ = ventanaN_ = 0;
    ready_ = true;
    ruta_ = path;
    dev_ = "CPU (sin red)";
    std::printf("[conversor] image depth: %.0f %% height and %.0f %% image cues (sharpness, color, center), map %d x %d\n",
                100.0f * (1.0f - mezcla_.load()), 100.0f * mezcla_.load(), sz_, sz_);
    return true;
  }
#endif
  if (fileBytes(path) < 0) {
    if (err)
      *err = "no esta el modelo de profundidad en " + path +
             "\n    la red abierta se baja con: spatialhub ctl net download [fp32] (o su casilla en la pestana 3D)";
    return false;
  }
#ifdef HAVE_ORT
  /* (3.2.40) On a card where a network must not share this process (net_process.h), it opens in a process of its own: asked
     before anything of CUDA's or cuDNN's is loaded here. `ownTried`: that was done, and what follows is the old way */
  bool ownTried = false;
  auto inOwnProcess = [&](int card, bool *answered) {
    *answered = false;
    const netproc::Decision np = netproc::decide(std::getenv("SPATIALHUB_NET_PROCESS"), card >= 0, ownProcessFor(card), g_netRefused, burnt, g_netWorker);
    if (!np.own || ownTried) return false;
    ownTried = true;
    bool started = false;
    if (initRemote(path, card, netproc::text(np.why), err, &started)) return *answered = true;
    if (started) {   /* that process said no: nothing of this one was touched, another network may still open */
      g_netRefused = true;
      dev_ = "nada";
      *answered = true;
      return false;
    }
    if (!burnt) std::printf("[conversor] the network opens in the viewer's own process, as before\n");
    std::fflush(stdout);
    return false;
  };
  {
    int asked = gpu_;
    if (const char *g = entornoOdyssey("ODYSSEYVK_GPU")) asked = std::atoi(g);
    bool answered = false;
    const bool open = inOwnProcess(asked, &answered);
    if (answered) return open;
    if (burnt) return burntText();   /* no process of its own could be started, or SPATIALHUB_NET_PROCESS=0 */
  }
  /* ONNX Runtime's CUDA plugin does not find cuDNN's symbols by itself: they have to be loaded in the global scope before
     opening it (tested with onnxruntime 1.29 + cudnn 9.28). */
#ifdef _WIN32
  /* (Windows) ONNX Runtime is loaded here, the first time (ortLoaded): a CUDA build gets cuDNN's folders in the DLL search path
     there, where Linux preloads it */
  {
    std::string why;
    if (!ortLoaded(&why)) {
      if (err) *err = "ONNX Runtime is not available: " + why;
      return false;
    }
  }
#else
  for (const char *lib : {"libcudnn.so.9", "libcudnn_cnn.so.9", "libcudnn_adv.so.9", "libcudnn_graph.so.9"})
    dlopen(lib, RTLD_NOW | RTLD_GLOBAL);
#endif
  /* Choose where the network runs: if the ~1.1 GB it needs (CUDA context + model + activations) do not fit on the requested
     card, look for the one with most free memory. And if it fits on none, go straight to the CPU before creating the
     session blows up. */
  /* The memory thresholds (kSamsungMiB, kNativaMiB, kColchonMiB) are above, with requisitoMiB(). Cushion: nvidia-smi says
     "free", but between our looking and the session opening the browser asks for a little more and the CUDA session claims
     its context before the network. Without a cushion the "it does fit" turns out to be a lie: measured on 23 Nov, with 1.2
     GB announced as free creating the session aborted inside ONNX Runtime and the viewer went down leaving the monitor in
     3D mode without video. */
  bool sinGpu = false;
  if (const char *g = entornoOdyssey("ODYSSEYVK_GPU"))   /* -1 forces the CPU: to test that path */
    gpu_ = std::atoi(g);
  if (gpu_ < 0)
    sinGpu = true;
  /* (v1.16) the card's engine, according to what this ONNX Runtime brings (Rodolfo: «can you implement rocm apart from
     cuda?»): CUDA (NVIDIA, the onnxruntime-cuda package), MIGraphX (AMD, onnxruntime-rocm: since Arch's 1.29 that is its
     engine) or ROCm (AMD, the earlier one, in old builds). ODYSSEYVK_PROVEEDOR=cuda|migraphx|rocm|cpu forces it (to test
     each one's path) */
  enum class Motor { Cpu, Cuda, Migraphx, Rocm, Dml };
  Motor motor = Motor::Cpu;
  const std::vector<std::string> provs = Ort::GetAvailableProviders();
  auto hay = [&](const char *nombre) { return std::find(provs.begin(), provs.end(), nombre) != provs.end(); };
  const std::string forzado = entornoOdyssey("ODYSSEYVK_PROVEEDOR") ? strLower(entornoOdyssey("ODYSSEYVK_PROVEEDOR")) : std::string();
#ifdef _WIN32
  /* (Windows) DirectML by default: part of Windows, on any vendor's card. CUDA when this ONNX Runtime brings it (a CUDA build,
     see ortLoaded) and NVIDIA's driver sees a card: faster where both exist (old port, RTX 4090: 5.2 against 9.0 ms a map with
     the FP16 network). MIGraphX and ROCm are not on Windows. ODYSSEYVK_PROVEEDOR=cuda|dml|cpu forces one */
  if (forzado == "cuda" || (forzado.empty() && hay("CUDAExecutionProvider") && !tarjetasCuda().empty())) motor = Motor::Cuda;
  else if (forzado == "dml" || forzado == "directml" || (forzado.empty() && hay("DmlExecutionProvider"))) motor = Motor::Dml;
#else
  if (forzado == "cuda" || (forzado.empty() && hay("CUDAExecutionProvider"))) motor = Motor::Cuda;
  else if (forzado == "migraphx" || (forzado.empty() && hay("MIGraphXExecutionProvider"))) motor = Motor::Migraphx;
  else if (forzado == "rocm" || (forzado.empty() && hay("ROCMExecutionProvider"))) motor = Motor::Rocm;
#endif
  const bool amd = motor == Motor::Migraphx || motor == Motor::Rocm;
  const char *nombreMotor = motor == Motor::Cuda ? "CUDA" : motor == Motor::Dml ? "DirectML" : (motor == Motor::Migraphx ? "MIGraphX" : "ROCm");
  if (motor == Motor::Cpu && !sinGpu) {
    std::string lista;
    for (const std::string &pv : provs) lista += (lista.empty() ? "" : ", ") + pv;
#ifdef _WIN32
    if (forzado == "cpu") std::printf("[conversor] ODYSSEYVK_PROVEEDOR=cpu: the network runs on the CPU (%s)\n", lista.c_str());
    else std::printf("[conversor] this ONNX Runtime brings neither DirectML nor CUDA (%s): the network runs on the CPU\n", lista.c_str());
#else
    std::printf("[conversor] este ONNX Runtime no trae CUDA, MIGraphX ni ROCm (%s): la red va por la CPU\n", lista.c_str());
#endif
    std::fflush(stdout);
    sinGpu = true;
  }
#ifdef _WIN32
  const std::vector<TarjetaGpu> tarjetas = sinGpu ? std::vector<TarjetaGpu>{} : (motor == Motor::Dml ? tarjetasDxgi() : tarjetasCuda());
#else
  const std::vector<TarjetaGpu> tarjetas = sinGpu ? std::vector<TarjetaGpu>{} : (amd ? tarjetasHip() : tarjetasCuda());
#endif
  if (!tarjetas.empty()) {
    if ((size_t)gpu_ >= tarjetas.size()) {
      std::printf("[conversor] %s %d is not there (there are %zu): card 0 is tried\n", amd ? "HIP" : (motor == Motor::Dml ? "DirectML" : "CUDA"),
                  gpu_, tarjetas.size());
      gpu_ = 0;
    }
    /* (3.2.36) the card asked for is one the network must stay off (the game's own): the allowed one with most free memory */
    if (keptOff(gpu_)) {
      int other = -1;
      for (size_t i = 0; i < tarjetas.size(); i++)
        if (!keptOff((int)i) && (other < 0 || tarjetas[i].libreMiB > tarjetas[(size_t)other].libreMiB)) other = (int)i;
      if (other >= 0) {
        std::printf("[conversor] card %d draws the game: the network goes to card %d (%s)\n", gpu_, other, tarjetas[(size_t)other].nombre.c_str());
        gpu_ = other;
      } else {
        std::printf("[conversor] card %d draws the game and there is no other: the network goes to the CPU, slower\n", gpu_);
        sinGpu = true;
      }
      std::fflush(stdout);
    }
    /* (v1.16) with AMD, the processor's integrated graphics may come out first (a Ryzen 7000 or 9000 brings it, and with
       only 0.5 to 2 GB): if the requested one has less than a quarter of the largest one's memory, the large one is used.
       HIP_VISIBLE_DEVICES lets only one be seen */
    if (amd && !sinGpu) {
      size_t grande = (size_t)gpu_;
      for (size_t i = 0; i < tarjetas.size(); i++)
        if (!keptOff((int)i) && tarjetas[i].totalMiB > tarjetas[grande].totalMiB) grande = i;
      const TarjetaGpu &pedida = tarjetas[(size_t)gpu_], &g = tarjetas[grande];
      if (pedida.totalMiB >= 0 && g.totalMiB > 0 && pedida.totalMiB * 4 < g.totalMiB) {
        std::printf("[conversor] la HIP %d (%s, %ld MB) es mucho mas chica que la %zu (%s, %ld MB): la red va a esa "
                    "(HIP_VISIBLE_DEVICES fija una)\n", gpu_, pedida.nombre.c_str(), pedida.totalMiB, grande, g.nombre.c_str(),
                    g.totalMiB);
        std::fflush(stdout);
        gpu_ = (int)grande;
      }
    }
    const long mia = tarjetas[(size_t)gpu_].libreMiB;
    int mejor = gpu_;
    for (size_t i = 0; i < tarjetas.size(); i++)
      if (!keptOff((int)i) && tarjetas[i].libreMiB > tarjetas[(size_t)mejor].libreMiB) mejor = (int)i;   /* (3.2.36) never to the game's */
    const long mejorMiB = tarjetas[(size_t)mejor].libreMiB, falta = requisitoMiB(path);
    if (!sinGpu && mia >= 0 && mia < falta) {
      if (mejor != gpu_ && mejorMiB >= falta) {
        std::printf("[conversor] la grafica %d tiene solo %ld MB libres: la red se va a la grafica %d "
                    "(%ld MB libres)\n", gpu_, mia, mejor, mejorMiB);
        gpu_ = mejor;
      } else {
        std::printf("[conversor] no hay %ld MB libres en ninguna grafica (esta red, con el colchon, "
                    "pide %ld): la red se hara con la CPU, mas despacio\n", mejorMiB, falta);
        sinGpu = true;
      }
      std::fflush(stdout);
    }
  }
  /* Samsung's network does not go on the CPU at all: it hangs creating the session (measured on 24 Nov with mde_large.onnx:
     more than 4 minutes burning CPU without finishing it) and ends in an abort. It is not tried: what is needed is said.
     (v1.16, PR #2) It is also looked at further down, if the CPU comes out because the CUDA provider did not start */
  auto sinSamsungEnCpu = [&]() {
    /* (v1.16) the video one neither: 32 frames per map on the processor are several seconds per map. The viewer then goes
       on with the usual one */
    if (esRedDeVideo(path)) {
      if (err)
        *err = "la red de video no va por la CPU (mira 32 cuadros por mapa: serian varios segundos por mapa); "
               "se sigue con la de siempre";
      return true;
    }
    if (!esRedDeSamsung(path)) return false;
    if (err)
      *err = std::string("la red de Samsung no puede abrirse por CPU: se cuelga creando la sesion ") +
             "(medido: mas de 4 minutos sin acabarla) y acaba abortando, asi que no se intenta. Hacen falta " +
             std::to_string(requisitoMiB(path)) +
             " MB libres en una grafica; sueltalos cerrando lo que ocupe la grafica, o usa la red nativa con el "
             "boton 2 (esa si va por CPU).";
    return true;
  };
  if (sinGpu && sinSamsungEnCpu()) return false;
  if (!sinGpu) {   /* (3.2.40) the card it moved to by itself may be one it must not share this process on */
    bool answered = false;
    const bool open = inOwnProcess(gpu_, &answered);
    if (answered) return open;
  }
  OrtImpl *im = new OrtImpl();
  im->so.SetIntraOpNumThreads(4);
  im->so.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
  /* Little margin: with the browser and the compositor ahead the card is usually almost full. With CUDA the arena grows
     only as much as it is asked for (the small model does not need 1 GB reserved at once; the card's arena cannot be turned
     off, see the CUDA branch), and even so a ceiling is left just in case. */
  if (sinGpu) {
    /* We already decided that there is no room on the card: CUDA must not be tried through the old door, which was what
       happened (the notice said "it will be done with the CPU" and then CUDA was opened all the same, and there ONNX
       Runtime aborted). */
    dev_ = "CPU";
  } else if (amd) {
    /* (v1.16) AMD: MIGraphX compiles the network on opening the session (the first time of each session may take a while);
       the memory limit, not set (the old structure leaves it at 0, which is not «no limit») */
    try {
      if (motor == Motor::Migraphx) {
        OrtMIGraphXProviderOptions o{};
        o.device_id = gpu_;
#if ORT_API_VERSION >= 23   /* (2.0) the field is not in older ones (Debian 13's 1.21): there the limit is what it was */
        o.migraphx_mem_limit = SIZE_MAX;
#endif
        im->so.AppendExecutionProvider_MIGraphX(o);
      } else {
        OrtROCMProviderOptions o;
        o.device_id = gpu_;
        im->so.AppendExecutionProvider_ROCM(o);
      }
      dev_ = "AMD";
      std::printf("[conversor] con %s en la HIP %d: la primera vez de cada sesion la red se prepara para la tarjeta y puede "
                  "tardar\n", nombreMotor, gpu_);
      std::fflush(stdout);
    } catch (const std::exception &e) {
      std::printf("[conversor] %s no se pudo usar (%s): se hara con la CPU, mas despacio\n", nombreMotor, resumenOrt(e.what()).c_str());
      dev_ = "CPU";
    }
#ifdef _WIN32
  } else if (motor == Motor::Dml) {
    /* (Windows) DirectML: no memory pattern and one stream, as its provider asks. The first session on a card prepares the
       network for it: up to 105 s the first time ever with the old port, 1.3 s afterwards (docs/PORT-WINDOWS.md) */
    try {
      im->so.DisableMemPattern();
      im->so.SetExecutionMode(ExecutionMode::ORT_SEQUENTIAL);
      appendDirectMl(im->so, gpu_);
      dev_ = "DirectML";
      std::printf("[conversor] DirectML on adapter %d%s%s: the first time on a card the network is prepared for it, and that may take "
                  "a while\n", gpu_, (size_t)gpu_ < tarjetas.size() && !tarjetas[(size_t)gpu_].nombre.empty() ? " " : "",
                  (size_t)gpu_ < tarjetas.size() ? tarjetas[(size_t)gpu_].nombre.c_str() : "");
    } catch (const std::exception &e) {
      std::printf("[conversor] DirectML could not be used (%s): the network runs on the CPU, slower\n", resumenOrt(e.what()).c_str());
      dev_ = "CPU";
    }
    std::fflush(stdout);
#endif
  } else {
    /* (v1.16) CUDA's options go the V2 way (CUDAProviderOptions). MEASURED on 27 Nov with onnxruntime-cuda 1.29:
       AppendExecutionProvider("CUDA", ...) by name no longer accepts CUDA (only DML, QNN, OpenVINO, ...), so it always
       failed and fell silently to the old structure, with the default arena. And V2 would not have swallowed those options
       either: enable_mem_arena does not exist («Unknown provider option») and "heuristic" goes in upper case. The card's
       arena is not turned off: with kSameAsRequested it grows what it is asked for and not to double. MEASURED with the
       FP16 one on the 5080 (CUDA 1): the process goes down from 666 to 636 MiB on the card (the arena reserves 191 MiB
       instead of 255) and the network takes the same (4.35 ms as a median). The old structure is left as a spare in case V2
       did not work. (v1.16) The video one (Video Depth Anything, with its window of 32 frames) asks for ~2.3 GB: with the
       550 MB ceiling it does not start (MEASURED on 27 Nov: «Available memory of 40894464 is smaller than requested bytes
       of 399237888»). For it the ceiling is 3.5 GB, both ways */
    const bool redVideo = esRedDeVideo(path);
    const unsigned long long techo = redVideo ? 3500ull << 20 : 550000000ull;
    tarjetaActualCuda(gpu_);   /* (v1.16) otherwise, the plugin leaves a context of 386 MiB on CUDA 0 */
    try {
#if ORT_API_VERSION >= 23
      Ort::CUDAProviderOptions co;
      co.Update({{"device_id", std::to_string(gpu_)},
                 {"gpu_mem_limit", std::to_string(techo)},
                 {"arena_extend_strategy", "kSameAsRequested"},
                 {"cudnn_conv_algo_search", "HEURISTIC"}});
      im->so.AppendExecutionProvider_CUDA_V2(*co);
      dev_ = "NVIDIA";
      std::printf("[conversor] CUDA con sus opciones por la via V2 (techo de %llu MB, arenal kSameAsRequested, "
                  "busqueda heuristica)\n", techo / 1000000ull);
#else
      /* (2.0) without Ort::CUDAProviderOptions (ONNX Runtime before 1.23, as Debian 13's): straight to the old structure, below */
      throw std::runtime_error("this ONNX Runtime has no CUDAProviderOptions");
#endif
    } catch (const std::exception &e) {
      try {
        OrtCUDAProviderOptions o{};
        o.device_id = gpu_;
        o.gpu_mem_limit = redVideo ? 3500ull << 20 : 550ull << 20;
        o.cudnn_conv_algo_search = OrtCudnnConvAlgoSearchHeuristic;
        im->so.AppendExecutionProvider_CUDA(o);
        dev_ = "NVIDIA";
        std::printf("[conversor] la via V2 de CUDA no fue (%s): opciones por la estructura vieja (techo de %d MiB, "
                    "busqueda heuristica, arenal de fabrica)\n", resumenOrt(e.what()).c_str(), redVideo ? 3500 : 550);
      } catch (const std::exception &e2) {
        std::printf("[conversor] la tarjeta no se pudo usar (%s): se hara con la CPU, mas despacio\n", e2.what());
        dev_ = "CPU";
      }
    }
    std::fflush(stdout);
  }
  if (dev_ == "CPU") {
    if (sinSamsungEnCpu()) {
      delete im;
      return false;
    }
    /* (v1.16, from Noa3's PR #2) on the CPU, the default FP16 goes to the FP32 if it is there: the same network, and on the
      processor much faster (MEASURED by Noa3 on a Ryzen 9 7950X3D, 4 threads: 298 ms per map the FP32 and 1447 the FP16).
      On the card the FP16 stays. Without the FP32, how to download it is said */
    if (path == rutaRedLigera()) {
      if (fileBytes(rutaRedVieja()) == 99060839) {
        std::printf("[conversor] por la CPU se usa la FP32 (%s): la FP16 alli va unas 5 veces mas lenta\n", rutaRedVieja().c_str());
        path = rutaRedVieja();
      } else {
        std::printf("[conversor] on the CPU the FP32 one would be about 5 times faster: spatialhub ctl net download fp32\n");
      }
      std::fflush(stdout);
    }
    /* CPU only: a smaller input unless the user chose one. MEASURED (ONNX Runtime 1.29, Depth Anything V2 Small FP32): 186 ms
       per map at 518 and 41 ms at 252. Only the image network (not the video one, whose window is fixed). */
    if (!entornoOdyssey("ODYSSEYVK_RED_ENTRADA") && !esRedDeVideo(path)) {
      inW_ = inH_ = 252;   /* multiple of 14 */
      std::printf("[depth] CPU only: FP32 at 252 input (about 4x faster)\n");
      std::fflush(stdout);
    }
#ifdef _WIN32
    /* (Windows) MEASURED in the Windows CI job (14 Dec 2026, ONNX Runtime 1.24.4 with DirectML, the FP16 network on the CPU):
       the session does not open, «Attempting to get index by a name which does not exist: InsertedPrecisionFreeCast_...
       for node: /blocks.0/norm1/Mul/SimplifiedLayerNormFusion/». The casts the CPU needs around FP16 and that fusion do not
       go together in that build (Linux's 1.29 opens it). Without the fusion it opens; the FP32 network has no such casts */
    im->so.AddConfigEntry("optimization.disable_specified_optimizers", "SimplifiedLayerNormFusion");
#endif
    const long mib = ramDisponibleMiB();
    if (mib >= 0 && mib < 1500) {
      std::printf("[conversor] la memoria de sistema esta justa (%ld MB disponibles): el conversor se "
                  "queda apagado; cerrar el navegador o el juego libera sitio\n", mib);
      std::fflush(stdout);
      if (err) *err = "no hay memoria de sistema libre para abrir la red por CPU";
      quemada_ = true;
      delete im;
      return false;
    }
  }
  auto abrir = [](OrtImpl *q, const std::string &ruta, int &iw, int &ih) {
#ifdef _WIN32
    q->ses = new Ort::Session(q->env, wideFromUtf8(ruta).c_str(), q->so);   /* wide characters on Windows */
#else
    q->ses = new Ort::Session(q->env, ruta.c_str(), q->so);
#endif
    q->inN = q->ses->GetInputNameAllocated(0, q->alloc).get();
    q->outN = q->ses->GetOutputNameAllocated(0, q->alloc).get();
    /* a network with a fixed-size input (MiDaS small: 256 x 256) is used at that size: the patches of 14 are a Depth
       Anything thing, which brings it free */
    {
      const std::vector<int64_t> dims = q->ses->GetInputTypeInfo(0).GetTensorTypeAndShapeInfo().GetShape();
      if (dims.size() == 4 && dims[2] > 0 && dims[3] > 0 && (dims[2] != ih || dims[3] != iw)) {
        std::printf("[conversor] la red pide su entrada fija de %lld x %lld\n", (long long)dims[3], (long long)dims[2]);
        iw = (int)dims[3], ih = (int)dims[2];
      }
      /* (v1.16) a video network: [1, frames, 3, height, width] (Video Depth Anything: 32 frames) */
      q->ventana = dims.size() == 5 ? (dims[1] > 0 ? (int)dims[1] : 32) : 0;
      if (q->ventana && dims[3] > 0 && dims[4] > 0) iw = (int)dims[4], ih = (int)dims[3];
    }
    q->in.assign((size_t)3 * (size_t)iw * (size_t)ih, 0.0f);
    std::vector<int64_t> shape{1, 3, ih, iw};
    if (q->ventana) {
      q->hist.assign((size_t)q->ventana * q->in.size(), 0.0f);
      shape = {1, q->ventana, 3, ih, iw};
    }
    Ort::MemoryInfo mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    Ort::Value tin = q->ventana ? Ort::Value::CreateTensor<float>(mem, q->hist.data(), q->hist.size(), shape.data(), shape.size())
                                : Ort::Value::CreateTensor<float>(mem, q->in.data(), q->in.size(), shape.data(), shape.size());
    const char *inN = q->inN.c_str(), *outN = q->outN.c_str();
    q->ses->Run(Ort::RunOptions{nullptr}, &inN, &tin, 1, &outN, 1);   /* the first one is good for warming up */
  };
  std::string fallo;
  const auto t0Abrir = std::chrono::steady_clock::now();
  try {
    abrir(im, path, inW_, inH_);
  } catch (const std::exception &e) {
    fallo = resumenOrt(e.what());
    const std::string donde = dev_;
    dev_ = "nada";
    delete im;
    /* The attempt is cut here: another session is not opened in this process. Measured on 23 Nov with both cards almost
       full: when the CUDA session failed the retry aborted inside libonnxruntime (the whole stack inside the library), the
       viewer died without time to give the panel back and the monitor was left with the 3D grid over the desktop. Without a
       retry the video looks normal, without relief, and the panel is given back properly. */
    if (donde != "CPU") quemada_ = true;   /* with CUDA damaged, another session in this process blows up (with AMD, just in case) */
    if (err && g_netWorker)   /* (3.2.40) in a process of its own nothing of the viewer's is damaged: it may try another */
      *err = "the network did not open on " + (donde == "CPU" ? std::string("the CPU") : "card " + std::to_string(gpu_)) + ", in a process of its own: " + fallo;
    else if (err)
      *err = (donde == "CPU")
                 ? "el modelo no abrio en la CPU: " + fallo
                 : ("the network did not open on card " + std::to_string(gpu_) + " (" + fallo +
                    "). No other session opens in this process (after a failed one ONNX Runtime used to abort inside it); "
                    "the next network the viewer tries opens in a process of its own (3.2.42)");
    return false;
  }
  impl_ = im;
  ready_ = true;
  ruta_ = path;
  ventana_ = im->ventana, ventanaN_ = 0;   /* (v1.16) the video network's window, empty */
  if (ventana_)
    std::printf("[conversor] red de video: mira %d cuadros a la vez (el de ahora y los %d anteriores), solo con videos\n",
                ventana_, ventana_ - 1);
  std::printf("[conversor] modelo %s (entrada %d x %d · mapa %d x %d%s) con %s%s\n", path.c_str(), inW_, inH_, sz_, sz_,
              topeArrastre_ ? " · tope de arrastre" : "", dev_.c_str(),
              dev_ == "NVIDIA" ? (" (CUDA " + std::to_string(gpu_) +
                                  ((size_t)gpu_ < tarjetas.size() ? " " + tarjetas[(size_t)gpu_].id : std::string()) + ")").c_str()
              : dev_ == "DirectML"
                  ? (" (adapter " + std::to_string(gpu_) +
                     ((size_t)gpu_ < tarjetas.size() && !tarjetas[(size_t)gpu_].nombre.empty() ? " " + tarjetas[(size_t)gpu_].nombre : std::string()) +
                     " · ready in " +
                     secondsText(std::chrono::duration<double>(std::chrono::steady_clock::now() - t0Abrir).count()) + " s)")
                        .c_str()
              : dev_ == "AMD"
                  ? (" (" + std::string(nombreMotor) + " · HIP " + std::to_string(gpu_) +
                     ((size_t)gpu_ < tarjetas.size() && !tarjetas[(size_t)gpu_].nombre.empty() ? " " + tarjetas[(size_t)gpu_].nombre : std::string()) +
                     " · lista en " +
                     std::to_string((int)std::lround(std::chrono::duration<double>(std::chrono::steady_clock::now() - t0Abrir).count())) + " s)")
                        .c_str()
                  : "");
  return true;
#else
  (void)path;
  if (err) *err = "el programa esta compilado sin ONNX Runtime: el conversor 2D a 3D no esta disponible";
  return false;
#endif
}

void DepthNet::cierra() {
  invalidateGameAlignment();
#ifdef HAVE_ORT
  if (impl_) { delete static_cast<OrtImpl *>(impl_); impl_ = nullptr; }
  if (remote_) { delete static_cast<NetRemote *>(remote_); remote_ = nullptr; }   /* (3.2.40) its process ends with it */
#endif
  ready_ = false;
}

void DepthNet::setImageOnly(bool enabled) {
  if (imageOnly_ == enabled) return;
  cierra();
  reset();
  focoListo_ = false;
  cuadrosDesdeCorte_ = 0;
  usandoJuego_.store(false);
  imageOnly_ = enabled;
}

DepthNet::~DepthNet() {
  cierra();
  delete juego_;
}

/* (v1.18) see depth.h */
std::vector<DepthNet::Candidata> DepthNet::candidatas(const std::string &modelo, int actual) {
  std::vector<Candidata> todas;
#ifdef HAVE_ORT
  const char *f = entornoOdyssey("ODYSSEYVK_PROVEEDOR");
  const std::string forzado = f ? strLower(f) : std::string();
  if (forzado == "cpu") return todas;
#ifdef _WIN32
  if (!ortLoaded(nullptr)) return todas;
#endif
  const std::vector<std::string> provs = Ort::GetAvailableProviders();
  auto hay = [&](const char *n) { return std::find(provs.begin(), provs.end(), n) != provs.end(); };
  bool amd = false;
#ifdef _WIN32
  /* (Windows) init's choice: CUDA's cards, or DXGI's for DirectML. `amd` is then the rule for integrated cards below, as DXGI
     lists every vendor's */
  if (forzado == "cuda" || (forzado.empty() && hay("CUDAExecutionProvider") && !tarjetasCuda().empty())) amd = false;
  else if (forzado == "dml" || forzado == "directml" || (forzado.empty() && hay("DmlExecutionProvider"))) amd = true;
  else
    return todas;
  const std::vector<TarjetaGpu> ts = amd ? tarjetasDxgi() : tarjetasCuda();
  const char *engine = amd ? "DirectML " : "CUDA ";
#else
  if (forzado == "cuda" || (forzado.empty() && hay("CUDAExecutionProvider"))) amd = false;
  else if (forzado == "migraphx" || forzado == "rocm" ||
           (forzado.empty() && (hay("MIGraphXExecutionProvider") || hay("ROCMExecutionProvider"))))
    amd = true;
  else
    return todas;
  const std::vector<TarjetaGpu> ts = amd ? tarjetasHip() : tarjetasCuda();
  const char *engine = amd ? "HIP " : "CUDA ";
#endif
  long grande = 0;
  for (const TarjetaGpu &t : ts) grande = std::max(grande, t.totalMiB);
  const long falta = requisitoMiB(modelo.empty() ? defaultModelPath() : modelo);
  for (size_t i = 0; i < ts.size(); i++) {
    const TarjetaGpu &t = ts[i];
    Candidata c;
    c.gpu = (int)i, c.id = t.id, c.libreMiB = t.libreMiB;
    c.nombre = !t.nombre.empty() ? t.nombre : std::string(engine) + std::to_string(i);
    /* NVIDIA: all discrete (in a PC there are no integrated NVIDIA ones). AMD: the processor's brings little memory of its
       own (0.5 to 2 GB of a Ryzen 7000 or 9000), or much less than the large one: the same rule as init */
    c.dedicada = !amd || !(t.totalMiB >= 0 && (t.totalMiB < 4096 || (grande > 0 && t.totalMiB * 4 < grande)));
    c.cabe = (int)i == actual || t.libreMiB < 0 || t.libreMiB >= falta;
    if (!t.id.empty()) todas.push_back(c);
  }
#else
  (void)modelo, (void)actual;
#endif
  return todas;
}

std::vector<std::string> DepthNet::engines(std::string *why) {
#ifdef HAVE_ORT
#ifdef _WIN32
  if (!ortLoaded(why)) return {};
#endif
  try {
    return Ort::GetAvailableProviders();
  } catch (const std::exception &e) {
    if (why) *why = resumenOrt(e.what());
    return {};
  }
#else
  if (why) *why = "this build has no ONNX Runtime";
  return {};
#endif
}

bool DepthNet::moverA(int gpu, std::string *err) {
  if (ruta_.empty() || gpu < 0) return false;
  if (gpu == gpu_ && enTarjeta()) return true;
  const std::string ruta = ruta_;
  const int antes = gpu_;
  const float sm = smooth_;
  const bool lim = limpieza_;
  /* as in cambiar: the old session is released first (it is what gives the memory back) and what was dragged along from the
     other card is no use (the scale, the rest plane) */
  cierra();
  prev_.clear();
  haveScale_ = false;
  focoListo_ = false;
  cuadrosDesdeCorte_ = 0;
  std::string e;
  if (init(ruta, &e, gpu) && gpu_ == gpu && enTarjeta()) {
    smooth_ = sm, limpieza_ = lim;
    return true;
  }
  if (err) *err = e.empty() ? std::string("no se quedo en esa tarjeta (sin sitio)") : e;
  cierra();
  std::string e2;
  init(ruta, &e2, antes);
  smooth_ = sm, limpieza_ = lim;
  return false;
}

bool DepthNet::cambiar(const std::string &model, std::string *err, bool forzar) {
  const std::string nueva = model.empty() ? defaultModelPath() : model;
  if (!forzar && !ruta_.empty() && nueva == ruta_) return true;   /* that network is already open */
  const std::string vieja = ruta_;
  const int gpu = gpu_;
  const float sm = smooth_;
  const bool lim = limpieza_;
  /* Separate notice for Samsung's network: if right now it fits on no card, releasing the current session does not always
     make room for it (CUDA's context is not given back altogether), and the attempt on the CPU is what sinks the viewer. It
     is tried all the same, because maybe it does fit, but notice is given. */
#ifdef HAVE_ORT
  if (esRedDeSamsung(nueva)) {
    long mejor = -1;
    for (const TarjetaGpu &t : tarjetasCuda()) mejor = std::max(mejor, t.libreMiB);
    const long falta = requisitoMiB(nueva);
    if (mejor >= 0 && mejor < falta)
      std::printf("[conversor] la grafica esta justa (%ld MB libres en la mejor, esta red pide %ld): si "
                  "no cabe, la red de Samsung NO se abrira por CPU\n", mejor, falta);
  }
#endif
  /* The old session is released BEFORE opening the new one: it is what gives the card's memory back, and without that the
     second network does not fit and goes to the CPU. */
  cierra();
  prev_.clear();
  haveScale_ = false;
  focoListo_ = false;              /* and the other network's rest plane is no use either */
  cuadrosDesdeCorte_ = 0;          /* the other network does not share the previous smoothing */
  std::string e;
  if (init(nueva, &e, gpu)) {
    smooth_ = sm;
    limpieza_ = lim;
    return true;
  }
  if (!vieja.empty()) {
    std::string e2;
    if (init(vieja, &e2, gpu)) {
      smooth_ = sm;
      limpieza_ = lim;
      if (err) *err = "no abrio " + nueva + ": " + e + "\n    se sigue con la anterior (" + vieja + ")";
      return false;
    }
  }
  if (err) *err = e;
  return false;
}

/* ---------------- saliency in the style of the Windows Hub (v0.65) ----------------
   Read from the NV assembly in its cache (glfx/binary/depth.salc_dspr.bin and depth.salc_merge.bin):
     centre-surround contrast of a field F = average of |F_s - F_c| over the six pairs of mip levels
       (c, s) = (3,6) (4,6) (4,7) (5,7) (5,8) (6,8)            [salc.level.center 3 / surround 6]
     saliency = (0.2 D + 0.6 contrast(D) + 0.1 edges + 0.1 contrast(Lab)) * smootherstep(1 - r/rmax)
   with r the distance to the centre and rmax half the diagonal. What weighs most (0.6) is what stands out in DEPTH from
   what surrounds it: the subject, not what has more edges. Lab is approximated here with luminance and two opponent
   channels. */
namespace {

struct Piramide {
  std::vector<std::vector<float>> nivel;
  std::vector<int> tam;
};

/* 2x2 averages up to `niveles` (level 0 = n x n) */
void hacerPiramide(const float *src, int n, int niveles, Piramide &p) {
  p.nivel.assign(1, std::vector<float>(src, src + (size_t)n * n));
  p.tam.assign(1, n);
  for (int l = 1; l < niveles; l++) {
    const int a = p.tam.back(), b = a > 1 ? (a + 1) / 2 : 1;
    const std::vector<float> &q = p.nivel.back();
    std::vector<float> r((size_t)b * b);
    for (int y = 0; y < b; y++)
      for (int x = 0; x < b; x++) {
        const int x0 = std::min(2 * x, a - 1), x1 = std::min(2 * x + 1, a - 1);
        const int y0 = std::min(2 * y, a - 1), y1 = std::min(2 * y + 1, a - 1);
        r[(size_t)y * b + x] = 0.25f * (q[(size_t)y0 * a + x0] + q[(size_t)y0 * a + x1] +
                                        q[(size_t)y1 * a + x0] + q[(size_t)y1 * a + x1]);
      }
    p.nivel.push_back(std::move(r));
    p.tam.push_back(b);
  }
}

/* level l sampled (bilinear) at position (u, v) in 0..1 */
float enNivel(const Piramide &p, int l, float u, float v) {
  const int t = p.tam[(size_t)l];
  const std::vector<float> &q = p.nivel[(size_t)l];
  float fx = u * (float)t - 0.5f, fy = v * (float)t - 0.5f;
  fx = fx < 0.0f ? 0.0f : (fx > (float)(t - 1) ? (float)(t - 1) : fx);
  fy = fy < 0.0f ? 0.0f : (fy > (float)(t - 1) ? (float)(t - 1) : fy);
  const int x0 = (int)fx, y0 = (int)fy, x1 = std::min(x0 + 1, t - 1), y1 = std::min(y0 + 1, t - 1);
  const float ax = fx - (float)x0, ay = fy - (float)y0;
  return (q[(size_t)y0 * t + x0] * (1.0f - ax) + q[(size_t)y0 * t + x1] * ax) * (1.0f - ay) +
         (q[(size_t)y1 * t + x0] * (1.0f - ax) + q[(size_t)y1 * t + x1] * ax) * ay;
}

/* (v1.13) the same with a sign: positive if the centre is NEARER than its surroundings (the object), negative if it is
   farther (what is behind it). The one above is worth the same on both sides of an edge. */
float centroEntornoSigno(const Piramide &p, float u, float v) {
  static const int pares[6][2] = {{3, 6}, {4, 6}, {4, 7}, {5, 7}, {5, 8}, {6, 8}};
  float s = 0.0f;
  for (const auto &cs : pares) s += enNivel(p, cs[0], u, v) - enNivel(p, cs[1], u, v);
  return s / 6.0f;
}

float centroEntorno(const Piramide &p, float u, float v) {
  static const int pares[6][2] = {{3, 6}, {4, 6}, {4, 7}, {5, 7}, {5, 8}, {6, 8}};
  float s = 0.0f;
  for (const auto &cs : pares) s += std::fabs(enNivel(p, cs[1], u, v) - enNivel(p, cs[0], u, v));
  return s / 6.0f;
}

/* percentile 99 of a list (to take each signal to 0..1 without an odd point ruling) */
float p99(std::vector<float> v) {
  if (v.empty()) return 1.0f;
  const size_t k = (size_t)((double)(v.size() - 1) * 0.99);
  std::nth_element(v.begin(), v.begin() + (long)k, v.end());
  return v[k] > 1e-6f ? v[k] : 1e-6f;
}

}  // namespace

/* Depth without a network (experimental branch, performance mode). Nearness (more = nearer) in the sz_ x sz_ map, taken
   from the luminance (guia_) and the opponent colour (opRG_, opBY_) estimate already has at that size. Classic cues of
   television sets' 2D-3D converters:
   - height: the bottom of the frame is usually the near ground, the top the sky or the background;
   - sharpness: what is in focus (with detail) is usually the subject, in front of an out-of-focus background;
   - colour: what is far comes out duller (aerial perspective);
   - centre: the subject usually goes in the centre.
   The last three are blurred a lot (boxes of 1/12 of the map): they are blobs, not detail; the edges are set afterwards by
   the guided filter against the luminance, as with the network. */
void DepthNet::profundidadSinRed(std::vector<float> &d) {
  const int n = sz_;
  const size_t plane = (size_t)n * (size_t)n;
  d.assign(plane, 0.0f);
  std::vector<float> alt(plane);
  for (int y = 0; y < n; y++) {
    const float v = (float)y / (float)(n - 1);
    const float a = rendimiento::groundDepth(v);
    for (int x = 0; x < n; x++) alt[(size_t)y * n + x] = a;
  }
  const float mezcla = mezcla_.load();
  if (mezcla <= 0.0f || guia_.size() != plane) {
    d = alt;
    return;
  }
  /* box of radius r with the integral image: average of each point over its window */
  auto caja = [&](const std::vector<float> &src, int r, std::vector<float> &dst) {
    std::vector<double> ii((size_t)(n + 1) * (size_t)(n + 1), 0.0);
    for (int y = 0; y < n; y++) {
      double fila = 0.0;
      for (int x = 0; x < n; x++) {
        fila += src[(size_t)y * n + x];
        ii[(size_t)(y + 1) * (n + 1) + (x + 1)] = ii[(size_t)y * (n + 1) + (x + 1)] + fila;
      }
    }
    dst.resize(plane);
    for (int y = 0; y < n; y++) {
      const int y0 = std::max(0, y - r), y1 = std::min(n, y + r + 1);
      for (int x = 0; x < n; x++) {
        const int x0 = std::max(0, x - r), x1 = std::min(n, x + r + 1);
        const double s2 = ii[(size_t)y1 * (n + 1) + x1] - ii[(size_t)y0 * (n + 1) + x1] -
                          ii[(size_t)y1 * (n + 1) + x0] + ii[(size_t)y0 * (n + 1) + x0];
        dst[(size_t)y * n + x] = (float)(s2 / (double)((y1 - y0) * (x1 - x0)));
      }
    }
  };
  std::vector<float> nit(plane, 0.0f), sat(plane, 0.0f), nitB, satB;
  for (int y = 1; y < n - 1; y++)
    for (int x = 1; x < n - 1; x++) {
      const size_t o = (size_t)y * n + x;
      nit[o] = std::fabs(guia_[o + 1] - guia_[o - 1]) + std::fabs(guia_[o + n] - guia_[o - n]);
      sat[o] = std::sqrt(opRG_[o] * opRG_[o] + opBY_[o] * opBY_[o]);
    }
  const int r = std::max(4, n / 24);
  caja(nit, r, nitB);
  caja(sat, r, satB);
  /* to 0..1 with each cue's percentile 95, so that an odd point does not rule */
  auto normaliza = [&](std::vector<float> &v) {
    std::vector<float> m;
    m.reserve(plane / 16 + 1);
    for (size_t i = 0; i < plane; i += 16) m.push_back(v[i]);
    const size_t k = m.size() * 95 / 100;
    std::nth_element(m.begin(), m.begin() + (long)k, m.end());
    const float tope = std::max(1e-5f, m[k]);
    for (float &x : v) x = std::min(1.0f, x / tope);
  };
  normaliza(nitB);
  normaliza(satB);
  const float cx = 0.5f * (float)(n - 1), cy = 0.5f * (float)(n - 1), rmax = std::sqrt(cx * cx + cy * cy);
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) {
      const size_t o = (size_t)y * n + x;
      float t = 1.0f - std::sqrt(((float)x - cx) * ((float)x - cx) + ((float)y - cy) * ((float)y - cy)) / rmax;
      t = t < 0.0f ? 0.0f : t;
      const float centro = t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);   /* smootherstep, like the saliency */
      /* the image's cues, in their own 0..1 (before, they went 0.25 / 0.10 / 0.15 next to 0.50 of height) */
      const float pistas = 0.50f * nitB[o] + 0.20f * satB[o] + 0.30f * centro;
      d[o] = (1.0f - mezcla) * alt[o] + mezcla * pistas;
    }
}

/* A film's black bars (experimental branch): rows (or columns) next to the edge in which almost everything is black.
   «Almost everything»: the subtitles go inside the bottom bar and are white, so 100 % of black points is not asked for. A
   whole screen gone black (a fade) does not count. They go down at once (as soon as the image takes those rows) and go up
   only if they hold for ~1.5 s, so that a dark scene does not eat the image at the top or bottom. */
void DepthNet::detectarBandas() {
  const int n = sz_;
  /* MEASURED with the film: the bars are pure black (median and percentile 80 = 0.000); the edges of a dark indoor scene
     are not (median 0.04-0.13). 85 % of points below 0.03 are asked for: the subtitles (less than 15 % of the row) do not
     break it and the scene's gloom does not imitate it. */
  auto negra = [&](int a, bool fila) {
    int oscuros = 0;
    for (int k = 0; k < n; k++) {
      const float v = fila ? guia_[(size_t)a * (size_t)n + (size_t)k] : guia_[(size_t)k * (size_t)n + (size_t)a];
      if (v < 0.03f) oscuros++;
    }
    return oscuros >= n * 85 / 100;
  };
  const int tope = n * 4 / 10, minimo = n * 15 / 1000;
  auto mide = [&](bool fila, bool desdeCero) {
    int k = 0;
    while (k < tope && negra(desdeCero ? k : n - 1 - k, fila)) k++;
    return k >= minimo ? k : 0;
  };
  int v[4] = {mide(true, true), mide(true, false), mide(false, true), mide(false, false)};
  /* an almost black frame (a fade, a transition) says nothing about the bars: they stay as they were. The same for a bar
     that reaches the 40 % limit: it is the dark scene, not the bar. MEASURED with the film: in a fade they measured 207 +
     207 rows, it was taken as «no bars» and these took 1.5 s to come back (the automatic Output jumped 6.6 % per frame
     instead of 1.5). */
  const bool fundidoV = v[0] + v[1] >= n * 8 / 10, fundidoH = v[2] + v[3] >= n * 8 / 10;
  int *cur[4] = {&bArr_, &bAb_, &bIz_, &bDe_};
  bool cambio = false;
  for (int k = 0; k < 4; k++) {
    if ((k < 2 ? fundidoV : fundidoH) || v[k] >= tope) continue;
    if (!bVistas_ && v[k] > 0) {   /* the first valid frame takes them at once: there is nothing to protect */
      *cur[k] = bCand_[k] = v[k];
      cambio = true;
      continue;
    }
    if (v[k] <= *cur[k]) {
      if (v[k] != *cur[k]) cambio = true;
      *cur[k] = v[k];
      bCand_[k] = v[k], bCuenta_[k] = 0;
    } else if (std::abs(v[k] - bCand_[k]) <= 2) {
      if (++bCuenta_[k] >= 15) {
        *cur[k] = bCand_[k];
        bCuenta_[k] = 0;
        cambio = true;
      }
    } else {
      bCand_[k] = v[k], bCuenta_[k] = 0;
    }
  }
  if (!fundidoV && !fundidoH) bVistas_ = true;
  if (cambio) {
    std::printf("[conversor] bandas negras: arriba %d %% · abajo %d %% · izquierda %d %% · derecha %d %% (en el plano de la pantalla)\n",
                100 * bArr_ / n, 100 * bAb_ / n, 100 * bIz_ / n, 100 * bDe_ / n);
    std::fflush(stdout);
  }
}

/* (v1.47) a Gaussian blur of the map (n x n), for the game's edges when the image moves fast: see DepthNet::estimate */
static void softenMap(std::vector<float> &v, int n, float sigma) {
  if (sigma < 0.1f || (int)v.size() != n * n) return;
  const int r = std::max(1, (int)std::ceil(2.5f * sigma));
  std::vector<float> k((size_t)(2 * r + 1));
  float total = 0.0f;
  for (int i = -r; i <= r; i++) total += k[(size_t)(i + r)] = std::exp(-0.5f * (float)(i * i) / (sigma * sigma));
  for (float &x : k) x /= total;
  std::vector<float> t(v.size());
#pragma omp parallel for schedule(static)
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) {
      float s = 0.0f;
      for (int i = -r; i <= r; i++) s += k[(size_t)(i + r)] * v[(size_t)y * n + std::max(0, std::min(n - 1, x + i))];
      t[(size_t)y * n + x] = s;
    }
#pragma omp parallel for schedule(static)
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) {
      float s = 0.0f;
      for (int i = -r; i <= r; i++) s += k[(size_t)(i + r)] * t[(size_t)std::max(0, std::min(n - 1, y + i)) * n + x];
      v[(size_t)y * n + x] = s;
    }
}

void game_depth::softenMotion(std::vector<float> &map, int side, float motion) {
  if (motion > 0.02f) softenMap(map, side, 1.6f * motion);
}

void DepthNet::invalidateGameAlignment() {
  if (juego_ && juego_->trackingAlignment()) {
    juego_->resetAlignment();
    heldSource_ = -1;
  }
}

bool DepthNet::localizedGameFrame() const {
  return juego_ && juego_->localized();
}

bool DepthNet::associatedGameFrame() const {
  return juego_ && juego_->trackingAlignment() && (juego_->aligned() || juego_->framesBack() > 0);
}

bool DepthNet::estimate(const uint8_t *rgba, int w, int h, std::vector<uint8_t> &out, std::string *err,
                        game_depth::GuideCapture capture) {
#ifdef HAVE_ORT
  if (!ready_ || !rgba || w < 2 || h < 2) return false;
  OrtImpl *im = (OrtImpl *)impl_;
  /* (3.2.40) with the network in a process of its own the frame is written straight into the memory shared with it */
  NetRemote *rm = (NetRemote *)remote_;
  float *const netIn = rm ? rm->current() : im ? im->in.data() : nullptr;
  const size_t netInCount = rm ? rm->frameFloats() : im ? im->in.size() : 0;
  const int netWindow = rm ? rm->window : im ? im->ventana : 0;
  float *const netHist = rm ? rm->input() : im ? im->hist.data() : nullptr;
  if (!sinRed_ && !netIn) return false;
  /* The filter's passes go in four threads: at 518 x 518 it goes down from 4.0 ms to 1.7 ms and no more is needed (with the
     machine's thirty-two threads the cost of splitting eats the gain). It can be changed with OMP_NUM_THREADS without
     rebuilding. */
#ifdef _OPENMP
  static const bool hebrasPuestas = [] {
    if (!std::getenv("OMP_NUM_THREADS")) omp_set_num_threads(4);
    return true;
  }();
  (void)hebrasPuestas;
#endif
  const auto t0 = std::chrono::steady_clock::now();
  const size_t plane = (size_t)sz_ * (size_t)sz_;
  const size_t planeIn = (size_t)inW_ * (size_t)inH_;
  float *input = sinRed_ ? imageInput_.data() : netIn;
  sampleBilinearWH(rgba, w, h, input, inW_, inH_);
  /* guide to clean the map afterwards: the picture's luminance, taken before normalising it for the network (it is the one
     that says where the objects' edges are). It goes at the MAP's size: if the network sees the frame at another measure
     (experimental branch), it is sampled apart. */
  guia_.resize(plane);
  opRG_.resize(plane);
  opBY_.resize(plane);
  {
    std::vector<float> cuad;
    const float *src = input;
    if (inW_ != sz_ || inH_ != sz_) {
      cuad.resize(3 * plane);
      sampleBilinearWH(rgba, w, h, cuad.data(), sz_, sz_);
      src = cuad.data();
    }
    for (size_t i = 0; i < plane; i++) {
      const float r = src[i], g = src[plane + i], b = src[2 * plane + i];
      guia_[i] = 0.299f * r + 0.587f * g + 0.114f * b;
      opRG_[i] = r - g;               /* opponent channels: the colour part of the saliency's Lab */
      opBY_[i] = b - 0.5f * (r + g);
    }
  }
  detectarBandas();
  /* (v1.16) The shot change looked at in the IMAGE and not in the map: a 32 x 32 thumbnail of the luminance against the
     previous frame's, the average difference without the cells black in both (a film's bars do not dilute it). MEASURED on
     27 Nov with two clips and a hard cut: with the video network the cut by the map (below) fires falsely inside a shot
     with motion (12 of 39 maps above its 0.12 in a person talking: the network's own noise reaches 0.23 and a real cut gave
     0.19), and each false firing throws its window of 32 frames away; and it sees it late: the new shot's first map comes
     out with 31 frames of the old one. The image does not depend on the network and is looked at BEFORE passing it, so the
     window is emptied in time. With the video network this one rules; the one-frame ones go on with the map's, which works
     well with them (it sees it in the same map and does not fire falsely) */
  bool corteImagen = false;
  if (ventana_) {   /* only the video network needs a thumbnail */
    constexpr int kCeldas = 32;
    const int n = sz_;
    std::vector<float> mini((size_t)kCeldas * kCeldas);
    for (int cy = 0; cy < kCeldas; cy++)
      for (int cx = 0; cx < kCeldas; cx++) {
        const int ya = n * cy / kCeldas, yb = n * (cy + 1) / kCeldas, xa = n * cx / kCeldas, xb = n * (cx + 1) / kCeldas;
        double s = 0.0;
        for (int y = ya; y < yb; y++)
          for (int x = xa; x < xb; x++) s += guia_[(size_t)y * (size_t)n + (size_t)x];
        mini[(size_t)cy * kCeldas + (size_t)cx] = (float)(s / std::max(1, (yb - ya) * (xb - xa)));
      }
    difImagen_ = 0.0f;
    const bool hay = miniAnt_.size() == mini.size();
    if (hay) {
      double s = 0.0;
      int cuenta = 0;
      for (size_t k = 0; k < mini.size(); k++) {
        if (mini[k] < 0.03f && miniAnt_[k] < 0.03f) continue;   /* black in both: a bar, or a fade */
        s += std::fabs(mini[k] - miniAnt_[k]);
        cuenta++;
      }
      if (cuenta > 0) difImagen_ = (float)(s / cuenta);
    }
    miniAnt_ = std::move(mini);
    corteImagen = hay && difImagen_ > kCorteImagen && cuadrosDesdeCorteImg_ >= 3;
    cuadrosDesdeCorteImg_ = corteImagen ? 0 : cuadrosDesdeCorteImg_ + 1;
    if (corteImagen) ventanaN_ = 0;
  }
  std::vector<Ort::Value> outs;
  std::vector<float> dRe, dSinRed, dJuego;
  FineDepth fineDepth;
  bool guideCut = corteImagen, sampledChange = false;
  /* (v1.43) is the image still? Points of the small copy whose brightness changed since the previous map. MEASURED with a
     scene of slanted posts (probe 15, share of wrong points next to the edges): with a still image the fine map 3.5 % and
     the 518 one 5.0 %, and the line of an edge wanders 0.6 px instead of 0.9; with the image 6 px ahead of the map, 11.0 and
     5.3 %. Still at under 1.5 % changed, in motion again at over 4 % */
  {
    size_t changed = 0, seen = 0;
    if (guiaAntes_.size() == guia_.size())
      for (size_t i = 0; i < guia_.size(); i += 5) changed += std::fabs(guia_[i] - guiaAntes_[i]) > 0.06f, seen++;
    const float share = seen ? (float)changed / (float)seen : 1.0f;
    sampledChange = changed > 0;
    guideCut = guideCut || share > 0.55f;
    oemCut_ = oemCut_ || share > 0.55f;   /* (v1.48) the whole image is another: for the OEM mode's plane */
    /* and it has to hold for 0.4 s: going from one map to the other remakes its image on the card */
    const double tNow = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (share >= 0.015f) stillSince_ = tNow;
    stillImage_ = stillImage_ ? share < 0.04f : tNow - stillSince_ >= 0.4;
  }
  const bool still = stillImage_;
  /* (v1.47) HOW FAST THE IMAGE MOVES. Rodolfo, comparing in Raji: «neural in movement somehow is the cleanest» and «not sure on why
     neural looks smoother than DLSS with less defined geometry». The network's map has wide ramps, so a late map is not
     noticed; the game's is cut to the pixel and any lag shows as teeth. At rest and slow, sharp; from 250 px/s of the screen
     and up to 700, it goes soft like the network's (the map blurred and the colour's cut faded out).
     ODYSSEYVK_MOTION_SOFT=<from>,<to> in px/s, or 0 = off */
  {
    static const std::pair<float, float> kSoft = [] {
      const char *e = std::getenv("ODYSSEYVK_MOTION_SOFT");
      float a = 250.0f, b = 700.0f;
      if (e && std::sscanf(e, "%f,%f", &a, &b) < 1) a = 250.0f;
      if (e && e[0] == '0' && e[1] == '\0') a = 1e9f, b = 2e9f;
      return std::pair<float, float>{a, std::max(a + 1.0f, b)};
    }();
    const double tM = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    float dx = 0.0f, dy = 0.0f, trust = 0.0f, soft = motionSoft_.load();
    const double dt = motionAt_ > 0.0 ? tM - motionAt_ : 0.0;
    if (imageMotion_.step(guia_, sz_, dx, dy, trust) && dt > 0.005 && dt < 0.5 && trust >= 0.7f) {
      const float speed = std::hypot(dx * 3840.0f / (float)sz_, dy * 2160.0f / (float)sz_) / (float)dt;
      motionSpeed_ += (speed - motionSpeed_) * (speed > motionSpeed_ ? 0.7f : 0.35f);
    } else {
      motionSpeed_ *= dt >= 0.5 || trust < 0.4f ? 0.5f : 0.85f;   /* a cut, or nothing to compare with: it is forgotten */
    }
    motionAt_ = tM;
    const float t = std::max(0.0f, std::min(1.0f, (motionSpeed_ - kSoft.first) / (kSoft.second - kSoft.first)));
    const float want = t * t * (3.0f - 2.0f * t);
    soft += (want - soft) * (want > soft ? 0.8f : 0.25f);
    motionSoft_.store(soft < 0.01f ? 0.0f : soft);
  }
  const float *d = nullptr;
  size_t n = 0;
  const auto tRed0 = std::chrono::steady_clock::now();
  auto tRed1 = tRed0;
  /* (v1.13, phase 2) the game's depth, the one DLSS gets, if the viewer is over a game and the layer is writing it (see
     profjuego.h): exact, without flicker and without spending the network */
  bool delJuego = false;
  bool sameImage = false;
  const bool oemAsked = oem_.load();
  if (quiereJuego() && permitirJuego_.load()) {
    if (!juego_) juego_ = new ProfundidadJuego;
    juego_->setEngineScale(oemAsked, oemBehind_.load(), oemCut_);
    oemCut_ = false;
    /* (v1.43) the finer map only with a still image (fineMap): in motion the map arrives late, and one point of a finer map
       is less distance to find the edge in */
    static const bool kFine = [] {
      const char *e = entornoOdyssey("ODYSSEYVK_FINE_MAP");
      return !(e && e[0] == '0');
    }();
    const GameDepth mode = gameDepthMode();
    const bool associate = mode == GameDepth::kNow && !sinRed_ && !oemAsked && capture.size.valid();
    sameImage = !sampledChange && guiaAntes_.size() == guia_.size() &&
                std::memcmp(guiaAntes_.data(), guia_.data(), guia_.size() * sizeof(float)) == 0;
    if (!associate || guideCut || prev_.empty()) invalidateGameAlignment();
    const bool tracking = juego_->trackingAlignment();
    const int inputSide = reducedGameInput_ ? std::min(sz_, 392) : sz_;
    delJuego = juego_->leer(dJuego, inputSide, kFine && still && mode == GameDepth::kNew ? &fineDepth : nullptr,
                            associate || mode == GameDepth::kNew ? &guia_ : nullptr, capture, !sameImage, sz_);
    if (delJuego && inputSide != sz_) {
      dRe.resize(plane);
      remuestrea(dJuego.data(), inputSide, inputSide, dRe.data(), sz_, sz_);
      dJuego.swap(dRe);
    }
    if (tracking && !juego_->trackingAlignment()) heldSource_ = -1;
    if (!delJuego) fineDepth = FineDepth{};
  } else invalidateGameAlignment();
  /* (v1.48) THE SAME IMAGE, THE SAME DEPTH. With the capture stopped (or a picture sent again), the map went on with the game's
     depth over a still image, and the edges of what moved crossed it like transparent strips (Rodolfo). Where the image has
     been exactly the same for 0.12 s, its depth stays too; with the game paused it also takes the antialiasing's shimmer off */
  bool frozenMap = false;
  if (delJuego) {
    const double tH = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (!sameImage) imageChangedAt_ = tH;
    const int source = fuenteJuego() + (oemAsked ? 10 + (int)std::lround(1000.0f * oemBehind_.load()) : 0);
    if (juego_->trackingAlignment() && !juego_->historyReady()) {
      heldSource_ = -1;  // A frozen image must not resurrect a map from the previous layout.
    } else if (tH - imageChangedAt_ > 0.12 && heldSource_ == source && heldGame_.size() == dJuego.size() && usandoJuego_.load() && !juego_->flat() && fineDepth.w == 0) {
      frozenMap = true;
      dJuego = heldGame_;
      juego_->forgetMatch();
    } else {
      heldGame_ = dJuego, heldSource_ = source;
    }
  }
  // Measure motion on the source depth before filtering. Apply the offset only to the
  // finished scene depth, before the viewer adds screen-space HUD, text and RGB guides.
  static thread_local depth_prediction::Predictor turnPredictor;
  int cameraShift = 0;
  if (predictCameraTurn_.load() && delJuego && juego_->porUso() && !oemAsked && !frozenMap &&
      gameDepthMode() == GameDepth::kNow && !juego_->flat())
    cameraShift = turnPredictor.estimate(dJuego, sz_, juego_->sampledSource, guideCut);
  else turnPredictor.reset();
  const bool oemMap = delJuego && oemAsked, oemChanged = oemMap != oemMap_.load();
  oemMap_.store(oemMap);
  gameFlat_.store(delJuego && juego_->flat());
  if (oemChanged) {   /* (v1.48) another scale and another plane: they are taken at once */
    focoListo_ = false;
    std::printf("[oem] the map goes %s\n", oemMap ? "in the engine's scale" : "back to each map's scale");
    std::fflush(stdout);
  }
  /* (v1.13) what the pill and the settings window show */
  {
    float fj = 0.0f, fc = 0.0f;
    if (delJuego) juego_->tasas(fj, fc);
    fpsJuego_.store(fj), fpsCapa_.store(fc);
    std::lock_guard<std::mutex> g(infoMx_);
    descJuego_ = delJuego ? juego_->descripcion() : std::string();
  }
  /* (v1.18) going from the network's to the game's, or the other way round, is a shot change: the other source's scale and
     rest plane are no use. MEASURED with the switch at once: without this, on going back to DLSS's the map took 14 maps to
     be the game's (the network's scale coming in little by little, until the cut by difference fired) */
  const bool cambioFuente = delJuego != usandoJuego_.load();
  if (cambioFuente && ventana_) ventanaN_ = 0;
  if (cambioFuente) {
    usandoJuego_.store(delJuego);
    if (delJuego)
      std::printf("[red] la profundidad del juego (%s, %s) en lugar de %s\n",
                  juego_->porUso() ? "la nativa: su bufer mas usado, sin DLSS" : "la que le da a DLSS", juego_->descripcion().c_str(),
                  sinRed_ ? "la de la imagen (modo rendimiento)" : "la red");
    else
      std::printf("[red] sin profundidad del juego: vuelve %s\n", sinRed_ ? "la profundidad sin red" : "la red");
    std::fflush(stdout);
  }
  if (delJuego) {
    if (gameDepthMode() == GameDepth::kNow)
      game_depth::softenMotion(dJuego, sz_, motionSoft_.load());
    d = dJuego.data();
    n = plane;
    tRed1 = std::chrono::steady_clock::now();
  } else if (sinRed_) {
    /* performance mode: the depth of the image itself, without a network */
    profundidadSinRed(dSinRed);
    d = dSinRed.data();
    n = plane;
    tRed1 = std::chrono::steady_clock::now();
  } else {
  /* the picture's normalisation: the same one the model was trained with */
  static const float mean[3] = {0.485f, 0.456f, 0.406f}, sd[3] = {0.229f, 0.224f, 0.225f};
  for (int c = 0; c < 3; c++) {
    const float m = mean[c], s = sd[c];
    float *p = netIn + (size_t)c * planeIn;
    for (size_t i = 0; i < planeIn; i++) p[i] = (p[i] - m) / s;
  }
  std::vector<int64_t> shape{1, 3, inH_, inW_};
  float *datosIn = netIn;
  size_t cuentaIn = netInCount;
  /* (v1.16) the video network: the current frame goes at the end of the window and the others move one place. Just opened
     (or after a shot change) the window is filled with the current one, like a still video */
  if (netWindow) {
    const size_t fr = netInCount;
    if (ventanaN_ <= 0) {
      for (int k = 0; k < netWindow; k++) std::copy(netIn, netIn + fr, netHist + (size_t)k * fr);
    } else {
      std::memmove(netHist, netHist + fr, (size_t)(netWindow - 1) * fr * sizeof(float));
      std::copy(netIn, netIn + fr, netHist + (size_t)(netWindow - 1) * fr);
    }
    ventanaN_ = std::min(netWindow, ventanaN_ + 1);
    shape = {1, netWindow, 3, inH_, inW_};
    datosIn = netHist, cuentaIn = (size_t)netWindow * fr;
  }
  std::vector<int64_t> shp;   /* the answer's shape */
  if (rm) {
    /* (3.2.40) the worker runs it on the memory the frame was just written to: 20 s is a session that hangs, not a slow map */
    if (!rm->run(20000, err)) return false;
    d = rm->output();
    n = (size_t)rm->h->outFloats;
    shp.assign(rm->h->outShape, rm->h->outShape + rm->h->outDims);
  } else {
    Ort::MemoryInfo mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    Ort::Value tin = Ort::Value::CreateTensor<float>(mem, datosIn, cuentaIn, shape.data(), shape.size());
    const char *inN = im->inN.c_str(), *outN = im->outN.c_str();
    try {
      outs = im->ses->Run(Ort::RunOptions{nullptr}, &inN, &tin, 1, &outN, 1);
    } catch (const std::exception &e) {
      if (err) *err = std::string("el modelo fallo: ") + resumenOrt(e.what());
      return false;
    }
    d = outs[0].GetTensorData<float>();
    auto info = outs[0].GetTensorTypeAndShapeInfo();
    n = info.GetElementCount();
    shp = info.GetShape();
  }
  tRed1 = std::chrono::steady_clock::now();
  if (!n) return false;
  /* (v1.16) the video network answers one map per frame of the window: the last one is valid, the current frame's */
  if (netWindow && n % (size_t)netWindow == 0) {
    const size_t porMapa = n / (size_t)netWindow;
    d += (size_t)(netWindow - 1) * porMapa;
    n = porMapa;
  }
  /* the network answers at its size: if it is not the map's (experimental branch), it is resampled here and everything
     below (cut, scale, filters, planes) works with the sz_ square map */
  {
    int ow = 0, oh = 0;
    if (shp.size() >= 2) {
      ow = (int)shp[shp.size() - 1];
      oh = (int)shp[shp.size() - 2];
    }
    if (ow <= 0 || oh <= 0 || (size_t)ow * (size_t)oh != n) {
      if (n != plane) {
        if (err) *err = "la red contesto con " + std::to_string(n) + " puntos y el mapa es de " + std::to_string(plane);
        return false;
      }
    } else if (ow != sz_ || oh != sz_) {
      dRe.resize(plane);
      remuestrea(d, ow, oh, dRe.data(), sz_, sz_);
      d = dRe.data();
      n = plane;
    }
  }
  }   /* end of the network */

  /* the model says how near each point is, in units of its own: we take it to 0..1 with the minimum and the maximum,
     looking only at a sample of points so that an odd pixel does not rule. */
  /* (v1.13) only the finite values: a NaN or an infinity in the scale leaves it at NaN FOR EVER (loS_ is followed with its
     own value) and from there it goes to the map. MEASURED: the viewer crashed like that with a half-written game depth
     (see ProfundidadJuego::leer, which now throws them away); this is just in case. */
  float lo = std::numeric_limits<float>::max(), hi = -std::numeric_limits<float>::max();
  size_t taken = 0;
  for (size_t i = 0; i < n; i += 17) {
    if (!std::isfinite(d[i])) continue;
    if (d[i] < lo) lo = d[i];
    if (d[i] > hi) hi = d[i];
    taken++;
  }
  if (taken < 8) {
    for (size_t i = 0; i < n; i++) {
      if (!std::isfinite(d[i])) continue;
      if (d[i] < lo) lo = d[i];
      if (d[i] > hi) hi = d[i];
    }
  }
  if (oemMap || !(hi >= lo)) lo = 0.0f, hi = 1.0f;   /* (v1.48) the engine's scale, or not one finite value */
  if (hi - lo < 1e-4f) hi = lo + 1e-4f;
  const float invCrudo = 1.0f / (hi - lo);

  /* The three LOOSE followings go by TIME, not by estimation (v0.69): the map's scale (0.25), the rest plane and the two
     sheets' positions (0.08). Their weights were set looking at the panel when ~6 estimations per second came out (the
     drawing thread stopped 75 ms in each one, see crearBufferDeLectura in vkweave.cpp). With that fixed 20 or more come
     out, and with the same weights per estimation the plane and the scale would run three times faster behind each change.
     `porTiempo(w)` gives the equivalent weight for the time that really went by: with one estimation every 1/6 s it is w as
     it is. They are loose numbers, without the map's loop further down. */
  double pasoEst = kPasoRef;
  {
    const double ahoraS =
        std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (pasoFijo_ > 0.0) pasoEst = pasoFijo_;
    else if (tUltima_ >= 0.0) pasoEst = ahoraS - tUltima_;
    tUltima_ = ahoraS;
    pasoEst = pasoEst < 0.004 ? 0.004 : (pasoEst > 0.5 ? 0.5 : pasoEst);
  }
  const float expoT = (float)(pasoEst / kPasoRef);
  auto porTiempo = [expoT](float w) { return 1.0f - std::pow(1.0f - w, expoT); };

  /* shot change: if the new map looks nothing like the previous one, the scale accumulated so far is no use and has to be
     reset at once (otherwise, the next few frames come out with the old shot's range: the relief looks dull or burnt). The
     figures are Samsung's program's: an average difference of 0.12 and a rest of 15 frames between resets. */
  float dif = 0.0f;
  size_t tomadas = 0;
  if (prev_.size() == plane && n == plane) {
    for (size_t i = 0; i < n; i += 41) {
      dif += std::fabs((d[i] - lo) * invCrudo * 255.0f - (float)prev_[i]);
      tomadas++;
    }
    if (tomadas) dif /= (float)tomadas * 255.0f;
  }
  /* (v1.16) with the video network the shot change by the image rules (above, before passing the network) */
  corte_ = cambioFuente || oemChanged || (ventana_ ? corteImagen : (tomadas > 0 && dif > 0.12f && cuadrosDesdeCorte_ >= 15));
  if (corte_) {
    cuadrosDesdeCorte_ = 0;
    cortes_++;
    haveScale_ = false;
    /* (v1.16) the video network already started its window with this frame, before passing it (the cut by the image) */
  } else {
    cuadrosDesdeCorte_++;
  }

  if (oemMap) {   /* (v1.48) it already comes in its scale: dc and what is behind it do not move with each map */
    loS_ = 0.0f, hiS_ = 1.0f;
    haveScale_ = true;
  } else if (!haveScale_) {
    loS_ = lo, hiS_ = hi;
    haveScale_ = true;
  } else {
    const float a = porTiempo(0.25f);   /* the new scale comes in little by little: the relief does not jitter */
    loS_ += (lo - loS_) * a;
    hiS_ += (hi - hiS_) * a;
    if (hiS_ - loS_ < 1e-4f) hiS_ = loS_ + 1e-4f;
  }
  const float inv = 1.0f / (hiS_ - loS_);

  /* nine work slots: five averages of the guided filter, two products (guide x guide and guide x depth) and one pass row
     per box. If another pass is added, raise it here. */
  std::vector<float> mapa(plane), limpio(plane), salida(plane), trabajo((size_t)9 * plane);
  for (size_t i = 0; i < plane; i++) {
    float v = (d[i] - loS_) * inv;
    mapa[i] = !(v > 0.0f) ? 0.0f : (v > 1.0f ? 1.0f : v);   /* NaN to the background, not inside */
  }

  /* over time: the new map comes in with the weight the user asks for, except on a shot change, which is taken as it is so
     as not to drag the previous frame over the new shot. */
  /* the game's is neither smoothed over time nor cleaned: it is exact on each frame, and the smoothing (meant for the
     network's trembling) would only make it arrive late behind what moves */
  const bool suavizar = prev_.size() == plane && smooth_ > 0.0f && !corte_ && !delJuego;
  /* CAREFUL: this weight stays PER ESTIMATION on purpose (v0.69). The previous map mixed here is the already processed
     OUTPUT (guided filter, dilation, local relief, two planes), and all that is applied on top again on each turn: what is
     seen is that loop's equilibrium point, and it depends on this weight. Making it "by time" changes the equilibrium
     (measured: 10 levels of average difference at 18 estimations per second). With the fixed weight, a still image gives
     the same map at any pace; the only thing that changes with more estimations is that the map reaches its place
     sooner. */
  const float q = 1.0f - smooth_;
  if (suavizar) {
    for (size_t i = 0; i < plane; i++)
      limpio[i] = mapa[i] * q + ((float)prev_[i] / 255.0f) * smooth_;
    /* drag limit (experimental branch, Any2Odyssey 1.0.0's idea): no point stays more than 1/16 of the scale behind the new
       map. A small change is still calmed with the weight above; a large one (something that moves) is taken at once,
       except for that sixteenth, and that way what moves does not leave behind a trail with the old depth. */
    /* And only where the IMAGE changed (26 Nov). Where the image is still, a large jump of the map is not something that
       moves: it is the network hesitating (a microphone's grille, a lectern, the border of a head), and the limit let it
       through whole. With the "relief reach" x2.88 that jump moves the line 2.88 times more, and straight lines «bailan»
       and «se pasan al otro extremo» (Rodolfo, 26 Nov). MEASURED with 2 x 90 consecutive frames of one of those videos:
       points of still image (change < 0.02 in 5 x 5) whose depth jumps more than 0.12 from one map to the next, 0.181 % /
       0.045 % without the limit and 0.326 % / 0.127 % with the limit. The image's change is measured against the previous
       estimation's, in a box of 5 x 5 points; between 0.02 and 0.05 it goes little by little from not limiting to
       limiting. */
    if (topeArrastre_) {
      const float tope = 1.0f / 16.0f;
      const bool conAntes = guiaAntes_.size() == plane;
      float *mov = trabajo.data() + 2 * plane;
      if (conAntes) {
        for (size_t i = 0; i < plane; i++)
          trabajo[i] = std::fabs(guia_[i] - guiaAntes_[i]);
        caja(trabajo.data(), trabajo.data() + plane, mov, sz_, 2);
      }
      for (size_t i = 0; i < plane; i++) {
        const float lo2 = mapa[i] - tope, hi2 = mapa[i] + tope;
        const float topado = limpio[i] < lo2 ? lo2 : (limpio[i] > hi2 ? hi2 : limpio[i]);
        float cuanto = 1.0f;
        if (conAntes) {
          const float t = std::min(1.0f, std::max(0.0f, (mov[i] - 0.02f) / 0.03f));
          cuanto = t * t * (3.0f - 2.0f * t);
        }
        limpio[i] += (topado - limpio[i]) * cuanto;
      }
    }
  } else {
    limpio = mapa;
  }

  const auto tFiltro0 = std::chrono::steady_clock::now();
  /* clean the map following the picture's edges and dilate what is near by a few points: with this the objects' edges stay
     in their place and the relief stops trembling from frame to frame. With ODYSSEYVK_LIMPIEZA=0 it is turned off, to
     compare on the panel the same network with the raw map. */
  if (limpieza_ && !delJuego) {
    filtroGuiado(guia_.data(), limpio.data(), salida.data(), sz_, 8, 0.04f, trabajo.data());
    if (dilata_ > 0) dilatar(salida.data(), mapa.data(), sz_, dilata_);
  } else {
    salida = limpio;
  }

  /* Local relief (v0.66), against the «cardboard effect»: networks give smooth maps and a face or an animal comes out as a
     flat cutout at some distance. The map is split into a BASE (each object's coarse shape) and the DETAIL (what varies
     inside the object), and a part of the detail is added to it: D' = D + alpha (D - base). The base comes from the guided
     filter of the map WITH ITSELF (radius 48, epsilon 0.002): the map's large steps (more than ~0.05, the edges between
     objects) stay in the base, so they are not inflated; with a normal blur a moat would form around each object. It is the
     technique of «depth unsharp masking» (Luft, Colditz and Deussen, 2006) with the edge-respecting filter.
     ODYSSEYVK_RELIEVE_LOCAL (or `relieve_local` in serve.conf) changes alpha; 0 turns it off. MEASURED (22 loose frames,
     alpha 1, radius 48): the slope inside objects goes up 11 %, the jump at the edges 6 % and 2.5 % of points stick to 0 or
     1. It is little: these networks give maps that are smooth inside and a relief they do not bring cannot be enhanced.
     With alpha 2: 19 % / 12 % / 4.5 %. */
  static const float kRelieveLocal = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_RELIEVE_LOCAL");
    std::string s = e ? e : "";
    for (char &c : s)
      if (c == ',') c = '.';
    const float v = s.empty() ? 1.0f : (float)std::atof(s.c_str());
    return (v >= 0.0f && v <= 3.0f) ? v : 1.0f;
  }();
  /* radius and epsilon of the base, for the workshop (ODYSSEYVK_RELIEVE_LOCAL_RADIO / _EPS) */
  static const int kRlRadio = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_RELIEVE_LOCAL_RADIO");
    const int v = e ? std::atoi(e) : 48;
    return (v >= 2 && v <= 128) ? v : 48;
  }();
  static const float kRlEps = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_RELIEVE_LOCAL_EPS");
    const float v = e ? (float)std::atof(e) : 0.002f;
    return (v > 0.0f && v < 1.0f) ? v : 0.002f;
  }();
  if (kRelieveLocal > 0.0f && !delJuego) {   /* the game's relief is the real one: nothing to enhance */
    filtroGuiado(salida.data(), salida.data(), limpio.data(), sz_, kRlRadio, kRlEps, trabajo.data());
    for (size_t i = 0; i < plane; i++) {
      const float v = salida[i] + kRelieveLocal * (salida[i] - limpio[i]);
      salida[i] = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
    }
  }

  const auto tPlano0 = std::chrono::steady_clock::now();
  const bool firstPlane = !focoListo_;   /* (v1.68) below, for the even plane: nothing to come from */
  /* rest plane: the weighted histogram's peak (more weight in the centre and at the edges, which is where the subject
     usually is). With the rest there the subject stays on the screen plane and the relief opens behind, which is how it
     tires the eyes least. As a floor the median is used, so that there is never more than half the image in front of the
     screen: that is where it bothers the eyes. */
  if (oemMap) {   /* (v1.48) the plane is the rule's: it is the map that moves with dc */
    focus_ = oem::kPlane, pivote_ = 0.0f, focoListo_ = true;
    salRejilla_.clear(), salLado_ = 0;
  } else {
    float hist[32] = {0.0f};
    float total = 0.0f;
    /* The Hub's saliency chooses the subject. ON by default since v0.66: Rodolfo compared on the panel `saliencia = no`
       against `si` (25 Nov) and kept `si`. ODYSSEYVK_SALIENCIA=0 (or `saliencia = no` in serve.conf) goes back to the
       earlier weight (edges and a step at the centre). */
    const bool kSaliencia = saliencia_.load();   /* on the go: the automatic Focus sets it (experimental branch) */
    if (kSaliencia) {
      /* a grid of every 8 map points (64 x 64): the pyramid's level 3 already measures 65, so finer adds nothing, and with
         every 4 the saliency cost ~6 ms per estimation */
      Piramide pD, pL, pA, pB;
      hacerPiramide(salida.data(), sz_, 9, pD);
      hacerPiramide(guia_.data(), sz_, 9, pL);
      hacerPiramide(opRG_.data(), sz_, 9, pA);
      hacerPiramide(opBY_.data(), sz_, 9, pB);
      const int paso = 8, g = (sz_ - 2) / paso + 1;
      std::vector<float> vD, vCS, vE, vLab, vW, vDelante;
      vD.reserve((size_t)g * g); vCS.reserve((size_t)g * g); vE.reserve((size_t)g * g);
      vLab.reserve((size_t)g * g); vW.reserve((size_t)g * g);
      std::vector<int> vBin, vCelda;   /* vCelda: where each point falls in the debug grid */
      vBin.reserve((size_t)g * g);
      vCelda.reserve((size_t)g * g);
      const float cx = 0.5f * (float)sz_, cy = 0.5f * (float)sz_, rmax = std::sqrt(cx * cx + cy * cy);
      for (int y = 1; y < sz_ - 1; y += paso)
        for (int x = 1; x < sz_ - 1; x += paso) {
          if (enBanda(x, y)) continue;   /* the black bars are not the subject */
          const size_t o = (size_t)y * (size_t)sz_ + (size_t)x;
          const float u = ((float)x + 0.5f) / (float)sz_, v = ((float)y + 0.5f) / (float)sz_;
          vD.push_back(salida[o]);
          vCS.push_back(centroEntorno(pD, u, v));
          if (delJuego) vDelante.push_back(centroEntornoSigno(pD, u, v));
          vE.push_back(std::fabs(guia_[o + 1] - guia_[o - 1]) + std::fabs(guia_[o + sz_] - guia_[o - sz_]));
          vLab.push_back(centroEntorno(pL, u, v) + centroEntorno(pA, u, v) + centroEntorno(pB, u, v));
          float t = 1.0f - std::sqrt(((float)x - cx) * ((float)x - cx) + ((float)y - cy) * ((float)y - cy)) / rmax;
          t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
          vW.push_back(t * t * t * (t * (6.0f * t - 15.0f) + 10.0f));   /* smootherstep, like the Hub */
          vBin.push_back((int)(salida[o] * 31.99f));
          vCelda.push_back(((y - 1) / paso) * g + (x - 1) / paso);
        }
      const float nCS = p99(vCS), nE = p99(vE), nLab = p99(vLab);
      std::vector<float> rejilla((size_t)g * g, 0.0f);
      float salMax = 0.0f;
      for (size_t i = 0; i < vD.size(); i++) {
        const float s = (0.2f * vD[i] + 0.6f * std::min(vCS[i] / nCS, 1.0f) + 0.1f * std::min(vE[i] / nE, 1.0f) +
                         0.1f * std::min(vLab[i] / nLab, 1.0f)) * vW[i];
        /* (v1.13) with the game's depth: the background out (the sky and what is far are worth exactly 0 and piled up in a
           single bin: with their floor of 0.02 they beat the subject, which with the exact depth spreads over a dozen), and
           the saliency's weight squared, so that the subject rules. MEASURED in Cyberpunk: the plane fell on the far
           asphalt (10 % of the range) with the rider, marked in orange by the saliency, coming whole out of the screen. */
        /* and only what is IN FRONT of its surroundings: the saliency measures the depth contrast, which is high on both
           sides of an edge, and the background next to the rider (farther away) kept pulling the plane back (MEASURED: 17 %
           of the range, on the asphalt behind) */
        const float wgt = delJuego ? ((vD[i] < 0.02f || vDelante[i] <= 0.0f) ? 0.0f : 0.002f + s * s)
                                   : 0.02f + s;   /* a floor: so that the histogram is never left empty */
        hist[vBin[i]] += wgt;
        total += wgt;
        rejilla[(size_t)vCelda[i]] = s;
        salMax = std::max(salMax, s);
      }
      /* for the debug view: relative to the point that weighs most, which is what decides the plane */
      salRejilla_.resize(rejilla.size());
      for (size_t i = 0; i < rejilla.size(); i++)
        salRejilla_[i] = (uint8_t)std::lround(salMax > 1e-6f ? 255.0f * rejilla[i] / salMax : 0.0f);
      salLado_ = g;
    } else {
      salRejilla_.clear(), salLado_ = 0;
      for (int y = 1; y < sz_ - 1; y++) {
        for (int x = 1; x < sz_ - 1; x++) {
          if (enBanda(x, y)) continue;
          const size_t o = (size_t)y * (size_t)sz_ + (size_t)x;
          const float gx = std::fabs(guia_[o + 1] - guia_[o - 1]) + std::fabs(guia_[o + sz_] - guia_[o - sz_]);
          float w = 0.15f + 5.0f * gx;
          if (w > 1.0f) w = 1.0f;
          const bool dentro = x >= sz_ * 2 / 10 && x < sz_ * 8 / 10 && y >= sz_ * 2 / 10 && y < sz_ * 8 / 10;
          w *= dentro ? 1.0f : 0.45f;      /* a gentle bias to the centre: a subject set apart anchors too */
          const int bin = (int)(salida[o] * 31.99f);
          hist[bin] += w;
          total += w;
        }
      }
    }
    int mejor = 0;
    for (int i = 1; i < 32; i++)
      if (hist[i] > hist[mejor]) mejor = i;
    int mediana = 31;
    if (total > 0.0f) {
      float acum = 0.0f;
      for (int i = 0; i < 32; i++) {
        acum += hist[i];
        if (acum >= 0.5f * total) { mediana = i; break; }
      }
    }
    float nuevo = ((float)(mejor > mediana ? mejor : mediana) + 0.5f) / 32.0f;
    /* with the game's, the median weighted by the saliency: the depth of the subject's body (the peak of a single bin would
       go to the part of the subject that takes most of the map, not to its centre) */
    if (delJuego && kSaliencia && total > 0.0f) nuevo = ((float)mediana + 0.5f) / 32.0f;
    /* 0.06 per estimation (the Hub's focus.iir.weight is 0.02: slower). ODYSSEYVK_FOCO_IIR or `foco_iir` in serve.conf
       change it (v0.65). */
    static const float kFocoIir = [] {
      const char *e = entornoOdyssey("ODYSSEYVK_FOCO_IIR");
      std::string s = e ? e : "";
      for (char &c : s)
        if (c == ',') c = '.';
      const float v = s.empty() ? 0.06f : (float)std::atof(s.c_str());
      return (v > 0.0f && v <= 1.0f) ? v : 0.06f;
    }();
    /* the first estimation jumps straight to the plane (v0.66): before, it started from 0.5 and took one or two seconds to
       get there, and in a loose picture the reported rest was not the picture's */
    /* Pivot (v0.66): with the screen plane ON the subject, almost everything is left behind and only the lens's inward
       budget is used (9.98 px per eye); the outward one (12.67 px) is left empty. With pivot p the plane moves back p of
       the way towards the background: the subject comes out and the background sinks, and both sides are used.
       ODYSSEYVK_PIVOTE / `pivote` in serve.conf; 0 = as before. */
    static const float kPivote = [] {
      const char *e = entornoOdyssey("ODYSSEYVK_PIVOTE");
      std::string s = e ? e : "";
      for (char &c : s)
        if (c == ',') c = '.';
      const float v = s.empty() ? 0.0f : (float)std::atof(s.c_str());
      return (v >= 0.0f && v <= 0.9f) ? v : 0.0f;
    }();
    pivote_ = kPivote;
    const bool salto = corte_ || !focoListo_;
    focoListo_ = true;
    if (salto || std::fabs(nuevo - focus_) >= 0.01f)
      focus_ += (nuevo - focus_) * (salto ? 1.0f : porTiempo(kFocoIir));
  }
  /* the 2 and 98 % quantiles of the already clean map, for the automatic Output (experimental branch): with the plane on
     the subject, the largest output that leaves at most 2 % stuck to each limit */
  {
    int h[256] = {0};
    long cuantos = 0;
    for (size_t i = 0; i < (size_t)sz_ * (size_t)sz_; i += 3) {
      if (enBanda((int)(i % (size_t)sz_), (int)(i / (size_t)sz_))) continue;
      const float v = salida[i] < 0.0f ? 0.0f : (salida[i] > 1.0f ? 1.0f : salida[i]);
      h[(int)(v * 255.99f)]++;
      cuantos++;
    }
    long acum = 0;
    int bajo = 0, alto = 255;
    bool hayBajo = false;
    for (int i = 0; i < 256; i++) {
      acum += h[i];
      if (!hayBajo && acum >= cuantos * 2 / 100) bajo = i, hayBajo = true;
      if (acum >= cuantos * 98 / 100) { alto = i; break; }
    }
    cuantilBajo_.store(((float)bajo + 0.5f) / 256.0f);
    cuantilAlto_.store(((float)alto + 0.5f) / 256.0f);
    /* (v1.68) the even plane's step, with this map's own quantiles. Not in the OEM mode: its plane is its rule's, and it leaves nothing
       behind (coming back from it, and on the first map, the share is there at once) */
    if (oemMap) {
      even_ = relief::Plane{};
      evenOffset_.store(0.0f);
    } else {
      const bool from0 = firstPlane || oemMapBefore_;
      if (from0) even_.share = balance_.load();
      evenOffset_.store(even_.follow(focusPlane(), focus_, cuantilBajo_.load(), cuantilAlto_.load(), balance_.load(), pasoEst, corte_ || from0));
    }
    oemMapBefore_ = oemMap;
  }

  /* The two planes. With hardness 0 (the usual, and what the program starts with) this block does not run even once. When
     it is raised the two groups are looked for in the already clean map, their positions are followed over time (0.08 per
     frame, at once on each shot change) and then each point is brought closer to its sheet. Following the positions and not
     taking each frame's is what keeps the seam from jittering with the network's noise; the output map is quantised here,
     before uploading it, so the shader and its limits per eye (+12.67 outwards / -9.98 inwards) do not change. */
  /* Not with the game's depth: it is exact, and bringing it closer to two sheets takes away the relief inside each group
     (`planos = 0,3` took 30 % of it). ODYSSEYVK_PLANES_GAME=1 leaves it as before */
  static const bool kPlanesGame = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_PLANES_GAME");
    return e && e[0] == '1';
  }();
  if (dureza_ > 0.0f && !oemMap && (!delJuego || kPlanesGame || gameDepthMode() != GameDepth::kNew)) {
    static char bufPl[96];
    char bufMd[40];
    const Planos visto = buscarPlanos(salida.data(), sz_ * sz_);
    if (visto.valido) {
      if (pFondo_ < 0.0f || corte_) {
        pFondo_ = visto.fondo;
        pFrente_ = visto.frente;
      } else if (std::fabs(visto.fondo - pFondo_) >= 0.004f || std::fabs(visto.frente - pFrente_) >= 0.004f) {
        pFondo_ += (visto.fondo - pFondo_) * porTiempo(0.08f);
        pFrente_ += (visto.frente - pFrente_) * porTiempo(0.08f);
      }
      if (pFrente_ - pFondo_ < 0.10f) {
        pFondo_ = visto.fondo;      /* they stuck together: take them as they are before applying */
        pFrente_ = visto.frente;
      }
      Planos seguidas;
      seguidas.valido = true;
      seguidas.fondo = pFondo_;
      seguidas.frente = pFrente_;
      fracFrente_ = aplicarPlanos(salida.data(), sz_ * sz_, seguidas, dureza_, muestras_);
    } else {
      pFondo_ = -1.0f;
      pFrente_ = -1.0f;
      fracFrente_ = 0.0f;
    }
    static const bool medirPl = entornoOdyssey("ODYSSEYVK_MEDIR") != nullptr;
    static long npl = 0;
    if (medirPl && ++npl % 30 == 1) {
      if (muestras_ >= 1)
        std::snprintf(bufMd, sizeof bufMd, " · %d muestra%s intermedia%s", muestras_,
                      muestras_ > 1 ? "s" : "", muestras_ > 1 ? "s" : "");
      else
        bufMd[0] = '\0';
      std::printf("[planos] dureza %.2f%s · %s\n", dureza_, bufMd,
                  visto.valido ? (std::snprintf(bufPl, sizeof bufPl, "atras %.2f · delante %.2f · "
                                                               "%.1f%% del cuadro por delante",
                                                pFondo_, pFrente_, 100.0f * fracFrente_), bufPl)
                               : "un solo plano claro (no se toca nada)");
    }
  }

  /* the black bars (experimental branch), on the screen plane: zero parallax, like a frame. MEASURED 26 Nov with a YouTube
     film: the network gave them 0.64-0.78 of nearness with the image at 0.20-0.35, and they floated in front of the film
     (stuck to the outer limit with Output 50 and `relieve = 2,00`). The plane is the one the weave uses (the viewer says
     it), or the automatic one. */
  /* (v1.30) With the game's depth, no: it is exact over the whole frame and there is nothing to correct. MEASURED in the
     log of 30 Nov with Stray in a dark tunnel: «bandas negras: arriba 14 % · izquierda 8 % · derecha 31 %», a third of the
     scene squashed to the screen plane with a straight cut at its border */
  if (bArr_ + bAb_ + bIz_ + bDe_ > 0 && !delJuego) {
    const float pp = planoPantalla_.load();
    const float pl = pp >= 0.0f ? pp : autoPlane();
    for (int y = 0; y < sz_; y++)
      for (int x = 0; x < sz_; x++)
        if (enBanda(x, y)) salida[(size_t)y * (size_t)sz_ + (size_t)x] = pl;
  }
  if (delJuego && juego_->flat()) {   /* (v1.43) a menu: the whole frame on the screen plane */
    const float pp = planoPantalla_.load();
    std::fill(salida.begin(), salida.end(), pp >= 0.0f ? pp : autoPlane());
    fineDepth = FineDepth{};
  }
  const auto tPlano1 = std::chrono::steady_clock::now();
  out.resize(plane);
  for (size_t i = 0; i < plane; i++) {
    const float v = salida[i] < 0.0f ? 0.0f : (salida[i] > 1.0f ? 1.0f : salida[i]);
    out[i] = (uint8_t)(v * 255.0f + 0.5f);
  }
  prev_ = out;
  /* (v1.43) the game's depth with more points, in the same scale as the map */
  fineW_ = fineH_ = 0;
  if (delJuego && fineDepth.w > 0) {
    fineW_ = fineDepth.w, fineH_ = fineDepth.h;
    fine_.resize(fineDepth.v.size());
#pragma omp parallel for schedule(static)
    for (long i = 0; i < (long)fine_.size(); i++) {
      const float v = (fineDepth.v[(size_t)i] - loS_) * inv;
      fine_[(size_t)i] = !(v > 0.0f) ? 0 : v >= 1.0f ? 255 : (uint8_t)(v * 255.0f + 0.5f);
    }
  }
  if (cameraShift) {
    depth_prediction::shiftRows(out, sz_, sz_, cameraShift);
    if (fineW_ > 0) depth_prediction::shiftRows(fine_, fineW_, fineH_, int(std::lround(double(cameraShift) * fineW_ / sz_)));
  }
  guiaAntes_ = guia_;          /* this estimation's image: with it the next one sees what moved */
  const auto tfin = std::chrono::steady_clock::now();
  ms_ = std::chrono::duration<double, std::milli>(tfin - t0).count();
  msRed_ = std::chrono::duration<double, std::milli>(tRed1 - tRed0).count();
  msPost_ = std::chrono::duration<double, std::milli>(tfin - tRed1).count();
  msIir_ = std::chrono::duration<double, std::milli>(tFiltro0 - tRed1).count();
  msFilt_ = std::chrono::duration<double, std::milli>(tPlano0 - tFiltro0).count();
  msPlano_ = std::chrono::duration<double, std::milli>(tPlano1 - tPlano0).count();
  msSubida_ = std::chrono::duration<double, std::milli>(tfin - tPlano1).count();
  /* ODYSSEYVK_MEDIR=1 shows how the frame's time is split without sitting in front of the panel: it is needed to decide
     whether lowering the disparity canvas is worth it (theirs works the map at 384x160) or whether the network rules and
     the rest does not matter. */
  static const bool medir = entornoOdyssey("ODYSSEYVK_MEDIR") != nullptr;
  static long nmed = 0;
  if (medir && ++nmed % 30 == 1)
    std::printf("[medir] mapa %d x %d por %s · red %.1f · suavizado %.1f · limpiar y dilatar %.1f · "
                "plano de apoyo %.1f · subir %.1f ms · total %.1f ms\n",
                sz_, sz_, dev_.c_str(), msRed_, msIir_, msFilt_, msPlano_, msSubida_, ms_);
  return true;
#else
  (void)rgba, (void)w, (void)h, (void)out, (void)capture;
  if (err) *err = "sin ONNX Runtime";
  return false;
#endif
}

/* ---------------- signs and subtitles: rest the text on the screen ---------------- It is needed because the depth network
   does not know that a subtitle is a drawing stuck to the screen: it sees a high-contrast patch of text and gives it the
   background's depth (or brings it out), and that is where the sliding appears. The lever is pure geometry: a point with a
   shift of 12 px per eye lies ~2 cm from the panel and sweeps ~30 px on the screen when the head moves 15 cm. Putting those
   areas on the rest plane the shift comes out zero, the text stays where it is and besides it reads better, because it is
   no longer mismatched between the eyes.

   The thresholds go in units of the map (518 x 518), not of the screen: at that scale a subtitle line measures 6 to 14
   points and the stroke 2 or 3. ODYSSEYVK_TEXTO_CONTRASTE and ODYSSEYVK_TEXTO_FINO serve to compare on the panel without
   rebuilding. */
float anclarTexto(const uint8_t *rgba, int w, int h, std::vector<uint8_t> &mapa, float plano,
                  int celdaPx, std::vector<uint8_t> *mascara, int *cwOut, int *chOut,
                  MemoriaTexto *memoria, bool juego, bool flat) {
  int alone = 0;
  auto pageSeenAlone = [&]() -> int & { return alone; };
  if (!rgba || w < 32 || h < 32 || mapa.size() != (size_t)w * (size_t)h)
    return 0.0f;
  static const float kContraste = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_TEXTO_CONTRASTE");
    return e ? (float)std::atof(e) : 55.0f;
  }();
  static const float kFino = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_TEXTO_FINO");
    return e ? (float)std::atof(e) : 0.26f;
  }();
  const float kDensidad = 0.13f;      // part of the cell that is edges
  const float kDensidadMax = 0.65f;   // ...but without filling the cell: that is texture, not letters
  const float kLlano = 0.25f;         // and around it smooth background has to be left (what neither
                                      // a cloth nor a thicket have: there is not one clear gap there)
  const float kTrazoMin = 0.10f;      // the stroke has to be thin...
  const float kTrazoMax = 0.70f;      // ...and leave room for the background
  const int celda = celdaPx < 4 ? 4 : (celdaPx > 16 ? 16 : celdaPx);
  const int cw = (w + celda - 1) / celda, ch = (h + celda - 1) / celda;
  if (cwOut) *cwOut = cw;
  if (chOut) *chOut = ch;

  /* gradient and second order of the whole picture: text is the only thing that has strong edges and at the same time fast
     alternation in both directions */
  std::vector<float> lum((size_t)w * h), gx((size_t)w * h), gy((size_t)w * h), lp((size_t)w * h);
  for (int y = 0; y < h; y++) {
    const uint8_t *p = rgba + ((size_t)y * w) * 4;
    for (int x = 0; x < w; x++)
      lum[(size_t)y * w + x] = 0.299f * p[x * 4] + 0.587f * p[x * 4 + 1] + 0.114f * p[x * 4 + 2];
  }
  for (int y = 0; y < h; y++) {
    const int yu = y > 0 ? y - 1 : 0, yd = y + 1 < h ? y + 1 : h - 1;
    for (int x = 0; x < w; x++) {
      const int xl = x > 0 ? x - 1 : 0, xr = x + 1 < w ? x + 1 : w - 1;
      const size_t i = (size_t)y * w + x;
      const float c = lum[i], d = lum[(size_t)y * w + xr], e = lum[(size_t)y * w + xl];
      const float u = lum[(size_t)yu * w + x], b = lum[(size_t)yd * w + x];
      gx[i] = d - e;
      gy[i] = b - u;
      lp[i] = std::fabs(4.0f * c - d - e - u - b);
    }
  }

  /* Each cell's measures. Nothing is decided yet: the decision also looks at the neighbourhood, which is where one sees
     whether the detail stands alone on smooth background (a sign) or fills everything (a cloth, a thicket, gravel). */
  const size_t celdas = (size_t)cw * ch;
  std::vector<float> cont(celdas, 0.0f), dens(celdas, 0.0f), llan(celdas, 0.0f), fina(celdas, 0.0f),
      traz(celdas, 0.0f), dark(celdas, 0.0f), light(celdas, 0.0f);
  /* still: the cell's strokes are where they were in the previous map (see MemoriaTexto) */
  static const bool kConMemoria = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_TEXTO_MEMORIA");
    return !(e && e[0] == '0');
  }();
  if (!kConMemoria) memoria = nullptr;
  const bool hayAnterior = memoria && memoria->w == w && memoria->h == h && memoria->lum.size() == lum.size();
  const float *antes = hayAnterior ? memoria->lum.data() : nullptr;
  std::vector<uint8_t> quieta(celdas, 0);
  for (int cy = 0; cy < ch; cy++) {
    const int y0 = cy * celda, y1 = std::min(h, y0 + celda);
    for (int cx = 0; cx < cw; cx++) {
      const int x0 = cx * celda, x1 = std::min(w, x0 + celda);
      float sL = 0.0f, mn = 1e9f, mx = -1e9f;
      int n = 0;
      for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
          const size_t i = (size_t)y * w + x;
          sL += lp[i];
          const float c = lum[i];
          if (c < mn) mn = c;
          if (c > mx) mx = c;
          n++;
        }
      if (n < 4)
        continue;
      const float contraste = mx - mn;
      /* The edge thresholds are referred to the cell's contrast, but with a floor and a ceiling: a smooth cell has to count
         as smooth, and otherwise a sign's clear neighbour does not add up and the detector does not recognise it. */
      const float umbral = std::max(24.0f, 0.32f * contraste);
      const float flojo = std::min(14.0f, std::max(2.0f, 0.12f * contraste));
      int densos = 0, claros = 0, llanos = 0;
      float movido = 0.0f;   /* how much the stroke points changed since the previous map */
      for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
          const size_t i = (size_t)y * w + x;
          const float g = std::fabs(gx[i]) + std::fabs(gy[i]);
          if (g > umbral) {
            densos++;
            if (antes) movido += std::fabs(lum[i] - antes[i]);
          }
          if (g < flojo)
            llanos++;
          if (lum[i] > 0.5f * (mn + mx))
            claros++;
        }
      const size_t q = (size_t)cy * cw + cx;
      /* Still = the strokes changed less than 12 % of the contrast (with a floor of 6 levels because of video compression).
         A texture that shifts 0.3 map points already changes 20 %. */
      if (antes && densos >= 4 && movido / (float)densos <= std::max(6.0f, 0.12f * contraste)) quieta[q] = 1;
      cont[q] = contraste;
      dens[q] = (float)densos / (float)n;
      llan[q] = (float)llanos / (float)n;
      fina[q] = (sL / (float)n) / std::max(24.0f, contraste);
      traz[q] = (float)claros / (float)n;
      dark[q] = mn, light[q] = mx;
    }
  }

  /* Average of the neighbourhood (3 x 3 cells, some 24 map points). A subtitle leaves clear parts around and a textured
     background does not: that is where they separate, measuring cell by cell they cannot be separated because both have the
     same contrast and the same edges. */
  std::vector<float> vDens(celdas, 0.0f), vLlan(celdas, 0.0f), vFina(celdas, 0.0f),
      vTraz(celdas, 0.0f);
  for (size_t q = 0; q < celdas; q++) {
    const int cy = (int)(q / cw), cx = (int)(q % cw);
    float sD = 0.0f, sL2 = 0.0f, sF = 0.0f, sT = 0.0f;
    int n = 0;
    for (int dy = -1; dy <= 1; dy++)
      for (int dx = -1; dx <= 1; dx++) {
        const int yy = cy + dy, xx = cx + dx;
        if (yy < 0 || yy >= ch || xx < 0 || xx >= cw)
          continue;
        const size_t r = (size_t)yy * cw + xx;
        sD += dens[r], sL2 += llan[r], sF += fina[r], sT += traz[r];
        n++;
      }
    vDens[q] = sD / (float)n, vLlan[q] = sL2 / (float)n, vFina[q] = sF / (float)n,
    vTraz[q] = sT / (float)n;
  }

  /* And now the decision. In the bottom band (subtitles) and in the top one (tickers and clocks) the thresholds are
     lowered, which is where almost all the text of a video lives. */
  std::vector<float> peso(celdas, 0.0f);
  for (size_t q = 0; q < celdas; q++) {
    const int cy = (int)(q / cw);
    const float centro = (cy + 0.5f) / (float)ch;
    const float banda = (centro > 0.76f || centro < 0.12f) ? 0.80f : 1.0f;
    if (cont[q] < kContraste * banda)
      continue;
    if (dens[q] < kDensidad * banda || dens[q] > kDensidadMax)
      continue;
    /* the detail's fineness is looked at cell by cell (it is the stroke's sign), and what is measured in the neighbourhood
       is whether there is clear background around: in a band of solid colour the fineness's neighbourhood average falls and
       the sign would be lost */
    if (vLlan[q] < kLlano || fina[q] < kFino * banda || vTraz[q] < kTrazoMin || vTraz[q] > kTrazoMax)
      continue;
    peso[q] = 1.0f;
  }

  /* (v1.43) A PAGE: a document, a web page or a slide that takes up the frame. The rules below leave text in the middle of the
     frame alone (there it is usually a T-shirt or a façade), and a page came out with each line at the depth of its place:
     Rodolfo, in the performance mode over a web page, «el texto no se deberia separar en varios planos, el paralax se pone
     raro». What tells a page from a texture: many marked cells over ONE background. Each marked cell has a background level
     (its lighter or its darker tone, whichever fills more of it); on a page almost all have the same one, and on foliage,
     gravel or a city they do not. The box of those cells, seen in two maps in a row, rests whole on the screen plane */
  struct Page { int x0 = 0, y0 = 0, x1 = -1, y1 = -1; bool yes = false; } page;
  float pageWeight = 0.0f;
  if (!juego) {
    /* two kinds of paper: light with dark letters (the marked cells share their lightest tone) or dark with light ones (their
       darkest). The kind that brings more of them together rules */
    std::vector<size_t> marked;
    for (size_t q = 0; q < celdas; q++)
      if (peso[q] > 0.0f) marked.push_back(q);
    int best = 0, bestN = -1;
    bool paperLight = true;
    for (int kind = 0; kind < 2; kind++) {
      std::vector<int> hist(64, 0);
      for (size_t q : marked) hist[(size_t)std::max(0, std::min(63, (int)((kind ? dark[q] : light[q]) / 4.0f)))]++;
      for (int k = 0; k < 64; k++) {
        int sum = 0;
        for (int j = std::max(0, k - 3); j <= std::min(63, k + 3); j++) sum += hist[(size_t)j];
        if (sum > bestN) bestN = sum, best = k, paperLight = kind == 0;
      }
    }
    const float cover = (float)marked.size() / (float)celdas;
    const float same = marked.empty() ? 0.0f : (float)bestN / (float)marked.size();
    /* not over black: a night city is lights over one background too. MEASURED: a page 7.2 % and 80 %, the settings panel 6.2
       and 92; a microphone 4.6 and 63, Raji 9.8 and 41, the portraits 6.1 and 52 */
    /* and in lines: rows of cells with a run of 10 or more (two cells of gap forgiven). A microphone over a white wall has
       its one background too, and 5 such rows at most; the page, 9 to 18 */
    int lines = 0;
    for (int cy = 0; cy < ch; cy++) {
      int run = 0, gap = 0, longest = 0;
      for (int cx = 0; cx < cw; cx++) {
        if (peso[(size_t)cy * cw + cx] > 0.0f) run += 1 + gap, gap = 0, longest = std::max(longest, run);
        else if (run > 0 && ++gap > 2) run = gap = 0;
      }
      lines += longest >= 10;
    }
    /* how much of the frame is really plain (a drawn graphic) */
    size_t plain = 0;
    for (size_t q = 0; q < celdas; q++) plain += light[q] - dark[q] <= 10.0f;
    const float plainShare = (float)plain / (float)celdas;
    /* (v1.46) A DARK SLIDE: a chart, a dark web page, the credits. The rule above asks for a background that is not black and
       for 8 lines, and a chart on near black with a title, four labels and a subtitle has neither: some labels went to the
       plane and the rest stayed at the height of the floor, the text came out double and the bars bent where the plane's box
       ended (Rodolfo, in the performance mode: the right column went to the other side). What tells it from a night is the
       plain drawing: MEASURED in 518 x 518, with the noise of a video added, slides 79-90 % of cells without detail, a night
       city 57, a face over black 82 (but 1 % of text). Only in the performance mode, where the depth is not measured */
    const bool slide = flat && cover >= 0.045f && same >= 0.85f && lines >= 4 && plainShare >= 0.72f;
    const bool looks = slide || (cover >= 0.03f && same >= 0.74f && best >= 6 && lines >= 8);
    int &seen = memoria ? memoria->pageSeen : pageSeenAlone();
    seen = looks ? std::min(6, seen + 1) : std::max(0, seen - 2);
    if (std::getenv("ODYSSEYVK_DEPURA_PAGINA"))
      std::fprintf(stderr, "[page] cover %.1f %% · same background %.0f %% (%s %d) · lines %d · plain %.0f %% · seen %d\n", 100.0f * cover, 100.0f * same, paperLight ? "light" : "dark", best * 4, lines, 100.0f * plainShare, seen);
    if (looks) {
      std::vector<int> xs, ys;
      for (size_t q : marked)
        if (std::abs((int)((paperLight ? light[q] : dark[q]) / 4.0f) - best) <= 3) xs.push_back((int)(q % cw)), ys.push_back((int)(q / cw));
      std::sort(xs.begin(), xs.end()), std::sort(ys.begin(), ys.end());
      const size_t lo = xs.size() / 100, hi = xs.size() - 1 - xs.size() / 100;
      page = {std::max(0, xs[lo] - 3), std::max(0, ys[lo] - 3), std::min(cw - 1, xs[hi] + 3), std::min(ch - 1, ys[hi] + 3), true};
      /* in the performance mode nothing is measured: over half the frame, the whole frame, without a seam */
      if (slide || (flat && (page.x1 - page.x0 + 1) * (page.y1 - page.y0 + 1) >= (int)celdas * 2 / 5)) page = {0, 0, cw - 1, ch - 1, true};
      if (memoria) memoria->page[0] = page.x0, memoria->page[1] = page.y0, memoria->page[2] = page.x1, memoria->page[3] = page.y1;
    } else if (memoria && seen > 0) {
      page = {memoria->page[0], memoria->page[1], memoria->page[2], memoria->page[3], true};   /* it leaves little by little */
    }
    /* it comes in over some four maps: at once, the page would jump */
    pageWeight = !memoria ? 1.0f : std::max(0.0f, std::min(1.0f, (float)(seen - 1) / 3.0f));
  }

  /* Shape (v0.60). Cell by cell, the face (glasses, nose, mouth) and a microphone's grille pass all the filters above:
     fine, high-contrast detail with smooth background next to it. Measured on a real frame (`texto-detect` on
     /tmp/rampa-chico.ppm, 25 Nov): the face came out marked in a column 3-4 cells wide by 18 high and the microphone in a
     block of ~9 x 16, and both were squashed against the screen, with cell steps (8 map points = 33 screen px) at their
     borders. A sign, on the other hand, is a wide low strip: even with two or three lines it does not go past ~10 cells
     high (80 map points, 15 % of the frame). The cell that stays is the one whose horizontal run (marked ones in a row,
     forgiving one gap) measures at least kRachaMin and which, besides, is twice as wide as its vertical run or does not go
     past kAltoMax high. (With "twice as wide" alone the short stretches of a two-line subtitle were lost: measured in
     pruebas-texto/t1.) ODYSSEYVK_TEXTO_RACHA changes kRachaMin (0 = without a shape filter). */
  const int kAltoMax = 10;
  static const int kRachaMin = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_TEXTO_RACHA");
    return e ? std::atoi(e) : 4;   /* 4: a sweep of 3..6 with the real frame and pruebas-texto (see CAMBIOS v0.60) */
  }();
  if (kRachaMin > 0) {
    auto marcada = [&](int x, int y) {
      return x >= 0 && x < cw && y >= 0 && y < ch && peso[(size_t)y * cw + x] > 0.0f;
    };
    /* length of the run that goes through (x, y) in the direction (dx, dy), forgiving one-cell gaps */
    auto racha = [&](int x, int y, int dx, int dy) {
      int n = 1;
      for (int s = -1; s <= 1; s += 2) {
        int cx = x, cy = y;
        for (;;) {
          const int nx = cx + s * dx, ny = cy + s * dy;
          if (marcada(nx, ny)) { cx = nx; cy = ny; n++; continue; }
          if (marcada(nx + s * dx, ny + s * dy)) { cx = nx + s * dx; cy = ny + s * dy; n += 2; continue; }
          break;
        }
      }
      return n;
    };
    /* (v1.13) In the middle of the frame, only a real line; and in the bands, lower blocks. MEASURED with Cyberpunk's dump
       (third person on a motorbike, a city with signs): 23.2 % of the frame was rested, 16.9 % outside the bands (façades,
       the railing, the rider's torso) and the rider and the bike came out in flat strips. In the bench of photos
       (`texto-detect --sequence`, each one still for 4 maps) everything marked in the middle was false: a T-shirt's print,
       a microphone, a guitar's neck; real subtitles fall in the bands. In the middle: a BLOCK (the marked cells that touch,
       forgiving one gap cell between words) stays if its box is a line: 3 rows at most, 6 columns or more and twice as wide
       as high (cell by cell was not enough: inside a large blob, the cells of its thin border passed for a line). And if
       even so it goes past 2 % of the frame, it is a world with detail and not signs: nothing in the middle. In the bands,
       the usual rule cell by cell and then, by blocks, those of more than 6 rows out (two subtitle lines with their gap
       fit; the blobs of a city's signs and a guitar's whole neck do not). */
    const int kAltoBanda = 6;
    auto enBanda = [&](int cy) {
      const float centro = ((float)cy + 0.5f) / (float)ch;
      return centro > 0.76f || centro < 0.12f;
    };
    std::vector<float> forma(celdas, 0.0f);
    for (int cy = 0; cy < ch; cy++) {
      if (!enBanda(cy)) continue;
      for (int cx = 0; cx < cw; cx++) {
        if (!marcada(cx, cy)) continue;
        const int h = racha(cx, cy, 1, 0), v = racha(cx, cy, 0, 1);
        /* the usual one (up to kAltoMax): with 6 here, a guitar's neck came out in loose pieces, each one low, and no
           longer formed the long line the strings' veto looks at */
        if (h >= kRachaMin && (h >= 2 * v || v <= kAltoMax)) forma[(size_t)cy * cw + cx] = 1.0f;
      }
    }
    /* the blocks of `fuente` (in the middle or in the bands, without mixing): each one with its box */
    struct Bloque { int x0, y0, x1, y1; std::vector<size_t> celdas; };
    auto bloques = [&](const std::vector<float> &fuente, bool deBanda) {
      std::vector<Bloque> lista;
      std::vector<uint8_t> visto(celdas, 0);
      for (size_t q0 = 0; q0 < celdas; q0++) {
        if (visto[q0] || fuente[q0] <= 0.0f || enBanda((int)(q0 / cw)) != deBanda) continue;
        Bloque b{(int)(q0 % cw), (int)(q0 / cw), (int)(q0 % cw), (int)(q0 / cw), {}};
        std::vector<size_t> pila{q0};
        visto[q0] = 1;
        while (!pila.empty()) {
          const size_t q = pila.back();
          pila.pop_back();
          b.celdas.push_back(q);
          const int x = (int)(q % cw), y = (int)(q / cw);
          b.x0 = std::min(b.x0, x), b.x1 = std::max(b.x1, x), b.y0 = std::min(b.y0, y), b.y1 = std::max(b.y1, y);
          for (int dy = -1; dy <= 1; dy++)
            for (int dx = -2; dx <= 2; dx++) {
              if ((dx == -2 || dx == 2) && dy != 0) continue;   /* the gap between words, only sideways */
              const int nx = x + dx, ny = y + dy;
              if (nx < 0 || nx >= cw || ny < 0 || ny >= ch) continue;
              const size_t r = (size_t)ny * cw + nx;
              if (visto[r] || fuente[r] <= 0.0f || enBanda(ny) != deBanda) continue;
              visto[r] = 1;
              pila.push_back(r);
            }
        }
        lista.push_back(std::move(b));
      }
      return lista;
    };
    /* the tall block goes away with two cells of margin, like the strings' veto (the loose marks of its border belong to
       the same object: without the margin, in the guitar video pieces of the neck were left, 0.9 % of the frame; with it,
       0.6 %, and 0.4 % before 1.13), and goes into the veto's memory so that it does not come back in the next map if it
       comes out split */
    std::vector<uint8_t> fuera(celdas, 0);
    for (const Bloque &b : bloques(forma, true))
      if (b.y1 - b.y0 + 1 > kAltoBanda)
        for (int fy = std::max(0, b.y0 - 2); fy <= std::min(ch - 1, b.y1 + 2); fy++)
          for (int fx = std::max(0, b.x0 - 2); fx <= std::min(cw - 1, b.x1 + 2); fx++) fuera[(size_t)fy * cw + fx] = 1;
    if (memoria && memoria->veto.size() != celdas) memoria->veto.assign(celdas, 0.0f);
    for (size_t q = 0; q < celdas; q++)
      if (fuera[q] && enBanda((int)(q / cw))) {
        forma[q] = 0.0f;
        if (memoria) memoria->veto[q] = 1.0f;
      }
    /* In a game (v1.13), in the bands only what goes in a long line. MEASURED in Cyberpunk: the rider's motorbike, centred
       at the bottom, was left as a block of 13 x 4 cells, the shape of a short subtitle, and was rested in strips on the
       screen. A game's subtitles are sentences: in each row of the band the run of 16 cells or more is valid (a quarter of
       the width), forgiving gaps of 4 like the filling of the lines below (the detector takes the subtitle out in patches,
       a word or half a thick letter), and the row above and the one below that run (the top of the letters and the
       descenders). With boxes it was no use: the subtitle at the bottom touched the drum above and the box came out too
       tall. A very short one («No.») is left without rest, which is much less bad than splitting the character. */
    if (juego) {
      std::vector<uint8_t> largo(celdas, 0);
      for (int cy = 0; cy < ch; cy++) {
        if (!enBanda(cy)) continue;
        int cx = 0;
        while (cx < cw) {
          if (forma[(size_t)cy * cw + cx] <= 0.0f) { cx++; continue; }
          int a = cx, b = cx, hueco = 0;
          for (int x = cx + 1; x < cw; x++) {
            if (forma[(size_t)cy * cw + x] > 0.0f) { b = x; hueco = 0; }
            else if (++hueco > 4) break;
          }
          if (b - a + 1 >= 16)
            for (int x = a; x <= b; x++) largo[(size_t)cy * cw + x] = 1;
          cx = b + 1;
        }
      }
      for (int cy = 0; cy < ch; cy++) {
        if (!enBanda(cy)) continue;
        for (int cx = 0; cx < cw; cx++) {
          const size_t q = (size_t)cy * cw + cx;
          if (forma[q] <= 0.0f) continue;
          const bool cerca = largo[q] || (cy > 0 && largo[q - cw]) || (cy + 1 < ch && largo[q + cw]);
          if (!cerca) forma[q] = 0.0f;
        }
      }
    }
    std::vector<size_t> deMedio;
    for (const Bloque &b : bloques(peso, false)) {
      const int ancho = b.x1 - b.x0 + 1, alto = b.y1 - b.y0 + 1;
      if (alto <= 3 && ancho >= 6 && ancho >= 2 * alto) deMedio.insert(deMedio.end(), b.celdas.begin(), b.celdas.end());
    }
    if ((float)deMedio.size() <= 0.02f * (float)celdas)
      for (size_t q : deMedio) forma[q] = 1.0f;
    peso.swap(forma);
  }

  /* Memory (v0.74, see MemoriaTexto). The cell is taken as a sign in this map if the detector marks it AND its strokes are
     still; with that, a low pass (0.5 per map) with hysteresis: it goes in on passing 0.7 (two maps in a row), goes out on
     falling below 0.3 (two in a row without being seen), and in the bottom band it goes in at the first. A session's first
     map rests nothing: there is no previous one to compare with. ODYSSEYVK_TEXTO_MEMORIA=0 goes back to deciding each map
     from scratch. */
  if (memoria) {
    if (memoria->cw != cw || memoria->ch != ch) {
      memoria->cw = cw;
      memoria->ch = ch;
      memoria->confianza.assign(celdas, 0.0f);
      memoria->puesta.assign(celdas, 0);
    }
    /* the shape was decided with all the marked ones; stillness is looked at in the cell and its neighbours, as a glyph
       falls between two cells and the run forgives gaps */
    for (size_t q = 0; q < celdas; q++) {
      const int cy = (int)(q / cw), cx = (int)(q % cw);
      bool visto = false;
      if (peso[q] > 0.0f) {
        int quietas = 0, marcadas = 0;
        for (int dy = -1; dy <= 1; dy++)
          for (int dx = -1; dx <= 1; dx++) {
            const int yy = cy + dy, xx = cx + dx;
            if (yy < 0 || yy >= ch || xx < 0 || xx >= cw) continue;
            const size_t r = (size_t)yy * cw + xx;
            if (peso[r] > 0.0f) {
              marcadas++;
              if (quieta[r]) quietas++;
            }
          }
        visto = quieta[q] && 2 * quietas > marcadas;
      }
      const float centro = ((float)cy + 0.5f) / (float)ch;
      float &c = memoria->confianza[q];
      uint8_t &puesta = memoria->puesta[q];
      /* subtitle: at the first still map, but only in a cell that was clean (a new line). The one just released that is
         marked again is a doubtful one: let it queue. */
      if (visto && centro > 0.76f && !puesta && c < 0.1f) c = 1.0f;
      else c += 0.5f * ((visto ? 1.0f : 0.0f) - c);
      if (!puesta && c >= 0.7f) puesta = 1;
      else if (puesta && c <= 0.3f) puesta = 0;
    }
    for (size_t q = 0; q < celdas; q++) peso[q] = memoria->puesta[q] ? 1.0f : 0.0f;
    memoria->lum = lum;   /* for the coming map */
    memoria->w = w;
    memoria->h = h;
  }

  /* Subtitles in one piece (experimental branch, 26 Nov). Cell by cell, a subtitle of thick letters with an outline comes
     out in patches: many cells are discarded because of «density» (the letter and its outline fill the cell with edges,
     like a texture) or because there is no smooth background next to them, and those cells' letters are left half rested:
     half way between the screen and the depth of what is behind. MEASURED with a yellow outlined subtitle over the laptop's
     frame: the end that passes in front of the laptop came out with -9, -16 and -25 px between the eyes and the rest at 0
     («los tuerce», Rodolfo). Here, in the bottom band and in the top one, each long line (a run of at least 10 cells,
     forgiving gaps of 4: the cells discarded because of density leave gaps of up to 3, and the space between words measures
     less than one) is rested WHOLE: the rectangle from its first to its last cell, with one cell of margin around (the
     descenders fall in the row below, and the last letter usually falls in a cell the line did not mark). Consecutive
     overlapping lines go together (jumping up to two rows without a run), up to kAltoMax rows. What is short (a print, a
     logo) stays as it was. */
  {
    const int kLargo = 10;
    std::vector<int> ini((size_t)ch, -1), fin((size_t)ch, -1);
    for (int cy = 0; cy < ch; cy++) {
      const float centro = ((float)cy + 0.5f) / (float)ch;
      if (!(centro > 0.76f || centro < 0.12f)) continue;
      int mejorIni = -1, mejorFin = -1, cx = 0;
      while (cx < cw) {
        if (peso[(size_t)cy * cw + cx] <= 0.0f) { cx++; continue; }
        int a = cx, b = cx, hueco = 0;
        for (int x = cx + 1; x < cw; x++) {
          if (peso[(size_t)cy * cw + x] > 0.0f) { b = x; hueco = 0; }
          else if (++hueco > 4) break;
        }
        if (mejorIni < 0 || b - a > mejorFin - mejorIni) { mejorIni = a; mejorFin = b; }
        cx = b + 1;
      }
      if (mejorIni >= 0 && mejorFin - mejorIni + 1 >= kLargo) { ini[(size_t)cy] = mejorIni; fin[(size_t)cy] = mejorFin; }
    }
    std::vector<float> lleno = peso;
    struct Caja { int y0, y1, x0, x1; };
    std::vector<Caja> vetadas;
    int cy = 0;
    while (cy < ch) {
      if (ini[(size_t)cy] < 0) { cy++; continue; }
      int y1 = cy, x0 = ini[(size_t)cy], x1 = fin[(size_t)cy];
      for (int y = cy + 1; y < ch; y++) {
        int yy = y;
        /* it forgives up to two rows: in the centre of thick letters almost all the cells are discarded because of density
           and no long run comes out there */
        while (ini[(size_t)yy] < 0 && yy + 1 < ch && yy - y < 2) yy++;
        if (ini[(size_t)yy] < 0 || ini[(size_t)yy] > x1 || fin[(size_t)yy] < x0) break;
        x0 = std::min(x0, ini[(size_t)yy]);
        x1 = std::max(x1, fin[(size_t)yy]);
        y1 = yy;
        y = yy;
      }
      /* a line of a single row of cells has to be very long: the loose ones of 12 that came out in frames without text (a
         drum, a violin's neck) were just that, loose */
      const bool vale = y1 - cy + 1 <= kAltoMax && (y1 > cy || x1 - x0 + 1 >= 18);
      /* Slanted is not text (v1.12). A guitar's neck crossing the bottom of the frame (strings and frets: thin, light and
         still lines over dark wood) passes cell by cell for letters, and was rested in pieces on the screen: the fret that
         crossed a piece's edge came out split in two («Y») on Rodolfo's panel. A subtitle line is horizontal: each row's
         run centre does not move (MEASURED in three subtitles: almost zero slope even if the detection comes out in
         patches); the neck goes diagonally (MEASURED: the run shifts 2.2 cells per row). If the centre shifts more than one
         cell per row, the block is not text: its rest is removed, with two cells of margin (the loose marks of its border
         belong to the same neck). */
      float sy = 0.0f, sc = 0.0f, syy = 0.0f, syc = 0.0f;
      int filas = 0;
      for (int y = cy; y <= y1; y++)
        if (ini[(size_t)y] >= 0) {
          const float c = 0.5f * (float)(ini[(size_t)y] + fin[(size_t)y]);
          sy += (float)y, sc += c, syy += (float)y * (float)y, syc += (float)y * c;
          filas++;
        }
      const float den = (float)filas * syy - sy * sy;
      const float pendiente = (filas >= 3 && den > 0.0f) ? ((float)filas * syc - sy * sc) / den : 0.0f;
      bool inclinado = std::fabs(pendiente) > 1.0f;
      /* And centred: a subtitle goes centred in the frame. The neck may come out split into two blocks (on each side of the
         hand) and each one, on its own, is horizontal; the one on one side lies far from the centre (MEASURED in Rodolfo's
         video: the block on the right, 35 % from the centre; the three subtitles, less than 10 %). The one that is not
         centred is not filled: it stays as the detector left it, cell by cell, as before 1.12. */
      const bool centrado = std::fabs(0.5f * (float)(x0 + x1) - 0.5f * (float)(cw - 1)) <= 0.15f * (float)cw;
      /* And without strings. With the neck split by the hand, one side's piece comes out horizontal and centred, and the
         signs' rest came in and out of the neck from one second to the next (0..10 % of the frame in the log): the frets
         changed separation. What gives it away are the strings: in the small image (518) each one is a light ridge of 1-2
         points over the wood (10 to 50 levels above), straight and almost horizontal, that crosses the block without
         breaking. In a line of text the horizontal strokes break at each letter. Straight lines from -12 to +12 degrees are
         looked for where the point is lighter than those two rows above and below (ridge >= 12 levels, with one row of
         margin) that run without breaks of more than 3 points along 60 % of the block (and 60 points); with 3 or more, they
         are strings and the block is not text. */
      int cuerdas = 0;
      if (!inclinado) {
        const int xa = x0 * celda, xb = std::min(w, (x1 + 1) * celda);
        const int ya = std::max(2, cy * celda - celda), yb = std::min(h - 2, (y1 + 1) * celda + celda);
        const int largo = std::max(60, (int)(0.6f * (float)(xb - xa)));
        auto cresta = [&](int x, int y) {
          if (y < 2 || y >= h - 2) return 0.0f;
          const float c = lum[(size_t)y * w + x];
          return c - 0.5f * (lum[(size_t)(y - 2) * w + x] + lum[(size_t)(y + 2) * w + x]);
        };
        if (xb - xa >= largo) {
          for (int ang = -12; ang <= 12; ang += 2) {
            const float t = std::tan((float)ang * 3.14159265f / 180.0f);
            int cuenta = 0, ultima = -100;
            const int sube = (int)std::ceil(std::fabs(t) * (float)(xb - xa));
            for (int y0 = ya - sube; y0 < yb + sube; y0++) {
              int corrida = 0, mejor = 0, hueco = 0;
              for (int x = xa; x < xb; x++) {
                const int y = y0 + (int)std::lround(t * (float)(x - xa));
                const bool hay = std::max(cresta(x, y), std::max(cresta(x, y - 1), cresta(x, y + 1))) >= 12.0f;
                if (hay) { corrida += 1 + hueco; hueco = 0; }
                else if (corrida > 0 && ++hueco <= 3) {}
                else { corrida = 0; hueco = 0; }
                mejor = std::max(mejor, corrida);
              }
              if (mejor >= largo) {
                if (y0 - ultima > 3) cuenta++;
                ultima = y0;
              }
            }
            cuerdas = std::max(cuerdas, cuenta);
          }
        }
        if (cuerdas >= 3) inclinado = true;
      }
      static const bool kDepura = std::getenv("ODYSSEYVK_DEPURA_RENGLON") != nullptr;   /* workshop */
      if (kDepura)
        std::fprintf(stderr, "[renglon] filas %d..%d columnas %d..%d pendiente %.2f cuerdas %d%s\n", cy, y1, x0, x1, pendiente,
                     cuerdas, inclinado ? " (no es texto: fuera)" : (!centrado ? " (sin centrar)" : (vale ? "" : " (no vale)")));
      if (inclinado) {
        vetadas.push_back({std::max(0, cy - 2), std::min(ch - 1, y1 + 2), std::max(0, x0 - 2), std::min(cw - 1, x1 + 2)});
        for (int fy = std::max(0, cy - 2); fy <= std::min(ch - 1, y1 + 2); fy++)
          for (int fx = std::max(0, x0 - 2); fx <= std::min(cw - 1, x1 + 2); fx++) lleno[(size_t)fy * cw + fx] = 0.0f;
      } else if (vale && centrado) {
        for (int fy = std::max(0, cy - 1); fy <= std::min(ch - 1, y1 + 1); fy++)
          for (int fx = std::max(0, x0 - 1); fx <= std::min(cw - 1, x1 + 1); fx++) lleno[(size_t)fy * cw + fx] = 1.0f;
      }
      cy = y1 + 1;
    }
    /* The veto's memory (v1.12). In motion one map in which the hand covers strings is enough for that piece of neck to
       pass for text again and be rested on the screen, and to be released in the next: the frets flickered between two
       separations. MEASURED with 20 s of Rodolfo's video at 6 maps per second (`texto-detect --sequence`): without memory,
       22 of 120 maps with more than 2 % rested and 10 jumps of more than 3 points between consecutive maps. What once came
       out as strings is still vetoed while its mark does not fall below 0.25: it wears off 5 % per map (some 4.5 s at 6
       maps per second). */
    if (memoria) {
      if (memoria->veto.size() != celdas) memoria->veto.assign(celdas, 0.0f);
      for (float &v : memoria->veto) v *= 0.95f;
      for (const Caja &c : vetadas)
        for (int fy = c.y0; fy <= c.y1; fy++)
          for (int fx = c.x0; fx <= c.x1; fx++) memoria->veto[(size_t)fy * cw + fx] = 1.0f;
      for (size_t q = 0; q < celdas; q++)
        if (memoria->veto[q] > 0.25f) lleno[q] = 0.0f;
    }
    peso.swap(lleno);
  }

  /* (v1.43) the performance mode's floor is nearest at the bottom, so a word the detector misses there is the one that
     stands out most (the second line of a subtitle came out slanted): in each band, the box of what was marked, whole */
  if (flat)
    for (int band = 0; band < 2; band++) {
      int x0 = cw, x1 = -1, y0 = ch, y1 = -1, count = 0;
      for (size_t q = 0; q < celdas; q++) {
        const float centro = ((float)(q / cw) + 0.5f) / (float)ch;
        if (peso[q] <= 0.0f || (band ? centro <= 0.76f : centro >= 0.12f)) continue;
        x0 = std::min(x0, (int)(q % cw)), x1 = std::max(x1, (int)(q % cw));
        y0 = std::min(y0, (int)(q / cw)), y1 = std::max(y1, (int)(q / cw));
        count++;
      }
      if (count < 8) continue;
      for (int fy = std::max(0, y0 - 2); fy <= std::min(ch - 1, y1 + 2); fy++)
        for (int fx = std::max(0, x0 - 3); fx <= std::min(cw - 1, x1 + 3); fx++) peso[(size_t)fy * cw + fx] = 1.0f;
    }
  if (page.yes)
    for (int fy = page.y0; fy <= page.y1; fy++)
      for (int fx = page.x0; fx <= page.x1; fx++) peso[(size_t)fy * cw + fx] = std::max(peso[(size_t)fy * cw + fx], pageWeight);

  /* dilate one cell (a glyph usually falls from one cell into another) and then blur, so that the rest comes in slowly and
     does not leave a hard edge in the relief */
  std::vector<float> dil((size_t)cw * ch, 0.0f);
  for (int cy = 0; cy < ch; cy++)
    for (int cx = 0; cx < cw; cx++) {
      float m = 0.0f;
      for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
          const int yy = cy + dy, xx = cx + dx;
          if (yy < 0 || yy >= ch || xx < 0 || xx >= cw)
            continue;
          m = std::max(m, peso[(size_t)yy * cw + xx]);
        }
      dil[(size_t)cy * cw + cx] = m;
    }
  std::vector<float> suave((size_t)cw * ch, 0.0f);
  for (int cy = 0; cy < ch; cy++)
    for (int cx = 0; cx < cw; cx++) {
      float s = 0.0f;
      int n = 0;
      for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
          const int yy = cy + dy, xx = cx + dx;
          if (yy < 0 || yy >= ch || xx < 0 || xx >= cw)
            continue;
          s += dil[(size_t)yy * cw + xx];
          n++;
        }
      suave[(size_t)cy * cw + cx] = s / (float)n;
    }

  /* and the map, towards the rest plane with the mask's weight. The weight is interpolated between the cells' centres
     (v0.60): read by whole cells it left steps of 8 map points in the relief, which on screen are 33 px blocks with a
     sawtooth edge. */
  const float destino = plano * 255.0f;
  float tocadas = 0.0f;
  auto pesoEn = [&](int cx, int cy) {
    cx = cx < 0 ? 0 : (cx >= cw ? cw - 1 : cx);
    cy = cy < 0 ? 0 : (cy >= ch ? ch - 1 : cy);
    return suave[(size_t)cy * cw + cx];
  };
  for (int y = 0; y < h; y++) {
    const float fy = ((float)y + 0.5f) / (float)celda - 0.5f;
    const int cy0 = (int)std::floor(fy);
    const float ty = fy - (float)cy0;
    for (int x = 0; x < w; x++) {
      const float fx = ((float)x + 0.5f) / (float)celda - 0.5f;
      const int cx0 = (int)std::floor(fx);
      const float tx = fx - (float)cx0;
      const float p = (pesoEn(cx0, cy0) * (1.0f - tx) + pesoEn(cx0 + 1, cy0) * tx) * (1.0f - ty) +
                      (pesoEn(cx0, cy0 + 1) * (1.0f - tx) + pesoEn(cx0 + 1, cy0 + 1) * tx) * ty;
      if (p <= 0.002f)
        continue;
      const size_t i = (size_t)y * w + x;
      const float v = (float)mapa[i];
      mapa[i] = (uint8_t)(v + (destino - v) * p + 0.5f);
    }
  }
  for (float p : suave)
    if (p >= 0.5f)
      tocadas += 1.0f;
  if (mascara) {
    mascara->assign((size_t)cw * ch, 0);
    for (size_t i = 0; i < suave.size(); i++)
      (*mascara)[i] = (uint8_t)(suave[i] * 255.0f + 0.5f);
  }
  return tocadas / (float)((size_t)cw * ch);
}

/* (v1.18) whether the game's depth is taken: the settings window's switch (or, without an order, the environment at
   start-up). In the performance mode too (not before: see depth.h): when the game gives it, instead of the image's */
bool DepthNet::quiereJuego() const {
  if (imageOnly_) return false;
  static const bool kEntorno = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_PROFUNDIDAD_JUEGO");
    return !(e && e[0] == '0');
  }();
  const int u = usarJuego_.load();
  return u < 0 ? kEntorno : u != 0;
}

/* ---------- (v1.13, phase 3c) the game's HUD ---------- */
bool DepthNet::mascaraHud(std::vector<uint8_t> &alfa, int &w, int &h, int *fuenteW, int *fuenteH) {
  if (!juego_ || !permitirJuego_.load() || !quiereJuego()) return false;
  if (!juego_->leerHud(alfa, w, h)) return false;
  if (fuenteW && fuenteH) juego_->fuenteHud(*fuenteW, *fuenteH);
  return true;
}

float aplicarHud(std::vector<uint8_t> &mapa, int lado, float plano, const std::vector<uint8_t> &alfa, int aw, int ah, bool excludeSmall) {
  if (lado < 2 || aw < 2 || ah < 2 || mapa.size() != (size_t)lado * lado || alfa.size() != (size_t)aw * ah) return 0.0f;
  /* 1. what is HUD: alpha above 6/255. MEASURED in Cyberpunk: the HUD's average alpha is 0.6-0.7 and the letters' edges,
     reduced to 960 x 540 (the average of 4 x 4), go down a lot; the background is exactly 0 */
  const size_t n = (size_t)aw * ah;
  /* sums over a sliding window (the same cost whatever the radius): horizontally or vertically, and with `media` divided by
     the points that fall inside (at the borders, fewer) */
  auto desliza = [aw, ah](const std::vector<float> &in, std::vector<float> &out, int r, bool horizontal, bool media) {
    out.resize(in.size());
    const int largo = horizontal ? aw : ah, lineas = horizontal ? ah : aw;
    const size_t paso = horizontal ? 1 : (size_t)aw;
    for (int l = 0; l < lineas; l++) {
      const size_t base = horizontal ? (size_t)l * aw : (size_t)l;
      float s = 0.0f;
      for (int k = 0; k <= std::min(r, largo - 1); k++) s += in[base + (size_t)k * paso];
      for (int i = 0; i < largo; i++) {
        const int a0 = std::max(0, i - r), a1 = std::min(largo - 1, i + r);
        out[base + (size_t)i * paso] = media ? s / (float)(a1 - a0 + 1) : s;
        if (i + r + 1 < largo) s += in[base + (size_t)(i + r + 1) * paso];
        if (i - r >= 0) s -= in[base + (size_t)(i - r) * paso];
      }
    }
  };
  std::vector<float> hud(n), tmp;
  for (size_t i = 0; i < n; i++) hud[i] = alfa[i] > 6 ? 1.0f : 0.0f;
  if (excludeSmall) hudmask::excludeTextAndMarkers(hud, aw, ah);
  /* 2. thickened: 6 points of 960 (24 px in 4K). MEASURED in the probe's dumps: the signs come out shifted by up to some 30
     4K px between the HUD layer and the presented frame (the HUD sways on moving) */
  const int R = 6;
  desliza(hud, tmp, R, true, false);
  for (size_t i = 0; i < n; i++) tmp[i] = tmp[i] > 0.5f ? 1.0f : 0.0f;
  desliza(tmp, hud, R, false, false);
  for (size_t i = 0; i < n; i++) hud[i] = hud[i] > 0.5f ? 1.0f : 0.0f;
  /* 3. the smooth edge: the average of 5 x 5 (a sheer step in the relief looks like a cut) */
  std::vector<float> peso;
  desliza(hud, tmp, 2, true, true);
  desliza(tmp, peso, 2, false, true);
  /* 4. to the map (the frame squashed to a square), with the weight interpolated, towards the rest plane */
  const float destino = plano * 255.0f;
  size_t tocadas = 0;
  for (int y = 0; y < lado; y++) {
    const float fy = ((float)y + 0.5f) * (float)ah / (float)lado - 0.5f;
    const int y0 = std::max(0, std::min(ah - 1, (int)std::floor(fy))), y1 = std::min(ah - 1, y0 + 1);
    const float ty = std::max(0.0f, std::min(1.0f, fy - (float)y0));
    for (int x = 0; x < lado; x++) {
      const float fx = ((float)x + 0.5f) * (float)aw / (float)lado - 0.5f;
      const int x0 = std::max(0, std::min(aw - 1, (int)std::floor(fx))), x1 = std::min(aw - 1, x0 + 1);
      const float tx = std::max(0.0f, std::min(1.0f, fx - (float)x0));
      const float p = (peso[(size_t)y0 * aw + x0] * (1.0f - tx) + peso[(size_t)y0 * aw + x1] * tx) * (1.0f - ty) +
                      (peso[(size_t)y1 * aw + x0] * (1.0f - tx) + peso[(size_t)y1 * aw + x1] * tx) * ty;
      if (p <= 0.002f) continue;
      const size_t i = (size_t)y * lado + x;
      const float v = (float)mapa[i];
      mapa[i] = (uint8_t)(v + (destino - v) * p + 0.5f);
      tocadas += p >= 0.5f;
    }
  }
  return (float)tocadas / (float)((size_t)lado * lado);
}
