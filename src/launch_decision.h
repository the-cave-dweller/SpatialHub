#pragma once
/* launch_decision.h — (2.6.17) how a game is launched, decided in ONE place: whether MAKO's layer goes into it (generating, or
   asleep in x0), and, inside gamescope, which way it presents (gamescope's WSI layer or its Xwayland) and with which variable.
   The Steam line (integ::recipe), the launcher (`spatialhub game`, arreglarEntornoDelJuego in main.cpp) and the viewer's menu
   all ask here, so that they cannot disagree.

   What it comes from, all MEASURED on Rodolfo's machine (gamescope 3.17.0, MAKO 5.0.0, NVIDIA 620.x):
     - MAKO's layer and gamescope's WSI layer in the same game clash: swapchains made and destroyed without presenting (Raji,
       29 Nov), gamescope down with «timeline: SyncobjFdToHandle failed» (Stray, 27 Nov), generated frames that never reach
       gamescope's output (Raji, 4 Dec: 24-35 captured against 80-88 through Xwayland), and NINJA GAIDEN 2 faults with MAKO's
       generation on either way. So: NEVER MAKO and gamescope's WSI layer in the same game, not even asleep;
     - Neural Forge needs the WSI layer for the capture to get its frames (NINJA GAIDEN 2, 4 Dec: 2-3 new frames per second
       through Xwayland against 60 of 60 through the layer);
     - the WSI layer needs __NV_DISABLE_EXPLICIT_SYNC=1 not to bring gamescope down (vkcube, 29 Nov), and gamescope's HDR needs
       the layer;
     - Weft generates in the viewer, from what is captured: it wants the capture whole, which is the WSI layer, and nothing of
       MAKO's in the game.
   These are variables of the game's environment: they hold from launch to exit, and the way a running game presents cannot be
   changed (`Launched` below is what the viewer reads back from it).

   Pure: no files, no environment, nothing of the system. tools/weft_test.cpp (`launch`) walks every combination. */
#include <map>
#include <string>

namespace launchdecision {

/* what was chosen to generate this game's frames */
enum class Generator {
  None,     /* nobody */
  Weft,     /* the viewer (weft.h): nothing in the game */
  MakoFg,   /* MAKO's own model, inside the game */
  Lsfg      /* Lossless Scaling's, inside the game through MAKO's layer */
};
inline bool inGame(Generator g) { return g == Generator::MakoFg || g == Generator::Lsfg; }
inline const char *name(Generator g) {
  return g == Generator::Weft ? "weft" : g == Generator::MakoFg ? "mako-fg" : g == Generator::Lsfg ? "lsfg" : "none";
}
inline Generator generatorNamed(const std::string &s) {
  return s == "weft" ? Generator::Weft : s == "mako-fg" ? Generator::MakoFg : s == "lsfg" ? Generator::Lsfg : Generator::None;
}

/* how the game's frames reach the compositor */
enum class Path {
  Direct,    /* not inside gamescope: nothing to choose */
  Wsi,       /* gamescope's WSI layer */
  Xwayland   /* gamescope's Xwayland (the layer, off) */
};
/* the variable that goes with each way */
enum class Sync { None, NvDisableExplicitSync, DisableGamescopeWsi };
inline const char *variable(Sync s) {
  return s == Sync::NvDisableExplicitSync ? "__NV_DISABLE_EXPLICIT_SYNC" : s == Sync::DisableGamescopeWsi ? "DISABLE_GAMESCOPE_WSI" : "";
}
/* what the game's own variables already say about gamescope's layer (ENABLE_GAMESCOPE_WSI, DISABLE_GAMESCOPE_WSI): that rules */
enum class Said { Nothing, Wsi, Xwayland };
/* one of the game's own assignments, added to what was said so far. The layer's manifest: DISABLE_GAMESCOPE_WSI turns it off by
   being there, whatever its value, and rules over ENABLE_GAMESCOPE_WSI, which only turns it on as «1» */
inline Said saidBy(Said sofar, const std::string &name, const std::string &value) {
  if (name == "DISABLE_GAMESCOPE_WSI") return Said::Xwayland;
  if (name == "ENABLE_GAMESCOPE_WSI" && sofar != Said::Xwayland) return value == "1" ? Said::Wsi : Said::Xwayland;
  return sofar;
}

struct Input {
  Generator generator = Generator::None;
  bool hdrGamescope = false;      /* gamescope's HDR (--hdr-enabled), which needs its WSI layer */
  bool neuralForge = false;
  bool insideGamescope = false;
  bool anticheat = false;         /* a game with an anticheat: MAKO does not go in it unless it generates there */
  bool makoInstalled = true;
  bool asleepAllowed = true;      /* ODYSSEYVK_MAKO_X0=0 says no */
  Said said = Said::Nothing;
};

/* what there is to tell the user about the combination (bits) */
enum Note : unsigned {
  kNeuralForgeStarvedOnXwayland = 1u,   /* Neural Forge through Xwayland: its capture was measured at 2-3 frames per second */
  kHdrLostOnXwayland = 2u,              /* gamescope's HDR needs the WSI layer: the game goes without it */
  kMakoOutOnWsi = 4u                    /* MAKO stays out because of the WSI layer: generating in the game needs another launch */
};

struct Decision {
  bool makoLoaded = false;        /* ENABLE_MAKO=1; if not, DISABLE_MAKO=1 */
  bool x0 = false;                /* loaded and generating nothing, so that it can be turned on with the game open */
  Path path = Path::Direct;
  Sync sync = Sync::None;         /* the variable to set (None too when the game's own variables rule) */
  bool neuralForgeKept = false;   /* never taken out here: where it suffers, it is said (kNeuralForgeStarvedOnXwayland) */
  bool hdrKept = false;           /* gamescope's HDR reaches the game */
  unsigned notes = 0;
};

inline Decision decide(const Input &in) {
  Decision d;
  const Generator g = inGame(in.generator) && !in.makoInstalled ? Generator::None : in.generator;
  const bool asleep = in.makoInstalled && in.asleepAllowed && !in.anticheat;
  d.neuralForgeKept = in.neuralForge;
  if (!in.insideGamescope) {
    /* outside gamescope there is no WSI layer to clash with: MAKO goes in as always, except where the viewer generates */
    d.makoLoaded = in.makoInstalled && g != Generator::Weft;
    d.x0 = d.makoLoaded && g == Generator::None && asleep;
    return d;
  }
  if (in.said != Said::Nothing) d.path = in.said == Said::Wsi ? Path::Wsi : Path::Xwayland;
  else if (inGame(g)) d.path = Path::Xwayland;                                    /* MAKO and the layer, never together */
  else if (g == Generator::Weft || in.neuralForge || in.hdrGamescope) d.path = Path::Wsi;
  else d.path = Path::Xwayland;                                                   /* the default since 1.18: no game has crashed with it */
  if (in.said == Said::Nothing) d.sync = d.path == Path::Wsi ? Sync::NvDisableExplicitSync : Sync::DisableGamescopeWsi;
  if (d.path == Path::Xwayland) {
    d.makoLoaded = in.makoInstalled && (inGame(g) || (g == Generator::None && asleep));
    d.x0 = d.makoLoaded && g == Generator::None;
    if (in.neuralForge) d.notes |= kNeuralForgeStarvedOnXwayland;
    if (in.hdrGamescope) d.notes |= kHdrLostOnXwayland;
  } else if (in.makoInstalled && g != Generator::Weft) {
    d.notes |= kMakoOutOnWsi;
  }
  d.hdrKept = in.hdrGamescope && d.path == Path::Wsi;
  return d;
}

/* gamescope's WSI layer, or its Xwayland: the question integ::gamescopeWsiPath answers */
inline bool wsiPath(const Input &in) { return decide(in).path == Path::Wsi; }

/* which generator a game is launched for, from what is kept of it: Weft if it is the game's model (weft_profile.h), on or off
   there, as turning it on later needs nothing in the game; MAKO's or Lossless Scaling's if MAKO generates in it */
inline Generator generatorOf(bool weftSelected, bool makoInstalled, bool makoGenerates, bool losslessModel) {
  if (weftSelected) return Generator::Weft;
  if (makoInstalled && makoGenerates) return losslessModel ? Generator::Lsfg : Generator::MakoFg;
  return Generator::None;
}

/* ---- the running game, as the viewer finds it ---- */
struct Launched {
  bool known = false;             /* its environment could be read */
  bool insideGamescope = false;
  Path path = Path::Direct;
  bool makoOut = false;           /* DISABLE_MAKO, or no ENABLE_MAKO=1 */
  bool neuralForge = false;
};
/* from the game's environment (/proc/PID/environ, name → value). The layer's manifest: on with ENABLE_GAMESCOPE_WSI=1 (gamescope
   sets it for what it launches), off with DISABLE_GAMESCOPE_WSI=1, and off rules */
inline Launched launched(const std::map<std::string, std::string> &env) {
  const auto is = [&](const char *k, const char *v) { const auto it = env.find(k); return it != env.end() && it->second == v; };
  const auto has = [&](const char *k) { return env.count(k) > 0; };   /* a disable_environment counts by being there, whatever it says */
  Launched l;
  l.known = !env.empty();
  l.insideGamescope = has("GAMESCOPE_WAYLAND_DISPLAY");
  if (l.insideGamescope) l.path = has("DISABLE_GAMESCOPE_WSI") || !is("ENABLE_GAMESCOPE_WSI", "1") ? Path::Xwayland : Path::Wsi;
  l.makoOut = has("DISABLE_MAKO") || !is("ENABLE_MAKO", "1");
  l.neuralForge = is("NEURAL_FORGE_ENABLE", "1");
  return l;
}

/* why a generator cannot be turned on in the game as it is running now */
enum class Blocked {
  No,
  MakoNotLoaded,   /* launched without MAKO's layer: it only goes in at launch */
  WsiPath          /* launched through gamescope's WSI layer, where MAKO never goes */
};
/* `makoInGame`: MAKO's layer is loaded in the running game (seen in its maps). Weft, and turning everything off, are always
   allowed: they need nothing in the game */
inline Blocked blocked(const Launched &l, Generator wanted, bool makoInGame) {
  if (!inGame(wanted)) return Blocked::No;
  if (l.known && l.insideGamescope && l.path == Path::Wsi) return Blocked::WsiPath;
  return makoInGame ? Blocked::No : Blocked::MakoNotLoaded;
}

}  // namespace launchdecision
