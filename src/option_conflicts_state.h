/* option_conflicts_state.h — (3.0.6) what is on for a game, read from its settings files, for option_conflicts.h. Shared by the
   hub (preferencias.cpp), `spatialhub game` and `spatialhub options` so that all of them see the same pairs. Only the game's
   Integraciones, its Weft line and its MAKO profile: the neural rows add their own (they need the screen the hub shows). */
#pragma once

#include <string>

#include "integraciones.h"
#include "forge_presence.h"
#include "launch_decision.h"
#include "mako.h"
#include "option_conflicts.h"
#include "weft_profile.h"

namespace optconflict {

/* the frame generation of the game with this executable: Weft as its model ((3.0.12) a written line, or the games' default when it
   has none: weftprofile::rules) and MAKO's profile */
inline void addFrameGeneration(State &s, const std::string &exe) {
  if (exe.empty()) return;
  const weftprofile::Game w = weftprofile::of(exe);
  const bool weft = weftprofile::rules(w);
  s.set(kWeftModel, weft);
  s.set(kWeftMailbox, weft && w.on && w.mailbox && !w.justInTime);
  if (!mako::instalado()) return;
  const mako::Perfil p = mako::leer(exe);
  s.set(kMakoFg, p.existe && p.puesta);
  s.set(kLsfg, p.existe && p.puesta && p.modelo == "lossless-scaling");
}

/* the executable whose MAKO profile and Weft line belong to the game (mako::exeDeJuego, as the game's page uses it) */
inline std::string exeOfGame(const integ::Estado &e, const std::string &appid) {
  return appid.empty() ? std::string() : mako::exeDeJuego(appid, integ::exeDe(e, appid));
}

inline State gameState(const integ::Estado &e, const std::string &appid) {
  State s;
  if (appid.empty()) return s;
  const integ::Ajustes a = integ::efectivo(e, appid);
  const auto val = [&](const char *k) {
    const auto it = a.find(k);
    return it == a.end() ? std::string() : it->second;
  };
  s.set(kGamescope, val("gamescope") == "1");
  s.set(kHdrGamescope, val("hdr_gamescope") == "1");
  s.set(kNeuralForge, val("neural_forge") == "1" && forgepresence::available());
  s.set(kFpsDisplay, val("fps") == "pantalla");
  /* the layer's switch, or ODYSSEYVK=1 among the game's own variables */
  s.set(kOwnLayer, val("odysseyvk") == "1" || (" " + val("otros") + " ").find(" ODYSSEYVK=1 ") != std::string::npos);
  s.set(kAnticheat, integ::effectsViewerOnly(e, appid) || !integ::sinCapa(appid).empty());
  /* (3.0.6) the game's own variables: ENABLE_GAMESCOPE_WSI=1 (what launchdecision::decide reads inside gamescope, and the line's
     other parameters or the Steam line it carried, integ::wsiSaid), and lsfg-vk turned on by hand while it is installed and the
     game's own variables do not already turn it off (what integ::linea checks before it adds DISABLE_LSFGVK=1) */
  s.set(kOwnWsi, integ::wsiSaid(a) == launchdecision::Said::Wsi);
  s.set(kMakoLoaded, mako::instalado() && val("mako") == "1");
  s.set(kOwnLsfgVk, mako::lsfgVkInstalado() && integ::ownLsfgVk(a) && val("otros").find("DISABLE_LSFGVK=") == std::string::npos);
  /* a `juego_tarjeta` other than the default card: of before 2.6.12, and never applied since (renderCard is what rules) */
  s.set(kRenderCard, true);
  if (const std::string old = val("juego_tarjeta"); !old.empty())
    for (const integ::TarjetaJuego &tj : integ::tarjetasParaJuego())
      if (tj.pci == old && !tj.predeterminada) s.set(kLegacyCard);
  addFrameGeneration(s, exeOfGame(e, appid));
  return s;
}

}  // namespace optconflict
