#pragma once
/* weft_profile.h — what was chosen for Weft (weft.h) in each game: one line per executable in
   ~/.config/spatialhub/weft-games,
       Stray-Win64-Shipping.exe = weft on x2 fifo multiplier
   «weft | other»: whether Weft is this game's frame generation model (other = MAKO's, as its profile says); «on | off», the
   multiplier (x2 to x6; x5 and x6 since 2.7.5), how the viewer presents its frames (fifo | mailbox | just-in-time) and what its output keeps to (multiplier: so
   many frames per real one · refresh: a frame for each refresh of the screen · half-refresh: for one in two, fg_pacing.h)
   are Weft's own and stay when another model is chosen, for when Weft comes back.
   MAKO's profile of the game is not Weft's to keep: choosing Weft only turns MAKO's generation off in it (two generators
   one over the other would double the frames), and fg_memory.h does not turn it on again while Weft is the model. */
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

#include "util.h"

namespace weftprofile {

struct Game {
  bool selected = false;   /* Weft is this game's model */
  bool on = false;
  int multiplier = 2;      /* 2 to 6 */
  bool mailbox = false;    /* the viewer presents its frames in Mailbox; if not, FIFO */
  bool justInTime = false; /* or in FIFO just in time (fg_pacing.h, JustInTime), which goes first if both are said */
  int target = 0;          /* 0 = the multiplier · 1 = filling to the screen's refresh · 2 = to half of it */
};

inline std::string path() { return rutaConfigOdyssey("weft-games"); }

inline std::map<std::string, Game> load() {
  std::map<std::string, Game> out;
  std::ifstream f(path());
  std::string line;
  while (std::getline(f, line)) {
    const size_t eq = line.rfind('=');
    if (eq == std::string::npos || line[0] == '#') continue;
    const std::string exe = strTrim(line.substr(0, eq));
    if (exe.empty()) continue;
    Game g;
    std::istringstream words(line.substr(eq + 1));
    std::string w;
    while (words >> w) {
      if (w == "weft") g.selected = true;
      else if (w == "on") g.on = true;
      else if (w == "mailbox") g.mailbox = true;
      else if (w == "just-in-time") g.justInTime = true;
      else if (w == "refresh") g.target = 1;
      else if (w == "half-refresh") g.target = 2;
      else if (w.size() == 2 && w[0] == 'x' && w[1] >= '2' && w[1] <= '6') g.multiplier = w[1] - '0';
    }
    out[exe] = g;
  }
  return out;
}

inline Game of(const std::string &exe) {
  if (exe.empty()) return Game{};
  const auto all = load();
  const auto it = all.find(exe);
  return it == all.end() ? Game{} : it->second;
}

/* The launcher's question (main.cpp, arreglarEntornoDelJuego): with Weft as a game's model, MAKO's layer is kept out of that game
   altogether (DISABLE_MAKO=1, no x0 profile made for it), whether Weft is on or off there: turning Weft on later needs nothing
   in the game, and MAKO asleep inside it would still be MAKO inside it */
inline bool makoStaysOut(const std::string &exe) { return of(exe).selected; }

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
       "multiplier | refresh | half-refresh\n";
  for (const auto &kv : all)
    f << kv.first << " = " << (kv.second.selected ? "weft" : "other") << (kv.second.on ? " on" : " off") << " x" << kv.second.multiplier
      << (kv.second.justInTime ? " just-in-time" : kv.second.mailbox ? " mailbox" : " fifo") << (kv.second.target == 1 ? " refresh" : kv.second.target == 2 ? " half-refresh" : " multiplier")
      << "\n";
  f.close();
  return f.good() && std::rename(tmp.c_str(), to.c_str()) == 0;
}

}  // namespace weftprofile
