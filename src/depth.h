/* depth.h — compute the depth of a normal (2D) frame to be able to give it relief on the Odyssey's panel. It uses a depth
   model (small Depth Anything V2) with ONNX Runtime: if there is an NVIDIA card it is used (some 7 milliseconds per frame);
   otherwise, the CPU. */
#ifndef ODYSSEY_DEPTH_H
#define ODYSSEY_DEPTH_H

#include <cstdint>
#include <atomic>
#include <mutex>
#include <memory>
#include <cstdlib>
#include <string>
#include <vector>

#include "depth_continuity.h"
#include "image_motion.h"
#include "provider_input.h"
#include "game_depth_frame.h"
#include "relief_presets.h"

/* --- signs and subtitles rested on the screen plane -------------------- A sign the converter gives depth to slides from
   side to side when one moves the head: it is the disparity's lever (a point 2 cm from the panel sweeps some 30 px on the
   screen with the head moved 15 cm). Subtitles have to be on the screen plane, which is what Samsung's program does with
   that band. This function looks in the picture for the areas that are text and, in those areas of the depth map, puts the
   rest plane's value: without a shift, the text is welded to the screen and does not move.

   The detection works at the map's scale (518 x 518), in cells of `celdaPx` points, and asks for the four signals only text
   gathers at once: a lot of contrast inside the cell, the edges taking up a wide part of the cell (thin strokes alternate
   light and dark many times), FINE detail (the second order is a large fraction of the contrast; a brick wall has contrast
   and density, but its detail is coarse), and the stroke taking up a small part of the cell because the rest is background.
   In the bands at the bottom and at the top the thresholds are lowered a little, which is where subtitles and tickers live.

   `mapa` is modified in place (w x h, one byte per point, the same size as the picture). Returns the fraction of cells
   touched (0..1). If `mascara` is passed, the detection grid is filled in, with the weight applied in each cell (0..255),
   and `cw`/`ch` return its size. */
/* Memory of the resting between one map and the next (v0.74). Without it each map decides from scratch, cell by cell and
   with hard thresholds, and over a moving texture the same cell comes out as text in one map and not in the next: the area
   jumps to the screen and back several times per second. Measured at 6 maps per second over 20 s of handheld video of a
   printed sheet: from each map to the next 2.4 % of the grid changed, with 4.3 % rested. With memory two more things are
   needed:
     - STILL: a sign is a drawing stuck to the screen and its strokes do not move from one map to the next; the scene's text
       and texture (a poster, a building's windows) do, as soon as the camera moves. The cell only counts if its strokes are
       where they were.
     - IN A ROW: the cell goes in when it has been seen like that for two maps and goes out when it has not been seen for
       two (in the band at the bottom, the subtitles' one, it goes in at the first).
   A new subtitle takes one more map to rest (0.17 s at 6 per second). */
struct MemoriaTexto {
  std::vector<float> lum;         /* the previous map's luminance, to see that it stayed still */
  int w = 0, h = 0;
  std::vector<float> confianza;   /* 0..1: how long each cell has been seen as a sign */
  std::vector<uint8_t> puesta;    /* the cell is rested */
  std::vector<float> veto;        /* (v1.12) how long ago the cell fell in a block that is not text (strings) */
  int cw = 0, ch = 0;
  int pageSeen = 0;               /* (v1.43) maps in a row with a page (see anclarTexto), and its box in cells */
  int page[4] = {0, 0, 0, 0};
  void olvidar() { cw = ch = w = h = 0; pageSeen = 0; veto.clear(); }
};

/* `flat` (v1.43): the performance mode, where the depth is not measured and resting too much costs nothing.
   `juego` (v1.13): the window is a game. There the bottom centre belongs to the third person character and subtitles are
   sentences: in the bands only a long line is valid (see anclarTexto) */
float anclarTexto(const uint8_t *rgba, int w, int h, std::vector<uint8_t> &mapa, float plano,
                  int celdaPx, std::vector<uint8_t> *mascara, int *cw, int *ch,
                  MemoriaTexto *memoria = nullptr, bool juego = false, bool flat = false);

/* (v1.13, phase 3c) The game's HUD to the screen plane, like anclarTexto's signs but with its exact mask: the alpha of the
   image where the game draws the HUD (from the layer, `alfa` of aw x ah, the whole frame). It is thickened a little (the
   HUD sways and the mask may belong to a frame before or after the captured image) and its edge is smoothed. `mapa` is the
   lado x lado one (the frame squashed to a square). Returns the part of the map left on the plane. */
float aplicarHud(std::vector<uint8_t> &mapa, int lado, float plano, const std::vector<uint8_t> &alfa, int aw, int ah, bool excludeSmall = false);

/* --- the two planes ------------------------------------------------------------ The converter gives a different depth to
   each point, and with that the whole frame is treated alike: a subject and the background behind it only separate if they
   fall on opposite sides of the rest plane. Here it is looked for whether the frame really has TWO groups (a background and
   a foreground) and, if so, each group can be given a single value: the image is left in two sheets with parallax of their
   own, which is how the Nintendo 3DS solves it (the content puts two layers and the screen only scales, with a fixed
   budget).

   `buscarPlanos` looks at the map's own histogram (0 = the background, 1 = the nearest) and cuts where the two groups
   separate most, which is the good old Otsu test: without hand-written thresholds and without learning anything from the
   frame. Returns valido = false when the frame does not have two clear groups (a flat shot, a corridor, fog), and then
   nothing must be touched.

   `aplicarPlanos` brings each point closer to its sheet's value with the strength `dureza` (0 = touch nothing, 1 = flat
   sheets). At the edge between the two it does not cut sharply: it crosses in a smooth strip, because a hard cut looks like
   a slash and also flickers.

   With `muestras` >= 1 the middle stretch stops being a ramp and gets its own intermediate samples (1 = background, middle,
   front). Each sample has its plateau, which is what looks solid, and the step between samples is still narrow and smooth,
   which is what keeps the edge without a slash and without flicker. With 0 it is the usual continuous ramp. */
struct Planos {
  bool valido = false;
  float fondo = 0.0f;      /* value of the back plane (0 background .. 1 near the screen) */
  float frente = 0.0f;     /* value of the front plane */
  float fraccion = 0.0f;   /* part of the frame that falls on the front plane */
};

Planos buscarPlanos(const float *mapa, int n);
float aplicarPlanos(float *mapa, int n, const Planos &p, float dureza, int muestras = 0);

class ProfundidadJuego;   /* profjuego.h: the depth DLSS gets, from the layer (v1.13) */

class DepthNet {
public:
  ~DepthNet();
  void cierra();          /* releases the ONNX Runtime session */
  // Switch the flat viewer's depth policy with the worker stopped. The next consumer opens its source.
  void setImageOnly(bool enabled);
  // Full 3D picks its depth mode from the settings: when false, init() ignores a stale ODYSSEYVK_SIN_RED.
  void setFollowNoNetworkEnv(bool follow) { followNoNetworkEnv_ = follow; }
  /* path of the .onnx model; empty = ~/.local/share/odysseyvk/models/depth_anything_v2_small_fp16.onnx */
  bool init(const std::string &model, std::string *err, int gpu = 0);   /* gpu: NVIDIA card to use */
  /* (3.6.28) ONNX Runtime is opened at run time, not linked (ort_runtime.h): whether the network has its library. NotBuilt:
     this program was built without its headers. Missing: no library opened. TooOld: the installed one is older than the
     headers this program was built with. `why`: the sentence for the log, or the library's version when Ready. Asking opens
     the library if it was not open yet; the image estimator (performance mode) needs none of this */
  enum class Runtime { Ready, NotBuilt, Missing, TooOld };
  static Runtime runtime(std::string *why = nullptr);
  /* (3.2.36) The cards (engine numbers) no network of this process may open on or move to by itself: the one that draws the
     game when the viewer is on another (net_card.h). init then goes to another card with room, else to the CPU */
  static void keepOff(const std::vector<int> &gpus);
  static bool keptOff(int gpu);
  /* (3.2.40) The cards (engine numbers) where a network of this process opens in a process of its own instead (net_process.h):
     those of a device of this process that has CUDA kernel launches on, which a network with kernels compiled at run time
     fails beside. SPATIALHUB_NET_PROCESS=1|0 says it outright for every card */
  static void ownProcessOn(const std::vector<int> &gpus);
  static bool ownProcessFor(int gpu);
  /* the network runs in a process of its own now, and which (0: none) */
  bool ownProcess() const { return remote_ != nullptr; }
  long workerPid() const;
  /* that process ended or stopped answering: every estimate fails until the network is opened again (cambiar, forced) */
  bool workerGone() const;
  /* that process: `spatialhub net-worker --ctl FD --mem FD --model FILE --gpu N [--keep-off A,B]`, started by init and ended
     by cierra. It opens the session as init would here and answers one map for each «go» until the viewer lets go */
  static int workerMain(int argc, char **argv);

  /* Changing the network with the viewer running: first the old session is released (which is what gives the graphics
     memory back) and then the new one is opened. If the new one does not open, the old one is opened again and the
     converter goes on as it was. */
  /* forzar (v1.12): reopen even if it is the same path, to go from the network to the mode without one and the other way
     round (`ODYSSEYVK_SIN_RED` is read in init) */
  bool cambiar(const std::string &model, std::string *err, bool forzar = false);

  /* (v1.18) The network's card, chosen by itself (`red = auto`) instead of fixed by hand (Rodolfo: «replicar el offloading
     de gpu: ellos hacen evaluaciones al inicio de la partida y ajustan y se quedan con la gpu y capa que mejor rinda», «que
     se haga con la capa que corre, que solo se repita al cambiar de capa», «prioritize dedicated cards», «recuerda que la
     tarjeta secundaria debe procesar lo pesado del modelo, no la principal»). Which card is the main one (the one that
     draws the 3D and the game) is known by the viewer, and the rule and the measurement go there (see paraLaRed and
     EvalTarjeta in vkview.cpp); here, the cards the network's engine sees and moving it from one to another on the go. */
  struct Candidata {
    int gpu = 0;              /* its engine's number (CUDA or HIP): init's */
    std::string id, nombre;   /* its UUID (NVIDIA, «gpu-…») or its PCI address (AMD), and its short name («RTX 5080») */
    bool dedicada = true;     /* the processor's integrated one, no */
    bool cabe = true;         /* there is room for this network (with its cushion, requisitoMiB) */
    long libreMiB = -1;       /* -1 = not known */
  };
  /* All the cards the network's engine sees (CUDA or ROCm), in its order, and whether `modelo` fits in each one. `actual`
     (the number of the card it already runs on, or -1) always fits: its free memory no longer counts the network's. Empty
     without CUDA or ROCm (or with ODYSSEYVK_PROVEEDOR=cpu) */
  static std::vector<Candidata> candidatas(const std::string &modelo, int actual = -1);
  /* The same network on card `gpu`, with the viewer running (like cambiar). If it does not open there, or init sends it to
     another for lack of memory, it goes back to the earlier one and returns false */
  bool moverA(int gpu, std::string *err);
  int tarjeta() const { return gpu_; }                                  /* its engine's number */
  bool enTarjeta() const { return dev_ == "NVIDIA" || dev_ == "AMD"; }  /* and not on the CPU */

  /* True if ONNX Runtime already blew up a session inside this process (an .onnx that did not open with CUDA). After that
     no network can be opened again without risking an abort: the viewer has to be closed and opened again. */
  bool quemada() const { return quemada_; }
  /* (3.2.42) another network may still be opened: not burnt, or a process of its own is allowed (net_process.h, AfterBurn) */
  bool canOpenAgain() const;
  const std::string &modelPath() const { return ruta_; }   /* the .onnx open now */
  bool ready() const { return ready_; }
  /* 0 = the network; 1 = without a network, ground; 2 = without a network, image (experimental branch, performance mode) */
  int sinRed() const { return sinRed_; }
  float mezcla() const { return mezcla_.load(); }
  void setMezcla(float m) { mezcla_.store(m < 0.0f ? 0.0f : (m > 1.0f ? 1.0f : m)); }
  /* the saliency chooses the subject of the automatic plane; the pill's automatic Focus starts it (experimental branch). By
     default, what ODYSSEYVK_SALIENCIA says (if it is not there: on). */
  bool saliencia() const { return saliencia_.load(); }
  /* the 2 and 98 % quantiles of the last map (0..1), for the automatic Output (experimental branch) */
  float cuantilBajo() const { return cuantilBajo_.load(); }
  float cuantilAlto() const { return cuantilAlto_.load(); }
  /* the plane the weave uses as the screen (0..1; the viewer says it on each frame): films' black bars are left there
     (experimental branch). Negative = the automatic one. */
  void setPlanoPantalla(float p) { planoPantalla_.store(p); }
  void setSaliencia(bool s) { saliencia_.store(s); }
  /* The debug view (v1.12, Ctrl+Shift+9): the saliency's weight at each point of its grid (one cell every 8 map points,
     side x side, 255 = the point that weighs most in this estimation, 0 = nothing or a black bar). `estimate` leaves it and
     it is read from the same thread, right after; empty without the saliency on. */
  void rejillaSaliencia(std::vector<uint8_t> &fuera, int &lado) const { fuera = salRejilla_, lado = salLado_; }
  /* (v1.43) the game's depth of the last estimate() with more points than the map, for the edges; false if the image moves
     or the depth is not the game's. The map's own thread, right after estimate() */
  bool fineMap(const uint8_t **data, int *w, int *h) const {
    if (fineW_ <= 0) return false;
    *data = fine_.data(), *w = fineW_, *h = fineH_;
    return true;
  }
  int size() const { return sz_; }                    /* the map that comes out is sz_ x sz_ */
  /* the network's input (experimental branch): by default 518 x 518 (the 16:9 image squashed to a square); with
     ODYSSEYVK_RED_ENTRADA=WxH the network sees the frame at that measure (its proportion, and larger if wanted) and the
     output is resampled to the sz_ map. ODYSSEYVK_MAPA changes sz_, which is a separate thing. */
  int entradaAncho() const { return inW_; }
  int entradaAlto() const { return inH_; }
  const std::string &device() const { return dev_; }  /* "NVIDIA", "AMD" (v1.16) or "CPU" */
  double lastMs() const { return ms_; }               /* what the last estimation took */
  double lastMsRed() const { return msRed_; }          /* only the network's pass */
  double lastMsPost() const { return msPost_; }        /* clean, dilate, rest, upload the texture */

  /* rgba with the first row at the top, w x h. Writes one byte per point, of the model's size (255 = the nearest to the
     screen, 0 = the background). */
  bool estimate(const uint8_t *rgba, int w, int h, std::vector<uint8_t> &out, std::string *err,
                game_depth::GuideCapture capture = {});
  // Worker, or its consumer after collecting a completed map.
  void invalidateGameAlignment();
  bool associatedGameFrame() const;
  bool localizedGameFrame() const;

  /* smoothing over time: 0 leaves each frame as it is, 0.7 leaves the map almost still. It serves so that the relief does
     not flicker from frame to frame. */
  void setSmoothing(float a) { smooth_ = a < 0.0f ? 0.0f : (a > 0.95f ? 0.95f : a); }
  float smoothing() const { return smooth_; }

  /* Forget the previous map and the followed scale. Needed when something that goes inside the map changes (for instance on
     removing the signs' rest), so that the new frame does not come out mixed with the old map. */
  void reset() { videoTransition_.reset(); prev_.clear(); haveScale_ = false; ventanaN_ = 0; invalidateGameAlignment(); }

  /* focus plane: where the screen plane should rest (0 = background, 1 = the nearest). It comes from the already clean
     map's histogram, weighting the frame's centre and the edges, so that the subject rests on the screen and the relief
     opens behind. It moves slowly so that the rest does not jitter, and at once on each shot change. */
  /* The plane that stays on the screen. With `pivote` 0 it is the subject's; with pivot p it lies p of the way between the
     subject and the background, so the subject COMES OUT of the screen and the background sinks (v0.66). */
  float focusPlane() const { return focus_ * (1.0f - pivote_); }
  float sujeto() const { return focus_; }
  /* (v1.68) the screen's plane in Auto: focusPlane(), and with the strength above 100 (setBalance) moved to use the two limits by
     the same (relief_presets.h). The lattice, the signs, the HUD and other layers' zones all take this one */
  float autoPlane() const {
    const float off = evenOffset_.load();
    return off == 0.0f ? focusPlane() : std::max(0.0f, std::min(1.0f, focusPlane() + off));
  }
  void setBalance(float share) { balance_.store(share); }
  /* Time step between estimations for the smoothings (v0.69). With <= 0 (the normal case) it is measured with the clock;
     the tools that pass pictures at full speed (`spatialhub depthmap`) fix it at kPasoRef so that a burst of frames is smoothed
     as in a video and not as if it lasted milliseconds. */
  static constexpr double kPasoRef = 1.0 / 6.0;
  /* (v1.16) the shot change by the image: average difference of the thumbnail (0..1) from which there is a cut */
  static constexpr float kCorteImagen = 0.14f;
  void setPasoFijo(double s) { pasoFijo_ = s; }
  /* Forgets what it drags from one frame to the next (previous map, scale, rest plane, sheets): the frame that comes is
     treated as the first. To measure loose pictures with `mapa --separate`: without this, passing several unrelated pictures
     in a single call mixes each map with the previous one (the smoothing over time) and the measurements come out
     contaminated (it happened on 25 Nov, see CAMBIOS v0.66). */
  void olvidar() {
    videoTransition_.reset();
    ventanaN_ = 0;   /* (v1.16) the video network starts the window again */
    tUltima_ = -1.0;
    prev_.clear();
    haveScale_ = false;
    focoListo_ = false;
    cuadrosDesdeCorte_ = 1000;
    pFondo_ = pFrente_ = -1.0f;
    miniAnt_.clear();
    cuadrosDesdeCorteImg_ = 1000;
  }
  void setVideoPlayback(bool enabled) { videoPlayback_.store(enabled); }
  bool videoReturn() const { return videoReturn_; }
  bool lastCut() const { return corte_; }    /* there was a shot change in the last estimation */
  /* (v1.16) the video network (Video Depth Anything): how many frames it looks at at once (0 = a one-frame network) */
  int ventana() const { return ventana_; }
  long cutCount() const { return cortes_; }  /* shot changes counted since the start */

  /* cleaning of the map (guided filter + dilate). Turned off with ODYSSEYVK_LIMPIEZA=0 to compare on the panel the same
     network with the raw map. */
  void setCleaning(bool on) { limpieza_ = on; }
  bool cleaning() const { return limpieza_; }
  /* radius of the dilation of what is near (0 = without dilating). See `dilatar` in depth.cpp. */
  void setDilatar(int r) { dilata_ = r < 0 ? 0 : (r > 6 ? 6 : r); }
  int radioDilatar() const { return dilata_; }

  /* The two planes (see Planos above). `dureza` goes from 0 to 1: 0 leaves the usual continuous relief (and costs nothing
     because the code is skipped whole), 1 leaves each sheet flat. The two sheets' positions are followed over time so that
     they do not jitter from frame to frame, and at once on each shot change. */
  void setPlanos(float dureza) {
    /* the other way round from normal: compared against 0 so that a number that is not a number (NaN) falls straight to off
       instead of slipping into the map */
    dureza_ = dureza > 0.0f ? (dureza > 1.0f ? 1.0f : dureza) : 0.0f;
  }
  float planosDureza() const { return dureza_; }
  /* Intermediate samples between the two sheets (0 = continuous ramp, 1 = background/middle/front).
     It does not change where the sheets are: only how the middle stretch is crossed. */
  void setMuestras(int n) { muestras_ = n >= 1 ? (n > 3 ? 3 : n) : 0; }
  int muestras() const { return muestras_; }
  float planoAtras() const { return pFondo_; }    /* -1 = two planes have not been seen yet */
  float planoDelante() const { return pFrente_; }
  float planoFraccion() const { return fracFrente_; }   /* part of the frame in the front sheet */

  /* (v1.13, phase 2) The game's depth, the one DLSS gets, instead of the network: it is written by OdysseyVK's layer inside
     the game (`ODYSSEYVK=1`, capa/) in a shared memory. The viewer allows it when the 3D's window is a game; if it does not
     arrive fresh, the network is used as always. ODYSSEYVK_PROFUNDIDAD_JUEGO=0 turns it off at start-up.
     (v1.18) «Usar la profundidad de DLSS» in the settings window is valid at once (the order `profundidad_dlss`, Rodolfo:
     «apagar profundidad de DLSS no manda a los modelos locales»): off, the network comes back on the next frame and the
     layer stops copying (without a heartbeat, after 2 s). The performance mode did not use it (Rodolfo: «rendimiento se
     deberia desconectar de cualquier modelo incluido dlss»): neither network nor DLSS, only the image.
     (v1.18, later) Now it DOES use it when there is one, and otherwise it goes on with the image. Rodolfo, with the depth
     by use already made (the layer takes it from the game's depth buffer, without DLSS or any model): «y el metodo que
     usaste de profundidad sin dlss se puede usar tambien en la pantalla normal?, como para reemplazar modelos en el modo
     rendimiento» and «Sí, hazlo». It is not a model: it is the game's geometry, and it costs the viewer no network. The
     performance mode's numbers (its relief, limit and parallax presets) are still its own. */
  void setPredictCameraTurn(bool enabled) { predictCameraTurn_.store(enabled); }
  void setProviderLease(const std::string &lease) {
    std::lock_guard<std::mutex> lock(providerMx_);
    providerLease_ = lease;
  }
  void setPermitirJuego(bool p) { permitirJuego_.store(p); }
  void setUsarJuego(bool u) { usarJuego_.store(u ? 1 : 0); }
  bool usandoJuego() const { return usandoJuego_.load(); }
  float motionSoft() const { return motionSoft_.load(); }   /* (v1.47) 0 = still or slow, 1 = fast: the game's edges are softened */
  bool gameDepthWanted() const { return quiereJuego(); }   /* (v1.45) for the pill's button */
  /* (v1.48) the OEM mode (oem.h): the game's depth in the engine's scale, with the plane and the gain of its rule, and with
     nothing that flattens it (two planes, saliency's plane). `behind` = the share of the scene behind the screen. With the
     network (no game depth) it changes nothing. `oemMap` = the last map is one of those; `gameFlat` = the game gives a depth
     without a scene */
  void setOem(bool on, float behind) { oemBehind_.store(behind), oem_.store(on); }
  bool oemMap() const { return oemMap_.load(); }
  bool gameFlat() const { return gameFlat_.load(); }
  bool gameMissing() const { return gameMissing_.load(); }
  unsigned missingCuts() const { return missingCuts_.load(); }
  bool menuActive() const { return menuActive_.load(); }
  bool gameRecovering() const { return gameRecovering_.load(); }
  /* (v1.13, phase 3c) the mask of the game's HUD, from the layer (see ProfundidadJuego::leerHud); in the map's thread,
     after estimate. `fuenteW/H`: the size of the game's HUD image, for the log */
  bool mascaraHud(std::vector<uint8_t> &alfa, int &w, int &h, int *fuenteW = nullptr, int *fuenteH = nullptr);
  /* (v1.13) for the pill's box and the settings window, from the drawing thread: the FPS of the game and of the layer (0 =
     no game depth now), what is read («1920x1080 D32_SFLOAT, Z invertida») and the part of the map the game's HUD leaves on
     the plane (< 0 = no mask) */
  float fpsJuego() const { return fpsJuego_.load(); }
  float fpsCapa() const { return fpsCapa_.load(); }
  std::string descJuego() const {
    std::lock_guard<std::mutex> g(infoMx_);
    return descJuego_;
  }
  float hudFrac() const { return hudFrac_.load(); }
  void setHudFrac(float f) { hudFrac_.store(f); }

private:

  bool ready_ = false;
  std::string ruta_;      /* the path of the network open now */
  int sz_ = 518;
  int inW_ = 518, inH_ = 518;           /* the network's input (see entradaAncho) */
  /* Without a network (experimental branch, performance mode): ODYSSEYVK_SIN_RED=suelo|imagen. The depth comes from the
     image itself on the CPU (the height; with «imagen», also the sharpness, the colour and the centre) and goes through all
     the rest like the network's. 0 = the network, 1 = ground, 2 = image. */
  int sinRed_ = 0;
  bool imageOnly_ = false;
  bool followNoNetworkEnv_ = true;
  std::vector<float> imageInput_;
  /* the mix without a network: 0 = only the height (ground), 1 = only the image's cues (sharpness, colour, centre);
     ODYSSEYVK_SIN_RED_MEZCLA. Without it: ground = 0, image = 0.35 (the most perceptible). */
  std::atomic<float> mezcla_{0.35f};   /* changed on the go (the pill's presets) */
  std::atomic<float> cuantilBajo_{0.0f}, cuantilAlto_{1.0f};
  std::atomic<float> planoPantalla_{-1.0f};
  std::atomic<float> balance_{0.0f}, evenOffset_{0.0f};   /* (v1.68) */
  relief::Plane even_;
  bool oemMapBefore_ = false;
  /* the black bars, in map points from each edge (top, bottom, left, right), and the candidate that has to hold to grow */
  int bArr_ = 0, bAb_ = 0, bIz_ = 0, bDe_ = 0;
  int bCand_[4] = {0, 0, 0, 0}, bCuenta_[4] = {0, 0, 0, 0};
  bool bVistas_ = false;   /* there already was a valid frame (the first one takes them without waiting) */
  void detectarBandas();
  bool enBanda(int x, int y) const { return y < bArr_ || y >= sz_ - bAb_ || x < bIz_ || x >= sz_ - bDe_; }
  bool reducedGameInput_ = false;
  // Only the converter worker owns the optional menu session.
  std::unique_ptr<DepthNet> menuModel_;
  bool menuTried_ = false;
  std::atomic<bool> menuActive_{false}, gameMissing_{false};
  std::atomic<unsigned> missingCuts_{0};
  ProfundidadJuego *juego_ = nullptr;   /* created on first use and deleted in ~DepthNet (depth.cpp) */
  std::atomic<bool> predictCameraTurn_{false};
  std::mutex providerMx_;
  std::string providerLease_;
  providerdepth::Input providerInput_;
  std::vector<float> providerMap_;
  std::atomic<bool> permitirJuego_{false}, usandoJuego_{false};
  std::atomic<int> usarJuego_{-1};   /* -1 = what the environment says at start-up; 0/1, the order `profundidad_dlss` */
  std::atomic<bool> gameRecovering_{false};
  std::atomic<bool> oem_{false}, oemMap_{false}, gameFlat_{false};   /* (v1.48) */
  std::atomic<float> oemBehind_{0.96f};
  bool oemCut_ = false;
  /* (v1.48) the game's nearness the last time the image changed, what it was made with, and when that was */
  std::vector<float> heldGame_;
  int heldSource_ = -1;
  double imageChangedAt_ = 0.0;
  bool quiereJuego() const;          /* the switch, and that it is not the performance mode */
  std::atomic<float> fpsJuego_{0.0f}, fpsCapa_{0.0f}, hudFrac_{-1.0f};
  mutable std::mutex infoMx_;
  std::string descJuego_;
  std::atomic<bool> saliencia_{[] {
    const char *e = std::getenv("ODYSSEYVK_SALIENCIA");
    if (!e) e = std::getenv("ODYSSEY3D_SALIENCIA");
    return !e || !(e[0] == '0' || e[0] == 'n');
  }()};
  void profundidadSinRed(std::vector<float> &d);
  bool topeArrastre_ = false;           /* experimental branch: limit of 1/16 on the smoothing's drag */
  int gpu_ = 0;
  std::string dev_ = "nada";
  double ms_ = 0.0;
  double msRed_ = 0.0, msPost_ = 0.0;   /* split of the time: network on one side, the rest on the other */
  double msIir_ = 0.0, msFilt_ = 0.0, msPlano_ = 0.0, msSubida_ = 0.0;
  float smooth_ = 0.60f;
  void *impl_ = nullptr;                 /* hide ONNX Runtime from this header file */
  void *remote_ = nullptr;               /* (3.2.40) the network in a process of its own (depth.cpp, NetRemote) */
  bool initRemote(const std::string &path, int gpu, const char *why, std::string *err, bool *started);
  std::vector<uint8_t> prev_;            /* previous map, to smooth */
  float loS_ = 0.0f, hiS_ = 1.0f;        /* scale over time (smoothed min/max) */
  bool haveScale_ = false;
  float focus_ = 0.5f;                  /* focus plane followed automatically */
  bool focoListo_ = false;              /* there already was an estimation: the plane is followed, not jumped to */
  float pivote_ = 0.0f;                 /* how far behind the subject the screen plane is (0..0.9) */
  double tUltima_ = -1.0;               /* clock of the previous estimation, in seconds (< 0 = there was none) */
  double pasoFijo_ = 0.0;               /* see setPasoFijo */
  std::atomic<bool> videoPlayback_{false};
  depth_continuity::VideoTransition videoTransition_;
  double videoStamp_ = 0.0;
  bool videoReturn_ = false;
  struct VideoReference {
    float low, high, focus, back, front;
    relief::Plane balance;
  } videoReference_{};
  bool corte_ = false;                  /* shot change in the last estimation */
  /* (v1.16) the shot change by the image: the previous frame's 32 x 32 thumbnail, what changed and the rest (in
     estimations) since the last one */
  std::vector<float> miniAnt_;
  float difImagen_ = 0.0f;
  int cuadrosDesdeCorteImg_ = 1000;
  /* (v1.16) the video network: the frames it looks at at once (0 = one frame) and how many its window already has */
  int ventana_ = 0, ventanaN_ = 0;
  long cortes_ = 0;
  int cuadrosDesdeCorte_ = 1000;        /* rest between restarts (15 frames in Samsung's program) */
  std::vector<float> guia_;             /* the picture's luminance: the one that guides the map's cleaning */
  std::vector<uint8_t> fine_;           /* see fineMap */
  int fineW_ = 0, fineH_ = 0;
  /* (v1.47) how fast the image moves (px of the screen per second) and how soft the game's edges go for it (0..1) */
  ImageMotion imageMotion_;
  double motionAt_ = -1.0;
  float motionSpeed_ = 0.0f;
  std::atomic<float> motionSoft_{0.0f};
  bool stillImage_ = false;
  double stillSince_ = 0.0;
  std::vector<float> guiaAntes_;        /* that of the previous estimation (the drag limit looks at what moved) */
  std::vector<float> opRG_, opBY_;      /* opponent colour (R-G, B-Y) for the saliency (v0.65) */
  std::vector<uint8_t> salRejilla_;     /* see rejillaSaliencia */
  int salLado_ = 0;
  bool limpieza_ = true;                /* guided filter + dilate on */
  int dilata_ = 3;                      /* radius of the dilation of what is near, in map points */
  bool quemada_ = false;                /* ONNX Runtime already blew up here: do not try another session */
  float dureza_ = 0.0f;                 /* strength of the separation in two planes (0 = off) */
  int muestras_ = 0;                    /* intermediate samples between the sheets (0 = ramp) */
  float pFondo_ = -1.0f, pFrente_ = -1.0f;   /* positions of the two sheets, followed over time */
  float fracFrente_ = 0.0f;             /* part of the frame in the front sheet */
};

#endif
