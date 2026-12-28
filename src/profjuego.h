/* profjuego.h — the game's depth, the one DLSS receives, read from the shared memory written by OdysseyVK's Vulkan layer
   inside the game (v1.13, phase 2; see capa/protocolo.h).

   Rodolfo: «I actually want my users to be able to use this without neural forge, just with the game
   dlss itself». DepthNet uses it instead of the network when the viewer is over a game and it arrives fresh: it is exact
   (the game's geometry), it does not flicker and it does not cost the network. If it stops arriving (the game closed, the
   layer is not there, another game without DLSS), it goes back to the network by itself. */
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "game_depth_frame.h"
#include "depth_prediction.h"
#include "game_depth_hold.h"
#include "oem.h"
#include "present_map_reader.h"

/* (v1.14, protocol v6) the layer's FPS cap requested by the viewer (Settings → Smoothness, `capa_fps_tope`): it is written
   to the layer with the heartbeat. 0 = no cap. From any thread */
void ponerTopeCapa(unsigned fps);
/* (v1.18) «El HUD al plano de la pantalla» (`hud_plano`), live: initially ODYSSEYVK_HUD_PLANO=0 turns it off, and the
   settings window's `hud_plano` command changes it while running. Off, the layer does not even copy the HUD mask */
void ponerHudPlano(bool si);
/* (v1.45) where the game's depth comes from: 0 = the layer decides (its most used buffer and, without it, DLSS's) · 1 = DLSS's ·
   2 = the most used buffer (v1.48: by default) */
void ponerFuenteJuego(int source);
int fuenteJuego();
/* (v1.47) how the game's depth (DLSS's and the native one) is treated. By default, kNow: depth associated with the worker's
   RGB guide when supported by the ring, otherwise the last depth; the 518 map, the two
   planes and, in the refining, the colours of the image of now. Rodolfo, with Raji: «mi nativa es mejor que el DLSS, pero peor
   que la neural» and «DLSS in movement looks terrible». ODYSSEYVK_GAME_DEPTH=before (as before 1.43: with the map's colours) or
   new (1.45's: pairing by frame, finer map and the exact cut), to compare */
enum class GameDepth { kNow, kBefore, kNew };
GameDepth gameDepthMode();
/* (v1.45) is a game with the layer open? (it exists, and its process is alive) */
bool gameLayerPresent();
// Observe the game's presentation counter without activating its depth or HUD producer.
class GamePresentRate {
public:
  float sample(long capturePid, long gamePid, long long gameStart, double now);
private:
  long capture_ = 0, game_ = 0;
  long long gameStart_ = 0;
  uint64_t device_ = 0, inode_ = 0, size_ = 0, baseline_ = 0, previous_ = 0;
  double since_ = 0.0, polled_ = 0.0, changed_ = 0.0;
  float fps_ = -1.0f;
};
/* (v1.47) the number of the last depth the layer has written (0 = none): from any thread */
uint64_t gameDepthSeq();
bool hudPlano();
bool excludeSmallHud();
void setExcludeSmallHud(bool enabled);

/* (v1.43) the same nearness with more points (about 1282 across, in the game's own aspect ratio) */
struct FineDepth {
  int w = 0, h = 0;
  std::vector<float> v;
};

namespace game_depth { class EdgeGuide; struct EdgeScore; }

/* (3.5.6) maps read for Neural Forge's finished frames, and how many of them by the present map (the depth of that very
   present): the viewer's [forge-sink] line says it every ten seconds */
extern std::atomic<uint64_t> g_forgeDepthPaired, g_forgeDepthTotal;

class ProfundidadJuego {
public:
  ProfundidadJuego() = default;
  ~ProfundidadJuego();
  ProfundidadJuego(const ProfundidadJuego &) = delete;
  ProfundidadJuego &operator=(const ProfundidadJuego &) = delete;

  /* The last whole frame, as nearness 0..1 (1 = near, the sky at 0) on a lado x lado grid (that of the network's map: the
     frame squashed into a square, like the small copy). False if no game is writing, if the latest is over half a second
     old or if the frame came out half written. Each call tells the layer that someone is reading (its heartbeat): without
     it, the layer does not copy. */
  bool leer(std::vector<float> &cercania, int lado, FineDepth *fine = nullptr, const std::vector<float> *guide = nullptr,
            game_depth::GuideCapture capture = {}, bool imageChanged = true, int guideSide = 0);
  depth_prediction::Source sampledSource{};
  int framesBack() const { return readBack_; }
  /* (2.6.19) the last map was read that many depths back without a sure pairing of its own: the lead a sure one measured
     is held (game_depth_hold.h) */
  bool heldLag() const { return heldRead_; }
  bool aligned() const { return history_.confirmed >= 0; }
  bool localized() const { return history_.localized; }
  void forgetMatch() { history_.localized = false; history_.confirmed = history_.previousLag = -1; }
  bool trackingAlignment() const { return history_.first != 0; }
  bool historyReady() const { return history_.first && history_.latest - history_.first >= 3; }
  void resetAlignment() { history_ = {}; }
  /* what was read last time, for the log: «1920x1080 D32_SFLOAT, Z invertida» */
  const std::string &descripcion() const { return desc_; }
  /* (v1.43) the last thing read has no scene (a menu, a loading screen): it goes flat */
  bool flat() const { return flat_; }
  bool connected() const { return base_ != nullptr; }
  bool recovering() const { return recovery_.remaining != 0; }
  /* (v1.48) the OEM mode (oem.h): from the next leer(), the nearness in the engine's own scale (d / (2.5 dc)) instead of each
     map's percentiles. `behind` = the share of the scene behind the screen; `cut` = a shot change: dc, at once */
  void setEngineScale(bool on, float behind, bool cut) {
    if (!on) conv_ = oem::Convergence{}, recovery_ = {};
    engine_ = on, engineBehind_ = behind, engineCut_ = on && (engineCut_ || cut);
  }
  float convergence() const { return conv_.dc; }
  /* (v1.18) the last thing read is not what the game gives DLSS, but its most used depth buffer (the layer, without DLSS:
     with FSR, with another card...). It arrives one frame late */
  bool porUso() const { return porUso_; }
  /* (phase 3c) the game's HUD mask: the alpha of its HUD layer reduced to w x h (960 x 540, the whole frame; 0 = no HUD);
     if the frame had two layers (a menu on top), their union. False if the layer does not write it (another game,
     ODYSSEYVK_HUD=0), if the latest is over half a second old or if it came out half written. After leer(), on the same
     thread. */
  bool leerHud(std::vector<uint8_t> &alfa, int &w, int &h);
  /* the size of the game's HUD image, for the log */
  void fuenteHud(int &w, int &h) const;
  /* (protocol v4) the game's FPS (its presented frames) and the layer's (the depths it sends), measured over one-second
     windows in leer(); 0 until the first one */
  void tasas(float &juego, float &capa) const { juego = fpsJuego_, capa = fpsCapa_; }

private:
  bool abrir();
  void cerrar();
  int fd_ = -1;
  uint8_t *base_ = nullptr;
  size_t tam_ = 0;
  uint64_t inodo_ = 0;
  uint64_t ultimoSeq_ = 0;
  bool porUso_ = false, flat_ = false;
  // In OEM mode keep the successful producer until its map disappears.
  uint32_t engineSource_ = 0;
  bool flatCapped_ = false;   /* (3.0.24) the layer was last asked for the probe rate (kFlatProbeFps) */
  static constexpr unsigned kFlatProbeFps = 4;
  bool engine_ = false, engineCut_ = false;   /* (v1.48) */
  float engineBehind_ = 0.96f;
  double engineAt_ = 0.0;
  oem::Convergence conv_;
  oem::MapRecovery recovery_;
  double cuandoCambio_ = 0.0, ultimoIntento_ = -10.0, avisoDescarte_ = -10.0;
  uint64_t descartados_ = 0;   /* frames discarded for not being a depth (see leer) */
  uint64_t hudSeq_ = 0;
  double hudCambio_ = 0.0;
  int pairFrame(uint64_t seq, uint32_t w, uint32_t h, uint32_t bpp, uint32_t huecos, uint64_t tamHueco, uint32_t formato, int lado,
                const std::vector<float> &guide);
  int pairBack_ = 0, pairVotes_ = 0, pairNext_ = 0;
  float pairScore_[3] = {0.0f, 0.0f, 0.0f};
  struct AlignmentHistory {
    std::array<uint64_t, 11> layout{};
    game_depth::GuideCapture::Clock::time_point lastGuide{};
    uint64_t first = 0, latest = 0;
    int previousLag = -1, confirmed = -1;
    bool localized = false;
    game_depth::LeadHold hold;   /* (2.6.19) forgotten with the rest: another layout, a cut, a menu */
  } history_;
  int readBack_ = 0;
  bool heldRead_ = false;
  /* (2.6.19) how far apart the depths come, followed from one map to the next (seconds; 0 = not known yet) */
  double interval_ = 0.0, intervalAt_ = 0.0;
  uint64_t intervalSeq_ = 0;
  /* (2.6.19) SHADERHUB_TRACE_DEPTH_PAIR=1: what the pairing chose, every five seconds */
  struct PairTrace {
    double since = 0.0;
    uint64_t seq = 0;
    unsigned maps = 0, sure[3] = {0, 0, 0}, held[3] = {0, 0, 0}, abstained = 0, untried = 0;
  } trace_;
  void tracePair(double now, uint64_t seq, bool tried, int match, bool held, int back);
  int matchSlots(uint64_t seq, uint32_t bpp, uint64_t stride, uint32_t format, uint32_t slots, const game_depth::EdgeGuide &edges) const;
  bool scoreSlot(uint64_t id, uint32_t bpp, uint64_t stride, uint32_t format, uint32_t slots, const game_depth::EdgeGuide &edges,
                 game_depth::EdgeScore &out) const;
  /* (3.5.6) the depth copy of Neural Forge's finished frame `capture` names, by the layer's present map; 0 = none (the ring no
     longer holds it, the map is not there, or our counts and Neural Forge's disagree in this lineage) */
  uint64_t presentDepth(int32_t pid, uint32_t origin, const game_depth::GuideCapture &capture, uint64_t latest, uint32_t slots);
  PresentMapReader presentMap_;
  uint64_t presentLast_ = 0;
  uint32_t presentW_ = 0, presentH_ = 0;
  bool presentOff_ = false, presentSaid_ = false;
  int presentTraced_ = 0;
  double tasaDesde_ = 0.0;
  uint64_t tasaSeq0_ = 0, tasaPres0_ = 0;
  float fpsJuego_ = 0.0f, fpsCapa_ = 0.0f;
  std::vector<float> dep_;   /* (v1.47) the whole depth, 0..1 (kept between maps: filling 15 MB of new memory cost more than copying it) */
  std::vector<float> fila_;
  std::string desc_;
};
