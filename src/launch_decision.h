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
/* (2.6.32) one of the game's own assignments that sends it through gamescope's Xwayland: DISABLE_GAMESCOPE_WSI, whatever its
   value, and ENABLE_GAMESCOPE_WSI other than «1» (saidBy) */
inline bool forcesXwayland(const std::string &name, const std::string &value) {
  return name == "DISABLE_GAMESCOPE_WSI" || (name == "ENABLE_GAMESCOPE_WSI" && value != "1");
}
/* (3.0.4) the variables about gamescope's WSI layer, and the NVIDIA sync workaround that goes with it */
inline bool isWsiWord(const std::string &name) {
  return name == "ENABLE_GAMESCOPE_WSI" || name == "DISABLE_GAMESCOPE_WSI" || name == "__NV_DISABLE_EXPLICIT_SYNC";
}
/* (3.0.4) lsfg-vk turned on by the game's own variables (its 0.x ENABLE_LSFG=1, its 1.x LSFG_PROCESS=name) */
inline bool enablesLsfgVk(const std::string &name, const std::string &value) {
  return (name == "ENABLE_LSFG" && value == "1") || (name == "LSFG_PROCESS" && !value.empty());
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
  bool lsfgVk = false;            /* (3.0.4) lsfg-vk turned on by the game's own variables (enablesLsfgVk) */
};

/* what there is to tell the user about the combination (bits) */
enum Note : unsigned {
  kNeuralForgeStarvedOnXwayland = 1u,   /* Neural Forge through Xwayland: its capture was measured at 2-3 frames per second */
  kHdrLostOnXwayland = 2u,              /* gamescope's HDR needs the WSI layer: the game goes without it */
  kMakoOutOnWsi = 4u,                   /* MAKO stays out because of the WSI layer: generating in the game needs another launch */
  kOwnXwaylandIgnored = 8u              /* the game's own variables asked for Xwayland, and nothing generates in the game to need it */
};

struct Decision {
  bool makoLoaded = false;        /* ENABLE_MAKO=1; if not, DISABLE_MAKO=1 */
  bool x0 = false;                /* loaded and generating nothing, so that it can be turned on with the game open */
  Path path = Path::Direct;
  Sync sync = Sync::None;         /* the variable to set (None too when the game's own variables rule) */
  bool neuralForgeKept = false;   /* never taken out here: where it suffers, it is said (kNeuralForgeStarvedOnXwayland) */
  bool hdrKept = false;           /* gamescope's HDR reaches the game */
  bool ownXwaylandIgnored = false; /* (2.6.32) the game's own Xwayland variables (forcesXwayland) are left out of its launch */
  /* (3.0.4) which of the game's own WSI variables (isWsiWord) stay in its launch: all of them only where MAKO or lsfg-vk
     generates in the game; inside gamescope otherwise only __NV_DISABLE_EXPLICIT_SYNC, which its WSI layer needs; outside
     gamescope ENABLE_GAMESCOPE_WSI never (wsiWordKept) */
  bool ownWsiKept = false;
  unsigned notes = 0;
};

/* (3.0.4) does MAKO or lsfg-vk generate frames inside this game? Only then do the WSI variables go in its launch */
inline bool generatesInGame(const Input &in) { return (inGame(in.generator) && in.makoInstalled) || in.lsfgVk; }

inline Decision decide(const Input &in) {
  Decision d;
  const Generator g = inGame(in.generator) && !in.makoInstalled ? Generator::None : in.generator;
  const bool asleep = in.makoInstalled && in.asleepAllowed && !in.anticheat;
  d.neuralForgeKept = in.neuralForge;
  /* (3.0.4) Rodolfo, 6 Dec 2026: «que solo corran con arreglo en MAKO o en lsfg, nuestro framegen ya no necesita el flag de
     WSI». MEASURED that day with NINJA GAIDEN 2 Black outside gamescope: its other parameters still carried
     ENABLE_GAMESCOPE_WSI=1 __NV_DISABLE_EXPLICIT_SYNC=1 from a launch inside gamescope; ENABLE_GAMESCOPE_WSI=1 loads gamescope's
     WSI layer by its manifest (enable_environment), the layer finds no gamescope socket, shows zenity's «Gamescope WSI Layer
     Error» and fails the swapchain: a white window at 0 fps, twice in two launches. So the game's own WSI variables stay only
     where MAKO or lsfg-vk generates in it; Weft (in the viewer), Neural Forge and plain launches go without them */
  d.ownWsiKept = generatesInGame(in);
  if (!in.insideGamescope) {
    /* outside gamescope there is no WSI layer to clash with: MAKO goes in as always, except where the viewer generates */
    d.makoLoaded = in.makoInstalled && g != Generator::Weft;
    d.x0 = d.makoLoaded && g == Generator::None && asleep;
    return d;
  }
  /* (2.6.32) a hand-written way to Xwayland in a game where MAKO does not generate is overruled. MEASURED on 6 Dec with Raji
     (Neural Forge, DISABLE_GAMESCOPE_WSI=1 in its other parameters): while the mouse moved over the game gamescope did not hand
     KWin a single frame in 4 s (30-44 a second with the mouse still); through gamescope's WSI layer, 37.75 a second while
     moving. Rodolfo: «Sí, quítalo solo». (3.0.4) And in every game where MAKO or lsfg-vk does not generate, not only with
     Weft or Neural Forge: there the game goes through gamescope's own way, its WSI layer, with only what gamescope needs
     (__NV_DISABLE_EXPLICIT_SYNC=1); with MAKO or lsfg-vk generating, the game's own variables rule, and Xwayland as always */
  const bool gen = inGame(g) || in.lsfgVk;
  d.ownXwaylandIgnored = in.said == Said::Xwayland && !gen;
  const Said said = gen ? in.said : Said::Nothing;
  if (d.ownXwaylandIgnored) d.notes |= kOwnXwaylandIgnored;
  if (said != Said::Nothing) d.path = said == Said::Wsi ? Path::Wsi : Path::Xwayland;
  else if (gen) d.path = Path::Xwayland;                                          /* MAKO and the layer, never together */
  else d.path = Path::Wsi;                                                        /* (3.0.4) gamescope's own way */
  if (said == Said::Nothing) d.sync = d.path == Path::Wsi ? Sync::NvDisableExplicitSync : Sync::DisableGamescopeWsi;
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

/* (3.0.4) whether one of the game's own variables stays in its launch. Not a WSI variable (isWsiWord): always. With MAKO or
   lsfg-vk generating in the game (Decision::ownWsiKept): all of them, except ENABLE_GAMESCOPE_WSI outside gamescope, which
   loads a layer that fails without gamescope. Otherwise, only __NV_DISABLE_EXPLICIT_SYNC inside gamescope, which gamescope's
   WSI layer needs (vkcube, 29 Nov) */
inline bool wsiWordKept(const Decision &d, bool insideGamescope, const std::string &name) {
  if (!isWsiWord(name)) return true;
  if (d.ownWsiKept) return insideGamescope || name != "ENABLE_GAMESCOPE_WSI";
  return insideGamescope && name == "__NV_DISABLE_EXPLICIT_SYNC";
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
inline bool effectsConfigIn(const std::string &path, const std::string &folder) {
  const size_t at = path.rfind(folder);
  return at != std::string::npos && path.size() > at + folder.size() + 5 && path.compare(path.size() - 5, 5, ".conf") == 0 &&
         path.find('/', at + folder.size()) == std::string::npos;
}
inline bool isRenderEffectsSnapshot(const std::string &path) { return effectsConfigIn(path, "/effects/render-launch/"); }
inline bool isEffectsLayerConfig(const std::string &path) {
  return effectsConfigIn(path, "/effects/layer/") || isRenderEffectsSnapshot(path);
}
inline constexpr const char *kRenderEffectsPlan = "SPATIALHUB_RENDER_EFFECTS_PLAN";

/* ---- (2.6.25) Neural Forge's model on a second card ----
   Rodolfo: «¿Y consideraste que neuralforge tiene dos modos de offload?, uno a segunda tarjeta y uno yendo y volviendo».
   What Neural Forge has, READ on 5 Dec 2026 from its user guide («The model on a second GPU»), its
   docs/SECOND_GPU_PRESENT_DESIGN.md and the layer and command line installed here (4.7.0, its `gpu2-next` branch). Nothing of
   it was run in a game for this: the latencies below are Neural Forge's own words, not measurements of ours.
     - NEURAL_FORGE_OFFLOAD_GPU in the game's environment puts the model on that card. What crosses then follows from where the
       model acts (its Placement setting, «Dónde actúa» in Efectos › Renderizado neuronal):
         before or after DLSS   the frame goes and only its EDIT comes back, applied to the next frame along the game's motion
                                vectors: nothing is shown later and the edit is one frame old. The game waits up to a tenth of a
                                second for it, so a slow second card sets the frame rate. After DLSS only since 4.7.0: an older
                                layer keeps the model on the game's card there;
         finished frame         the ROUND TRIP: the whole frame goes and comes back through system memory and is shown one frame
                                later than on one card.
     - Its setting `second_gpu_present` (a setting of its own, in its config.ini or the game's own in games.ini; not a
       variable), with every pass on the finished frame, makes the second card SHOW the frame itself, on a swapchain of its own:
       each frame crosses once, nothing comes back and the game never waits; frames that card cannot carry are skipped. Only the
       card the desktop draws the game's window on can do it (an X11 window through Xwayland belongs to the compositor's card,
       whichever card the monitor hangs from). Anywhere else Neural Forge says so and goes on with the round trip. The game's
       V-Sync no longer holds the game back and Reflex does nothing. It is read when the game makes its window's swapchain.
     - By itself it also tries the model on the game's card and the faster of the two keeps it until the game closes (its
       «trial», about a second without the model at each switch). NEURAL_FORGE_OFFLOAD_TRIAL=off keeps it on the second card.
   Which layer has which of these is asked of the layer's own file (nfctl::layerIn): version numbers do not say it, as the
   branch that brought the trial and the second card's own present counts its releases apart from the main one (main's 4.6.0
   has neither).

   Rodolfo, on seeing the choices: «que la automática sea la default». AUTOMATIC is Neural Forge's trial: the second card is
   named and Neural Forge keeps the model on whichever of the two gives more frames. It is what a game gets when nothing was
   chosen for it. A layer without the trial has nothing automatic: there the model would stay on the second card whatever it
   cost, so Automatic leaves it on the game's card (no crossing, no edit a frame late, nothing to wait for) and says so.
   A layer whose file was not found is treated the same: nothing is sent to a second card on a guess.

   Pure, like the rest of this file: tools/test_nf_offload.cpp walks it. */
enum class NfMode {
  Auto,         /* the second card named and Neural Forge's trial on: the faster of the two keeps the model */
  GameCard,     /* the model on the card that draws the game */
  RoundTrip,    /* on the second card, and what it makes comes back to the game's card, which shows the frame */
  SecondShows   /* on the second card, which also shows the frame: nothing comes back */
};
/* where the model acts in the frame: Neural Forge's `placement`, 0 to 3 */
enum class NfPlacement { Auto, BeforeDlss, AfterDlss, FinishedFrame };
inline NfPlacement nfPlacement(int n) {
  return n == 1 ? NfPlacement::BeforeDlss : n == 2 ? NfPlacement::AfterDlss : n == 3 ? NfPlacement::FinishedFrame : NfPlacement::Auto;
}
/* what the installed layer can do with a second card. `known` false: its file was not found, and nothing is ruled out */
struct NfLayer {
  bool known = false;
  bool offload = false;         /* NEURAL_FORGE_OFFLOAD_GPU */
  bool afterDlss = false;       /* the second card after DLSS too */
  bool trial = false;           /* tries the game's card by itself; NEURAL_FORGE_OFFLOAD_TRIAL */
  bool pacing = false;          /* NEURAL_FORGE_OFFLOAD_PACING (cpu, relay, gpu): who waits in the round trip */
  bool secondPresent = false;   /* the setting second_gpu_present */
  bool sink = false;            /* (3.5.6) NEURAL_FORGE_SECOND_GPU_SINK: it hands the finished frame to the viewer (4.8) */
};
enum class Tri { Unknown, No, Yes };
struct NfInput {
  NfMode mode = NfMode::Auto;
  bool keepOnSecond = false;            /* RoundTrip with the trial off: the model stays there whatever its frame rate */
  NfPlacement placement = NfPlacement::Auto;
  NfLayer layer;
  Tri desktopOnSecond = Tri::Unknown;   /* the desktop draws its windows on the second card (compositor_card.h) */
  bool insideGamescope = false;
};
/* what the second card ends up doing with those */
enum class NfApplied {
  GameCard,      /* the model on the game's card: nothing crosses */
  ByGame,        /* Placement on Auto: the edit one frame late in a game with DLSS, the round trip in one without */
  EditLate,      /* before or after DLSS: the edit is one frame old, nothing is shown later */
  RoundTrip,     /* the finished frame goes and comes back: shown one frame later */
  SecondShows    /* the second card shows the frame itself: one crossing, nothing back, frames skipped when it cannot keep up */
};
enum NfNote : unsigned {
  kNfNotInLayer = 1u,           /* the installed layer has no second card, or not that way of using it */
  kNfNeedsFinishedFrame = 2u,   /* «shows it itself» with the model somewhere else than the finished frame: not engaged */
  kNfDesktopOnOtherCard = 4u,   /* «shows it itself» and the desktop draws on another card: Neural Forge keeps the round trip */
  kNfAfterDlssStays = 8u,       /* a layer from before 4.7.0 with the model after DLSS: it stays on the game's card */
  kNfTrialMayReturn = 16u,      /* the trial is on: Neural Forge may leave the model on the game's card, if that is faster */
  kNfGamescopeUnmeasured = 32u, /* «shows it itself» inside gamescope: its window is gamescope's, and nobody has measured it */
  kNfNoTrial = 64u              /* Automatic with a layer that cannot compare the cards (or that was not found): the game's card */
};
struct NfDecision {
  bool offloadGpu = false;      /* NEURAL_FORGE_OFFLOAD_GPU goes in the game's line */
  bool trialOff = false;        /* and NEURAL_FORGE_OFFLOAD_TRIAL=off with it */
  bool secondPresent = false;   /* what Neural Forge's `second_gpu_present` has to say for this choice */
  NfApplied applied = NfApplied::GameCard;
  unsigned notes = 0;
};
inline NfDecision nfSecondCard(const NfInput &in) {
  NfDecision d;
  if (in.mode == NfMode::GameCard) return d;
  if (in.mode == NfMode::Auto && !(in.layer.known && in.layer.trial)) {
    d.notes |= kNfNoTrial;   /* nothing would bring the model back from a slow second card: it is not sent there */
    return d;
  }
  d.offloadGpu = true;
  /* a layer without the trial does not read it: there the model stays on the second card anyway */
  d.trialOff = in.mode == NfMode::RoundTrip && in.keepOnSecond;
  d.secondPresent = in.mode == NfMode::SecondShows;
  if (in.layer.known && !in.layer.offload) {
    d.notes |= kNfNotInLayer;
    return d;
  }
  switch (in.placement) {
    case NfPlacement::Auto: d.applied = NfApplied::ByGame; break;
    case NfPlacement::BeforeDlss: d.applied = NfApplied::EditLate; break;
    case NfPlacement::AfterDlss:
      if (in.layer.known && !in.layer.afterDlss) d.notes |= kNfAfterDlssStays;
      else d.applied = NfApplied::EditLate;
      break;
    case NfPlacement::FinishedFrame: d.applied = NfApplied::RoundTrip; break;
  }
  if (in.mode == NfMode::SecondShows) {
    if (in.layer.known && !in.layer.secondPresent) d.notes |= kNfNotInLayer;
    else if (in.placement != NfPlacement::FinishedFrame) d.notes |= kNfNeedsFinishedFrame;
    else if (in.desktopOnSecond == Tri::No) d.notes |= kNfDesktopOnOtherCard;
    else {
      d.applied = NfApplied::SecondShows;
      if (in.insideGamescope) d.notes |= kNfGamescopeUnmeasured;
    }
  }
  /* the trial counts frames that wait for the second card or come back from it: with that card showing them there are none */
  const bool crosses = d.applied == NfApplied::ByGame || d.applied == NfApplied::EditLate || d.applied == NfApplied::RoundTrip;
  if (crosses && !d.trialOff && (!in.layer.known || in.layer.trial)) d.notes |= kNfTrialMayReturn;
  return d;
}
/* the trial's variable, as a line carries it: only «off» (or 0, false) says something Neural Forge would not do by itself */
inline bool nfTrialOff(const std::string &value) {
  std::string v;
  for (char c : value) v += (char)(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
  return v == "off" || v == "0" || v == "false";
}

/* ---- the running game, as the viewer finds it ---- */
struct Launched {
  bool known = false;             /* its environment could be read */
  bool insideGamescope = false;
  Path path = Path::Direct;
  bool makoOut = false;           /* DISABLE_MAKO, or no ENABLE_MAKO=1 */
  bool neuralForge = false;
  bool effectsInGame = false;     /* (2.6.20) launched with SpatialHub's effects in vkDaedalus's or vkBasalt's layer */
  EffectsLayer splitEffectsLayer = EffectsLayer::None;
  std::string renderEffects;     /* the effects chosen for this launch's game-side prefix, separated by colons */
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
    if (!on || off) continue;
    if (isRenderEffectsSnapshot(it->second)) {
      const auto plan = env.find(kRenderEffectsPlan);
      if (plan == env.end() || plan->second.empty()) continue;
      l.splitEffectsLayer = layer;
      l.renderEffects = plan->second;
    }
    l.effectsInGame = true;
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

/* ---- (2.6.31) SpatialHub's own neural rendering inside the game ----
   Rodolfo: «No veo por qué no podrías tener un modo before DLSS … si obtienes la profundidad DLSS directamente del juego».
   An optional plugin (its own project; SpatialHub's plugin «neural») that SpatialHub's layer loads inside the game and calls at
   DLSS's evaluate (capa/neural_plugin.h, capa/neural_hook.h). Neural Forge does the same thing from its own layer, on the same
   image at the same point: the two NEVER go in the same game. Where ours is chosen and can run, Neural Forge is taken out of
   that game's launch, whatever its switch in Integraciones says; where ours cannot run (the plugin is not installed, or the
   game has an anticheat and our layer stays inert in it), Neural Forge is left as it was. The layer keeps the same rule on
   its side: with NEURAL_FORGE_ENABLE=1 in the game it does not load the plugin. */
struct OwnNeuralInput {
  bool pluginInstalled = false;   /* the plugin's library is where the layer looks for it */
  bool chosen = false;            /* the menu has ours on for this game (neural_plugin_ctl.h) */
  bool anticheat = false;         /* our layer is inert in this game */
  bool neuralForge = false;       /* Neural Forge would go in this game (its switch, or the game's own line) */
  /* (2.7.2) for switching between the two while the game runs (neural_switch.h) */
  bool forgeInstalled = false;    /* Neural Forge's layer and command line are on this computer */
  bool forgeBlocked = false;      /* SpatialHub took Neural Forge out of this game after a crash of the card */
  bool liveSwitch = true;         /* `neural_live_switch` in serve.conf is not «no» */
};
struct OwnNeuralDecision {
  bool on = false;               /* SPATIALHUB_NEURAL=1 goes in the game */
  bool armed = false;            /* (2.7.5) and only armed: in, with its model off until it is chosen (on without `chosen`) */
  bool neuralForgeOut = false;   /* NEURAL_FORGE_ENABLE is taken out of it */
  /* (2.7.2) BOTH go in, and one acts at a time: NEURAL_FORGE_ENABLE=1 and SPATIALHUB_NEURAL_SWITCH=1 next to ours. Ours
     waits in the game for the switch file; `startsOurs` says which one the launcher hands the game to */
  bool both = false;
  bool startsOurs = false;
};
/* (2.7.2) Rodolfo: «sería genial si se pudiera cambiar entre los 2 activamente». Where a game uses either renderer and both
   are installed, both go in, unless the user said no, the game has an anticheat, or Neural Forge was taken out of it after
   a crash. MEASURED in Raji that this is safe with one acting (the header of neural_switch.h). Otherwise the rule of
   2.6.31 holds: never both */
/* (2.7.5) ARMED BY DEFAULT. Rodolfo: «el render solo si se pide, pero que cualquier flag necesario se integre en vivo». Where ours
   can run, every game is opened with it in and its model off (its settings say `enabled = 0` unless it was chosen): turning it
   on later is a line of its settings, which the layer reads once a second, and needs no new launch. MEASURED on 6 Dec 2026 in
   Raji's menu (DLSS on, about 20 kernel launches a frame, Mailbox, 65-70 frames a second on the RTX 4090 with the Full 3D
   viewer running, so far from the 165 Hz refresh; the layer's frame counter read once a second, seconds 25 to 110 of each
   run): without the plugin 66.3 and 66.9; armed and off 65.0 and 67.7; the game's CPU 147 % against 144 and 149 %. Nothing
   that rises above the run-to-run spread (about 2 frames a second). The one game where it stays out without being chosen is
   one that Neural Forge goes in alone (no live switch there): never both without the switch file between them.
   Neural Forge is NOT put in a game that did not ask for it (its switch, its own line, or ours chosen with the live switch).
   Its layer loaded with its model off cost nothing measurable in the same menu (68.5 and 66.2 frames a second; CPU 158 and
   146 %), but that is one game, and in every game it would set the device up for its network, open its app and arm the
   launcher's guard that relaunches a game after a card crash (Xid) without it: a third-party layer in every game is a risk
   to stability that one menu does not rule out. So choosing Neural Forge in a game opened without it still counts at the
   next launch, and the menu says so */
inline OwnNeuralDecision ownNeural(const OwnNeuralInput &in) {
  OwnNeuralDecision d;
  const bool ours = in.pluginInstalled && !in.anticheat;
  d.both = ours && in.liveSwitch && in.forgeInstalled && !in.forgeBlocked && (in.chosen || in.neuralForge);
  if (d.both) {
    d.on = true, d.startsOurs = in.chosen, d.armed = !in.chosen;
    return d;
  }
  d.on = ours && (in.chosen || !in.neuralForge);
  d.armed = d.on && !in.chosen;
  d.neuralForgeOut = d.on && in.chosen && in.neuralForge;
  return d;
}
/* (3.5.6) NEURAL FORGE WITH TWO GPUS. Until 3.5.4 a route that uses two cards kept Neural Forge out: its round trip
   returned every frame to the game's card one frame late and our bridge crossed it again. Neural Forge 4.8 hands its finished
   frame to the viewer on the monitor's card instead (NEURAL_FORGE_SECOND_GPU_SINK, forge_sink_source.h). So with two cards it
   is allowed only on that route, and only when everything it needs holds; with one card the old rules stay as they were:
     c. the second card by hand (nf_offload = 1) with no card named for it;
     d. a NEURAL_FORGE_OFFLOAD_GPU that names another card than the game's;
     e. the viewer's own work moved to another card, or the round trip chosen for this monitor.
   The capability is read from Neural Forge's layer file (nfctl::layerIn), not from a version number */
struct ForgeRouteInput {
  bool twoCards = false;             /* the game draws on another card than the monitor's */
  bool nfOffloadWithoutGpu = false;  /* rule c */
  bool otherTargetOneCard = false;   /* rule d */
  bool viewerStageOnOther = false;   /* rule e */
  NfLayer layer;
  const char *userSaid = nullptr;    /* SPATIALHUB_FORGE_SINK in the game's line, or null */
  bool targetOkForSink = false;      /* NEURAL_FORGE_OFFLOAD_GPU unset, or naming the monitor's card */
  bool insideGamescope = false;
  bool hdrWanted = false;
  bool generatesInGame = false;      /* MAKO or lsfg-vk inside the game */
  bool outputIsNvidia = false;       /* the monitor's card is NVIDIA's (10de:) */
  bool viewerShowsGame = false;      /* a 3D monitor, or ShaderHub on for that display: a viewer will take the frames */
};
enum class ForgeWhy {
  OneCardOk, OneCardBlocked, SinkRoute, UserSaid, NoLayer, OldLayer, Gamescope, Hdr, InGameGenerator, ViewerStageMoved,
  OtherOffloadTarget, OutputNotNvidia, NoViewer
};
struct ForgeRoute {
  bool allowed = false;
  bool sink = false;
  ForgeWhy why = ForgeWhy::OneCardOk;
};
inline ForgeRoute forgeRoute(const ForgeRouteInput &in) {
  if (!in.twoCards) {
    const bool blocked = in.nfOffloadWithoutGpu || in.otherTargetOneCard || in.viewerStageOnOther;
    return {!blocked, false, blocked ? ForgeWhy::OneCardBlocked : ForgeWhy::OneCardOk};
  }
  const auto no = [](ForgeWhy w) { return ForgeRoute{false, false, w}; };
  if (in.userSaid && in.userSaid[0] == '0' && !in.userSaid[1]) return no(ForgeWhy::UserSaid);
  if (!in.layer.known) return no(ForgeWhy::NoLayer);
  if (!in.layer.sink) return no(ForgeWhy::OldLayer);
  if (in.insideGamescope) return no(ForgeWhy::Gamescope);
  if (in.hdrWanted) return no(ForgeWhy::Hdr);
  if (in.generatesInGame) return no(ForgeWhy::InGameGenerator);
  if (in.viewerStageOnOther) return no(ForgeWhy::ViewerStageMoved);
  if (!in.targetOkForSink) return no(ForgeWhy::OtherOffloadTarget);
  if (!in.outputIsNvidia) return no(ForgeWhy::OutputNotNvidia);
  if (!in.viewerShowsGame) return no(ForgeWhy::NoViewer);
  return {true, true, ForgeWhy::SinkRoute};
}
/* for the launcher's log */
inline const char *text(ForgeWhy w) {
  switch (w) {
    case ForgeWhy::OneCardOk: return "one GPU: Neural Forge runs as always";
    case ForgeWhy::OneCardBlocked: return "its route would use a second GPU";
    case ForgeWhy::SinkRoute: return "Neural Forge hands its finished frame to the viewer on the monitor's GPU";
    case ForgeWhy::UserSaid: return "SPATIALHUB_FORGE_SINK=0 in the game's line turns the hand-over to the second GPU off";
    case ForgeWhy::NoLayer: return "Neural Forge's layer was not found";
    case ForgeWhy::OldLayer: return "Neural Forge's layer cannot hand its finished frame to the viewer (4.8 or later is needed)";
    case ForgeWhy::Gamescope: return "with two GPUs Neural Forge does not work inside gamescope";
    case ForgeWhy::Hdr: return "with two GPUs Neural Forge does not take HDR";
    case ForgeWhy::InGameGenerator: return "with two GPUs Neural Forge does not work with a frame generator inside the game";
    case ForgeWhy::ViewerStageMoved: return "with two GPUs Neural Forge needs the viewer on the monitor's GPU";
    case ForgeWhy::OtherOffloadTarget: return "the game's line sends Neural Forge to another GPU";
    case ForgeWhy::OutputNotNvidia: return "with two GPUs Neural Forge needs an NVIDIA card on the monitor";
    case ForgeWhy::NoViewer: return "with two GPUs Neural Forge needs the viewer to show the game";
  }
  return "";
}

inline const char *ownNeuralVariable() { return "SPATIALHUB_NEURAL"; }
inline const char *ownNeuralSwitchVariable() { return "SPATIALHUB_NEURAL_SWITCH"; }

}  // namespace launchdecision
