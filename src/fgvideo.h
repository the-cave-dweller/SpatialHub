#pragma once
/* fgvideo.h — (v1.18) frame generation for VIDEOS (not games), inside the viewer.
   Rodolfo: «y no puedes poner una capa de vulkan entre los videos (no juegos) y el 3d donde se puedan generar?» and
   «todo esto puede no afectar a como lo hace con los juegos?, digo, ser independiente».

   A Vulkan layer only lives inside the program that draws (the game, mpv): between the video's window and the viewer there
   is none. So here the viewer talks to mako-fg-host (MAKO FG, the one `spatialhub mako install` installs) through its
   protocol 3, the same one MAKO's layer uses (engine/mako-backend/src/mako_fg.cpp):
     - Hello (protocol 3), Devices (the viewer's card, by its deviceUUID) and Open with 2 input images and N output ones,
       optimal RGBA8 with exported dedicated memory (opaque fd), and an exported timeline semaphore
     - each real frame of the video is copied to input b%2 and signals v; Schedule with times i/(N+1); the host signals
       v+1..v+N as each generated one is done; the next real one is v+N+1
   MEASURED on 27 Nov with a 24 fps clip (tools/prueba_fg_video.cpp): 1.7 ms per frame at 1080p and 2.3 ms at 4K on the 4090.

   The generated ones are copied to a ring of our own (the host rewrites its outputs on the next batch, and the viewer may
   have frames in flight still reading them) and are shown spread over the video's interval: with x2, the generated one
   between the previous real one and the new one as soon as the new one arrives, and the new one half an interval later. So
   the video runs N/(N+1) of an interval behind (21 ms with 24 fps and x2).

   Independent of games: it only opens with 3D over something that is not a game; its mako-fg-host is not any game's;
   nothing goes to the Steam line or the layer. If anything fails, it is turned off for the session and 3D goes on with the
   real frames.

   (2.6.17) A second engine behind the same ring, plan and views: Weft (weft.h), our own interpolator, as compute shaders on
   the viewer's own device and queue. No host, no exported memory and no semaphore: the real frame is copied to one of two
   images of ours, the analysis and the generated frames are recorded in the same command buffer and copied to the ring,
   and whatever is drawn later on the queue comes after them. With Weft it also runs over games (weft_profile.h), since it
   needs nothing inside them. The moments each frame is shown at are in fg_pacing.h, for both engines.

   (2.6.20) Weft's analysis on another card (offloadTo; weft_remote.h, offload.h): the real frame's luminance goes there when
   the frame is taken and the flow comes back once, and this card only projects it and composes. In batches the generated
   frames are then made when the first of them is shown (bring), waiting a little for the flow like MAKO FG's are waited
   for; filling to the refresh, a frame's luminance goes when it ARRIVES, while it waits its turn, so its flow is here
   before its pair is the engine's and nothing is waited for. A flow that does not come in time is measured here instead,
   in the same command buffer: the picture is the same, only this card's work is not spared that time.

   (2.6.31) In batches the turn no longer WAITS for that flow. Rodolfo: «no solo just in time iba lento, el FIFO daba
   tironcitos». MEASURED in his log of 6 Dec 2026 (Weft over a game at 35 frames on a 165 Hz screen, its analysis on the RTX
   5080, which also runs the depth network): «a flow is back 7.8 to 9.3 ms after its frame is taken (0.7 to 2.1 on the
   viewer's card, 7.1 to 7.7 there)», against the 3.6 ms measured with that card idle, and the turn that showed a batch's
   first frame stood waiting for it: «a turn of 8.5 ms: 8.4 of them in taking the frame and the generated ones», 39 of them
   in 20 s where there had been one. A refresh lasts 6.06 ms, so every real frame cost a refresh that repeated its picture:
   the hitches in FIFO, and what just in time could not fit either (fg_pacing.h).
   Now the turns go on while the flow is on its way and show the real frame from BEFORE the one just taken (held_: the
   batch's frames go between the two, so the new one cannot be shown yet); when the flow is in, or its wait is over (it is
   measured here then, as before), the batch is made and its frames keep the distances they were planned with, counted
   from that turn. The picture is as late as it was (the flow takes what it takes) and no turn stands still for it. By
   place (ShaderBeam by itself, vistaEn), where each refresh of the group has its frame, it is waited for as before.

   (2.7.5) Over a video, a frame that is the same picture as the one before is not a real frame (fg_pacing.h, samePicture):
   Weft's frames wait a turn on arrival (trial_), copied aside with a sample of their rows read back, and the turn after they
   are taken as real or let go. And filling to the refresh and batches are switched in place (switchFill): both have their
   images from the start, and nothing is closed and opened again when the multiplier comes near the refresh or leaves it.

   (2.7.21) Over a video, Weft's batches are paced by the source's own beat, not by when the capture's buffers bring its
   frames (fg_pacing.h, Cadence): the interval is measured over the distinct frames, and each batch starts an interval after
   the one before, so a frame that came a buffer early does not cut the batch before short. Until it starts the batch
   before goes on (fgpacing::carry): its generated frames from the ring and its real frame, copied aside (beforeReal_). */
#include "vkdev.h"
#include "frame_trace.h"
#include "fg_pacing.h"
#include "weft.h"
#include "weft_remote.h"
#include "weft_compose.h"
#include "game_motion.h"
#include "game_depth_reader.h"

#include <string>
#include <vector>

class FgVideo {
public:
  FgVideo() = default;
  ~FgVideo() { cerrar(); }
  FgVideo(const FgVideo &) = delete;
  FgVideo &operator=(const FgVideo &) = delete;

  /* opens (or leaves as it is if it already fits) the host and the images for w x h frames with this multiplier (2 to 4; with
     Weft, (2.7.5) 2 to fgpacing::kWeftMost) */
  /* `formato`: the source's (B8G8R8A8 for the capture, R8G8B8A8 for the CPU upload): the ring has the same one, because the
     bytes go through the host's RGBA8 images as they are */
  /* `most`: (v1.78) room for so many generated per real one, whatever the multiplier (those made to measure for ShaderBeam, haz_clock.h) */
  enum class Engine { Mako, Weft };
  /* `fill`: (2.6.17) Weft filling to the refresh, what a CRT gets (fg_pacing.h, Filler): no batches and no multiplier, a frame
     for each refresh of the screen, asked for with vistaRefresh */
  bool preparar(VkDev &dev, int w, int h, int mult, VkFormat formato, std::string *err, int most = 0, Engine engine = Engine::Mako,
                bool fill = false);
  /* (2.6.20) Weft's analysis on the card at this PCI address (empty = on this one, as always). Looked at by the next
     preparar, which opens again if it changed. `index` >= 0 (the test): that Vulkan device by its number */
  /* (3.0.28) `whole`: Weft whole there, its analysis and its composing (weft_compose.h), not its analysis alone */
  void offloadTo(const std::string &pci, int index = -1, bool whole = false) { remoteWantPci_ = pci, remoteWantIndex_ = index, remoteWantWhole_ = whole; }
  /* (3.0.28) the screen's refresh: Weft whole on the other card composes at most one generated frame per refresh */
  void refreshRate(double hz) { refreshHz_ = hz; }
  void autoVideoFlow(bool use, bool pauseHelper = false) {
    if (autoVideoFlow_ != use) flowBudget_.reset();
    autoVideoFlow_ = use;
    pauseVideoHelper_ = use && pauseHelper;
  }
  void latencyFifo(double hz) { latencyHz_ = hz; }
  /* the other card is measuring the flow now (false while it is being opened, and if it failed) */
  bool offloadWorking() const { return !pauseVideoHelper_ && remote_.opened() && remote_.working(); }
  std::string offloadCard() const { return compose_.opened() ? compose_.cardName() : remote_.cardName(); }
  /* (3.0.28) the other card composes Weft whole now, and how it goes */
  bool composeWorking() const { return compose_.opened() && compose_.working(); }
  WeftCompose::Figures composeFigures() const { return compose_.figures(); }
  WeftRemote::Figures offloadFigures() const { return remote_.figures(); }
  /* the flows that came from the other card, and the ones measured here because its own did not come in time */
  long offloadUsed() const { return remoteUsed_; }
  long offloadLate() const { return remoteLate_; }
  /* (2.6.31) the batches whose flow was still on its way when a turn first asked for them: the turns went on with the frame before */
  /* the last picture given was that frame; (2.7.5) or the real frame closing a batch, shown while the next one is in trial */
  bool holding() const {
    return ultimaVista_ != VK_NULL_HANDLE && (ultimaVista_ == held_.view || ultimaVista_ == lastReal_.view || ultimaVista_ == beforeReal_.view);
  }
  long offloadHeldBatches() const { return heldBatches_; }
  /* (3.5.14) a batch's flow, or its pictures with Weft whole there, still to come from the other card: nothing signals them */
  bool flowOwed() const { return (owed_.any && !flowHere_) || compose_.opened(); }
  bool fills() const { return fill_; }
  bool fillOriginal() const { return fill_ && fillOriginal_ && ultimaVista_ != VK_NULL_HANDLE; }
  /* filling: where in the source the last frame made stands, in source frames since this was opened (tools/weft_test.cpp) */
  double fillPlace() const { return fillPlace_; }
  /* filling to the refresh: the frame of the refresh the turn at `ahora` draws, made now for its exact moment (the real frame
     as it is if it falls on the refresh). VK_NULL_HANDLE = the source is as fast as the screen, or not known yet: the real ones */
  /* `every`: a frame for each refresh, or for one in so many (2 = half the screen's rate) */
  VkImageView vistaRefresh(double ahora, double refreshHz, bool *cambio, int every = 1, int ceiling = 0, bool mailbox = false, double targetHz = 0);
  fgpacing::BasePriority &videoPriority() { return priority_; }
  double nextFillDue() const { return fill_ && ultimaVista_ ? filler_.nextFillDue() : -1.0; }
  // Advance the game interpolation clock once per successful FIFO submission.
  void submittedGame() { if (fill_ && overGame_) filler_.submitted(); }
  void submittedVideo() { if (fill_ && !overGame_) filler_.submitted(); }
  void cerrar();
  bool abierto() const { return ctx_ >= 0 || weft_.ready(); }
  Engine engine() const { return engine_; }
  int multiplicador() const { return mult_; }
  int room() const { return (int)n_; }   /* (v1.78) how many can be generated per real one */

  /* a new real frame (the image imported from the capture, in GENERAL): it is copied to the input, the generated ones are
     requested and their moments planned. False if the host failed (then it is closed) */
  /* `times`: (v1.78) the moments to generate (0 to 1 between the previous real one and this); without it, the multiplier's. They are brought
     from the host one by one, as they are shown: the first one is waited for, and the others are done by then */
  bool nuevoReal(const VkImg &src, double ahora, std::string *err, const std::vector<float> *times = nullptr,
                 frame_trace::Capture capture = {});
  /* (2.7.5) whether each Weft frame waits a turn to be compared with the one before (over a video; not over a game, where a
     turn more is felt, nor with ShaderBeam's moments) */
  void watchRepeats(bool on) { watchRepeats_ = on; }
  /* the frames that came, and of them the ones that were the same picture as the one before (not counted in reales()) */
  long arrivals() const { return arrivals_; }
  /* once a turn, before vista (whose moment looks ahead of the turn): the frame that came last turn, if its rows are back, is
     taken as real at `ahora` or let go. False = the card did not finish (as nuevoReal) */
  bool settleTrial(double ahora, std::string *err) { return settle(ahora, false, err); }
  long repeats() const { return repeats_; }
  /* what has to be drawn now: the view of a generated one, or VK_NULL_HANDLE (the real one). `cambio` = other than before */
  VkImageView vista(double ahora, bool *cambio, double panel = 0, bool mailbox = false, bool variable = false);
  void submittedSix() { six_.submitted(); }
  bool pacedSix() const { return manualMultiplier_ == 6 && six_.ready; }
  /* (v1.70) the same by its place in the batch (0 the first generated one, multiplicador()-1 the real one) and not by the clock: with
     ShaderBeam by itself each CRT refresh has its frame, and by the clock a millisecond's difference skipped one or lit it twice */
  VkImageView vistaEn(size_t place, bool *cambio);
  /* (v1.18) that view's image (in GENERAL) and its size: ReShade's effects go over the generated ones too */
  VkImage imagenDe(VkImageView v, frame_trace::Generated *identity = nullptr) const {
    for (const Img *held : {&held_, &lastReal_, &beforeReal_}) {
      if (v != VK_NULL_HANDLE && v == held->view) {
        if (identity) *identity = held->identity;
        return held->img;
      }
    }
    for (const Img &im : anillo_)
      if (im.view == v && v != VK_NULL_HANDLE) {
        if (identity) *identity = im.identity;
        return im.img;
      }
    return VK_NULL_HANDLE;
  }
  int ancho() const { return w_; }
  int alto() const { return h_; }
  /* how many have been shown (for the log and the state); (2.7.5) over a video, only the distinct pictures */
  long reales() const { return reales_; }
  /* (2.7.21) the source's rate the batches are paced by: distinct frames a second */
  double pace() const { return intervalo_ > 0.0 ? 1.0 / intervalo_ : 0.0; }
  /* (2.7.21) when the next slot of the batch comes due after `ahora` (-1 = none): Mailbox presents each one on its moment */
  double nextDue(double ahora) const { return fill_ ? -1.0 : pacedSix() ? six_.next : fgpacing::nextDue(plan_, ahora); }
  long generados() const { return generadosVistos_; }
  // A sample must never mix two multipliers, even when the ring
  // can be reused. Zero means a display target or an external clock.
  void manualBatch(int multiplier) {
    if (manualMultiplier_ != multiplier) production_ = {}, six_ = {};
    manualMultiplier_ = multiplier;
  }
  const fgpacing::Production &production(double now);
  /* (2.6.17) what each frame Weft generates costs the card, in milliseconds (the menu's «Ahora»): the time of its command
     buffers that generate, by the card's own clock, over the frames made in them, smoothed. 0 = not measured (yet, or a card
     without timestamps) */
  double costMs() const { return costMs_; }
  /* (3.0.12) the «Adaptativo» target (fg_pacing.h, Adaptive): each Weft batch's count is picked per real frame to reach
     `targetHz` (the refresh if 0), up to the multiplier given to preparar. Off: the multiplier's, as always. Only Weft in
     batches, without ShaderBeam's moments; a real-only frame is still analysed, so the history stays warm. Changing what it
     is configured with keeps what was learnt; turning it on starts it from its warm-up */
  void adaptive(bool on, double targetHz, double refreshHz, fgpacing::Present present);
  /* (3.0.22) Mailbox locked to the refresh (fg_pacing.h, locked and LockWatch): on while Weft's batches are presented in Mailbox,
     with the screen's refresh and what a picture takes the loop (ms, 0 = not known). Off: the batches as before */
  void lockMailbox(bool on, double refreshHz, double drawMs) {
    lockOn_ = on && refreshHz > 1.0, lockHz_ = refreshHz, lockDrawMs_ = drawMs;
    if (!lockOn_) lockClasses_ = 0;
  }
  int lockClasses() const { return lockOn_ ? lockClasses_ : 0; }
  const fgpacing::LockWatch &lockWatch() const { return lockWatch_; }
  /* the picture of the last view given was presented with this number (VK_KHR_present_id; 0 = none) */
  void presented(uint64_t id);
  /* a look at the swapchain found every picture up to `id` done, `gap` seconds after the look before. True: the grid moved */
  bool lockDone(uint64_t id, double gap) { return lockOn_ && lockHz_ > 1.0 && lockWatch_.done(id, gap, 1.0 / lockHz_, lockClasses_); }
  /* (3.0.22) the moment in the source (the clock the real frames were taken by) that the picture with this present number
     stands for: a real frame's, or between two of them; -1 = not known. To measure the steps on screen (vkview.cpp) */
  /* (3.0.22) when the slot of the last view given was due (-1 = no slot): how late the loop presents a locked point */
  double shownDue() const { return shownDue_; }
  double momentOf(uint64_t id) const {
    const Shown &x = shownIds_[id % kShownIds];
    return x.id == id ? x.moment : -1.0;
  }
  /* (3.1.4) over a game (game_motion.h): the game's motion vectors for the next real frame (nullptr = none for it; `steps`
     game frames from the real frame before), and whether fewer frames are generated while the picture moves fast
     (Fluidez › Avanzado). Before each nuevoReal over a game; over a video `overGame` false, and nothing of this runs */
  void gameMotion(bool overGame, const gamemotion::Field *field, float steps, bool guard);
  struct MotionFigures {
    long priors = 0;       /* real frames analysed with the game's vectors */
    long judged = 0;       /* pairs whose flow was compared with them (to learn their units) */
    long capped = 0;       /* real frames with fewer generated frames for the speed */
    int units = -1;        /* game_motion.h, readingOf; -1 = not learnt */
    bool capping = false;
    float speed = -1.0f;   /* the last speed measured, widths of the picture per real frame */
  };
  MotionFigures motionFigures() const;
  /* (3.2.22) over a game (game_depth_reader.h): the game's own depth of the next real frame, nullptr = none for it. Before
     each nuevoReal over a game, like gameMotion. Both batches and filling to the refresh use it when analysed on this card. */
  void gameDepth(const gamedepth::Map *map);
  long depthMaps() const { return depthUsed_; }   /* real frames analysed with their depth map */
  long lateDepthMaps() const { return depthLate_; }
  bool depthPair() const { return weft_.depthInUse(); }
  bool adaptiveOn() const { return adaptiveOn_; }
  /* the generated frames' share of the last two seconds' decisions (0..1); without adaptive, the multiplier's (mult - 1) / mult */
  double generatedShare() const;
  int adaptiveMultiplier() const { return adaptiveOn_ ? adaptive_.multiplier() : mult_; }
  const fgpacing::Adaptive &adaptivePolicy() const { return adaptive_; }

private:
  /* (3.1.4) the game's motion (gameMotion): the field for the next real frame, the units learnt, the guard, the prior's
     uploads (one per command buffer) and the coarse flow read back to compare with the field it was measured with */
  struct HostBuffer {
    VkBuffer buf = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE;
    void *map = nullptr;
  };
  bool hostBuffer(HostBuffer &b, VkDeviceSize size, VkBufferUsageFlags usage, bool cached, std::string *err);
  void dropBuffer(HostBuffer &b);
  void motionBefore(VkCommandBuffer cb, size_t k, bool local);
  void motionAfter(VkCommandBuffer cb, size_t k, bool local);
  /* (3.6.30) the speed the guard goes by, whoever measured the flow: this card's read-back (recordFlowReadBack, read by the
     next motionBefore), the other card's flow when it comes or was left unbrought, or the other card itself when it
     composes Weft whole. `speedAge_`: the real frames since it was last measured; past two it is not known */
  void recordFlowReadBack(VkCommandBuffer cb, size_t k);
  void noteSpeed(float speed) { flowSpeed_ = speed, speedAge_ = 0; }
  int speedAge_ = 0;
  uint64_t composeSpeeds_ = 0;   /* the speeds the other card had measured when it was last asked (WeftCompose::speed) */
  /* (3.2.22) the game's depth (gameDepth): the map of the next real frame, Weft's two depth inputs (written in turn, like
     the frames) and their uploads, one per command buffer */
  bool openDepth(std::string *err);
  void depthBefore(VkCommandBuffer cb, size_t k, int slot, bool local, gamedepth::Map &map);
  gamedepth::Map depthMap_, waitingDepth_;   /* the arriving picture and the one in waiting_.img */
  std::vector<HostBuffer> depthUp_;
  long depthUsed_ = 0, depthLate_ = 0;
  bool overGame_ = false, guardWanted_ = true, fieldHere_ = false;
  gamemotion::Field field_, judgedField_;
  float fieldSteps_ = 0.0f, judgedSteps_ = 0.0f, flowSpeed_ = -1.0f, lastSpeed_ = -1.0f;
  gamemotion::Units units_;
  gamemotion::Guard guard_;
  std::vector<HostBuffer> priorUp_;
  HostBuffer readback_;
  bool readbackPending_ = false;
  size_t readbackCb_ = 0;
  int readbackLevel_ = -1;
  long priorsUsed_ = 0, pairsJudged_ = 0;
  std::vector<uint16_t> priorBytes_;
  fgpacing::Adaptive adaptive_;
  bool adaptiveOn_ = false;
  /* (3.0.22) the lock, and what the last view given stands for (its grid point, its moment, and whether it is another view) */
  bool lockOn_ = false;
  double lockHz_ = 0.0, lockDrawMs_ = 0.0;
  int lockClasses_ = 0;
  fgpacing::LockWatch lockWatch_;
  long shownPoint_ = -1;
  double shownMoment_ = -1.0, shownDue_ = -1.0;
  bool freshView_ = false;
  struct Shown {
    uint64_t id = 0;
    double moment = -1.0;
  };
  static constexpr size_t kShownIds = 256;
  Shown shownIds_[kShownIds] = {};
  /* the real frames each plan goes between (their take times), the plan's generated count, and the same of the batch before */
  double planFrom_ = -1.0, planTo_ = -1.0, beforeFrom_ = -1.0, beforeTo_ = -1.0;
  int planCount_ = 0, beforeCount_ = 0;
  double fillTimes_[64] = {};   /* filling: each real frame's take time, by its number (Filler::newest) */
  void note(const fgpacing::Slot *slot, VkImageView v);
  int adaptiveCount_ = -1;   /* the count Adaptive gave the real frame being taken (-1 = none: the multiplier's) */
  struct Img {
    VkImage img = VK_NULL_HANDLE;
    VkDeviceMemory mem = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    frame_trace::Generated identity;
    VkImageView storage = VK_NULL_HANDLE;  // additional RGBA8 view of BGRA8 ring images only
  };
  bool crearExportada(Img &im, VkImageUsageFlags uso, int *fd, std::string *err);
  bool crearAnillo(Img &im, std::string *err, bool storage = false);
  bool openDirectRing(std::vector<Weft::Target> &targets);
  bool directRing_ = false;
  bool createOwn(Img &im, VkFormat format, VkImageUsageFlags usage, const char *what, std::string *err);
  bool openWeft(std::string *err);
  bool newRealWeft(const VkImg &src, double ahora, std::string *err, const std::vector<float> *times, frame_trace::Capture capture, gamedepth::Map &depth);
  bool newRealFill(const VkImg &src, double ahora, std::string *err, frame_trace::Capture capture);
  /* (2.7.5) a real frame taken: what nuevoReal did before, and what the frame in trial gets when it is not a repeat */
  bool takeReal(const VkImg &src, double ahora, std::string *err, const std::vector<float> *times, frame_trace::Capture capture);
  /* the frame in trial, once its rows are back (or, with `wait`, waiting for them): taken, or let go as a repeat */
  bool settle(double ahora, bool wait, std::string *err);
  void recordProbe(VkCommandBuffer cb, VkImage from);
  bool openProbe(std::string *err);
  void switchFill(bool fill);
  VkCommandBuffer beginOwn(size_t *k, std::string *err);
  bool submitOwn(size_t k, std::string *err, int made = 0);   /* `made`: the frames generated in it, for costMs() */
  /* two timestamps around a buffer of Weft's: read back when the buffer comes round again, its fence already waited for */
  void stampRead(size_t k);
  void stampOpen(VkCommandBuffer cb, size_t k);
  void stampClose(VkCommandBuffer cb, size_t k, int made);
  void recordCopy(VkCommandBuffer cb, VkImage from, VkImage to);
  void recordPromote(VkCommandBuffer cb, size_t k);
  /* (2.6.20) the other card: whether it measures the flow now, the flow of the engine's pair where recordGenerate reads it
     (brought, or measured here in `cb`), a flow that is no longer wanted, and the batch's frames once its flow is in */
  bool remoteLive();
  bool composeLive();   /* (3.0.28) */
  void shareWithCopies(VkImageCreateInfo &ci) const;
  bool budgetVideoFlow() const { return autoVideoFlow_ && !manualFlowWait_ && !overGame_; }
  void flowIn(VkCommandBuffer cb, size_t k, int newest, double waitMs, double now = -1.0);
  void dropFlow(uint64_t &ticket);
  bool bringWeft(std::string *err);
  bool flowPending(double ahora);   /* (2.6.31) the batch's flow is still on its way from the other card, within its wait */
  void recordBatch(VkCommandBuffer cb, int newest, const std::vector<float> &moments, const std::vector<size_t> &ring);
  VkImageView viewOf(const fgpacing::Slot &slot) const {
    if (slot.before) return slot.frame < 0 ? beforeReal_.view : (size_t)slot.frame < batchBefore_.size() ? batchBefore_[(size_t)slot.frame] : VK_NULL_HANDLE;
    return slot.frame < 0 || (size_t)slot.frame >= batch_.size() ? VK_NULL_HANDLE : batch_[(size_t)slot.frame];
  }
  void destruir(Img &im);
  bool bring(size_t i, std::string *err);   /* (v1.78) generated one number i of the batch, from the host to the ring, if it is not there yet */
  bool enviar(size_t k, uint64_t espera, uint64_t senal, std::string *err);   /* buffer k of cbs_, with its fence */

  VkDev *dev_ = nullptr;
  int w_ = 0, h_ = 0;
  VkFormat formato_ = VK_FORMAT_B8G8R8A8_UNORM;
  uint32_t n_ = 0;   /* generated per real one, at most */
  int mult_ = 1;
  struct Pending {
    size_t output = 0, ring = 0;
    uint64_t value = 0;
    bool here = false;
    frame_trace::Generated identity;
  };
  std::vector<Pending> pending_;   /* (v1.78) the batch's generated ones that are brought one by one */
  int control_ = -1, ctx_ = -1;
  std::vector<Img> fuente_, destino_, anillo_;
  std::vector<Img> depthIn_;   /* (3.2.22) Weft's two depth inputs (openDepth) */
  VkSemaphore tl_ = VK_NULL_HANDLE;
  VkCommandPool pool_ = VK_NULL_HANDLE;
  std::vector<VkCommandBuffer> cbs_;
  std::vector<VkFence> vallas_;
  size_t cbSig_ = 0;
  uint64_t valor_ = 1, ultimoFin_ = 0;
  long lote_ = 0;
  uint64_t traceBatch_ = 0;
  frame_trace::Capture traceInput_, tracePrevious_;
  bool fillOriginal_ = false;
  double lastFillPicture_ = -1.0;
  size_t anilloSig_ = 0;
  /* the plan: when to show each generated one of the last batch, and then the real one */
  std::vector<fgpacing::Slot> plan_;
  std::vector<VkImageView> batch_;   /* the ring views of the last batch's generated ones, by their number */
  Engine engine_ = Engine::Mako;
  Weft weft_;
  WeftRemote remote_;
  WeftCompose compose_;   /* (3.0.28) Weft whole on the other card */
  bool remoteWantWhole_ = false, remoteWhole_ = false, shareCopies_ = false;
  double refreshHz_ = 0.0, latencyHz_ = 0.0;
  uint64_t composeTicket_ = 0, composeBefore_ = 0;   /* the last batch's pictures, and the batch before's (carried) */
  bool composeSaid_ = false;
  uint64_t composeShownLast_ = 0;   /* the newest batch with a picture shown */
  double composeDelayMs_ = 15.0;    /* how much later a batch is shown: its first picture's way back, measured */
  int composeRow_ = 0;   /* batches in a row with none of their pictures shown */
  uint64_t composeLateKey_ = 0;   /* the last picture counted late (its batch and place) */
  std::string remoteWantPci_, remotePci_;
  int remoteWantIndex_ = -1, remoteIndex_ = -1;
  bool remoteSaid_ = false;       /* that the other card is up has been logged */
  uint64_t flowTicket_ = 0;       /* the other card's flow for the engine's pair, not brought yet (0 = none is coming) */
  uint64_t aheadTicket_ = 0;      /* the same for the waiting frame, whose pair is not the engine's yet */
  bool aheadSent_ = false;        /* the waiting frame's luminance went to the other card when it arrived */
  bool flowHere_ = true;          /* the engine's pair has its flow on this card */
  long remoteUsed_ = 0, remoteLate_ = 0;
  int lateRow_ = 0;
  double remoteWaitMs_ = 0.0, remoteFillWaitMs_ = 0.0;
  // A temporary "other GPU busy" or "render GPU idle" decision
  // suspends traffic, not the local engine and its pair of frames.
  bool keepIdleHelper() const {
    return pauseVideoHelper_ && !remoteWhole_ && !remoteWantWhole_ && !remotePci_.empty() &&
           remoteWantPci_.empty() && remoteWantIndex_ < 0;
  }
  bool autoVideoFlow_ = false, pauseVideoHelper_ = false, manualFlowWait_ = false;
  fgpacing::VideoFlowBudget flowBudget_;
  struct Owed {                   /* in batches: the generated frames of the last real one, to make when its flow is in */
    bool any = false;
    int newest = 0;
    std::vector<float> moments;
    std::vector<size_t> ring;
  } owed_;
  /* (2.6.31) while that flow comes: the real frame before the one just taken, as a picture to show (the ring's format), when
     the first turn asked for the batch (vista's own clock; -1 = not yet), and how long bringWeft may wait (-1 = remoteWaitMs_) */
  Img held_;
  bool heldReady_ = false;
  double heldFrom_ = -1.0, bringWaitMs_ = -1.0;
  long heldBatches_ = 0;   /* the batches the turns went on with the held frame for */
  VkQueryPool stamps_ = VK_NULL_HANDLE;   /* two per buffer of cbs_; none on a queue without timestamps */
  double stampNs_ = 0.0;                  /* nanoseconds per tick of the card's clock */
  uint64_t stampMask_ = 0;                /* the bits of it that count */
  std::vector<int> stamped_;              /* the frames generated in each buffer's last use; 0 = nothing to read */
  double costMs_ = 0.0;
  bool fill_ = false;
  fgpacing::BasePriority priority_;
  fgpacing::Filler filler_;
  double fillPlace_ = 0.0;
  Img waiting_;   /* filling: the real frame taken while the picture is still inside the pair before it */
  VkImageView ultimaVista_ = VK_NULL_HANDLE;
  double ultimoReal_ = -1.0, intervalo_ = 1.0 / 24.0;
  fgpacing::SixPresentation six_;
  int manualMultiplier_ = 0;
  fgpacing::Production production_;
  long reales_ = 0, generadosVistos_ = 0;
  /* (2.7.5) the frame in trial and the rows read back: two slots of kProbeRows rows, the trial's and the frame's before */
  static constexpr int kProbeRows = 48;
  Img trial_, lastReal_;
  // Batch represented by the retained original. A capture can repeat
  // many times, and a capture sequence of zero is perfectly valid.
  long lastRealBatch_ = -1;
  VkBuffer probe_ = VK_NULL_HANDLE;
  VkDeviceMemory probeMem_ = VK_NULL_HANDLE;
  uint8_t *probeMap_ = nullptr;
  int probeSlot_ = 0;          /* where the frame in trial's rows go */
  bool probeBefore_ = false;   /* the other slot has the rows of the frame before */
  bool trialOn_ = false, watchRepeats_ = false;
  size_t trialCb_ = 0;         /* the buffer of cbs_ that copied it and read its rows */
  double trialAt_ = 0.0;
  frame_trace::Capture trialCapture_;
  long arrivals_ = 0, repeats_ = 0;
  double realBeforeAt_ = -1.0;   /* the real frame before ultimoReal_: the pair the Filler starts from (switchFill) */
  fgpacing::Cadence cadence_;
  /* (2.7.21) when the last batch starts (its beat: fgpacing::Cadence::taken), and the batch before, shown until then: its
     generated frames' views (still in the ring) and its real frame, copied aside in the ring's format */
  double batchStart_ = 0.0;
  std::vector<VkImageView> batchBefore_;
  Img beforeReal_;
};
