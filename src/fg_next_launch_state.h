#pragma once
/* fg_next_launch_state.h — (3.2.18) what a game's frame generation cannot work with, turned off while that generation is the
   game's and put back when it no longer is. Rodolfo, 12 Dec 2026: «igual si ello debe tocar hdr que lo toque y reactive
   retroactivamente», «dependiendo de si hdr no soporta el framegen, como mako».

   Which options: the pairs of option_conflicts.h that name MAKO's generation and a switch of the game's Integraciones. Today one,
   «hdr-mako»: inside gamescope a game where MAKO generates goes through Xwayland, and gamescope's HDR only reaches a game through
   its WSI layer, so `--hdr-enabled` stayed in the line and did nothing. Before 3.2.18 the hub refused MAKO's generation until the
   user turned HDR off by hand, and the viewer's menu let it through with HDR silently lost. Now choosing the generator turns HDR
   off in that game (gamescope's and the game's own, the two the hub's HDR button sets together), remembers what they were in
   ~/.config/spatialhub/fg-held, and when MAKO stops generating in that game (Weft chosen, generation off, back to the default) they
   go back to what they were. Weft, in the viewer, clashes with neither and touches nothing.
   Neural Forge, the other pair with MAKO inside gamescope, is not touched here: Rodolfo asked for HDR, and the hub goes on showing
   that pair in grey with its reason.

   The Steam line changes with it (gamescope's `--hdr-enabled`), so the mark is put (integ::ponerMarca) and the usual «Cerrar y
   aplicar» writes it. */
#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "fg_memory.h"
#include "fg_next_launch.h"
#include "integraciones.h"
#include "option_conflicts_state.h"

namespace fgnext {

/* the Integraciones switches behind an option of option_conflicts.h that a generator can hold off; none for the others */
inline std::vector<const char *> keysOf(optconflict::Opt o) {
  if (o == optconflict::kHdrGamescope) return {"hdr_gamescope", "hdr_juego"};
  return {};
}

inline std::string heldPath() { return rutaConfigOdyssey("fg-held"); }

/* appid -> the switches turned off for its generator, each with the value to put back («hdr_gamescope=1 hdr_juego=1») */
using HeldKeys = std::vector<std::pair<std::string, std::string>>;
inline std::map<std::string, HeldKeys> loadHeld() {
  std::map<std::string, HeldKeys> out;
  std::ifstream f(heldPath());
  std::string line;
  while (std::getline(f, line)) {
    const size_t eq = line.find(" = ");
    if (eq == std::string::npos || line[0] == '#') continue;
    const std::string appid = strTrim(line.substr(0, eq));
    std::istringstream words(line.substr(eq + 3));
    std::string w;
    HeldKeys keys;
    while (words >> w)
      if (const size_t at = w.find('='); at != std::string::npos && at > 0) keys.push_back({w.substr(0, at), w.substr(at + 1)});
    if (!appid.empty() && !keys.empty()) out[appid] = keys;
  }
  return out;
}
inline bool storeHeld(const std::map<std::string, HeldKeys> &all) {
  const std::string to = heldPath(), tmp = to + ".tmp";
  if (all.empty()) return ::unlink(to.c_str()) == 0 || !fileExists(to);
  std::error_code ignored;
  std::filesystem::create_directories(std::filesystem::path(to).parent_path(), ignored);
  std::ofstream f(tmp, std::ios::trunc);
  if (!f) return false;
  f << "# switches of a game's Integraciones turned off because its frame generation cannot work with them, by Steam appid, with the value\n"
       "# each one had: they go back to it when that generation is no longer the game's (fg_next_launch_state.h)\n";
  for (const auto &[appid, keys] : all) {
    f << appid << " =";
    for (const auto &[k, v] : keys) f << " " << k << "=" << v;
    f << "\n";
  }
  f.close();
  return f.good() && std::rename(tmp.c_str(), to.c_str()) == 0;
}
/* an option of this game is off because of its generator, and comes back by itself */
inline bool holds(const std::string &appid, optconflict::Opt o) {
  const auto all = loadHeld();
  const auto it = all.find(appid);
  if (it == all.end()) return false;
  for (const char *key : keysOf(o))
    for (const auto &kv : it->second)
      if (kv.first == key) return true;
  return false;
}

/* who generates a game's frames as its files say now: Weft if it is the game's model; MAKO's or Lossless Scaling's if the game
   was left generating with it (fg_memory.h, which the launcher puts in MAKO's profile) or its profile already says so */
inline launchdecision::Generator chosenFor(const std::string &exe) {
  if (exe.empty()) return launchdecision::Generator::None;
  const bool installed = mako::instalado();
  const mako::Perfil p = installed ? mako::leer(exe) : mako::Perfil{};
  return launchdecision::generatorOf(weftprofile::rules(weftprofile::of(exe)), installed, fgmem::choiceOf(exe) == 1 || (p.existe && p.puesta),
                                     p.modelo == "lossless-scaling");
}

struct Settled {
  std::vector<optconflict::Opt> off, back;   /* what was turned off for the generator, and what went back to how it was */
  bool written = false;                       /* Integraciones changed: the game's Steam line waits to be written */
};

/* after a game's generator changed (or at any time: it does nothing when all is as it should be). `generator` is the game's
   choice now. Inside gamescope, with MAKO's or Lossless Scaling's generation: every switch it cannot work with goes off and is
   remembered. Otherwise: what was turned off for it goes back to what it was. Integraciones is saved and the mark put here */
inline Settled settle(const std::string &appid, launchdecision::Generator generator) {
  Settled out;
  if (appid.empty()) return out;
  integ::Estado e = integ::cargar();
  auto held = loadHeld();
  const integ::Ajustes now = integ::efectivo(e, appid);
  const auto value = [&](const std::string &k) {
    const auto it = now.find(k);
    return it == now.end() ? std::string() : it->second;
  };
  bool changed = false;
  if (launchdecision::inGame(generator)) {
    optconflict::State s = optconflict::gameState(e, appid);
    s.set(optconflict::kWeftModel, false), s.set(optconflict::kMakoFg, false);
    for (const optconflict::Rule &r : optconflict::rules()) {
      if (r.kind != optconflict::kExcludes || !optconflict::counts(r, s)) continue;
      const optconflict::Opt other = r.a == optconflict::kMakoFg ? r.b : r.b == optconflict::kMakoFg ? r.a : optconflict::kCount;
      if (other == optconflict::kCount || !s[other] || keysOf(other).empty()) continue;
      HeldKeys &keys = held[appid];
      for (const char *key : keysOf(other)) {
        bool already = false;
        for (const auto &kv : keys) already = already || kv.first == key;
        if (already || value(key) != "1") continue;
        keys.push_back({key, "1"});
        integ::fijar(e, appid, key, "0");
        changed = true;
      }
      out.off.push_back(other);
    }
    if (held[appid].empty()) held.erase(appid);
  } else if (const auto it = held.find(appid); it != held.end()) {
    for (const auto &[key, was] : it->second) {
      /* only what is still as the generator left it: a switch the user has since turned on by hand is theirs */
      if (value(key) != "0") continue;
      integ::fijar(e, appid, key, was), changed = true;
      for (int o = 0; o < optconflict::kCount; o++)
        for (const char *mine : keysOf((optconflict::Opt)o))
          if (key == mine && (out.back.empty() || out.back.back() != (optconflict::Opt)o)) out.back.push_back((optconflict::Opt)o);
    }
    held.erase(it);
    if (!storeHeld(held) || (changed && !integ::guardar(e))) {
      out.back.clear();
      return out;
    }
    if (changed) integ::ponerMarca(), out.written = true;
    return out;
  }
  if (!changed) {
    out.off.clear();   /* nothing was on to turn off */
    return out;
  }
  if (!storeHeld(held) || !integ::guardar(e)) {
    out.off.clear();
    return out;
  }
  integ::ponerMarca();
  out.written = true;
  return out;
}

/* what `settle` did, in a sentence for the user (already translated by `tr`); empty when it did nothing */
template <typename Tr>
inline std::string said(const Settled &s, Tr tr) {
  std::string out;
  for (const optconflict::Opt o : s.off)
    if (o == optconflict::kHdrGamescope) out += tr(OC_TR("El HDR queda apagado en este juego mientras MAKO genere en él, y vuelve solo después."));
  for (const optconflict::Opt o : s.back)
    if (o == optconflict::kHdrGamescope) out += tr(OC_TR("El HDR de este juego vuelve a estar como estaba: vale al volver a abrirlo."));
  return out;
}

}  // namespace fgnext
