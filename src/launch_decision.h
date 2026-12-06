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

/* ---- (2.6.20) where a game's ReShade effects run ----
   Rodolfo: «opcionalmente en efectos pon la opcion de inyectar shader al juego, o correr en el visor (recomendado), que el visor
   sea la primera y sea default, y que cambiarlo se recuerde por juego».
     - in the viewer (the default): over each captured frame, with the network's or DLSS's depth, after frame generation; a
       capture of only the game's window (Discord) does not carry them;
     - in the game: the same list and values (efectos::textoCapa) go to vkDaedalus's or vkBasalt's layer through its config
       variable, so the game's own window carries them, and the viewer then applies none (no double application).
   The clash that is known: vkDaedalus and vkBasalt in the same game apply the effects twice (vkDaedalus says so itself: «leave
   ENABLE_VKBASALT out of the game's launch options»). So one layer only: vkBasalt if the game already turns it on, otherwise
   vkDaedalus if it is installed, otherwise vkBasalt. vkdaedalus-run turns vkDaedalus on by itself: then only its config variable
   goes in. Nothing was measured against gamescope's WSI layer, MAKO, Neural Forge or Weft: MAKO's chain was measured as game →
   SpatialHub → MAKO → vkDaedalus → driver (mako.h), so the layer also sees MAKO's generated frames */
enum class EffectsLayer { None, VkDaedalus, VkBasalt };
struct EffectsInput {
  bool inGame = false;              /* the user chose «in the game» for it */
  bool daedalusInstalled = false, basaltInstalled = false;
  bool daedalusOn = false;          /* ENABLE_VKDAEDALUS=1 is already set for the game (its switch in Integraciones) */
  bool daedalusRun = false;         /* vkdaedalus-run goes in front of the game */
  bool basaltOn = false;            /* ENABLE_VKBASALT=1 is already set for the game */
};
struct EffectsDecision {
  EffectsLayer layer = EffectsLayer::None;
  bool addEnable = false;           /* the layer's enable variable has to be added (nothing else turns it on) */
};
inline EffectsDecision effectsLayer(const EffectsInput &in) {
  EffectsDecision d;
  if (!in.inGame) return d;
  if (in.basaltOn && in.basaltInstalled) d.layer = EffectsLayer::VkBasalt;   /* never both layers: the effects would run twice */
  else if (in.daedalusInstalled) d.layer = EffectsLayer::VkDaedalus;
  else if (in.basaltInstalled) d.layer = EffectsLayer::VkBasalt;
  if (d.layer == EffectsLayer::VkDaedalus) d.addEnable = !in.daedalusOn && !in.daedalusRun;
  if (d.layer == EffectsLayer::VkBasalt) d.addEnable = !in.basaltOn;
  return d;
}
inline const char *name(EffectsLayer l) { return l == EffectsLayer::VkDaedalus ? "vkdaedalus" : l == EffectsLayer::VkBasalt ? "vkbasalt" : ""; }
inline EffectsLayer effectsLayerNamed(const std::string &s) {
  return s == "vkdaedalus" ? EffectsLayer::VkDaedalus : s == "vkbasalt" ? EffectsLayer::VkBasalt : EffectsLayer::None;
}
inline const char *enableVariable(EffectsLayer l) {
  return l == EffectsLayer::VkDaedalus ? "ENABLE_VKDAEDALUS" : l == EffectsLayer::VkBasalt ? "ENABLE_VKBASALT" : "";
}
inline const char *configVariable(EffectsLayer l) {
  return l == EffectsLayer::VkDaedalus ? "VKDAEDALUS_CONFIG_FILE" : l == EffectsLayer::VkBasalt ? "VKBASALT_CONFIG_FILE" : "";
}
/* the config files SpatialHub writes for the layer live in the effects folder: ~/.config/spatialhub/effects/layer/APPID.conf */
inline bool isEffectsLayerConfig(const std::string &path) {
  const std::string dir = "/effects/layer/";
  const size_t at = path.rfind(dir);
  return at != std::string::npos && path.size() > at + dir.size() + 5 && path.compare(path.size() - 5, 5, ".conf") == 0 &&
         path.find('/', at + dir.size()) == std::string::npos;
}

/* ---- the running game, as the viewer finds it ---- */
struct Launched {
  bool known = false;             /* its environment could be read */
  bool insideGamescope = false;
  Path path = Path::Direct;
  bool makoOut = false;           /* DISABLE_MAKO, or no ENABLE_MAKO=1 */
  bool neuralForge = false;
  bool effectsInGame = false;     /* (2.6.20) launched with SpatialHub's effects in vkDaedalus's or vkBasalt's layer */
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
  /* (2.6.20) our config variable, with its layer on (vkdaedalus-run turns vkDaedalus on by itself) and not turned off */
  for (const EffectsLayer layer : {EffectsLayer::VkDaedalus, EffectsLayer::VkBasalt}) {
    const auto it = env.find(configVariable(layer));
    if (it == env.end() || !isEffectsLayerConfig(it->second)) continue;
    const bool off = has(layer == EffectsLayer::VkDaedalus ? "DISABLE_VKDAEDALUS" : "DISABLE_VKBASALT");
    const bool on = is(enableVariable(layer), "1") || (layer == EffectsLayer::VkDaedalus && has("VKDAEDALUS_RUN"));
    if (on && !off) l.effectsInGame = true;
  }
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
