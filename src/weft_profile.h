#pragma once
/* weft_profile.h — what was chosen for Weft (weft.h) in each game: one line per executable in
   ~/.config/spatialhub/weft-games,
       Stray-Win64-Shipping.exe = weft on x2 fifo multiplier
   «weft | other»: whether Weft is this game's frame generation model (other = MAKO's, as its profile says); «on | off», the
   multiplier (x2 to x6; x5 and x6 since 2.7.5), how the viewer presents its frames (fifo | mailbox | just-in-time) and what its output keeps to (multiplier: so
   many frames per real one · refresh: a frame for each refresh of the screen · half-refresh: for one in two · (3.0.12) adaptive: the
   multiplier picked per moment to reach the screen's refresh, up to the one chosen, fg_pacing.h Adaptive)
   are Weft's own and stay when another model is chosen, for when Weft comes back.
   MAKO's profile of the game is not Weft's to keep: choosing Weft only turns MAKO's generation off in it (two generators
   one over the other would double the frames), and fg_memory.h does not turn it on again while Weft is the model.

   (2.7.5) WEFT IN x0 BY DEFAULT. Rodolfo: «Weft sí, pero en x0». A game with no line of its own has Weft as its model and
   generating nothing (`stored` false): the viewer runs no flow and presents nothing extra for it (fgpacing::route gives
   multiplier 0), and raising it to x2-x4 from the FG menu works at once, as Weft needs nothing inside the game. A game whose
   line was written keeps what it says.
   (3.0.12) WEFT IS THE MODEL OF EVERY GAME. Rodolfo: «make our framegen default one», then «pasa todos a weft». The 2.7.5
   exception (a game without a line where MAKO already generated kept MAKO) is gone: only a written line saying `other` (MAKO
   or LSFG chosen in that game, from the hub's «Dónde se generan los cuadros») makes another model the game's. The games of
   before were moved once (weft_migration.h). */
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

#include "fg_defaults.h"
#include "util.h"

namespace weftprofile {

struct Game {
  bool selected = false;   /* Weft is this game's model */
  bool on = false;
  int multiplier = 2;      /* 2 to 6 */
  bool mailbox = false;    /* the viewer presents its frames in Mailbox; if not, FIFO */
  bool justInTime = false; /* or in FIFO just in time (fg_pacing.h, JustInTime), which goes first if both are said */
  int target = 0;          /* 0 = the multiplier · 1 = filling to the screen's refresh · 2 = to half of it · 3 = (3.0.12) adaptive */
  bool stored = false;     /* (2.7.5) the game has a line of its own; false: the default, Weft in x0 (`of`) */
  /* (3.0.12) its presentation came from the defaults (just in time the first time, fg_defaults.h), not from a choice: written
     `by-default`, and gone when a presentation is chosen. A CRT and ShaderBeam keep FIFO for it (fgpacing::route) */
  bool presentDefault = false;
  int adaptiveFps = 0;
  weftneural::Profile neural;
};

inline std::string path() { return rutaConfigOdyssey("weft-games"); }

/* a game's line after its «=», read and written: also how fg_next_launch.h keeps what goes on running while another choice waits */
inline Game parse(const std::string &text) {
  Game g;
  g.stored = true;
  std::istringstream words(text);
  std::string w;
  while (words >> w) {
    if (w == "weft") g.selected = true;
    else if (w == "on") g.on = true;
    else if (w == "mailbox") g.mailbox = true;
    else if (w == "just-in-time") g.justInTime = true;
    else if (w == "refresh") g.target = 1;
    else if (w == "half-refresh") g.target = 2;
    else if (w == "adaptive") g.target = 3;
    else if (w == "by-default") g.presentDefault = true;
    else if (w.size() == 2 && w[0] == 'x' && w[1] >= '2' && w[1] <= '6') g.multiplier = w[1] - '0';
    else if (!weftlimit::read(w, g.adaptiveFps)) g.neural.read(w);
  }
  return g;
}
inline std::string words(const Game &g) {
  return std::string(g.selected ? "weft" : "other") + (g.on ? " on" : " off") + " x" + std::to_string(g.multiplier) +
         (g.justInTime ? " just-in-time" : g.mailbox ? " mailbox" : " fifo") +
         (g.target == 1 ? " refresh" : g.target == 2 ? " half-refresh" : g.target == 3 ? " adaptive" : " multiplier") + (g.presentDefault ? " by-default" : "") + weftlimit::token(g.adaptiveFps) + g.neural.token();
}

inline std::map<std::string, Game> load() {
  std::map<std::string, Game> out;
  std::ifstream f(path());
  std::string line;
  while (std::getline(f, line)) {
    const size_t eq = line.rfind('=');
    if (eq == std::string::npos || line[0] == '#') continue;
    const std::string exe = strTrim(line.substr(0, eq));
    if (exe.empty()) continue;
    out[exe] = parse(line.substr(eq + 1));
  }
  return out;
}

/* (2.7.5) what a game without a line gets: Weft as its model, in x0. (3.0.12) The games' scope of fg_defaults.h, on the monitor
   `screen` (empty = the scope's own line): «Automático» and Weft make Weft the model, with its power, multiplier, presentation and
   target; MAKO or LSFG leave Weft unselected (MAKO's profile and fg_memory.h then say what it generates) */
inline Game byDefault(const std::string &screen = {}) {
  const fgdefaults::Scope d = fgdefaults::of(false, screen);
  Game g;
  g.selected = fgdefaults::weftModel(d.model);
  g.on = g.selected && d.on, g.multiplier = d.multiplier, g.mailbox = d.present == 1, g.justInTime = d.present == 2, g.target = d.target;
  g.adaptiveFps = d.adaptiveFps;
  g.neural = d.neural;
  g.presentDefault = !fgdefaults::told(false);   /* nothing chosen in the defaults either: the built-in just in time */
  return g;
}

inline Game of(const std::string &exe, const std::string &screen = {}) {
  if (exe.empty()) return byDefault(screen);
  const auto all = load();
  const auto it = all.find(exe);
  return it == all.end() ? byDefault(screen) : it->second;
}

/* whether Weft is the game's model: (3.0.12) Weft unless a written line chose another one (`other`). MAKO's profile having its
   generation on no longer makes MAKO the model: that is MAKO's side of the Weft⟂MAKO pair, inactive (option_conflicts.h) */
inline bool rules(const Game &g) { return g.selected; }

/* The launcher's question (main.cpp, arreglarEntornoDelJuego): with Weft as a game's model, MAKO's layer is kept out of that game
   altogether (DISABLE_MAKO=1, no x0 profile made for it), whether Weft is on or off there: turning Weft on later needs nothing
   in the game, and MAKO asleep inside it would still be MAKO inside it */
inline bool makoStaysOut(const std::string &exe) { return rules(of(exe)); }

// C rename on Windows rejects an existing destination. Both saving a
// second choice and restoring defaults need replacement in one operation.
inline bool replaceProfile(const std::string &tmp, const std::string &to) {
  std::error_code error;
  std::filesystem::rename(tmp, to, error);
  return !error;
}

/* true if it was written */
inline bool store(const std::string &exe, const Game &game) {
  if (exe.empty() || exe.find('\n') != std::string::npos) return false;
  auto all = load();
  all[exe] = game;
  const std::string to = path(), tmp = to + ".tmp";
  std::error_code ignored;
  std::filesystem::create_directories(std::filesystem::path(to).parent_path(), ignored);   /* a new home has no folder yet */
  std::ofstream f(tmp, std::ios::trunc);
  if (!f) return false;
  f << "# Weft, the viewer's own frame generation, in each game by its executable: weft | other (the model), on | off, x2 to x6, fifo | mailbox | just-in-time, "
       "multiplier | refresh | half-refresh | adaptive\n";
  for (const auto &kv : all) f << kv.first << " = " << words(kv.second) << "\n";
  f.close();
  return f.good() && replaceProfile(tmp, to);
}

/* (3.0.12) «Volver al por defecto»: the game's line goes, and it follows the games' scope again (fg_defaults.h). True if it was
   written (or there was no line) */
inline bool forget(const std::string &exe) {
  auto all = load();
  if (!all.erase(exe)) return true;
  const std::string to = path(), tmp = to + ".tmp";
  std::ofstream f(tmp, std::ios::trunc);
  if (!f) return false;
  f << "# Weft, the viewer's own frame generation, in each game by its executable: weft | other (the model), on | off, x2 to x6, fifo | mailbox | just-in-time, "
       "multiplier | refresh | half-refresh | adaptive\n";
  for (const auto &kv : all) f << kv.first << " = " << words(kv.second) << "\n";
  f.close();
  return f.good() && replaceProfile(tmp, to);
}

}  // namespace weftprofile
