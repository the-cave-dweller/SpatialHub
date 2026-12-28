#pragma once
/* fg_defaults.h — (3.0.12) the frame generation that a game or a video follows when it has no choice of its own. Rodolfo: «que FG
   deje editarse para seleccionar el por defecto o preferencias default de juego o video, y en automático pon Weft».

   Two scopes, «Juegos (por defecto)» and «Vídeos (por defecto)», in ~/.config/spatialhub/fg-defaults:
       games model=auto on=no x2
       games@SAM-7861-305a4634 present=just-in-time target=multiplier
       videos model=auto on=no x2
       videos@SAM-7861-305a4634 present=just-in-time target=adaptive
   The model, the power and the multiplier are the same on every screen; how the viewer presents and what its output keeps to
   depend on the screen (a CRT at 75 Hz is not the Odyssey at 165 Hz), so they are kept for each monitor (pantallas::keyOf), and a
   monitor with no line of its own takes the scope's line without a monitor, which takes the built-in ones below.

   A game follows its scope live while it has no line in weft-games (weft_profile.h: the line is the game's own choice, «propio»;
   «Volver al por defecto» deletes it). Over a video, the videos' scope is what the viewer runs, and YouTube's own row keeps its
   multiplier (video_profile.h).

   «Automático» is the model by default and is Weft today; later it may pick by measurement (autoModel). MAKO and LSFG as a default
   only reach games that have no line, and only from their next launch: they live inside the game (launch_decision.h). */
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

#include "util.h"
#include "weft_limit.h"
#include "weft_neural.h"

namespace fgdefaults {

enum class Model { Auto, Weft, Mako, Lsfg };

struct Scope {
  Model model = Model::Auto;
  bool on = false;          /* x0 by default (Rodolfo: «Weft sí, pero en x0») */
  int multiplier = 2;       /* 2 to 6 (MAKO and LSFG stop at 4) */
  /* 0 FIFO · 1 Mailbox · 2 FIFO just in time: (3.0.12) just in time the first time (Rodolfo: «que la primera vez el framegen se
     active en JIT»). Where it does not apply it is not used: a CRT, filled to its refresh, and ShaderBeam keep FIFO
     (fgpacing::route, RouteChoice::presentByDefault) */
  int present = 2;
  int target = 0;           /* 0 the multiplier · 1 the refresh · 2 half of it · 3 adaptive */
  int adaptiveFps = 0;       // Zero follows the active display.
  bool screenOwn = false;   /* present and target came from this monitor's own line */
  weftneural::Profile neural;   // Games only. Scale the viewer model while Weft runs.
};

/* the model «Automático» stands for now */
inline Model autoModel() { return Model::Weft; }
inline Model effective(Model m) { return m == Model::Auto ? autoModel() : m; }
inline bool weftModel(Model m) { return effective(m) == Model::Weft; }

inline const char *word(Model m) { return m == Model::Weft ? "weft" : m == Model::Mako ? "mako" : m == Model::Lsfg ? "lsfg" : "auto"; }
inline const char *presentWord(int p) { return p == 2 ? "just-in-time" : p == 1 ? "mailbox" : "fifo"; }
inline const char *targetWord(int t) { return t == 1 ? "refresh" : t == 2 ? "half-refresh" : t == 3 ? "adaptive" : "multiplier"; }

inline std::string path() { return rutaConfigOdyssey("fg-defaults"); }

namespace detail {
inline std::map<std::string, std::string> lines() {
  std::map<std::string, std::string> out;
  std::ifstream f(path());
  for (std::string line; std::getline(f, line);) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream in(line);
    std::string key;
    if (!(in >> key)) continue;
    std::string rest;
    std::getline(in, rest);
    out[key] = rest;
  }
  return out;
}
inline void read(const std::string &words, Scope &s, bool screen) {
  std::istringstream in(words);
  for (std::string w; in >> w;) {
    if (!screen && w.rfind("model=", 0) == 0) {
      const std::string m = w.substr(6);
      s.model = m == "weft" ? Model::Weft : m == "mako" ? Model::Mako : m == "lsfg" ? Model::Lsfg : Model::Auto;
    } else if (!screen && w == "on=si") s.on = true;
    else if (!screen && w == "on=no") s.on = false;
    else if (!screen && w.size() == 2 && w[0] == 'x' && w[1] >= '2' && w[1] <= '6') s.multiplier = w[1] - '0';
    else if (w == "present=fifo") s.present = 0;
    else if (w == "present=mailbox") s.present = 1;
    else if (w == "present=just-in-time") s.present = 2;
    else if (w == "target=multiplier") s.target = 0;
    else if (w == "target=refresh") s.target = 1;
    else if (w == "target=half-refresh") s.target = 2;
    else if (w == "target=adaptive") s.target = 3;
    else if (!weftlimit::read(w, s.adaptiveFps) && !screen) s.neural.read(w);
  }
}
}  // namespace detail

/* the scope (`videos` or the games') on the monitor `screen` (pantallas::keyOf; empty = any) */
inline Scope of(bool videos, const std::string &screen = {}) {
  Scope s;
  const auto all = detail::lines();
  const std::string base = videos ? "videos" : "games";
  if (const auto it = all.find(base); it != all.end()) detail::read(it->second, s, false);
  if (!screen.empty())
    if (const auto it = all.find(base + "@" + screen); it != all.end()) detail::read(it->second, s, true), s.screenOwn = true;
  return s;
}

/* whether the file says anything for this scope (a videos' scope with nothing takes serve.conf's settings of before 3.0.12) */
inline bool told(bool videos) { return detail::lines().count(videos ? "videos" : "games") > 0; }

/* writes the scope: its model, power and multiplier for every screen; its presentation and target for `screen` (or, with no
   screen, as the scope's own). True if it was written */
inline bool store(bool videos, const std::string &screen, const Scope &s) {
  if (screen.find_first_of(" \t\n#") != std::string::npos) return false;
  auto all = detail::lines();
  const std::string base = videos ? "videos" : "games";
  std::ostringstream main, scr;
  main << "model=" << word(s.model) << (s.on ? " on=si" : " on=no") << " x" << std::max(2, std::min(6, s.multiplier));
  if (!videos) main << s.neural.token();
  scr << "present=" << presentWord(s.present) << " target=" << targetWord(s.target) << weftlimit::token(s.adaptiveFps);
  if (screen.empty()) all[base] = main.str() + " " + scr.str();
  else {
    Scope kept = of(videos);
    std::ostringstream m2;
    m2 << main.str() << " present=" << presentWord(kept.present) << " target=" << targetWord(kept.target) << weftlimit::token(kept.adaptiveFps);
    if (!s.adaptiveFps && kept.adaptiveFps) scr << " fps-0";
    all[base] = m2.str(), all[base + "@" + screen] = scr.str();
  }
  std::error_code ec;
  const std::string to = path(), tmp = to + ".tmp";
  std::filesystem::create_directories(std::filesystem::path(to).parent_path(), ec);
  {
    std::ofstream f(tmp, std::ios::trunc);
    if (!f) return false;
    f << "# Frame generation by default (SpatialHub 3.0.12): what a game or a video with no choice of its own follows.\n"
         "# games | videos: model=auto|weft|mako|lsfg on=si|no x2..x6 · games@MONITOR | videos@MONITOR: present=fifo|mailbox|just-in-time "
         "target=multiplier|refresh|half-refresh|adaptive [fps-N]\n";
    for (const auto &kv : all) f << kv.first << " " << kv.second << "\n";
    f.flush();
    if (!f) return false;
  }
  std::filesystem::rename(tmp, to, ec);
  return !ec;
}

}  // namespace fgdefaults
