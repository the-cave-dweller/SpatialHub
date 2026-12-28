/* vkweave.h — the Vulkan viewer: swapchain, the weave pass with a full-screen triangle and the interface pass on top, all
   with dynamic rendering (Vulkan 1.3) and without a render pass. KWin's frame is sampled straight from its DMA-BUF: it does
   not go through the CPU. */
#ifndef ODYSSEY_VKWEAVE_H
#define ODYSSEY_VKWEAVE_H

#include "frame.h"
#include "frame_trace.h"
#include "game_depth_frame.h"
#include "haz.h"
#include "haz_clock.h"
#include <chrono>
#include "vkdev.h"
#include "external_frame.h"
#include "../capa/direct_upload_vk.h"
#include "efectos_vk.h"
#include "see_split.h"
#include "neural_stage.h"
#include "scene_pass.h"
#include "vkui.h"
#include "weave.h"
#include "util.h"
#include "buffer_frame.h"

#include <array>
#include <cstddef>
#include <cstdlib>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

/* Size of weave.frag's std140 block. It lives here so that the CPU storage (`uboData_`) and the copies to the Vulkan buffer
   measure THE SAME: in v0.45 the eighth vec4 was added (the layers by depth) and the block went from 288 to 320 bytes, but
   the storage stayed at 288; on each frame 32 bytes were written out of bounds and the viewer was painted grey (the weave's
   and the contrast's numbers stepped on each other). Each field's offsets are in kOff... inside the .cpp, with a
   static_assert that warns if it grows more. */
/* v0.62: ninth vec4 (tun8, the map's guided upscaling): 320 -> 336.
   v0.67: tenth vec4 (tun9, the motion parallax): 336 -> 352.
   v0.83: tun10 (softened split video): 352 -> 368. v0.90: tun11 (the bar's strip): 368 -> 384.
   v1.18: tun12 and tun13 (ShaderBeam, haz.h): 384 -> 416. */
constexpr size_t kUboBytes = 752;

namespace desk3d { struct RevealFrame; struct SeeThroughFrame; struct SeeBackdrop; struct SeeVideoPicture; struct SeePicture; }

class VkWeave {
public:
  bool init(VkDev &dev, VkSurfaceKHR surface, int w, int h, std::string *err);
  void destroy();
  bool ok() const { return sc_ != VK_NULL_HANDLE; }
  int width() const { return ext_.width; }
  int height() const { return ext_.height; }
  VkFormat colorFormat() const { return fmt_; }

  /* new source: imported DMA-BUF or image uploaded by the CPU (test pattern, PNG) */
  bool sourceFromRgba(const uint8_t *rgba, int w, int h, bool topFirst, std::string *err);
  // Captured pixels are copied unchanged. A busy upload leaves the previous source available for rendering.
  enum class MemoryUpload { Queued, Busy, Failed, Torn };
  /* A Guesthouse VM's frame already on this card, in a buffer or an image (src/buffer_frame.h, guesthouse_mirror_vk.h): one
     submit on the viewer's queue, with the caller's command buffer and fence, copies it into the source image, whose view reads
     the fourth byte as 1 when `opaque`. Only images made so are used again for it. Never Busy */
  MemoryUpload sourceFromBuffer(const BufferFrame &f, std::string *err);
  MemoryUpload sourceFromDma(const GpuFrame &f, std::shared_ptr<const void> lease, std::string *err);
  MemoryUpload sourceFromMemoria(const uint8_t *px, int w, int h, int stride, bool rgb, std::string *err,
                                 const std::function<bool()> &validCopy = {}, const directupload::Region *host = nullptr);
  bool prepareDirectHost(unsigned index, const std::shared_ptr<directupload::Region> &region);
  /* (3.5.6) a finished frame in another process's image (Neural Forge's pool, forge_sink_vk.h): one submit acquires it from
     VK_QUEUE_FAMILY_EXTERNAL, copies it into a private image of ours, gives it back, waits `ready` and signals `released`.
     The caller has already seen ready >= readyValue on the host, so the shared queue never waits on a stalled producer; the
     wait in the submit is there for the memory dependency. The imported image is never kept as a source */
  MemoryUpload sourceFromExternal(const ExternalFrame &f, std::string *err);
  /* (3.5.6) waits, at most `timeoutNs`, for the copies of that owner (one pool) still in flight; false on a timeout or a lost
     device, and the caller then leaks the pool instead of freeing memory a copy may still read */
  bool finishExternalCopies(uint64_t owner, uint64_t timeoutNs);
  void pollCaptureCopies();
  void finishCaptureCopies();
  void identifyPendingCapture(frame_trace::Capture capture) { nextCapture_ = capture; }
  /* (v1.18) some effect that is on reads the depth: without any, ShaderHub does not run the network */
  bool efectosConProfundidad() const { return efectos_.conProfundidad(); }
  bool hasSource() const { return gen_ > 0; }
  /* (v1.18) the videos' frame generation (fgvideo.h): while there is a view here, the weave draws it (a generated frame, in
     GENERAL) instead of the real source; VK_NULL_HANDLE = the real one. The view belongs to whoever sets it */
  /* `img`, `w`, `h` (v1.18): its image (in GENERAL) and its size, to pass the effects over it as over the real frame.
     Rodolfo: «los videos parpadean si se usa efecto con framegen»: the effects only ran on the real frame, and the
     generated ones (three out of four with x4) went to the screen without them */
  void setFuenteGenerada(VkImageView v, VkImage img = VK_NULL_HANDLE, int w = 0, int h = 0,
                         frame_trace::Generated identity = {}) {
    fuenteGenerada_ = v, fuenteGeneradaImg_ = v ? img : VK_NULL_HANDLE, fuenteGeneradaW_ = w, fuenteGeneradaH_ = h;
    generatedIdentity_ = identity;
  }
  long efectosEnGenerados() const { return efectosEnGenerados_; }   /* for the log */
  /* (v1.18) the ReShade effects on the source, before the weave (efectos_vk.h): the viewer gives it the game's settings */
  CadenaEfectos &efectos() { return efectos_; }
  /* (v1.18) the effects in the weave, or only in the effects view (the Efectos tab open with them off) */
  void efectosEnPantalla(bool si) { efectosEnPantalla_ = si; }
  /* (v1.18) the effects preview (Rodolfo: «show a preview square for the game with the effect applied on the half of the
     screen shown», «can you find a way to make the preview fast?, maybe not cpu based», and then «distribuyelo como en la
     vista de depuracion»): with its checkbox ticked the panel stays in a column on the left and the viewer paints on each
     frame the game at (x, y, width, height), without effects to the left of the line `corte` and with them to the right
     (with `corte` 0, no line: the whole game with its effects, as the panel has asked for since «just show it full now»):
     copies on the card, without going through the CPU. All in fractions of the screen; width 0 = none. If it covers the
     whole screen, that frame's weave is not painted */
  /* (v1.23) `soloIzquierda`: the source to the left of the line; to the right nothing is copied (what the weave painted
     stays: the depth view), and the weave is painted even if the hole covers the screen */
  /* (3.0.32) `efectosEnteros`: two neural models on the line (neural_compare.h): the effects on the whole game and the line only
     dividing the models (neuralLine), so that both sides carry the same effects */
  void ponerVista(float x, float y, float w, float h, float corte, bool soloIzquierda = false, bool efectosEnteros = false, bool effectsPanel = false) {
    vista_[0] = x, vista_[1] = y, vista_[2] = w, vista_[3] = h, vista_[4] = corte;
    vistaSoloIzq_ = soloIzquierda && corte > 0.0f;
    vistaEfectosEnteros_ = efectosEnteros && !vistaSoloIzq_;
    effectsPanelPreview_ = effectsPanel && w > 0.0f && h > 0.0f;
  }
  /* the newest real source (the one that arrived and has not yet gone through frame(), or the last one that did) */
  const VkImg *fuenteReal() const;

  /* (2.7.5) THE NEURAL PLUGIN'S PASS, on the frame that has just arrived (neural_stage.h). Called right after a new source is
     taken (sourceFromDma, sourceFromMemoria, sourceFromRgba) and BEFORE frame generation is given it: the edited picture
     takes the source's place, so the effects, the depth, frame generation and the weave all read it, and both eyes are made
     from the same edit. `format`: the source's. `cut`: this frame does not follow the one before (another window). True:
     the edited picture is the source now. False: the frame goes as it came (no module, the pass off for this content,
     standing aside for a renderer in the game, or the network not ready yet).
     THE PREVIEW'S LINE DIVIDES IT TOO: with the effects preview in sight the pass leaves the picture as it came left of the
     line, like the effects (pintarVista paints the source there, and the source is this). A picture that stands still is
     made again when the line moves or the settings change (neuralRefresh, at every frame drawn).
     The frame as it came is kept until the card has run its pass; the last one stays for those re-runs */
  void setNeuralStage(NeuralStage *stage) { neural_ = stage; }
  /* what the viewer is over now (neuralviewer::Content, -1 not known): told every turn, for a picture that stands still */
  void setNeuralContent(int content, double directHz = -1.0);
  bool neuralSource(int content, VkFormat format, bool cut = false);
  bool neuralAcceptCapture() const;
  long neuralRuns() const { return neuralRuns_; }
  std::string neuralGameStatus() const;

  /* the panel's correction maps (grey R8) */
  void setCorrections(const uint8_t *a, int aw, int ah, const uint8_t *b, int bw, int bh);

  void setField(const LensField &f, const EyePose &e) { field_ = f, eye_ = e, cornersDirty_ = true; }
  void setEye(const EyePose &e) { eye_ = e; cornersDirty_ = true; }
  const EyePose &eye() const { return eye_; }
  const LensField &field() const { return field_; }
  void setPanelPixels(int w, int h) { pw_ = w, ph_ = h, cornersDirty_ = true; }
  WeaveTuning &tuning() { return tune_; }
  void setAtlas(const std::vector<uint8_t> &px, int w, int h);
  void setHud(const std::vector<HudVertex> &v);
  void setHudState(int st) { hudState_ = st; }
  /* (v1.66) with the window in HDR10: the matrix from sRGB to the panel's colours, by rows (panel_colour.h). Before init */
  void setPanelColours(const float m[9]) { for (int i = 0; i < 9; i++) colourM_[i] = m[i]; }
  /* (2.7.5) whether the screen is in HDR now (hdr_watch.h): the window is drawn in HDR10 only then. True when it changed; the swapchain
     is remade with the next resize */
  bool setScreenHdr(bool on) {
    if (screenHdr_ == on) return false;
    screenHdr_ = on;
    return true;
  }
  bool nativeOut() const { return nativeOut_; }
  /* (v1.58) the hub's cursor, on top of everything and woven: its tip and its length in pixels (0 = none), its colour, how much each
     eye shifts at its end and 0..1 of its ring (< 0 without it) */
  void setCursor(float x, float y, float size, const float rgb[3], float depthPx, float pulse) {
    cursor_.at[0] = x, cursor_.at[1] = y, cursor_.at[2] = size, cursor_.at[3] = pulse;
    cursor_.colour[0] = rgb[0], cursor_.colour[1] = rgb[1], cursor_.colour[2] = rgb[2], cursor_.colour[3] = depthPx;
  }
  void noCursor() { cursor_.at[2] = 0.0f; }
  void setDepthShift(float d) { depthShift_ = d; }
  /* how much the head has moved, in half eye distances and already with gain and limit (v0.67): one view, up to one and a half in
     the OEM mode (v1.56, oem::headLimit) */
  void setParalaje(float h, float most = 1.0f) { paralaje_ = h < -most ? -most : (h > most ? most : h); }
  /* (2.4.1) and how much it has moved DOWN, the same way (Full 3D mode only; 0 elsewhere) */
  void setParalajeV(float v, float most = 1.0f) { paralajeV_ = v < -most ? -most : (v > most ? most : v); }
  void setGazeFront(const std::array<float, 4> &bounds) { gazeFront_ = bounds; }
  void setGazeTilt(float x, float y) { gazeTilt_[0] = x; gazeTilt_[1] = y; }
  /* the subject's depth in the map (0..1), for the detail enhancement; < 0 = use the rest plane (v0.68) */
  void setSujeto(float d) { sujeto_ = d; }
  /* Split video: the rows above and below (fraction of the height) woven in 2D with the whole frame, because the player
     painted its bar across there (see barra.h). 0 = none. */
  void setFilas2D(float arriba, float abajo) { filasArriba_ = arriba, filasAbajo_ = abajo; }
  /* `barra_2d = entera`: those rows, whole and as they are (v0.81's strip), without v0.90's cleaning */
  void setFranjaEntera(bool e) { franjaEntera_ = e; }
  /* (v1.18) the "full" split video (proporcion.h): how much each view is enlarged vertically, from 1 to 2 (0 = nothing) */
  void setProporcion(float cuanto) { proporcion_ = cuanto; }
  /* (v1.18) the player's box over the split video (recuadro.h), in the window from 0 to 1; x1 <= x0 = there is none */
  void setRecuadro(float x0, float y0, float x1, float y1) { recuadro_[0] = x0, recuadro_[1] = y0, recuadro_[2] = x1, recuadro_[3] = y1; }
  float proporcion() const { return proporcion_; }
  /* Softened split video (v0.83): the source brings two images side by side and the converter works only with the left one,
     stretched to the full width. On changing it, the depth map there was has to be thrown away (`dropDepthMap`): it
     belonged to another image. */
  void setMediaFuente(bool m) { mediaFuente_ = m; }
  bool mediaFuente() const { return mediaFuente_; }
  void dropDepthMap() { depthUsable_ = false; }
  /* Fine edges (v0.89): the map is uploaded exactly as the network gives it (without spreading it per eye on the CPU) and
     the shader looks for each eye's view point by point. See buscaVista in weave.frag. */
  void setCantosFinos(bool c) { cantosFinos_ = c; }
  bool cantosFinos() const { return cantosFinos_; }
  void setSrcFlipY(bool f) { srcFlipY_ = f; }

  /* off-screen frame: it draws weave + interface in an image of its own and brings it down to the CPU (for --dump, without
     touching the panel). Returns RGBA with the first row at the top.
     `copiaPura` draws the same image WITHOUT weaving (the shader's copy pass): it serves to compare and to know whether a
     flat frame comes from the source or from the weave's computations. */
  bool grab(std::vector<uint8_t> &rgbaTopFirst, std::string *err, bool copiaPura = false);

  /* --- converter of normal video to 3D ------------------------------------------------- The depth model needs a small
     copy of the image (it is reduced on the GPU itself: 1 MB instead of the whole frame's 33 MB) and returns an
     8-bit-per-point map the weave's shader uses to shift each eye's view. */
  bool prepareConverter(int sz, std::string *err);      /* create the small copy and the map */
  bool converterReady() const { return small_.valid(); }
  int converterSize() const { return smallW_; }
  /* source -> RGBA sz x sz. Normally what the converter sees comes out (with `setMediaFuente`, only the left image);
     `entera` = the whole frame no matter what, which is what the player bar's detector needs to compare the two halves. */
  bool readSmall(std::vector<uint8_t> &rgba, std::string *err, bool entera = false, float anchoEntero = 0.0f);
  /* (v1.18) some crops of the source as it is, pixel by pixel (without scaling or going through the weave), to measure it
     on the CPU (reescala.h): `n` crops of `lado` x `lado` with their corner at x0[k], y0[k]; they come out one after
     another in `rgba` (RGBA8). And what the current source measures (0 if there is none) */
  /* (v1.24) Without stopping the card. Rodolfo: «noto pequeños stutters en el video, casi no se sienten»; the log: «leer
     2.2 ms, cuentas 2.7 ms» in each measurement and «adquirir max» of 9 to 12 ms every 5 s (a refresh at 165 Hz is 6).
     Before, it waited for the card (vkDeviceWaitIdle), copied and read, all in the drawing thread. Now they are REQUESTED:
     the copy goes in the next frame's command list, as one more thing, and they are PICKED UP a few frames later, when that
     list has finished */
  bool pedirRecortes(const int *x0, const int *y0, int n, int lado, std::string *err);
  bool tomarRecortes(std::vector<uint8_t> &rgba);   /* true when they are ready (and takes them) */
  /* (v1.26) the small copy for the network, the same: it is requested, the next frame's command list paints and copies it
     and it is picked up a few frames later. See readSmall in vkweave.cpp */
  /* (2.0) `part`, x, y, width and height from 0 to 1: the copy is of that part of the image alone */
  bool pedirChico(std::string *err, const float *part = nullptr, bool whole = false, game_depth::GuideCapture guide = {});
  bool tomarChico(std::vector<uint8_t> &rgba, game_depth::GuideCapture *guide = nullptr);
  bool chicoPendiente() const { return chicoEstado_ != 0; }
  int fuenteAncho() const;
  int fuenteAlto() const;
  /* (v1.18) `anchoEntero` > 0: the copy comes out WITHOUT deforming, as if the whole frame measured that in width (the
     height is the copy's): only its left part fits. To measure shapes (apretado.h); without aspect or box */
  bool setDepthMap(const uint8_t *g, int w, int h, std::string *err);
  /* the same, with the map already spread per eye (two bytes per point: left, right) */
  bool setDepthMapRG(const uint8_t *rg, int w, int h, std::string *err);
  /* fine edges (v0.89): the map exactly as the network gives it and, with it, the colour of the image that gave it (four
     bytes per point: depth, red, green, blue). See afinar() in weave.frag. */
  /* (v1.45) what the map put next is: 1 = a network's (1.5 in games) · 2, 3, 4 = the game's own depth, see exactDepth_ · 5 = (2.0) the desktop's, with its
     edges in their place and without colours */
  void setExactDepth(float what) { exactDepth_ = what; }
  bool setDepthMapGuia(const uint8_t *rgba, int w, int h, std::string *err);
  /* The depth debug view (v1.12): with it on, instead of the two views one sees flat the depth the weave uses (grey, white
     = near), on top of it the saliency in orange and in cyan what falls on the screen plane. `setSaliencia` uploads
     DepthNet's grid (rejillaSaliencia, side x side, R8). */
  /* (2.0) the video that is drawn here, a wallpaper's or a screen saver's: RGBA, w x h. It takes the place of the saliency's texture, which Full 3D mode
     does not use */
  bool setWall(const uint8_t *rgba, int w, int h, std::string *err);
  bool hasWall() const { return wall_.valid(); }
  /* (2.6.17) the depth of a mono video screen saver that covers the screen (desk3d::Session::saverVideo): side x side, 255 = near. The recorded
     drawing shifts each eye by it, as the windows; null = without it */
  bool setSaverDepth(const uint8_t *map, int side, std::string *err);
  /* Before init: whether the shader carries what follows. `mediaFirst`: the viewer starts over a video and may turn into the
     desktop's in place, so it also gets the media pipelines. MEASURED on an RTX 5080 at 4K over the same YouTube video: 14.5 ms
     per frame with the desktop's variant, 1.0 with the media one, and a 165 Hz refresh lasts 6.06 */
  void withScenes(bool on, bool mediaFirst = false) { scenes_ = on, mediaFirst_ = on && mediaFirst, drawsDesktop_ = !mediaFirst_; }
  // Set by the viewer only for a game presented without frame generation.
  void drawOriginalGame(bool on) {
    if (originalGame_ != on) composition_.valid = false;
    originalGame_ = on;
  }
  void drawDesktop(bool on) { if (drawsDesktop_ != on) roleTraced_ = composition_.valid = false; drawsDesktop_ = on; }   /* at any time: whether what is drawn now is the desktop */
  /* (2.0) what there is on the desktop besides its windows (scene, in weave.frag): 0 nothing of ours, 9 the video of two images, 13 the screen saver;
     and how much of it there is */
  void setScene(int which, float amount, bool ordinaryVideoWallpaper = false) {
    scene_[0] = (float)which;
    scene_[1] = amount;
    ordinaryVideoWallpaper_ = ordinaryVideoWallpaper;
  }
  bool setDesktopReveal(std::shared_ptr<const desk3d::RevealFrame> frame);
  /* (3.6.32) the desktop seen through translucent windows goes back to its own depth (desk_see_through.h). It uploads the
     desktop's picture in bands, a few megabytes in each draw, and comes in little by little: while seeThroughBusy(), draw on */
  bool setDesktopSeeThrough(std::shared_ptr<const desk3d::SeeThroughFrame> frame, const std::array<float, 8> &rects = {});
  bool seeThroughBusy() const;
  /* the screen saver's drawing (SPIR-V), and what it takes: the weave puts the size, the eye and the shifts */
  bool setSaver(const std::vector<uint32_t> &spirv, std::string *err, const meshes::File *solids = nullptr);
  void setSolids(std::vector<meshes::Draw> &&d) { solids_ = std::move(d); }
  /* (1.98) the windows' pictures that get out of the way (dodge.h), and where each one is now */
  bool setSaverCards(const std::vector<ScenePass::Picture> &pictures, std::string *err) { return saverPass_.setCards(pictures, 18, err); }
  void setCards(const std::vector<ScenePass::Card> &c) { cards_ = c; }
  SceneBlock &saverBlock() { return saver_; }
  void setVerProfundidad(bool v) { verProfundidad_ = v; }
  bool verProfundidad() const { return verProfundidad_; }
  void setCompactDepth(bool show) { compactDepth_ = show; }
  void setCompactDepthMix(float value) { compactDepthMix_ = value; }
  bool panelDepthComparison() const { return vistaSoloIzq_; }
  // The normalized position of the divider in the standalone comparison.
  void setVerMezcla(float f) { verMezcla_ = f < 0.0f ? 0.0f : (f > 1.0f ? 1.0f : f); }
  float verMezcla() const { return verMezcla_; }
  // On the map side of that comparison, how much of the image is seen over the map (0 = only the map, 1 = only the image).
  void setDepthBlend(float f) { depthBlend_ = f < 0.0f ? 0.0f : (f > 1.0f ? 1.0f : f); }
  bool setSaliencia(const uint8_t *s, int lado, std::string *err);
  /* how many refining passes have been drawn and how many were saved because nothing had changed */
  void cuentaAfinado(long *hechos, long *ahorrados) const { *hechos = finoHechos_, *ahorrados = finoAhorrados_; }
  bool hasDepthMap() const { return depthUsable_; }
  void setConverter(float gain, float ref, bool on) { convGain_ = gain, convRef_ = ref, convOn_ = on; }
  /* for the dump: being able to turn the relief off for a moment and leave it as it was */
  bool converterOn() const { return convOn_; }
  float converterGain() const { return convGain_; }
  float converterRef() const { return convRef_; }
  /* The jitter of the shift, the width of the edge's bridge and the phase jitter came from an environment variable read
     ONLY once at start-up (ODYSSEYVK_DITHER / _CANTO / _FASE_TEMBLOR). Now they are members, so that the development window
     can move them with the viewer open; the starting value is exactly the usual one. */
  void setTemblor(float px) { temblorPx_ = px; }
  void setCanto(float v) { cantoS_ = v > 0.0f ? v : 0.004f; }
  void setFaseTemblor(float v) { faseTemblor_ = v > 0.0f && v < 1.0f ? v : 0.0f; }
  float temblor() const { return temblorPx_; }
  float canto() const { return cantoS_; }
  float faseTemblor() const { return faseTemblor_; }
  /* The same with the pitch of the written grid: the configuration's `rampa_x`/`rampa_y` were an environment variable read
     once, and now they can be moved with the window open. They are added to what the keys `[` `]` and `;` ' carry
     (tune_.rampaDX/rampaDY), and the total is still limited. */
  void setRampaBase(bool ejeX, float v) {
    const float t = (v > -0.05f && v < 0.05f) ? v : (v >= 0.05f ? 0.05f : -0.05f);
    if (ejeX) rampaBaseX_ = t; else rampaBaseY_ = t;
  }
  float rampaBase(bool ejeX) const { return ejeX ? rampaBaseX_ : rampaBaseY_; }

  /* (v1.18) ShaderBeam (haz.h): the simulator of a CRT's beam (or the simple BFI) at the end of the weave, on every refresh.
     `hzPanel` is the panel's (165 on the G90XF). With it on, `frame` counts the refreshes and paints the one due */
  bool ponerHaz(const haz::Ajustes &a, double hzPanel, int autoScans = 1);
  bool hazEncendido() const { return haz_.puesto && haz_.modo != haz::Apagado; }   /* its switch */
  /* and working: (v1.70) by itself, it waits until the video's pace is known, and steps aside when about as many frames come out as the
     panel has refreshes (the brightness goes back to the usual one and nothing is spent) */
  bool hazPuesto() const { return hazEncendido() && (!haz_.porSiSolo() || hazDrive_.ready); }
  /* (v1.70) by itself: at how many Hz the CRT goes, and how far it is from the frames; before each `frame` */
  void hazPulso(const haz::Drive &d, int lost);   /* `lost`: the refreshes the viewer has not painted since the last one */
  const haz::Drive &hazDrive() const { return hazDrive_; }
  const haz::Beam &hazBeam() const { return hazBeam_; }
  bool hazNuevoCiclo() const { return !hazPuesto() || (haz_.porSiSolo() ? hazBeam_.fresh : haz::fase(hazCuenta_, hazN_).cicloNuevo); }
  /* panel refreshes per CRT refresh (2.75 at 165/60); (v1.71) by itself, without the nudges of this refresh (hazN_) */
  float hazRefrescos() const { return haz_.porSiSolo() && hazDrive_.ready ? (float)hazDrive_.n : hazN_; }
  const haz::Ajustes &hazAjustes() const { return haz_; }
  double hazHzPanel() const { return hazHzPanel_; }   /* the panel Hz the computations were made with */
  bool hazDepura() const { return hazEncendido() && haz_.depura; }   /* the debug view (haz.h) */
  /* (v1.25) where that view goes: the panel's hole and the line (haz::Zona). Without the panel, the whole screen and in the
     middle */
  void ponerZonaHaz(const haz::Zona &z) { hazZona_ = z; }
  const haz::Zona &zonaHaz() const { return hazZona_; }
  /* the next `frame` starts a CRT refresh: it is when the viewer takes the game's new frame (that way the beam does not
     paint half a frame of one and half of another; ShaderBeam's NewInputRequired). Without the beam, always */
  bool hazTomaCuadro() const { return !hazPuesto() || (haz_.porSiSolo() ? (hazDrive_.loose ? hazBeam_.fresh : hazBeam_.takes()) : haz::fase(hazCuenta_, hazN_).cicloNuevo); }
  /* for the dump's measurement: the refresh the next `frame` or `grab` paints (-1 = the one due) */
  void setBfiDepth(float depth) { bfiDepth_ = depth; }
  float hazModulation() const { return beamModulation_; }
  void hazSetModulation(float strength) { beamModulation_ = strength; }
  void hazFijarRefresco(long long k) { hazFijo_ = k; }
  uint64_t hazCuenta() const { return hazCuenta_; }
  void acquireDesktopImage();
  /* a whole frame: acquire, draw weave + interface, present */
  using BeforePresent = std::function<void(const frame_trace::Presented &)>;
  bool frame(std::string *err, bool onlyIfReady = false, frame_trace::Presented *presented = nullptr,
             const BeforePresent &beforePresent = {});
  /* Where presenting spends its time (experimental branch, stutters): on the CPU, waiting for the card to finish this
     slot's previous frame (valla), waiting for a free swapchain image (adquirir) and handing over (presentar); and on the
     CARD, what our frame really took (timestamps at the beginning and the end of its command list). Maxima and averages
     since the last call, in ms; the call sets them to zero. */
  struct TiemposCuadro {
    double vallaMax = 0, adquirirMax = 0, presentarMax = 0, gpuMax = 0, gpuMedia = 0;
    long n = 0, gpuN = 0;
    long desktopFrames = 0, desktopStable = 0, desktopReused = 0, desktopPatched = 0;
    uint64_t desktopPatchPixels = 0;
    long gameFrames = 0, gameReused = 0, gamePatched = 0;
    uint64_t gamePatchPixels = 0;
    double acquireMs = 0.0;
    void recordAcquire(double ms) {
      acquireMs += ms;
      if (ms > adquirirMax) adquirirMax = ms;
    }
    /* (3.2.36) the card time by stage, means in ms: the copies and the small pass, the fine edges and the effects, the weave
       with the interface, and the output pass (in HDR10 the only one that writes the screen image, so a wait for the
       compositor to give that image back falls in it; without HDR10 the weave writes it and the wait falls there) */
    double stage[4] = {0, 0, 0, 0};
  };
  TiemposCuadro tomaTiempos();
  /* enlarges the limits per eye (+12.67 / -9.98 px) by that factor: the performance mode without a network exaggerates the
     3D, and without enlarging the limits the extra relief was squashed against them (experimental branch) */
  void setTopeEscala(float f) { topeEscala_ = f < 1.0f ? 1.0f : (f > 4.0f ? 4.0f : f); }
  bool resize(int w, int h);   /* swapchain lost (window changed or out of date) */
  bool lost() const { return lost_; }
  /* (2.6.17) how the swapchain presents: FIFO (the default: one picture per refresh, the present call waits) or Mailbox
     (the newest picture replaces the one waiting and the call never waits), where the surface offers it. Changing it
     marks the swapchain lost, so that the loop makes it again. With Mailbox the loop paces itself (fg_pacing.h) */
  void setMailbox(bool on) {
    if (on == wantMailbox_) return;
    wantMailbox_ = on;
    if (sc_) lost_ = true;
  }
  bool mailbox() const { return pm_ == VK_PRESENT_MODE_MAILBOX_KHR; }
  /* (2.6.17) for the just-in-time pace (fg_pacing.h, JustInTime): each present carries a number, and waitPresented waits (40 ms
     at most) until the last one is on screen. False = nothing new was presented since the last wait, the card cannot say, or
     the wait gave up */
  void setPresentIds(bool on) { presentIds_ = on && dev_ && dev_->presentWait(); }
  bool presentIds() const { return presentIds_; }
  /* (2.7.x) `behind`: the picture so many presents before the last one (a compositor shows each a refresh later: fg_pacing.h) */
  int waitPresented(int behind = 0);   /* 1 = it is on screen now · 0 = nothing new was presented · -1 = the card cannot say, or the wait gave up */
  uint64_t presentedId() const { return waitedId_; }   /* the one waitPresented last waited for */
  /* (3.0.22) without waiting: whether the picture with this number is done (shown, or replaced by a later one) */
  bool presentDone(uint64_t id);
  uint64_t presentCount() const { return presentId_; }
  void waitIdle();

private:
  static constexpr uint32_t kWeaveImageBindings = 13, kComparisonBinding = 9, kBackdropBinding = 10, kAverageBinding = 12;

  struct WeaveImages {
    VkImageView source;
    VkImageView refinement = VK_NULL_HANDLE;
    VkImageView reveal = VK_NULL_HANDLE;
    bool externalSource = false;
    VkImageView comparisonSource = VK_NULL_HANDLE;
    bool externalComparisonSource = false;
    VkImageView backdrop = VK_NULL_HANDLE, seeThrough = VK_NULL_HANDLE, backdropAverage = VK_NULL_HANDLE;
    bool externalBackdrop = false;   /* both the backdrop and its average: the effects' chain and the split remake theirs */
    VkImageView videoDesktop = VK_NULL_HANDLE;    // binding 7 is free outside the screen saver
    VkImageView glassDesktop = VK_NULL_HANDLE;    // binding 8 is free as well
  };

  struct WeaveBindings {
    std::array<VkImageView, kWeaveImageBindings> views{};
    VkSampler sampler = VK_NULL_HANDLE;
    VkBuffer ubo = VK_NULL_HANDLE;
  };

  struct FrameSlot {
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    VkSemaphore sem = VK_NULL_HANDLE;
    VkDescriptorSet weave = VK_NULL_HANDLE, hud = VK_NULL_HANDLE;
    WeaveBindings weaveBindings, refineBindings;
    VkImageView hudAtlas = VK_NULL_HANDLE;
    VkBuffer vbo = VK_NULL_HANDLE;
    VkDeviceMemory vboMem = VK_NULL_HANDLE;
    void *vboMapped = nullptr;
    bool hudUploaded = false;
    VkBuffer ubo = VK_NULL_HANDLE;
    VkDeviceMemory uboMem = VK_NULL_HANDLE;
    void *uboMapped = nullptr;
    /* the map's refining pass (v0.89) has its own bindings and parameters */
    VkDescriptorSet weavePre = VK_NULL_HANDLE;
    VkBuffer uboPre = VK_NULL_HANDLE;
    VkDeviceMemory uboPreMem = VK_NULL_HANDLE;
    void *uboPreMapped = nullptr;
    VkBuffer revealStage = VK_NULL_HANDLE;
    VkDeviceMemory revealMemory = VK_NULL_HANDLE;
    void *revealPixels = nullptr;
    size_t revealCapacity = 0;
    VkBuffer seeStage = VK_NULL_HANDLE;
    VkDeviceMemory seeMemory = VK_NULL_HANDLE;
    void *seePixels = nullptr;
    size_t seeCapacity = 0;
    int gen = -1;         /* generation of the source this slot used */
  };

  struct Keep {
    VkImg img;
    int gen = -1;
    VkFormat memoryFormat = VK_FORMAT_UNDEFINED;
    frame_trace::Capture capture;
    bool pooled = false;   /* (2.7.5) one of the neural pass's own pictures: its pool keeps it */
  };

  struct MemoryUploadSlot {
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    VkBuffer stage = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    void *pixels = nullptr;
    VkDeviceSize capacity = 0;
    VkImg dmaSource{};
    std::shared_ptr<const void> dmaLease;
    uint64_t externalOwner = 0;   /* (3.5.6) the pool an external copy in flight reads; 0 once its fence is seen */
  };

  bool createSwapchain(int w, int h, std::string *err);
  void destroySwapchain();
  // Source copies, thumbnails and a fallback refinement need the general shader
  // of the current role, never the full-source-only fast pass.
  VkPipeline generalPipeline() const { return !drawsDesktop_ && mediaWeavePipe_ ? mediaWeavePipe_ : weavePipe_; }
  VkPipeline stereoPipeline() const;
  bool createPipelines(std::string *err);
  void destroyPipelines();
  bool createFrames(std::string *err);
  void destroyFrames();
  /* canales=2 is the depth map, which carries one channel per eye (R8G8: .r left, .g right). Each eye sees the map already
     put in its destination place and with the hole behind the edge filled; see src/hoyos.cpp. */
  bool uploadR8(const uint8_t *px, int w, int h, VkImg &out, std::string *err,
                VkFormat fmt = VK_FORMAT_R8_UNORM, int canales = 1);
  bool uploadRgba8(const uint8_t *px, int w, int h, VkImg &out, std::string *err);
  /* (3.2.36) four, not two: an upload ends only after the frames queued before it on the same queue, and with two the direct
     frames found both busy one turn in three (22 of the game's 60 frames taken at 33 turns a second, 12 Dec 2026) */
  std::array<MemoryUploadSlot, 4> memoryUploads_{};
  std::array<directupload::ReadSlot, directupload::MaxSlots> directHosts_;
  VkImg spareMemorySource_{};
  VkFormat spareMemoryFormat_ = VK_FORMAT_UNDEFINED, nextMemoryFormat_ = VK_FORMAT_UNDEFINED;
  MemoryUpload uploadCapture(const uint8_t *px, int w, int h, int stride, VkFormat format, std::string *err,
                             const std::function<bool()> &validCopy, const directupload::Region *host,
                             VkImg *dma, std::shared_ptr<const void> dmaLease, const ExternalFrame *external = nullptr);
  bool prepareMemoryUpload(MemoryUploadSlot &slot, VkDeviceSize size, std::string *err);
  void replaceSource(VkImg img, VkFormat memoryFormat = VK_FORMAT_UNDEFINED);
  void barrier(VkCommandBuffer cb, VkImage img, VkImageLayout from, VkImageLayout to, VkAccessFlags srcA,
               VkAccessFlags dstA);
  void fillUbo(uint8_t *dst);
  VkDescriptorSet newSet(VkDescriptorSetLayout lay);
  void writeWeaveSet(VkDescriptorSet set, VkBuffer ubo, const WeaveImages &images, WeaveBindings *bindings = nullptr);
  void destroyDescriptorImage(VkImg &image);
  bool prepareReveal(FrameSlot &slot);
  void recordReveal(VkCommandBuffer cb, const FrameSlot &slot, bool upload);
  void revealParams(uint8_t *ubo) const;
  struct SeeUpload { bool map = false; int from = 0, to = 0; VkDeviceSize videoOffset = 0, glassOffset = 0; };
  SeeUpload prepareSeeThrough(FrameSlot &slot);
  void recordSeeThrough(VkCommandBuffer cb, const FrameSlot &slot, const SeeUpload &upload);
  float seeThroughAmount();
  bool prepareSeeEffects(bool effectsShown, bool whole, bool settled, int w, int h);
  bool seeReady() const;
  /* The refining pass (v0.89): before the weave, the source's depth with the edge in its place (afinar() in weave.frag) is
     drawn, once per pixel, in an image of the screen's size; the weave reads it from there when looking for each eye's
     view. */
  bool asegurarFino(int w, int h);
  void pasoFino(VkCommandBuffer cb, VkDescriptorSet set);
  void uboDelAfinado(uint8_t *dst) const;
  void writeHudSet(VkDescriptorSet set, VkImageView atlasView);

  VkDev *dev_ = nullptr;
  VkSurfaceKHR surface_ = VK_NULL_HANDLE;
  VkSwapchainKHR sc_ = VK_NULL_HANDLE;
  VkFormat fmt_ = VK_FORMAT_UNDEFINED;
  VkColorSpaceKHR cs_ = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
  /* (v1.66) with the monitor in HDR and ODYSSEYVK_HDR10=1: everything is drawn as always into `present_` (fmt_) and a last pass
     writes it in PQ (native_out.frag). `swFmt_`: the swapchain's format, the same as fmt_ otherwise */
  bool nativeOut_ = false;
  VkFormat swFmt_ = VK_FORMAT_UNDEFINED;
  VkImg present_;
  VkDescriptorSetLayout outSetLay_ = VK_NULL_HANDLE;
  VkDescriptorPool outPool_ = VK_NULL_HANDLE;
  VkDescriptorSet outSet_ = VK_NULL_HANDLE;
  VkPipelineLayout outLay_ = VK_NULL_HANDLE;
  VkPipeline outPipe_ = VK_NULL_HANDLE;
  bool screenHdr_ = true;       /* (2.7.5) the screen in HDR (hdr_watch.h)
                                   */
  float nativeColour_ = 1.0f;   /* how much of each eye's colour is converted before the weave */
  float colourM_[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};   /* to what: panel_colour.h, by rows */
  float nativeParts_ = 0.0f;   /* 1 the workshop's three parts; over 1, the test's two sides (hdr_eyes.h) */
  /* (2.7.5) the preview's colour as the weave gives it (shaders/vista_colour.frag): the preview is copied into `vistaTmp_` and drawn from it
     onto the screen with the weave's contrast and toPanel, without its interleave */
  VkImg vistaTmp_;
  VkDescriptorSetLayout vistaSetLay_ = VK_NULL_HANDLE;
  VkDescriptorPool vistaPool_ = VK_NULL_HANDLE;
  VkDescriptorSet vistaSet_ = VK_NULL_HANDLE;
  VkPipelineLayout vistaLay_ = VK_NULL_HANDLE;
  VkPipeline vistaPipe_ = VK_NULL_HANDLE;
  bool vistaColourFailed_ = false;
  bool vistaColourWanted() const;
  float vistaBeam() const;   /* (3.1.2) ShaderBeam's average light on the flat preview, in the panel's values (1: none) */
  bool prepareVistaColour(VkExtent2D size);
  void destroyVistaColour();
  bool nativeOff_ = false;   /* its pass could not be made: not tried again */
  bool createNativeOut(std::string *err);
  bool prepareNativeOut(int w, int h, std::string *err);
  void destroyNativeOut();
  void drawNativeOut(VkCommandBuffer cb, uint32_t idx, bool reused);
  VkPresentModeKHR pm_ = VK_PRESENT_MODE_FIFO_KHR;
  bool wantMailbox_ = false;
  bool presentIds_ = false;
  uint64_t presentId_ = 0, waitedId_ = 0;   /* of this swapchain: the last one presented and the last one waited for */
  PFN_vkWaitForPresentKHR waitForPresent_ = nullptr;
  VkExtent2D ext_{};
  std::vector<VkImage> imgs_;
  std::vector<VkImageView> views_;
  // Presentation may still be waiting after a frame slot's fence signals.
  // The next acquire of this specific image makes its semaphore reusable.
  std::vector<VkSemaphore> readyToPresent_;

  VkDescriptorSetLayout srcSetLay_ = VK_NULL_HANDLE, hudSetLay_ = VK_NULL_HANDLE;
  VkPipelineLayout weaveLay_ = VK_NULL_HANDLE, hudLay_ = VK_NULL_HANDLE;
  VkPipeline weavePipe_ = VK_NULL_HANDLE, refinePipe_ = VK_NULL_HANDLE, hudPipe_ = VK_NULL_HANDLE;
  VkPipeline fullSourcePipe_ = VK_NULL_HANDLE;
  VkPipeline desktopPipe_ = VK_NULL_HANDLE;
  bool desktopTraced_ = false;
  VkPipeline mediaWeavePipe_ = VK_NULL_HANDLE;   /* the general weave without the desktop, for a viewer that carries both */
  VkPipeline flatPipe_ = VK_NULL_HANDLE;
  VkPipeline flatPlainPipe_ = VK_NULL_HANDLE;
  bool fullSourceTraced_ = false, roleTraced_ = false;
  /* (v1.58) the woven cursor: one pipeline per channel (see cursor.frag) */
  VkPipelineLayout cursorLay_ = VK_NULL_HANDLE;
  VkPipeline cursorPipe_[3] = {VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE};
  struct CursorPush {
    float at[4] = {0, 0, 0, -1};
    float colour[4] = {0, 0, 0, 0};
    int channel = 0;
    VkRect2D bounds(VkExtent2D ext) const;
  } cursor_;
  // Only the last composition can be in present_. Slot-local UBO addresses
  // and DMA descriptors are not content identities.
  struct CompositionStamp {
    std::array<uint8_t, kUboBytes> uniforms{};
    std::array<VkImageView, kWeaveImageBindings> views{};
    VkSampler sampler{};
    VkImageView source{}, backdrop{};
    uint64_t generation = 0, depth = 0;
    CursorPush cursor{};
    bool valid = false;
    // setHud may be called more than once between two actual submissions.
    VkRect2D hudDamage{};
    bool sameScene(const CompositionStamp &other) const;
    bool sameCursor(const CompositionStamp &other) const;
  } composition_;
  CompositionStamp compositionStamp(const WeaveBindings &bindings, VkImageView source, VkImageView backdrop) const;
  bool originalGame_ = false;
  bool canKeepComposition(VkPipeline pipe, bool game) const;
  struct HudPush {   /* hud.vert's block */
    float w = 0, h = 0, hdr = 0, pad = 0;
    float m[3][4] = {};
  };
  HudPush hudPush(VkExtent2D ext) const;
  void drawCursor(VkCommandBuffer cb, VkRenderingInfo &ri, VkRenderingAttachmentInfo &att, VkDescriptorSet set, VkExtent2D ext);
  VkDescriptorPool pool_ = VK_NULL_HANDLE;

  std::vector<FrameSlot> slots_;
  VkQueryPool marcas_ = VK_NULL_HANDLE;      /* kStamps timestamps per slot: the frame's start, three stage ends and its end */
  static constexpr uint32_t kStamps = 5, kStampQueries = 64;
  uint64_t timestampMask_ = 0;
  double lastWeaveMs_ = 0.0;
  double stageSum_[4] = {0, 0, 0, 0};
  std::vector<bool> marcasPuestas_;
  double periodoMarcaNs_ = 0.0;              /* ns per tick of the card's clock (0 = no timestamps) */
  TiemposCuadro tiempos_{};
  double gpuSuma_ = 0.0;
  VkFence desktopAcquireFence_ = VK_NULL_HANDLE;
  uint32_t desktopImage_ = UINT32_MAX;
  size_t frameNo_ = 0;
  bool lost_ = false;

  std::vector<Keep> keep_; /* live sources: each frame slot points to a generation */
  uint64_t gen_ = 0;
  VkImg next_{};           /* new source waiting to come in */
  frame_trace::Capture nextCapture_;
  /* (2.7.5) the neural pass (neuralSource, above) */
  NeuralStage *neural_ = nullptr;
  double directHz_ = -1.0;     /* refresh budget for direct or handed-off game frames; negative outside these paths, zero if unknown */
  bool directPassAllowed(const neuralviewer::DirectPassKey &key, double now);
  bool sourcePacedNeural() const;
  bool gameNeuralPreview() const;
  neuralviewer::DirectPassCost directPass_;
  neuralviewer::DirectPassKey timedKey_;
  bool directTimingPending_ = false;
  neuralviewer::PassAction passAction_ = neuralviewer::PassAction::Off;
  uint64_t budgetedSubmits_ = 0;
  frame_trace::OriginalPresents originalPresents_;
  bool lastGamePictureEdited_ = false;
  struct NeuralRaw {       /* a frame as it came, kept while a run may still read it */
    VkImg img;
    VkFormat memoryFormat = VK_FORMAT_UNDEFINED, format = VK_FORMAT_UNDEFINED;
    uint64_t run = 0;
    frame_trace::Capture capture;
  };
  struct NeuralOut {       /* an edited picture: free again when no slot shows it and it is not waiting to come in */
    VkImg img;
    bool fresh = true, retired = false;
    uint64_t writer = 0;   /* an unshown probe may still be writing this image */
  };
  std::vector<NeuralRaw> neuralRaws_;
  std::vector<NeuralOut> neuralPool_;
  VkFormat neuralPoolFormat_ = VK_FORMAT_UNDEFINED;
  int neuralPoolW_ = 0, neuralPoolH_ = 0;
  bool nextPooled_ = false, neuralShown_ = false;
  int neuralContent_ = -1;
  VkImage neuralCame_ = VK_NULL_HANDLE;     /* the last frame offered, as it came, and its format */
  VkFormat neuralCameFormat_ = VK_FORMAT_UNDEFINED;
  std::chrono::steady_clock::time_point neuralTried_{};
  float neuralSplit_ = -1.0f;
  uint64_t neuralSerial_ = 0;
  long neuralRuns_ = 0;
  float neuralLine(int w, int h) const;
  NeuralOut *neuralTarget(int w, int h, VkFormat format);
  NeuralStage::Depth neuralDepth() const;
  void neuralRelease(bool keepLast);
  void neuralRefresh();
  void neuralDropAll();
  VkImageView fuenteGenerada_ = VK_NULL_HANDLE;   /* (v1.18) */
  frame_trace::Generated generatedIdentity_;
  VkImage fuenteGeneradaImg_ = VK_NULL_HANDLE;
  int fuenteGeneradaW_ = 0, fuenteGeneradaH_ = 0;
  VkImageView efectosDeGenerada_ = VK_NULL_HANDLE;   /* the generated one that last went through the effects (null: it was the real one) */
  long efectosEnGenerados_ = 0;
  CadenaEfectos efectos_;                          /* (v1.18) */
  int efectosGen_ = -1;                            /* the source that already went through the effects */
  uint64_t efectosMapaGen_ = ~0ull;                 /* (v1.18) the map the chain last ran with */
  bool efectosEnPantalla_ = true;                  /* (v1.18) */
  /* (v1.18) the effects view: the panel's hole, whether the swapchain lets its images be copied to, and the line's target */
  float vista_[5] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
  bool effectsPanelPreview_ = false;
  bool vistaSoloIzq_ = false;
  bool vistaEfectosEnteros_ = false;   /* (3.0.32) ponerVista: the effects on both sides of the line */
  haz::Ajustes haz_;                               /* (v1.18) ShaderBeam */
  float beamModulation_ = 1.0f, bfiDepth_ = 0.0f;
  float hazN_ = 1.0f;                              /* panel refreshes per CRT refresh, with the LCD slip */
  double hazHzPanel_ = 0.0;
  haz::Drive hazDrive_;                            /* (v1.70) by itself */
  haz::Beam hazBeam_;
  std::chrono::steady_clock::time_point hazLuzAt_{};
  float hazLuz_ = 1.0f;                            /* the gain being painted: it goes to its own little by little, and to 1 when aside */
  haz::Zona hazZona_;                              /* (v1.25) the debug view: the hole and the line */
  /* (v1.26) the small copy without waiting (0 nothing, 1 requested, 2 recorded in frame chicoCuadro_) and the map to be
     copied */
  float smallPart_[4] = {0, 0, 0, 0};   /* (2.0) the part of the image the requested copy is of; width 0 = all of it */
  game_depth::GuideCapture smallGuide_;
  float scene_[2] = {0.0f, 0.0f};
  bool ordinaryVideoWallpaper_ = false;
  bool scenes_ = false, mediaFirst_ = false, drawsDesktop_ = true;
  VkImg revealImage_{};
  std::shared_ptr<const desk3d::RevealFrame> revealFrame_;
  std::weak_ptr<const desk3d::RevealFrame> revealUploaded_;
  std::array<uint64_t, 4> revealVersions_{};
  bool needsRevealCopy(int side) const;
  bool revealFailed_ = false, revealInitialized_ = false, revealContainsPixels_ = false;
  VkImg seeBackdrop_{}, seeMap_{}, seeVideo_{};
  VkImg seeGlass_{};
  bool videoLaidOut_ = false, glassLaidOut_ = false;
  std::shared_ptr<const desk3d::SeePicture> glassPicture_;
  std::weak_ptr<const desk3d::SeePicture> glassUploaded_, underUploaded_;
  std::shared_ptr<const desk3d::SeeVideoPicture> videoPicture_;
  std::weak_ptr<const desk3d::SeeVideoPicture> videoUploaded_;
  /* the desktop's effects over its picture: what is taken off and put back has to look like what the window came with */
  CadenaEfectos seeEffects_;
  SeeSplit seeSplit_;
  bool effectsSplit_ = false;                      /* the effects' output was made without the desktop's detail */
  uint64_t seeEffectsSettings_ = 0, seeEffectsSerial_ = 0;
  double seeAsked_ = -1.0;                         /* since when there is something to correct */
  bool seeEffectsRun_ = false;                     /* in this draw */
  VkImageView seeView_ = VK_NULL_HANDLE;           /* the picture the weave reads: with the effects, or as it came */
  std::array<float, 8> seeRects_{}, splitRects_{};
  std::shared_ptr<const desk3d::SeeThroughFrame> seeFrame_;
  std::weak_ptr<const desk3d::SeeThroughFrame> seeUploaded_;
  uint64_t maskUploaded_ = 0;
  uint64_t seeSerial_ = 0;             /* the desktop picture that is, or is being, uploaded */
  int seeRow_ = 0, seeRowEnd_ = 0;     /* its rows still to go */
  bool seeWhole_ = false, seeFailed_ = false, seeBackdropLaidOut_ = false, seeMapLaidOut_ = false;
  double seeSince_ = -1.0;             /* when it started to be shown */
  SceneBlock saver_;
  ScenePass saverPass_;
  std::vector<meshes::Draw> solids_;
  std::vector<ScenePass::Card> cards_;
  bool saverInit_ = false;
  VkImg saverC_, saverD_;   /* its colour and how near it is, one eye per half */
  bool saverOn() const { return scene_[0] == 13.0f && scene_[1] > 0.0f && saverPass_.ready() && saverC_.valid(); }
  bool ensureSaver(int w, int h);
  void drawSaver(VkCommandBuffer cb, int use, VkImageView src);
  VkImg wall_;
  VkBuffer wallStage_ = VK_NULL_HANDLE;
  VkDeviceMemory wallStageMem_ = VK_NULL_HANDLE;
  int wallW_ = 0, wallH_ = 0;
  bool wallToCopy_ = false;
  void recordWall(VkCommandBuffer cb);
  VkImg saverDepth_;
  VkBuffer saverDepthStage_ = VK_NULL_HANDLE;
  VkDeviceMemory saverDepthStageMem_ = VK_NULL_HANDLE;
  int saverDepthSide_ = 0;
  bool saverDepthToCopy_ = false, saverDepthOn_ = false;
  std::vector<uint8_t> saverDepthRgba_;
  void recordSaverDepth(VkCommandBuffer cb);
  int chicoEstado_ = 0;
  bool smallWhole_ = false;
  uint64_t chicoCuadro_ = 0;
  size_t chicoHueco_ = 0;   /* (v1.30) the frame slot whose command list recorded it: its fence says when the card finished */
  bool mapaPorCopiar_ = false;
  bool prepararChico(VkImageView fuente, bool entera, float anchoEntero, std::string *err, const float *part = nullptr);
  void grabarPaseChico(VkCommandBuffer cb);
  bool leerChico(std::vector<uint8_t> &rgba, std::string *err);
  void grabarMapa(VkCommandBuffer cb);
  uint64_t hazCuenta_ = 0;                         /* refreshes presented with the beam since it was turned on */
  long long hazFijo_ = -1;                         /* (the measurement) the refresh being painted, -1 = hazCuenta_ */
  void hazAlUbo(uint8_t *dst) const;
  bool swapCopiable_ = false;
  VkImg blanco_{};
  void pintarVista(VkCommandBuffer cb, VkImage destino, VkImageView destinoView, VkExtent2D lienzo, const VkImg &fuente, VkImage conEfectos);
  VkImg black_{};          /* spare in case there is no source yet */
  VkImg corrA_{};          /* neutral if there are no files */
  VkImg corrB_{};
  VkImg atlas_{};
  VkImg small_{};          /* small copy of the source, for the depth model */
  VkBuffer smallStage_ = VK_NULL_HANDLE;   /* where the copy comes down to the CPU */
  VkImg recorte_{};                        /* (v1.18) the source's crops, in a row (leerRecortes) */
  VkBuffer recorteStage_ = VK_NULL_HANDLE;
  VkDeviceMemory recorteStageMem_ = VK_NULL_HANDLE;
  int recEstado_ = 0, recN_ = 0, recLado_ = 0;   /* (v1.24) 0 = nothing · 1 = requested · 2 = their copy goes in a frame already sent */
  std::vector<int> recX_, recY_;
  uint64_t cuadro_ = 0, recCuadro_ = 0;          /* the recorded frames, and in which one the copy went */
  void grabarRecortes(VkCommandBuffer cb, const VkImg &fuente);
  VkDeviceMemory smallStageMem_ = VK_NULL_HANDLE;
  VkBuffer smallUbo_ = VK_NULL_HANDLE;     /* the small pass's fixed parameters */
  VkDeviceMemory smallUboMem_ = VK_NULL_HANDLE;
  VkDescriptorSet smallSet_ = VK_NULL_HANDLE;
  VkImg depth_{};          /* depth map (R8G8: one channel per eye) the shader reads */
  float exactDepth_ = 1.0f;   /* (v1.45) 1 = the map is a network's · 2 = the game's own, exact · 3 = the game's, as before 1.43 · 4 = the game's, with the colours of now: see tun10.w in weave.frag */
  int depthCanales_ = 2;   /* 2 = one channel per eye · 4 = depth + the colour of the image that gave it */
  VkImg fino_{};           /* the refined depth, at screen size (v0.89) */
  int finoW_ = 0, finoH_ = 0;
  bool finoEnUso_ = false; /* this frame is drawn with the refining pass */
  bool finoPintado_ = false;   /* (v1.18) fino_ already has a refining inside: the effects read the previous frame's */
  bool finoAvisado_ = false;
  uint64_t mapaGen_ = 0;   /* goes up with each new map */
  std::vector<uint8_t> refineScratch_, finoFirma_;   /* what the refining in the image was drawn from */
  long finoHechos_ = 0, finoAhorrados_ = 0;
  std::vector<uint8_t> mapRG_;   /* the map already split per eye, before uploading it */
  bool compactDepth_ = false;
  bool verProfundidad_ = false;  /* see setVerProfundidad */
  float verMezcla_ = depthdiag::kCenter;
  float depthBlend_ = depthdiag::kImageBlend;
  float compactDepthMix_ = depthdiag::kCenter;
  VkImg sal_{};                  /* the saliency's grid (R8), only with the debug view */
  int salLado_ = 0;
  VkBuffer salStage_ = VK_NULL_HANDLE;
  VkDeviceMemory salStageMem_ = VK_NULL_HANDLE;
  bool subirMapaRG(const uint8_t *rg, int w, int h, std::string *err, int canales = 2);   /* the upload to the card, nothing more */
  double msHoyos_ = 0.0;         /* what filling the holes takes (measurable with ODYSSEYVK_MEDIR=1) */
  long mapasContados_ = 0;
  bool depthUsable_ = false;
  int smallW_ = 0, smallH_ = 0;
  VkBuffer mapStage_ = VK_NULL_HANDLE;    /* the depth map goes up through here, without creating and
                                             deleting an image on each frame */
  VkDeviceMemory mapStageMem_ = VK_NULL_HANDLE;
  int depthW_ = 0, depthH_ = 0;
  float convGain_ = 0.0f, convRef_ = 0.5f;
  bool convOn_ = false;
  /* Read from the environment only once, when the object is set up: they are the usual values and can still be forced with
     ODYSSEYVK_DITHER / _CANTO / _FASE_TEMBLOR. Now they are members because the development window moves them with the
     viewer open (see setTemblor above). */
  float temblorPx_ = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_DITHER");
    return e ? (float)std::atof(e) : 0.25f;   /* 0.01 of dither_strength over the 25 px of travel */
  }();
  float cantoS_ = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_CANTO");
    const float v = e ? (float)std::atof(e) : 0.004f;
    return v > 0.0f ? v : 0.004f;
  }();
  float faseTemblor_ = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_FASE_TEMBLOR");
    const float v = e ? (float)std::atof(e) : 0.0f;
    return v > 0.0f && v < 1.0f ? v : 0.0f;
  }();
  float rampaBaseX_ = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_RAMPA_X");
    const float v = e ? (float)std::atof(e) : 0.0f;
    return (v > -0.05f && v < 0.05f) ? v : 0.0f;
  }();
  float rampaBaseY_ = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_RAMPA_Y");
    const float v = e ? (float)std::atof(e) : 0.0f;
    return (v > -0.05f && v < 0.05f) ? v : 0.0f;
  }();
  float topeEscala_ = 1.0f;   /* the limits per eye, enlarged (performance mode without a network: exaggerating the 3D) */
  bool conTope_ = [] {
    const char *e = entornoOdyssey("ODYSSEYVK_TOPE");
    return !e || e[0] != '0';
  }();
  std::vector<HudVertex> hud_;
  bool atlasDirty_ = false;

  LensField field_{};
  EyePose eye_{};
  WeaveTuning tune_{};
  std::vector<uint8_t> atlasPx_;
  int atlasW_ = 0, atlasH_ = 0;
  int hudState_ = 0;
  float depthShift_ = 0.0f;
  float paralaje_ = 0.0f, paralajeV_ = 0.0f;
  std::array<float, 4> gazeFront_{}, gazeTilt_{};
  float sujeto_ = -1.0f;
  float filasArriba_ = 0.0f, filasAbajo_ = 0.0f;
  bool franjaEntera_ = false;
  float proporcion_ = 0.0f;
  float recuadro_[4] = {0.0f, 0.0f, 0.0f, 0.0f};
  bool mediaFuente_ = false;
  bool cantosFinos_ = false;
  bool srcFlipY_ = false;
  VkCommandPool cmdPool_ = VK_NULL_HANDLE;
  int pw_ = 3840, ph_ = 2160;
  bool cornersDirty_ = true;
  uint8_t uboData_[kUboBytes]{};  /* size of weave.frag's std140 block (kUboBytes above) */
};

#endif
