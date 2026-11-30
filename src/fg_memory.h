/* fg_memory.h — (v1.49) frame generation, off in every game until it is turned on there, and each game remembers it. Rodolfo,
   with Stray in jerks again with the generated frames: «desactiva framegen por defecto y que se recuerde tambien por juego».
   MAKO keeps the switch in its profile of each executable, but that profile may be an old one, may come from another program
   and may name several games at once: what rules is what was chosen in THIS game, one line per executable in
   ~/.local/state/odysseyvk/generacion-juegos, «Stray-Win64-Shipping.exe = si | no». The viewer (the FPS box's menu, End,
   ShaderHub's pill) and the panel (the FG tab, the game's Integraciones) write it when it is turned on or off, and the viewer
   too if the profile changes from elsewhere with the game open. Without a line, off. It is put in the profile when the game
   appears under the viewer and, with the launcher in its Steam line, before the game starts.
   What ShaderBeam turns off while it is on is not a choice: it is not written down (see fg-por-haz in vkview.cpp) */
#pragma once

#include <cstdio>
#include <fstream>
#include <map>
#include <string>

#include "mako.h"
#include "util.h"

namespace fgmem {

inline std::string path() { return rutaEstadoOdyssey("generacion-juegos"); }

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

/* what was chosen in a game: 1 on, 0 off, -1 nothing yet (off) */
inline int choiceOf(const std::string &exe) {
  if (exe.empty()) return -1;
  const auto all = load();
  const auto it = all.find(exe);
  return it == all.end() ? -1 : it->second ? 1 : 0;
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
  a.on = a.choice == 1;
  if (heldByBeam() == exe) return a;
  const mako::Perfil p = mako::leer(exe);
  if (!p.existe || p.puesta == a.on) return a;
  a.changed = mako::fijar(exe, {{"frame_generation_enabled", a.on ? "true" : "false"}}, &a.err);
  return a;
}

}  // namespace fgmem
