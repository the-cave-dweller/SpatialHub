/* session.h — what the OpenGL viewer and the Vulkan viewer share: bringing up the monitor's hardware (lens, scaler, panel
   mode), choosing the display and the weave tuning keys. It is here so that both paths use exactly the same numbers. */
#ifndef ODYSSEY_SESSION_H
#define ODYSSEY_SESSION_H

#include "lens.h"
#include "lens_owner.h"
#include "panel.h"
#include "scaler.h"
#include "viewer.h"
#include "weave.h"

#include <GLFW/glfw3.h>

#include <cstdint>
#include <string>
#include <atomic>
#include <thread>
#include <vector>

// Exit status used by a managed video viewer that leaves the hardware active.
inline constexpr int kPanelHeldForFull3D = 42;
inline constexpr int kPanelTakeoverFailed = 43;
/* (3.5.10) the viewer refused or left because the monitor's lens board is not Linux's (lens_owner.h): not a crash. The service
   neither counts it as a death nor doubles Full 3D's wait, and offers the window again when the board is back */
inline constexpr int kLensAway = 44;

/* Lens + scaler + panel mode. bringUp() stores the previous state and shutDown() restores it. */
struct Rig {
  Lens lens;
  Scaler scaler;
  PanelState saved{};
  bool panelApplied = false;
  int panelHdr = -1;   /* (v1.66) the panel's HDR on entering: 1 on, 0 off, -1 not read */
  bool panelSinGeometria = false;   /* 3D changed neither mode, scale nor positions: on leaving they are not touched either (v0.76) */
  bool rateOwed = false;   /* (v1.71) ShaderBeam changed the monitor's rate and could not give it back: shutDown() tries, and if it cannot either the snapshot stays */
  bool scalerOn = false;
  bool lensOk = false;
  /* Original positions of the other outputs we moved when enlarging the panel: shutDown() restores them. */
  std::vector<Placement> otras;
  /* the monitor this session goes by has no scaler to switch (supported_monitors.h): with the lens alone it is ready */
  bool noScalerInMonitor = false;
  int hud() const { return (lensOk ? 1 : 0) + (scalerOn || (noScalerInMonitor && lensOk) ? 2 : 0); }
  std::string output;

  // Prepare the devices while the viewer starts. Managed captures switch them on after submitting a usable image.
  void bringUp(const ViewerOpts &o, bool deferOptics = false);
  void esperar();
  bool waitingForFirstFrame() const { return opticsPending_; }
  bool enableOpticsAfterFrame();
  void stopOptics();
  void shutDown();
  bool canHoldForFull3D(double hz);
  bool takeFromVideo(const ViewerOpts &opts, int channel, std::string &err);
  /* (v1.16, from Noa3's PR #2) the scaler's 3D was ordered on and was not confirmed: the viewer does not go on (it would
     weave on a 2D panel) and on leaving it is ordered off anyway, in case the monitor did get it. It is checked without
     waiting */
  bool fallo() const { return blocked() || scalerIncierto_.load() || lensLost_.load(); }
  bool blocked() const { return ambiguousDevices_ || panelSetupFailed_ || lensAway_; }
  /* (3.5.10) the monitor's lens board is not Linux's (lens_owner.h): seen before anything was touched (blocked), or its port
     could not be used while the session was starting (lensLost). Either way nothing is woven */
  bool lensLost() const { return lensLost_.load(); }
  bool lensAway() const { return lensAway_; }
  Rig() = default;
  Rig(const Rig &) = delete;
  Rig &operator=(const Rig &) = delete;
  ~Rig() { esperar(); }

private:
  void switchOnOptics();
  std::thread hilo_;
  std::string scalerDevice_;
  std::atomic<bool> scalerIncierto_{false};
  bool opticsPending_ = false;
  bool ambiguousDevices_ = false;
  bool panelSetupFailed_ = false;
  bool lensAway_ = false;
  std::atomic<bool> lensLost_{false};
};

/* (3.5.10) The card that says why the 3D does not come out on a monitor whose lens board Linux does not hold, in the user's
   language; `holder` names the process that has the board, when it is known. And the card for when it is back */
void lensAwayNotice(const lensowner::Report &r, const std::string &holder, std::string &title, std::vector<std::string> &lines);
void lensBackNotice(std::string &title, std::vector<std::string> &lines);

/* Chooses the panel's output by name (DP-4) or by looking for the 4K mode. */
GLFWmonitor *pickMonitor(const std::string &output, bool requireMatch = false);
/* Frequency of the mode nearest to wantHz; (3.2.20) with 0, the one the monitor is at. */
int refreshOf(GLFWmonitor *mon, double wantHz);

/* Weave tuning keys (both viewers respond the same). Returns the action's label in *tag if the key was consumed. `mods` are
   GLFW's modifiers: with Shift the ramps go at a fine step (v0.59); the GL viewer does not pass them and stays coarse. */
bool tuningKey(WeaveTuning &t, int key, const char **tag, int mods = 0);

/* Side-by-side test pattern in RGBA by CPU (top row first). Each eye sees the same drawing shifted by `parallax` pixels:
   with the lens on that does give real depth. */
void makeTestSbs(std::vector<uint8_t> &rgba, int w, int h, double t, double parallax);

#endif
