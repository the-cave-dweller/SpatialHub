#pragma once
/* forge_sink_choice.h — (3.5.6) where the viewer takes a game's frames from, for a game drawn on another card: its window,
   our own bridge (direct_frames.h), or Neural Forge's finished frames (forge_sink_source.h). Pure; no I/O.

   Neural Forge's route is taken only for a game the launcher armed for it (NEURAL_FORGE_SECOND_GPU_SINK pointing at our
   socket, neural_in_game.h: Loaded::sink). In a game opened with both renderers (Loaded::both) it is taken only while the
   switch file says Neural Forge's frames are shown (neuralswitch::framesFor). While Neural Forge's frames are the source the
   bridge is never used: our layer must stay passive (no beat) so that every present reaches Neural Forge below it.

   The launcher keeps the bridge armed on this route, idle, as the way back when Neural Forge's frames do not come: a swapchain
   its sink refuses (sRGB, 10 bit, HDR, its pool's budget, its trial), or Neural Forge turned off by the launcher's watcher.
   Once the game has presented down to Neural Forge for five seconds (the layer's beat in the bridge's region while the bridge
   does not hold its swapchain) without Neural Forge's frames flowing, the viewer gives up on them for that game (Stall; until
   the next switch to Neural Forge in a game with both) and asks for the bridge, and the layer's OUT_OF_DATE moves the game's
   own swapchain onto it. Only those presents count: a game that is slow to show its first frame, or the moment the bridge
   still holds the swapchain after a switch to Neural Forge, never loses it. The give-up is kept because the bridge's
   swapchain sends Neural Forge only the window's first frame, which must not bring it back. Without the bridge's region the
   window is shown after three seconds without Neural Forge's frames (its own picture, whatever it holds), and they are taken
   up again as soon as they flow. */
#include <algorithm>

namespace forgesink {

enum class GameFrames { Window, Direct, ForgeSink };

constexpr double kForgeGrace = 3.0;   // without the bridge's region: the window after this long without Neural Forge's frames
constexpr double kForgeGiveUp = 5.0;  // with it: the bridge after the game presented down to Neural Forge this long without them

// How long the game has presented while Neural Forge's frames did not flow, and whether the viewer gave up on them.
class Stall {
 public:
  // Each turn: `wanted` (forgeWanted), `flowing` (finished frames arrive), `feeding` (the game presented down to Neural Forge
  // lately: the layer's beat, and the bridge does not hold its swapchain).
  void step(double now, bool wanted, bool flowing, bool feeding) {
    if (!wanted) {
      *this = Stall();
      return;
    }
    const double dt = last_ < 0.0 || now < last_ ? 0.0 : std::min(now - last_, 0.5);
    last_ = now;
    if (gaveUp_) return;
    if (flowing) {
      seconds_ = 0.0;
      return;
    }
    if (feeding) seconds_ += dt;
    if (seconds_ >= kForgeGiveUp) gaveUp_ = true;
  }
  bool gaveUp() const { return gaveUp_; }
  double seconds() const { return seconds_; }

 private:
  double last_ = -1.0, seconds_ = 0.0;
  bool gaveUp_ = false;
};

struct ChoiceIn {
  bool armed = false;               // the launcher armed the game for Neural Forge's finished frames
  bool both = false;                // the game has both renderers in it (switchable live)
  bool framesForge = false;         // the switch file says Neural Forge's frames are shown in that game
  bool sinkFlowing = false;         // finished frames are arriving
  double secondsSinceWanted = 0.0;  // since Neural Forge's frames became the choice (only without the bridge's region)
  bool gaveUp = false;              // Stall::gaveUp: the game presented and Neural Forge's frames did not come
  bool directRegionOpen = false;    // our bridge's region for that game is open
};

// Whether Neural Forge's frames are the ones wanted (before the flow is looked at).
inline bool forgeWanted(const ChoiceIn &in) { return in.armed && (!in.both || in.framesForge); }

inline GameFrames chooseGameFrames(const ChoiceIn &in) {
  if (!forgeWanted(in)) return in.directRegionOpen ? GameFrames::Direct : GameFrames::Window;
  if (in.directRegionOpen) return in.gaveUp ? GameFrames::Direct : GameFrames::ForgeSink;
  return in.sinkFlowing || in.secondsSinceWanted < kForgeGrace ? GameFrames::ForgeSink : GameFrames::Window;
}

/* THE GAME'S WINDOW. Neural Forge's sink gives the window only the first frame of each swapchain, so while its frames are the
   source and it is connected the screen is not handed over to that window (Tab, the controller's desktop button: the viewer
   stays and says why). Our bridge, by contrast, gives the game back to its window at once */
inline bool forgeHoldsGame(GameFrames chosen, bool connected) { return chosen == GameFrames::ForgeSink && connected; }

/* The viewer no longer shows the armed game: the connection is kept, paused, while Neural Forge is connected (letting it go
   would not give the game back to its window, and showing the game again finds its frames at once); without one, the
   listener goes after 5 s */
constexpr double kHiddenListen = 5.0;
inline bool keepWhenHidden(bool connected, double secondsSinceShown) {
  return connected || (secondsSinceShown >= 0.0 && secondsSinceShown <= kHiddenListen);
}

inline const char *name(GameFrames f) {
  switch (f) {
    case GameFrames::Direct: return "direct";
    case GameFrames::ForgeSink: return "forge-sink";
    default: return "window";
  }
}

}  // namespace forgesink
