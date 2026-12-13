/* option_conflicts.h — (3.0.6) options that break each other, in one table. Rodolfo, 6 Dec 2026: «si una opción rompe otra no
   permitas su selección». Where turning one option on would break another one that is on, the second choice is not
   selectable: the settings show it in grey with one plain line saying why and what to turn off first, the command line and
   `ctl` refuse it with the same line, and nothing changes the other option behind the user's back.

   Pure: no files, no Vulkan, no idioma. The caller fills a State with what is on for the page, game or monitor it shows
   (only the options that page knows of; the rest stay off and never clash), asks `check` for each value it offers, and
   translates the reason with idioma::tr. tools/test_option_conflicts.cpp checks the table.

   A SETTINGS FILE THAT ALREADY HAS A CONFLICTING PAIR (written before 3.0.6, or by hand): `resolve` keeps one side and marks the
   other inactive. Which side stays is the one the runtime was already honouring (Rule::keepA), so nothing that worked before
   stops working: that is the first choice the user saw take effect. The file itself is not rewritten; the inactive side is
   shown off and in grey with its reason, and the caller tells the user once (option_conflicts_notice in preferencias.cpp,
   the `[conflicts]` line of `spatialhub game`).

   THE PAIRS, each with the code that shows the break (see also the 3.0.6 entry of CAMBIOS.md):
     Weft ⟂ MAKO's frame generation, in one game. With Weft as the game's model (a line of weft-games that says `weft`),
       weftprofile::rules makes the launcher keep MAKO out (DISABLE_MAKO, main.cpp arreglarEntornoDelJuego) and
       fgmem::apply writes `frame_generation_enabled = false`: MAKO turned on in the game's page was silently undone.
     gamescope's HDR ⟂ MAKO generating, inside gamescope. launchdecision::decide takes a game where MAKO generates through
       Xwayland, and gamescope's HDR only reaches the game through its WSI layer (kHdrLostOnXwayland): `--hdr-enabled` stayed
       in the line and did nothing.
     Neural Forge ⟂ MAKO generating, inside gamescope. The same Xwayland path: Neural Forge's capture was measured at 2-3 frames
       a second there (kNeuralForgeStarvedOnXwayland), and only stderr said so.
     Límite de FPS «Pantalla» ⟂ LSFG. With the Lossless Scaling model on, `spatialhub game` drops ODYSSEYVK_FIFO and sets
       VKD3D_SWAPCHAIN_PRESENT_MODE=MAILBOX (Rodolfo, 1.27: «lsfg no soporta fifo»): the forced FIFO was ignored.
     SpatialHub's neural rendering in the game needs our layer (ODYSSEYVK=1) and no anticheat: launchdecision::ownNeural takes it
       out otherwise (own.pluginInstalled, own.anticheat) and only stderr said so.
     The round trip («ida y vuelta») ⟂ a second or third pass, the compare line's other model and faces' tiles: the plugin's
       round trip carries one pass, one model and no tiles (spatialhub-neural docs/DESIGN.md 20: «Forced, it says why and
       stays on the game's card»).
     ShaderBeam with more than one refresh per frame ⟂ Weft's Mailbox: the beam holds FIFO (vkview.cpp beamHoldsFifo) and the
       Mailbox asked for was dropped.
     Full 3D «Movimiento con la cabeza» needs «Seguir la cabeza con la cámara»: without it nothing says where the head is.
     MAKO's generation ⟂ the game's own ENABLE_GAMESCOPE_WSI=1, inside gamescope: decide keeps MAKO out (Path::Wsi, kMakoOutOnWsi).
       Listed before the two Xwayland pairs, so that MAKO inactive no longer clashes with HDR or Neural Forge.
     lsfg-vk turned on by hand ⟂ MAKO's layer: integ::linea adds DISABLE_LSFGVK=1 with ENABLE_MAKO=1 (installed lsfg-vk, no
       DISABLE_LSFGVK in the game's own variables): lsfg-vk never ran next to MAKO, only the line said nothing.
     `juego_tarjeta` ⟂ «Tarjeta de render»: since 2.6.12 integ::linea writes only the card of renderCard; an old value stays in
       the file, unapplied (shown as inactive, with a notice).
     Legacy mode over the weave's fine numbers: while it is on, the viewer's aplicarAjuste moves only relief and support.
     (3.0.28) Ajustes › Offload (offload.h), each stage on the other card: none without a card besides the monitor's; Weft whole
       there ⟂ ShaderBeam with more than one refresh per frame (vistaEn asks for each refresh's frame at that moment, and from the
       other card it is a crossing away); the effects there need the viewer there (they draw on the viewer's picture and depth);
       ShaderBeam kept on the output card ⟂ the viewer on the other one (ShaderBeam is the weave's last step: it runs where the
       viewer weaves). */
#pragma once

#include <cstddef>
#include <string>
#include <vector>

/* marks a Spanish interface string that is translated later with idioma::tr (tools/traducciones.py revisar reads it) */
#define OC_TR(s) s

namespace optconflict {

enum Opt : int {
  kWeftModel = 0,     /* Weft is the game's frame generation model (its weft-games line says `weft`) */
  kMakoFg,            /* MAKO's frame generation on in the game's profile */
  kLsfg,              /* ... with the Lossless Scaling model */
  kGamescope,         /* the game goes inside gamescope (context for the two Xwayland pairs) */
  kHdrGamescope,      /* «HDR de gamescope» (--hdr-enabled) */
  kNeuralForge,       /* Neural Forge in the game (NEURAL_FORGE_ENABLE) */
  kFpsDisplay,        /* «Límite de FPS: Pantalla» (forced FIFO) */
  kOwnLayer,          /* SpatialHub's layer in the game (ODYSSEYVK=1) */
  kAnticheat,         /* the game carries an anticheat: not an option, never blocked */
  kNeuralOurs,        /* «Dónde corre: En el juego · SpatialHub» */
  kRoundTrip,         /* «Renderizado neuronal: tarjeta» = ida y vuelta */
  kExtraPasses,       /* «Pases del modelo» 2 or 3 */
  kCompareModel,      /* «Comparar con» another model, with the line on */
  kFaces,             /* «Caras con detalle» */
  kBeamMultiRefresh,  /* ShaderBeam with more than one refresh per frame (it holds FIFO) */
  kWeftMailbox,       /* Weft presents in Mailbox */
  kHeadTracking,      /* «Seguir la cabeza con la cámara» */
  kHeadMotion,        /* Full 3D «Movimiento con la cabeza» above «Apagado» */
  kLegacy,            /* legacy mode (`legado = si`, `ctl legacy on`): the factory weave */
  kWeaveTuning,       /* the weave's fine numbers from the hub: «Reducir el fantasma», «Suavizar entre las vistas» */
  kOwnWsi,            /* (3.0.6) the game's own variables say ENABLE_GAMESCOPE_WSI=1 (launchdecision::Said::Wsi): not a choice here */
  kMakoLoaded,        /* (3.0.6) MAKO's layer in the game's line (ENABLE_MAKO=1), generating or asleep */
  kOwnLsfgVk,         /* (3.0.6) lsfg-vk turned on by the game's own variables (ENABLE_LSFG=1, LSFG_PROCESS) and installed: not a choice here */
  kLegacyCard,        /* (3.0.6) a `juego_tarjeta` of before 2.6.12 in the game's settings: never applied since */
  kRenderCard,        /* (3.0.6) «Tarjeta de render»: always in force, it is what rules the game's card (integ::renderCard) */
  kSecondCard,        /* (3.0.28) a card besides the monitor's: not a choice */
  kOffViewer,         /* (3.0.28) Offload: the viewer whole on the other card */
  kOffAnalysis,       /* (3.0.28) Offload: Weft's analysis on the other card */
  kOffCompose,        /* (3.0.28) Offload: Weft whole (analysis and composition) on the other card */
  kOffEffects,        /* (3.0.28) Offload: the effects on the other card */
  kOffBeam,           /* (3.0.28) Offload: ShaderBeam on the other card */
  kBeamOutput,        /* (3.0.28) Offload: ShaderBeam kept on the output card */
  kCount
};

/* the option's name in the command line and the log */
inline const char *nameOf(Opt o) {
  static const char *const kNames[kCount] = {"weft",           "mako-fg",      "lsfg",       "gamescope",   "hdr-gamescope", "neural-forge",
                                             "fps-display",    "layer",        "anticheat",  "neural-ours", "round-trip",    "extra-passes",
                                             "compare-model",  "faces",        "beam-multi", "weft-mailbox", "head-tracking", "head-motion",
                                             "legacy",         "weave-tuning", "own-wsi",     "mako-loaded", "own-lsfgvk",  "legacy-card",   "render-card",
                                             "second-card",    "off-viewer",   "off-analysis", "off-compose", "off-effects", "off-beam",     "beam-output"};
  return o >= 0 && o < kCount ? kNames[o] : "?";
}

enum Kind {
  kExcludes,   /* a and b are never on together */
  kNeeds,      /* a needs b on (b's own switch is not held: turning b off leaves a in grey, saying why) */
  kOverrides   /* b wins while it is on: a is held, b never is (legacy mode over the weave's numbers) */
};

struct Rule {
  const char *id;    /* stable, for the once-only notice and the tests */
  Kind kind;
  Opt a, b;
  Opt context;       /* kCount: always; else the rule only counts while this one is on */
  bool keepA;        /* a file with both: a stays and b is inactive (the side the runtime already honoured) */
  const char *whyA;  /* shown on a's value when b blocks it */
  const char *whyB;  /* shown on b's value when a blocks it (kExcludes) */
};

inline const std::vector<Rule> &rules() {
  static const std::vector<Rule> kRules = {
      {"weft-mako", kExcludes, kWeftModel, kMakoFg, kCount, true,
       OC_TR("Necesita apagar la generación de MAKO en este juego"),
       OC_TR("Necesita apagar Weft en este juego: en el menú FG del visor, «En el juego»")},
      /* (3.0.6) before the two Xwayland pairs: with the game's own ENABLE_GAMESCOPE_WSI=1 MAKO stays out (decide: the game's own
         variables rule, Path::Wsi, kMakoOutOnWsi), so it no longer takes HDR or Neural Forge through Xwayland */
      {"mako-ownwsi", kExcludes, kMakoFg, kOwnWsi, kGamescope, false,
       OC_TR("No funciona con ENABLE_GAMESCOPE_WSI=1 de los parámetros del juego: dentro de gamescope, MAKO se queda fuera"), nullptr},
      {"hdr-mako", kExcludes, kHdrGamescope, kMakoFg, kGamescope, false,
       OC_TR("No funciona con la generación de MAKO: dentro de gamescope va por Xwayland, sin HDR"),
       OC_TR("Necesita apagar el HDR de gamescope: MAKO lleva el juego por Xwayland, sin HDR")},
      {"forge-mako", kExcludes, kNeuralForge, kMakoFg, kGamescope, false,
       OC_TR("No funciona con la generación de MAKO dentro de gamescope: por Xwayland, Neural Forge recibe 2 o 3 cuadros por segundo"),
       OC_TR("Necesita apagar Neural Forge: dentro de gamescope, MAKO lo deja en 2 o 3 cuadros por segundo")},
      {"fps-lsfg", kExcludes, kFpsDisplay, kLsfg, kCount, false,
       OC_TR("«Pantalla» no funciona con LSFG: LSFG presenta en Mailbox, no en FIFO"),
       OC_TR("LSFG necesita otro Límite de FPS: «Pantalla» fuerza FIFO y LSFG no lo admite")},
      /* (3.0.6) MAKO's line adds DISABLE_LSFGVK=1 (integ::linea) unless the game's own variables already say it: lsfg-vk, turned on
         by hand, never generates next to MAKO. The side the runtime honoured is MAKO's */
      {"mako-lsfgvk", kExcludes, kOwnLsfgVk, kMakoLoaded, kCount, false,
       OC_TR("lsfg-vk no funciona con MAKO en este juego: la línea de MAKO lo apaga con DISABLE_LSFGVK=1"),
       OC_TR("Necesita apagar lsfg-vk (ENABLE_LSFG o LSFG_PROCESS en los parámetros del juego): con MAKO, su línea lo apaga con DISABLE_LSFGVK=1")},
      /* the anticheat first: with it the layer is off too (integ::efectivo), and the anticheat is what to say */
      {"ours-anticheat", kExcludes, kNeuralOurs, kAnticheat, kCount, false,
       OC_TR("SpatialHub en el juego no funciona con el anticheat de este juego: su capa no entra"), nullptr},
      {"ours-layer", kNeeds, kNeuralOurs, kOwnLayer, kCount, false,
       OC_TR("SpatialHub en el juego necesita su capa: enciende ODYSSEYVK=1 en las Integraciones de este juego"), nullptr},
      {"roundtrip-passes", kExcludes, kRoundTrip, kExtraPasses, kCount, false,
       OC_TR("La ida y vuelta lleva un solo pase: deja «Pases del modelo» en 1"),
       OC_TR("Dos o tres pases no funcionan con la ida y vuelta, que lleva uno solo: elige otra tarjeta")},
      {"roundtrip-compare", kExcludes, kRoundTrip, kCompareModel, kCount, false,
       OC_TR("La ida y vuelta no lleva otro modelo para comparar: en «Comparar con», elige «Original» o un aspecto"),
       OC_TR("Otro modelo no funciona con la ida y vuelta, que lleva uno solo: elige otra tarjeta")},
      {"roundtrip-faces", kExcludes, kRoundTrip, kFaces, kCount, false,
       OC_TR("Para usar la ida y vuelta, desactiva «Detalle donde miras» en este juego."),
       OC_TR("No funciona con la ida y vuelta, que no lleva las caras: elige otra tarjeta")},
      {"beam-mailbox", kExcludes, kBeamMultiRefresh, kWeftMailbox, kCount, true,
       OC_TR("Necesita apagar Mailbox en Weft: ShaderBeam presenta en FIFO"),
       OC_TR("Mailbox no funciona con ShaderBeam, que presenta en FIFO")},
      {"head-motion", kNeeds, kHeadMotion, kHeadTracking, kCount, false,
       OC_TR("Necesita encender «Seguir la cabeza con la cámara» en Ajustes"), nullptr},
      /* (3.0.6) `juego_tarjeta` (before 2.6.12) is not applied any more: integ::linea writes only the card of «Tarjeta de render» */
      {"legacy-card", kOverrides, kLegacyCard, kRenderCard, kCount, false,
       OC_TR("La tarjeta guardada de antes (juego_tarjeta) ya no se usa: el juego va en la que elige «Tarjeta de render»"), nullptr},
      /* (3.0.6, the coordinator's decision) legacy wins while on: vkview.cpp aplicarAjuste moves no number but relief and support */
      {"legacy-tuning", kOverrides, kWeaveTuning, kLegacy, kCount, false,
       OC_TR("El modo heredado está encendido: solo usa relieve y apoyo"), nullptr},
      /* (3.0.28) Ajustes › Offload: nothing goes to another card without one */
      {"offload-viewer-card", kNeeds, kOffViewer, kSecondCard, kCount, false, OC_TR("Una sola tarjeta: no hay otra a la que llevarlo"), nullptr},
      {"offload-analysis-card", kNeeds, kOffAnalysis, kSecondCard, kCount, false, OC_TR("Una sola tarjeta: no hay otra a la que llevarlo"), nullptr},
      {"offload-compose-card", kNeeds, kOffCompose, kSecondCard, kCount, false, OC_TR("Una sola tarjeta: no hay otra a la que llevarlo"), nullptr},
      {"offload-effects-card", kNeeds, kOffEffects, kSecondCard, kCount, false, OC_TR("Una sola tarjeta: no hay otra a la que llevarlo"), nullptr},
      {"offload-beam-card", kNeeds, kOffBeam, kSecondCard, kCount, false, OC_TR("Una sola tarjeta: no hay otra a la que llevarlo"), nullptr},
      /* (3.0.28) vistaEn asks for each refresh's frame at its moment; from the other card it is a crossing away. The beam stays */
      {"compose-beam", kExcludes, kOffCompose, kBeamMultiRefresh, kCount, false,
       OC_TR("Weft entero en la otra tarjeta no funciona con ShaderBeam de varios refrescos: cada refresco necesita su cuadro al momento"),
       OC_TR("Necesita Weft en la tarjeta de salida: con ShaderBeam, cada refresco necesita su cuadro al momento")},
      /* (3.0.28) the effects draw on the viewer's picture with its depth map: they go where the viewer is */
      {"effects-viewer", kNeeds, kOffEffects, kOffViewer, kCount, false,
       OC_TR("Los efectos van donde se trama: elige antes «Visor completo» en la otra tarjeta"), nullptr},
      /* (3.0.28) ShaderBeam is the weave's last step: it runs where the viewer weaves. The viewer's choice stays */
      {"beam-output-viewer", kExcludes, kBeamOutput, kOffViewer, kCount, false,
       OC_TR("ShaderBeam va donde se trama: con el visor en la otra tarjeta, va con él"),
       OC_TR("Necesita ShaderBeam en «Automático» o en la otra tarjeta: ShaderBeam va donde se trama")},
  };
  return kRules;
}

struct State {
  bool on[kCount] = {};
  State &set(Opt o, bool v = true) {
    on[o] = v;
    return *this;
  }
  bool operator[](Opt o) const { return on[o]; }
};

struct Verdict {
  bool allowed = true;
  const Rule *rule = nullptr;   /* the rule that holds it */
  Opt by = kCount;              /* the option that holds it */
  const char *reason = "";      /* Spanish source, for idioma::tr; empty when allowed */
};

inline bool counts(const Rule &r, const State &s) { return r.context == kCount || s[r.context]; }

/* can `want` be turned on (or chosen) now, with `s` as it is? Its own state in `s` does not matter */
inline Verdict check(const State &s, Opt want) {
  Verdict v;
  if (want == kAnticheat || want == kGamescope || want == kOwnWsi || want == kOwnLsfgVk || want == kRenderCard || want == kSecondCard) return v;   /* not chosen here, or context only */
  for (const Rule &r : rules()) {
    if (!counts(r, s)) continue;
    if (r.kind == kNeeds) {
      if (r.a == want && !s[r.b]) return {false, &r, r.b, r.whyA};
      continue;
    }
    if (r.a == want && s[r.b]) return {false, &r, r.b, r.whyA};
    if (r.kind == kOverrides) continue;
    if (r.b == want && s[r.a]) return {false, &r, r.a, r.whyB};
  }
  return v;
}

/* a pair that is on together in a file, and which side stays */
struct Clash {
  const Rule *rule;
  Opt kept, inactive;
};

/* the clashes in `s`, and `s` with each inactive side turned off (in the table's order: an option made inactive by an earlier
   rule no longer clashes with a later one) */
inline std::vector<Clash> resolve(State &s) {
  std::vector<Clash> out;
  for (const Rule &r : rules()) {
    if (!counts(r, s)) continue;
    if (r.kind == kNeeds) {
      if (s[r.a] && !s[r.b]) out.push_back({&r, r.b, r.a}), s.on[r.a] = false;
      continue;
    }
    if (r.kind == kOverrides) {
      if (s[r.a] && s[r.b]) out.push_back({&r, r.b, r.a}), s.on[r.a] = false;
      continue;
    }
    if (!s[r.a] || !s[r.b]) continue;
    const Opt kept = r.keepA ? r.a : r.b, gone = r.keepA ? r.b : r.a;
    if (gone == kAnticheat || gone == kGamescope || gone == kRenderCard || gone == kSecondCard) continue;   /* never made inactive: they are not choices */
    out.push_back({&r, kept, gone});
    s.on[gone] = false;
    if (gone == kMakoFg) s.on[kLsfg] = false;   /* LSFG is MAKO's generation with another model */
  }
  return out;
}

/* the option's name in the interface, for the once-only notice (Spanish source, for idioma::tr) */
inline const char *labelOf(Opt o) {
  static const char *const kLabels[kCount] = {
      OC_TR("Weft en este juego"),           OC_TR("La generación de MAKO"),       OC_TR("LSFG"),
      OC_TR("Gamescope"),                    OC_TR("El HDR de gamescope"),          OC_TR("Neural Forge"),
      OC_TR("El Límite de FPS «Pantalla»"), OC_TR("La capa de SpatialHub"),       OC_TR("El anticheat"),
      OC_TR("El renderizado neuronal de SpatialHub en el juego"), OC_TR("La ida y vuelta"), OC_TR("El segundo y el tercer pase"),
      OC_TR("Comparar con otro modelo"),     OC_TR("Las caras con detalle"),        OC_TR("ShaderBeam"),
      OC_TR("Mailbox en Weft"),              OC_TR("Seguir la cabeza con la cámara"), OC_TR("El movimiento con la cabeza"),
      OC_TR("El modo heredado"),             OC_TR("Los números finos de la trama"),
      OC_TR("ENABLE_GAMESCOPE_WSI=1 del juego"), OC_TR("MAKO en el juego"),           OC_TR("lsfg-vk"),
      OC_TR("La tarjeta guardada de antes"),  OC_TR("«Tarjeta de render»"),
      OC_TR("Otra tarjeta"),                 OC_TR("El visor completo en la otra tarjeta"), OC_TR("El análisis de Weft en la otra tarjeta"),
      OC_TR("Weft entero en la otra tarjeta"), OC_TR("Los efectos en la otra tarjeta"), OC_TR("ShaderBeam en la otra tarjeta"),
      OC_TR("ShaderBeam en la tarjeta de salida")};
  return o >= 0 && o < kCount ? kLabels[o] : "";
}

/* the option with this command-line name, kCount if none */
inline Opt named(const std::string &n) {
  for (int k = 0; k < kCount; k++)
    if (n == nameOf((Opt)k)) return (Opt)k;
  return kCount;
}

}  // namespace optconflict
