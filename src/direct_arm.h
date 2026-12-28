#pragma once
/* direct_arm.h — (3.2.34) when `spatialhub game` arms the direct frames (capa/direct_present.h, capa/direct_share.h) for a game.

   The direct path is for a game drawn on another card than the one the desktop is composited on: there a present to the game's
   window crosses cards pixel by pixel (MEASURED on 12 Dec 2026: 9 frames a second at 3840x2160, cut in bands). On the same card
   the window's own path hands the frame over as it is, and the direct one would only add a copy: not armed.

   The launcher knows the desktop's card (compositor_card.h) and what the game's settings say about the game's; the game may
   still end up on another one (its own launcher, a line that names a card), so the launcher also tells the layer the desktop's
   card (SPATIALHUB_DIRECT_DESKTOP_PCI) and the layer, which sees the card the game really opened, stands aside when it is
   that one.

   Not armed inside gamescope (the game presents to gamescope there, on its own card: what crosses cards is gamescope's window,
   which this layer does not see), nor with a frame generator inside the game (MAKO FG, lsfg-vk: they work on the presents the
   direct path takes away). SPATIALHUB_DIRECT_FRAMES in the game's line rules: 0 keeps it off, 1 arms it anyway (the layer still
   stands aside on the desktop's card). A value the launcher exported itself is marked with SPATIALHUB_DIRECT_BY_LAUNCHER, so
   that a launcher started from another does not take it for the user's; an empty value is as if it were not there.

   (3.5.6) Neural Forge's two-GPU sink route changes nothing here: the bridge stays armed, idle while Neural Forge's finished
   frames are the viewer's source, and takes the game's swapchain when they do not come (forge_sink_choice.h).

   (4.0) THE LAYER. The path lives in SpatialHub's layer, an implicit one the Vulkan loader only takes with ODYSSEYVK=1, and that
   is a switch each game has (integraciones.cpp, kVariables). MEASURED on 23 Dec 2026 (Clash: Artifacts of Chaos on the RTX 4090,
   the desktop on the RTX 5080, `odysseyvk = 0` in the game's settings): the launcher armed the frames and said they went
   straight to the viewer, the layer was not in the game, and its window crossed cards on the CPU: 67 frames a second with the
   card at 26 %, the game's present thread at 97 % in the kernel, the picture cut in bands. The decision now asks what is known
   about the layer (Layer):
     - the game's line loads it: armed, as before;
     - it is off for the game and the installed one has the frames-only mode: armed, and the launcher loads it for those frames
       alone (SH_DIRECT_BRIDGE_ENV with ODYSSEYVK=1: no depth, no neural rendering, no HUD mask, no frame limit, no count). A
       game on another card than the desktop's goes by the direct path, and the layer's features stay the switch the user set;
     - it cannot go in (the viewer shield of a game with an anticheat, ODYSSEYVK_DISABLE=1, none installed that the game can
       load, or one older than this launcher that would load whole): not armed, and the reason is said.

   Pure. tools/test_direct_frames.cpp walks it. */
#include <cstddef>
#include <string>

#include "../capa/direct_share.h"   /* SH_DIRECT_BRIDGE_ENV */

namespace directarm {

enum class Why {
  Arm,
  UserSaid,
  InsideGamescope,
  GeneratorInGame,
  OneCard,
  NoDesktopCard,
  SameCard,
  /* (4.0) the path is wanted and the layer it lives in will not be in the game */
  Shielded,
  LayerDisabled,
  LayerMissing,
  LayerOutdated
};

/* (4.0) what the launcher knows about SpatialHub's layer in this game */
enum class Layer {
  On,        /* the game's line loads it (ODYSSEYVK=1) */
  Bridge,    /* off for this game; the installed layer can be loaded for the frames alone */
  Shielded,  /* the viewer shield keeps every layer out (an anticheat, or the game's own setting); loaded anyway, it stays inert */
  Disabled,  /* ODYSSEYVK_DISABLE=1 in the game's line: the loader never takes it */
  Missing,   /* none installed that this game can load (none at all, or not of the game's 32 or 64 bits) */
  Outdated   /* off for this game, and the installed one has no frames-only mode: it would load whole */
};

struct In {
  const char *userSaid = nullptr;   /* SPATIALHUB_DIRECT_FRAMES as the game's line brings it, or null */
  bool insideGamescope = false;
  bool generatesInGame = false;
  size_t cards = 0;                 /* graphics cards a game can be put on */
  std::string desktopCard;          /* PCI address of the card the desktop is composited on; empty = not known */
  std::string gameCard;             /* the one the game's settings put it on; empty = not known (the layer will see) */
  Layer layer = Layer::On;          /* (4.0) */
};

struct Decision {
  bool arm = false;
  Why why = Why::OneCard;
  bool bridgeOnly = false;   /* (4.0) armed, and the layer has to be loaded for the frames alone */
};

/* whether the path is wanted, whatever the layer */
inline Decision wanted(const In &in) {
  if (in.userSaid && *in.userSaid) return {in.userSaid[0] == '1' && !in.userSaid[1], Why::UserSaid};
  if (in.insideGamescope) return {false, Why::InsideGamescope};
  if (in.generatesInGame) return {false, Why::GeneratorInGame};
  if (in.cards < 2) return {false, Why::OneCard};
  if (in.desktopCard.empty()) return {false, Why::NoDesktopCard};
  if (!in.gameCard.empty() && in.gameCard == in.desktopCard) return {false, Why::SameCard};
  return {true, Why::Arm};
}

inline Decision decide(const In &in) {
  const Decision d = wanted(in);
  if (!d.arm) return d;
  switch (in.layer) {
    case Layer::On: return d;
    case Layer::Bridge: return {true, d.why, true};
    case Layer::Shielded: return {false, Why::Shielded};
    case Layer::Disabled: return {false, Why::LayerDisabled};
    case Layer::Missing: return {false, Why::LayerMissing};
    case Layer::Outdated: return {false, Why::LayerOutdated};
  }
  return {false, Why::LayerMissing};
}

/* (4.0) the path was wanted and is not there because of the layer: the game's window crosses cards */
inline bool layerKeepsItOut(Why w) {
  return w == Why::Shielded || w == Why::LayerDisabled || w == Why::LayerMissing || w == Why::LayerOutdated;
}

/* for the launcher's log; empty where there is nothing worth a line (one card) */
inline const char *text(Why w) {
  switch (w) {
    case Why::Arm: return "its frames go straight to the viewer while it shows the game, not through its window";
    case Why::UserSaid: return "as SPATIALHUB_DIRECT_FRAMES in its line says";
    case Why::InsideGamescope: return "inside gamescope its frames go through gamescope's window, as always";
    case Why::GeneratorInGame: return "a frame generator works inside the game, so its frames go through its window, as always";
    case Why::NoDesktopCard: return "the desktop's card is not known, so its frames go through its window, as always";
    case Why::SameCard: return "it is drawn on the card the desktop is composited on, where its window costs nothing";
    case Why::Shielded:
      return "the viewer shield (an anticheat, or the game's own setting) keeps SpatialHub's layer out of this game, and the direct path lives in that layer";
    case Why::LayerDisabled: return "ODYSSEYVK_DISABLE=1 in its line keeps SpatialHub's layer out, and the direct path lives in that layer";
    case Why::LayerMissing: return "no SpatialHub layer is installed that this game can load, and the direct path lives in that layer";
    case Why::LayerOutdated:
      return "SpatialHub's layer is off for this game and the installed one is older than this launcher, with no frames-only mode: turn the "
             "layer on in this game's Integraciones, or update SpatialHub";
    default: return "";
  }
}

/* ---- (4.0) what a running game's environment says, for the viewer ---- NUL-separated, as /proc/PID/environ gives it */
struct InGame {
  bool armed = false;        /* SPATIALHUB_DIRECT_FRAMES=1: the frames were meant to come straight from the game */
  bool layerAsked = false;   /* ODYSSEYVK=1 without ODYSSEYVK_DISABLE=1: the loader was asked for the layer */
  bool bridgeOnly = false;   /* the layer was loaded for the frames alone */
};

inline bool environmentSays(const std::string &environment, const char *name, const char *value) {
  const std::string wanted = std::string(name) + "=" + value;
  for (size_t a = 0; a < environment.size();) {
    const size_t b = environment.find('\0', a);
    const size_t end = b == std::string::npos ? environment.size() : b;
    if (environment.compare(a, end - a, wanted) == 0) return true;
    a = end + 1;
  }
  return false;
}

inline InGame inGame(const std::string &environment) {
  InGame g;
  g.armed = environmentSays(environment, "SPATIALHUB_DIRECT_FRAMES", "1");
  g.layerAsked = environmentSays(environment, "ODYSSEYVK", "1") && !environmentSays(environment, "ODYSSEYVK_DISABLE", "1");
  g.bridgeOnly = g.layerAsked && environmentSays(environment, SH_DIRECT_BRIDGE_ENV, "1");
  return g;
}

/* What the viewer says of an armed game whose region does not appear (direct_frames.h finds none): `layerMapped` is whether the
   layer's library is among the game's mapped files. Empty = nothing to say (not armed) */
inline const char *withoutRegion(const InGame &g, bool layerMapped) {
  if (!g.armed) return "";
  if (!layerMapped)
    return g.layerAsked ? "window: armed, but SpatialHub's layer did not load into the game"
                        : "window: armed, but SpatialHub's layer is not in the game";
  return "window: the layer has no region for this game (its device is the desktop's own card, or has no queue or shared memory for it)";
}

}  // namespace directarm
