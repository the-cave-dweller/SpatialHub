/* relief_memory.h — the relief each game was left with (relief_presets.h), as depth_memory.h does with its mode. One line per game in
   ~/.config/spatialhub/relieve-juegos: «730390 = 15 100 150», the margin of reach, the strength and the head's parallax over it
   in Native, DLSS and Neural; and «730390:oem = 15 100 150» in the OEM mode. The viewer writes it when one of the three is moved over
   the game or a preset is chosen, and reads it when the game appears. Without a line the game goes with serve.conf's */
#pragma once

#include <unistd.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "oem.h"
#include "reach.h"
#include "relief_presets.h"
#include "util.h"

namespace reliefmem {

inline std::string path() { return rutaConfigOdyssey("relieve-juegos"); }
/* (steam_app_0 and steam_app_default are what many games that are not Steam's come as, and gamescope's own window has its name until the
   layer of the game inside says whose it is: they would share one line) */
inline std::string keyOf(const std::string &game, bool oem) {
  return game.empty() || game == "0" || game == "default" || game.rfind("gamescope", 0) == 0 ? std::string() : oem ? game + ":oem" : game;
}

/* the three figures of a line, each within its slider; false if it is not three numbers */
inline bool parse(const std::string &text, relief::Preset *out) {
  std::istringstream in(text);
  int m = 0, s = 0, p = 0;
  if (!(in >> m >> s >> p)) return false;
  out->margin = std::max(0, std::min(reach::kMost, m));
  out->strength = relief::strengthIn(s);
  out->parallax = std::max(0, std::min(oem::kHeadMost, p));
  return true;
}

inline std::map<std::string, relief::Preset> load() {
  std::map<std::string, relief::Preset> out;
  std::ifstream f(path());
  std::string line;
  while (std::getline(f, line)) {
    const size_t eq = line.find('=');
    if (eq == std::string::npos || line[0] == '#') continue;
    const std::string k = strTrim(line.substr(0, eq));
    relief::Preset p{};
    if (!k.empty() && parse(line.substr(eq + 1), &p)) out[k] = p;
  }
  return out;
}

/* false if the game has none */
inline bool of(const std::string &key, relief::Preset *out) {
  if (key.empty()) return false;
  const auto all = load();
  const auto it = all.find(key);
  if (it == all.end()) return false;
  *out = it->second;
  return true;
}

/* true if it was written (or was already so). The file's other lines stay as they are, the comments too */
inline bool store(const std::string &key, const relief::Preset &p) {
  if (key.empty() || key.find_first_of("=\n#") != std::string::npos) return false;
  relief::Preset now{};
  if (of(key, &now) && now.margin == p.margin && now.strength == p.strength && now.parallax == p.parallax) return true;
  const std::string line = key + " = " + std::to_string(p.margin) + " " + std::to_string(p.strength) + " " + std::to_string(p.parallax);
  std::vector<std::string> lines;
  {
    std::ifstream f(path());
    std::string l;
    while (std::getline(f, l)) lines.push_back(l);
  }
  if (lines.empty())
    lines.push_back("# the relief each game was left with (margin of reach, strength, head parallax, in percent; :oem = in the OEM mode): written by the viewer");
  bool placed = false;
  for (std::string &l : lines) {
    const size_t eq = l.find('=');
    if (eq == std::string::npos || l[0] == '#' || strTrim(l.substr(0, eq)) != key) continue;
    l = line, placed = true;
  }
  if (!placed) lines.push_back(line);
  const std::string to = path(), tmp = to + "." + std::to_string((long)::getpid()) + ".tmp";
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::path(to).parent_path(), ec);
  std::ofstream f(tmp, std::ios::trunc);
  if (!f) return false;
  for (const std::string &l : lines) f << l << "\n";
  f.close();
  if (f.good() && std::rename(tmp.c_str(), to.c_str()) == 0) return true;
  std::remove(tmp.c_str());
  return false;
}

}  // namespace reliefmem
