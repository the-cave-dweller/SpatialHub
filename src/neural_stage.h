/* neural_stage.h — (2.7.5) the viewer's neural pass: the neural plugin's viewer module (neural_viewer.h), opened and called.

   neural_viewer_host.h says what the pass is and holds what needs no Vulkan (where the module is, its settings, its status,
   the rule that keeps it out of a picture a renderer in the game already edits). This is the rest:
     - BEFORE THE DEVICE: attach() opens the module and makes VkDev ask it, with the card taken, what the device needs
       (VK_NV_cuda_kernel_launch and the rest, RTX 40 and newer). A card that cannot gets a reason, which the module's
       status file carries to the menu;
     - ONE RUN PER SOURCE FRAME: run() gets the captured frame and an image to write the edited picture to. It records the
       module's commands in a command buffer of its own and submits it on the viewer's queue at once: whatever the viewer
       records afterwards (frame generation's copy of the real frame, the effects, the weave) comes after it on that queue
       and reads the edited picture. Nothing is waited for;
     - THE HISTORY'S MOTION: a Weft of its own (weft.h) measures the flow between each frame and the one before, on a copy
       of them a quarter of 4K wide, in the same submit and ahead of the module's commands. The module carries the
       network's previous answer along it. It runs only for content whose settings ask for a history;
     - THE SETTINGS, looked at once a second, and who acts inside the game, at each frame offered;
     - (2.7.7) ONE SCREEN AT A TIME: once a second its claim (what it shows, whether the user wants the pass there), and the
       others' read; it stands aside while another viewer holds the pass (neuralviewer::holderOf).
   The weave (vkweave.cpp, neuralSource) owns the images: the raw frame until its run is over, and a pool the edited ones
   come from.

   What is NOT here: the edit carried without running the network (a frame cap), a region of the frame alone, and a second
   queue or device for it: the run goes on the viewer's own queue, in front of the frame that shows it. */
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "neural_history.h"
#include "neural_viewer.h"
#include "neural_viewer_host.h"
#include "neural_offload_choice.h"
#include "vkdev.h"
#include "weft.h"

class NeuralStage {
public:
  NeuralStage() = default;
  ~NeuralStage() { stop(); }
  NeuralStage(const NeuralStage &) = delete;
  NeuralStage &operator=(const NeuralStage &) = delete;

  /* before dev.createDevice: opens the installed module (none: false, and nothing changes in the device) */
  bool attach(VkDev &dev);
  /* the device exists: the module's side of it. False: the module stays out (said in the log) */
  bool start(VkDev &dev);
  /* the device is idle and about to go */
  void stop();
  bool running() const { return self_ != nullptr; }
  void original(const std::string &window, neuralviewer::Original frame) {
    if (running()) temporal_.observe(window, frame);
  }

  /* the settings and who acts inside the game: called with every source frame and once a turn; it looks at the file once a
     second. `content`: neuralviewer::Content, or -1 while it is not known what the viewer is over */
  void look(int content, const std::string &gameKey, long gamePid, double now);
  void gameModelScale(float scale) {
    if (scale != gameScale_) gameScale_ = scale, configured_ = false;
  }
  void videoModelLimit(float limit) {
    if (limit != videoLimit_) videoLimit_ = limit, configured_ = false;
  }
  void viewerOnly(bool value) { if (viewerOnly_ != value) viewerOnly_ = value, configured_ = false; }
  const std::string &gamePci() const { return gamePci_; }
  neuraloffload::ViewerHandoff gameHandoff() const { return handoff_; }
  double gameSourceFps() const { return sourceFps_; }
  /* (2.7.5) the screen this viewer shows on: empty for the 3D monitor, its key (pantallas::keyOf) for any other, whose own
     sections of neural.conf it then reads (neural_viewer_host.h) */
  void setScreen(const std::string &key, int wideFollow = -1) {
    if (key != screen_ || wideFollow != wideFollow_) screen_ = key, wideFollow_ = wideFollow, configured_ = false;
  }
  /* (2.7.7) the screen's connector and the name the panel gives it: what this viewer's claim says (one screen at a time) */
  void setOutput(const std::string &output, const std::string &name, const std::string &key, const std::string &pci) {
    output_ = output, outputName_ = name, monitorKey_ = key, outputPci_ = pci;
  }
  const std::string &output() const { return output_; }
  /* this content's pass would record now: on, and not standing aside */
  bool wantsFaces(int content) const { return wants(content) && areaFaces_[content]; }
  bool followsHead(int content) const { return wants(content) && headFoveation_[content]; }
  bool wantsDepth(int content) const { return wants(content) && depthFoveation_[content]; }
  bool wants(int content) const { return running() && content >= 0 && content < 3 && enabled_[content] && aside_.empty(); }
  /* the settings or the aside changed since the caller last asked: a picture that stands still is to be made again */
  uint64_t settingsSerial() const { return settingsSerial_; }

  struct Depth {
    VkImage image = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    int w = 0, h = 0;
  };
  /* records the pass on `src` into `out` and submits it. Both are in GENERAL and stay so; `outFresh`: `out` was never
     written (its layout is given here). `split`: the preview's compare line in parts of the width, below 0 for none.
     `cut`: this frame does not follow the one before. False: nothing was submitted and `out` is as it was */
  /* Optional pair of GPU timestamps around the flow and the plugin when budgeting game originals. */
  struct Timer { VkQueryPool pool; uint32_t first; };
  bool run(const VkImg &src, VkFormat srcFormat, const VkImg &out, bool outFresh, int content, float split, bool cut, const Depth &depth, Timer timer = {});
  /* the number of the last run submitted, and whether the card has finished that one (what it read may go) */
  uint64_t lastRun() const { return serial_; }
  bool finished(uint64_t run) const;
  void tick(uint64_t presented);
  std::string statusLine();
  long runs() const { return (long)serial_; }

private:
  static void logLine(void *context, const char *line);
  static PFN_vkVoidFunction deviceProc(void *context, const char *name);
  static PFN_vkVoidFunction instanceProc(void *context, const char *name);
  bool prepareFlow(int w, int h);
  void dropFlow();

  VkDev *dev_ = nullptr;
  void *library_ = nullptr;
  const ShvPlugin *plugin_ = nullptr;
  void *self_ = nullptr;
  ShvHost host_{};
  ShvDeviceRequest request_{};
  bool asked_ = false;
  std::string modulePath_;

  /* runs that may be on the card at once. The viewer takes one source frame a turn and a turn waits for its slot of the
     swapchain, so the runs in flight are never more than its frames in flight: this many are not reached, and no frame
     goes unedited between two edited ones because the card was busy */
  static constexpr size_t kRing = 8;
  VkCommandPool pool_ = VK_NULL_HANDLE;
  std::array<VkCommandBuffer, kRing * 2> cbs_{};   /* per run: the flow's and the module's */
  std::array<VkFence, kRing> fences_{};
  uint64_t serial_ = 0, frames_ = 0;

  /* the flow: the last two frames, small, and Weft's analysis of them */
  neuralviewer::TemporalHistory temporal_;
  Weft weft_;
  VkImg pair_[2];
  int pairW_ = 0, pairH_ = 0, srcW_ = 0, srcH_ = 0, newest_ = 0;
  bool pairFresh_ = true, havePrevious_ = false, flowBroken_ = false;

  float videoLimit_ = 1.0f, gameScale_ = 0.0f;
  /* the settings */
  bool areaFaces_[3] = {}, depthFoveation_[3] = {}, headFoveation_[3] = {};
  int wideFollow_ = -1;
  bool enabled_[3] = {false, false, false}, history_[3] = {false, false, false};
  std::string aside_, gameKey_, configText_;
  double lookedAt_ = -10.0;
  std::string defaultModel_;
  long configStamp_ = -1;
  uint64_t settingsSerial_ = 0;
  bool configured_ = false;
  /* (3.0) the game's plugin handed its network to this viewer (neural_offload.h, «la muestra ella»): the game's own look runs here */
  bool handed_ = false;
  bool viewerOnly_ = false;
  std::string gamePci_;
  neuraloffload::ViewerHandoff handoff_ = neuraloffload::ViewerHandoff::None;
  double sourceFps_ = 0.0;
  std::string monitorKey_, outputPci_;
  long handedSourcePid_ = 0;
  std::string screen_;   /* (2.7.5) see setScreen */
  /* (2.7.7) one screen at a time: this viewer's claim, written once a second, and who holds the pass (neural_viewer_host.h) */
  std::string output_, outputName_, elsewhere_;
  int claimContent_ = -2;
  double claimSince_ = 0.0, claimedAt_ = -10.0;
  bool claimWants_ = false;
  std::string claimApp_;
};
