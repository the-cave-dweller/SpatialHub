/* fg_memory.h — (v1.49) frame generation, off in every game until it is turned on there, and each game remembers it. Rodolfo,
   with Stray in jerks again with the generated frames: «desactiva framegen por defecto y que se recuerde tambien por juego».
   MAKO keeps the switch in its profile of each executable, but that profile may be an old one, may come from another program
   and may name several games at once: what rules is what was chosen in THIS game, one line per executable in
   ~/.config/spatialhub/generacion-juegos (before, in ~/.local/state), «Stray-Win64-Shipping.exe = si | no». The viewer (the FPS
   box's menu, End, ShaderHub's pill) and the panel (the FG tab, the game's Integraciones) write it when it is turned on or off, and the viewer
   too if the profile changes from elsewhere with the game open. Without a line, off. It is put in the profile when the game
   appears under the viewer and, with the launcher in its Steam line, before the game starts.
   What ShaderBeam turns off while it is on is not a choice: it is not written down (see fg-por-haz in vkview.cpp) */
#pragma once

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>

#include "mako.h"
#include "util.h"
#include "weft_profile.h"

namespace fgmem {

inline std::string path() { return rutaAjusteOdyssey("generacion-juegos"); }

inline std::map<std::string, bool> load() {
  std::map<std::string, bool> out;
  std::ifstream f(path());
  std::string line;
  while (std::getline(f, line)) {
    const size_t eq = line.rfind('=');
    if (eq == std::string::npos || line[0] == '#') continue;
    const std::string k = strTrim(line.substr(0, eq)), v = strTrim(line.substr(eq + 1));
    if (!k.empty() && (v == "si" || v == "no")) out[k] = v == "si";
  }
  return out;
}

/* what was chosen in a game: 1 on, 0 off, -1 nothing yet (off). (3.0.12) A game with no line here and none in weft-games follows
   the games' default (fg_defaults.h): on when MAKO or LSFG is the default model and generation is on there */
inline int choiceOf(const std::string &exe) {
  if (exe.empty()) return -1;
  const auto all = load();
  const auto it = all.find(exe);
  if (it != all.end()) return it->second ? 1 : 0;
  if (weftprofile::load().count(exe)) return -1;
  const fgdefaults::Scope d = fgdefaults::of(false);
  return !fgdefaults::weftModel(d.model) && d.on ? 1 : -1;
}

/* true if it was written (or was already so) */
inline bool store(const std::string &exe, bool on) {
  if (exe.empty() || exe.find('\n') != std::string::npos) return false;
  auto all = load();
  const auto it = all.find(exe);
  if (it != all.end() && it->second == on) return true;
  all[exe] = on;
  const std::string to = path(), tmp = to + ".tmp";
  std::ofstream f(tmp, std::ios::trunc);
  if (!f) return false;
  f << "# frame generation in each game, by its executable (si | no), as it was left: written by the viewer and the panel. Without a line, off\n";
  for (const auto &kv : all) f << kv.first << " = " << (kv.second ? "si" : "no") << "\n";
  f.close();
  return f.good() && std::rename(tmp.c_str(), to.c_str()) == 0;
}

/* the game whose generation ShaderBeam is holding off (empty = none) */
inline std::string heldByBeam() {
  std::string t;
  readSmallFile(rutaEstadoOdyssey("fg-por-haz"), t);
  return strTrim(t);
}

struct Applied {
  bool changed = false;   /* the profile was written */
  bool on = false;        /* with it on */
  int choice = -1;        /* what was chosen in the game (choiceOf) */
  std::string err;        /* MAKO did not accept it */
};

/* the game's MAKO profile, as the game was left. A game without a profile does not generate: nothing is created for it */
inline Applied apply(const std::string &exe) {
  Applied a;
  if (exe.empty() || !mako::instalado()) return a;
  a.choice = choiceOf(exe);
  /* (2.6.17) with Weft as this game's model (weft_profile.h) the frames are generated in the viewer: MAKO's stays off */
  a.on = a.choice == 1 && !weftprofile::rules(weftprofile::of(exe));
  if (heldByBeam() == exe) return a;
  const mako::Perfil p = mako::leer(exe);
  if (!p.existe || p.puesta == a.on) return a;
  a.changed = mako::fijar(exe, {{"frame_generation_enabled", a.on ? "true" : "false"}}, &a.err);
  return a;
}

/* (v1.53) x0: MAKO in the game and generating nothing, so that it can be turned on and off with the game open. Rodolfo: «añade el
   X0 e inicia la primera vez cada juego en ese, porque no me dejan apagar y encenderlo». MEASURED with MAKO 5.0.0 and vkcube: with
   a provisioned profile that is off, turning it on and off live gives 1 and 0 generated per real; with no profile at the start,
   MAKO stays asleep whatever is written later. So the profile has to be there before the game starts. True if it was written */
inline bool provision(const std::string &exe, std::string *err = nullptr) {
  if (exe.empty() || !mako::instalado()) return false;
  const mako::Perfil p = mako::leer(exe);
  if (p.existe) return !p.provista && mako::fijar(exe, {{"frame_generation_provisioned", "true"}, {"frame_generation_enabled", p.puesta ? "true" : "false"}}, err);
  /* (3.0.12) with MAKO or LSFG as the games' default model (fg_defaults.h), its multiplier and model */
  const fgdefaults::Scope d = fgdefaults::of(false);
  const bool byDefault = !fgdefaults::weftModel(d.model);
  const std::string mult = std::to_string(byDefault ? std::max(2, std::min(4, d.multiplier)) : 2);
  const bool lossless = byDefault && d.model == fgdefaults::Model::Lsfg ? !mako::dllLossless().empty() : !(mako::generadorInstalado() || mako::dllLossless().empty());
  return mako::fijar(exe, {{"frame_generation_enabled", choiceOf(exe) == 1 && !weftprofile::rules(weftprofile::of(exe)) ? "true" : "false"}, {"multiplier", mult}, {"flow_scale", "0.85"},
                           {"performance_mode", "false"}, {"adaptive", "true"}, {"adaptive_target_refresh_rate", "true"}, {"adaptive_max_multiplier", mult},
                           {"frame_generation_model", lossless ? "'lossless-scaling'" : "'mako-fg'"}}, err);
}
/* the executable of a command, for a game that was never seen running: an Unreal game's «-Win64-Shipping.exe» next to or below the
   .exe it starts, or that .exe; a Linux game, its program */
inline std::string exeOfCommand(char *const *argv) {
  namespace fs = std::filesystem;
  std::string exe, last;
  for (int i = 0; argv && argv[i]; i++) {
    const std::string a = argv[i];
    if (a == "--") last.clear();
    else if (last.empty()) last = a;
    if (a.size() > 4 && strLower(a.substr(a.size() - 4)) == ".exe") exe = a;
  }
  if (exe.empty()) return last.empty() ? std::string() : fs::path(last).filename().string();
  std::error_code ec;
  fs::recursive_directory_iterator it(fs::path(exe).parent_path(), fs::directory_options::skip_permission_denied, ec), end;
  for (int seen = 0; !ec && it != end && seen < 20000; it.increment(ec), seen++) {
    if (it.depth() >= 4) it.disable_recursion_pending();
    const std::string n = it->path().filename().string();
    if (n.size() > 19 && n.compare(n.size() - 19, 19, "-Win64-Shipping.exe") == 0) return n;
  }
  return fs::path(exe).filename().string();
}

}  // namespace fgmem
