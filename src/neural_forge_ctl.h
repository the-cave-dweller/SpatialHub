/* neural_forge_ctl.h — (2.6.22) Neural Forge's own settings, read and changed from our Efectos menu.

   Rodolfo: «que tenga su seccion de neural rendering en efectos, igual con side by side», «que se asegure de que tambien
   tenga los modos de neural forge, before dlss y mas». The placements before and after DLSS only exist inside the game,
   where Neural Forge's layer is: they cannot be done from the viewer, so the menu drives Neural Forge itself. No code of
   Neural Forge's is here (it is AGPL): only its command line, as a separate program, and its two settings files.
     - what is set:  ~/.config/neural-forge/config.ini (`set_NAME=value`, all games) and games.ini (`[appid]`), read as files;
     - changing it:  `neural-forge-cli shmctl set NAME VALUE` (all games: saved, and live in the game that runs) or
                     `neural-forge-cli game-settings set APPID NAME VALUE` (that game's own). Neural Forge checks the name
                     and the value and says why not;
     - what it does now: `neural-forge-cli shmctl status`, which only looks («# live status», then «# settings»).
   The command line is found as integ::exesNeuralForge finds it (ODYSSEYVK_NEURAL_FORGE_CLI, its folder in the home, PATH). */
#pragma once

#include <array>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include <unistd.h>

#include "launch_decision.h"
#include "util.h"

namespace nfctl {

using Values = std::map<std::string, std::string>;

inline std::string trimmed(const std::string &s) {
  const size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return {};
  return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

/* ---- what Neural Forge's files and its status say (no process, no file: text in, values out) ---- */

/* config.ini: `set_NAME=value` → NAME (the other lines are not settings) */
inline Values parseSaved(const std::string &ini) {
  Values out;
  std::istringstream f(ini);
  std::string line;
  while (std::getline(f, line)) {
    line = trimmed(line);
    const size_t eq = line.find('=');
    if (line.rfind("set_", 0) != 0 || eq == std::string::npos) continue;
    const std::string name = trimmed(line.substr(4, eq - 4));
    if (!name.empty()) out[name] = trimmed(line.substr(eq + 1));
  }
  return out;
}

/* games.ini: the `set_NAME=value` lines of section [game] */
inline Values parseGame(const std::string &ini, const std::string &game) {
  std::istringstream f(ini);
  std::string line, own;
  bool inside = false;
  while (std::getline(f, line)) {
    line = trimmed(line);
    if (!line.empty() && line.front() == '[' && line.back() == ']') inside = line.substr(1, line.size() - 2) == game;
    else if (inside) own += line + "\n";
  }
  return game.empty() ? Values{} : parseSaved(own);
}

/* `shmctl status`: «name=value» lines, the live ones before «# settings» and the settings after. A value may carry its
   meaning in brackets («2 (holding before the upscaler)»): `word` takes it off. Without a channel there are no lines */
struct Status {
  bool channel = false;
  Values live, settings;
};
inline Status parseStatus(const std::string &text) {
  Status s;
  std::istringstream f(text);
  std::string line;
  bool settings = false;
  while (std::getline(f, line)) {
    line = trimmed(line);
    if (line.rfind("# settings", 0) == 0) settings = true;
    const size_t eq = line.find('=');
    if (line.empty() || line[0] == '#' || eq == std::string::npos || eq == 0 || line.find(' ') < eq) continue;   /* a sentence, not a field */
    (settings ? s.settings : s.live)[line.substr(0, eq)] = line.substr(eq + 1);
    s.channel = true;
  }
  return s;
}
inline std::string word(const std::string &value) { return trimmed(value.substr(0, value.find(" ("))); }

/* Neural Forge's defaults for what the menu shows (its `shmctl status` on a new channel, 4.7.0) */
inline const char *defaultOf(const std::string &name) {
  static const std::map<std::string, const char *> k = {
      {"enabled", "1"},        {"placement", "0"},       {"network", "0"},        {"style", "0"},          {"intensity", "1"},
      {"local_tone", "1"},     {"local_structure", "1"}, {"skin_structure", "-1"}, {"auto_mask", "1"},     {"mask_sky", "1"},
      {"mask_dark", "0"},      {"mask_motion", "0"},     {"hud_detect", "1"},     {"model_interval", "1"}, {"passes", "1"},
      {"working_scale", "1"},  {"preupscale_scale", "1"}, {"sharpen_cas", "0"},   {"clarity_strength", "0"}, {"ghost_guard", "1"},
      {"hold_frame", "0"},     {"compare_mode", "0"},    {"compare_split", "0.5"}, {"compare_swap", "0"},  {"compare_zoom", "1"},
      {"second_gpu_present", "0"}};
  const auto it = k.find(name);
  return it == k.end() ? "" : it->second;
}

/* a game's own value, else everybody's, else the default */
inline std::string effective(const Values &all, const Values &game, const std::string &name) {
  if (const auto it = game.find(name); it != game.end()) return it->second;
  if (const auto it = all.find(name); it != all.end()) return it->second;
  return defaultOf(name);
}
inline float number(const std::string &text, float fallback) {
  char *end = nullptr;
  const float v = std::strtof(text.c_str(), &end);
  return end != text.c_str() && std::isfinite(v) ? v : fallback;
}
/* the number as Neural Forge takes it: up to three decimals, without trailing zeros */
inline std::string decimal(float v) {
  char b[32];
  std::snprintf(b, sizeof b, "%.3f", (double)v);
  std::string s = b;
  s.erase(s.find_last_not_of('0') + 1);
  if (!s.empty() && s.back() == '.') s.pop_back();
  return s == "-0" ? "0" : s;
}

/* where the model runs in the frame: status and files say 0..3, `set` takes the word */
inline const char *placementWord(int placement) {
  static const char *const k[4] = {"auto", "before", "upscaled", "present"};
  return k[placement < 0 || placement > 3 ? 0 : placement];
}
inline int placementOf(const std::string &value) {
  for (int i = 0; i < 4; i++)
    if (value == placementWord(i)) return i;
  const int n = (int)number(value, 0.0f);
  return n < 0 || n > 3 ? 0 : n;
}

/* ---- (2.6.25) the second card ---- what the installed layer can do with one (launch_decision.h, NfLayer), from the bytes of
   the layer's own file: the names of its variables and of its settings are in it as text, and so are the sentences of its
   Status tab. Asked of the file and not of a version number, as Neural Forge's `gpu2-next` branch (4.7.0, the one with the
   trial and the second card's own present) numbers its releases apart from its main one, whose 4.6.0 has neither.
   READ on 5 Dec 2026: main's 4.6.0 says «the second GPU covers only before DLSS» where the model acts after DLSS, and 4.7.0
   says «before and after DLSS, its edits applied one frame later». A layer with neither sentence is taken for a newer one */
inline launchdecision::NfLayer layerIn(const std::string &bytes) {
  const auto has = [&](const char *text) { return bytes.find(text) != std::string::npos; };
  launchdecision::NfLayer l;
  l.offload = has("NEURAL_FORGE_OFFLOAD_GPU");
  l.known = l.offload || has("NEURAL_FORGE_TARGET_EXE") || has("NEURAL_FORGE_SHM");   /* it is Neural Forge's layer at all */
  l.afterDlss = l.offload && (has("before and after DLSS, its edits") || !has("the second GPU covers only before DLSS"));
  l.trial = has("NEURAL_FORGE_OFFLOAD_TRIAL");
  l.pacing = has("NEURAL_FORGE_OFFLOAD_PACING");
  l.secondPresent = has("second_gpu_present");
  return l;
}
/* its «Second GPU shows the frame» setting, as status and files say it (0 or 1) */
inline bool secondPresentOn(const std::string &value) { return number(value, 0.0f) >= 0.5f; }

/* the strength presets of its Model tab: intensity, local tone, local structure, skin structure (-1 = follows structure) */
struct Strength {
  float intensity, tone, structure, skin;
};
inline const std::array<Strength, 5> &strengths() {
  static const std::array<Strength, 5> k = {{{0.45f, 0.55f, 0.25f, 0.15f},    /* Light */
                                             {0.70f, 0.80f, 0.55f, 0.40f},    /* Moderate */
                                             {1.00f, 1.00f, 1.00f, -1.0f},    /* Reference: NVIDIA's own defaults */
                                             {1.30f, 1.25f, 1.45f, 1.20f},    /* Overdrive */
                                             {1.00f, 0.30f, 0.70f, 0.50f}}};  /* Remix */
  return k;
}
inline int strengthOf(float intensity, float tone, float structure, float skin) {
  const auto near = [](float a, float b) { return std::fabs(a - b) < 0.006f; };
  for (size_t i = 0; i < strengths().size(); i++) {
    const Strength &s = strengths()[i];
    if (near(intensity, s.intensity) && near(tone, s.tone) && near(structure, s.structure) && near(skin, s.skin)) return (int)i;
  }
  return -1;
}

/* the model's resolution as a share of the frame: Full, Quality, Balanced, Performance, Ultra Performance */
inline constexpr std::array<float, 5> kScales = {1.0f, 0.667f, 0.58f, 0.5f, 0.333f};
inline int scaleOf(float scale) {
  for (size_t i = 0; i < kScales.size(); i++)
    if (std::fabs(kScales[i] - scale) < 0.0015f) return (int)i;
  return -1;
}

/* the command line's arguments for one change: everybody's, or a game's own */
inline std::vector<std::string> setArgs(const std::string &game, const std::string &name, const std::string &value) {
  if (game.empty()) return {"shmctl", "set", name, value};
  return {"game-settings", "set", game, name, value};
}
inline std::string quoted(const std::string &s) {
  std::string out = "'";
  for (char c : s) out += c == '\'' ? std::string("'\\''") : std::string(1, c);
  return out + "'";
}

/* ---- on this machine ---- */

/* the command line, or empty: Neural Forge is not installed */
inline std::string cli() {
  if (const char *c = std::getenv("ODYSSEYVK_NEURAL_FORGE_CLI")) return std::string(c) == "-" ? std::string() : std::string(c);
  if (const char *home = std::getenv("HOME")) {
    const std::string own = std::string(home) + "/.local/share/neural-forge/bin/neural-forge-cli";
    if (::access(own.c_str(), X_OK) == 0) return own;
  }
  if (const char *path = std::getenv("PATH")) {
    std::istringstream dirs(path);
    std::string dir;
    while (std::getline(dirs, dir, ':')) {
      const std::string there = dir + "/neural-forge-cli";
      if (!dir.empty() && ::access(there.c_str(), X_OK) == 0) return there;
    }
  }
  return {};
}
inline std::string configDir() {
  const char *xdg = std::getenv("XDG_CONFIG_HOME"), *home = std::getenv("HOME");
  return (xdg && *xdg ? std::string(xdg) : std::string(home ? home : "") + "/.config") + "/neural-forge";
}
inline std::string fileText(const std::string &path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream text;
  text << f.rdbuf();
  return text.str();
}

/* what is saved: everybody's and that game's own (empty game: only everybody's). Read again at most twice a second */
struct Saved {
  Values all, game;
  std::string value(const std::string &name) const { return effective(all, game, name); }
  bool own(const std::string &name) const { return game.count(name) > 0; }
};
inline double &savedStamp() {
  static double at = -10.0;
  return at;
}
inline Saved saved(const std::string &game) {
  static Saved kept;
  static std::string keptGame = "\x01";
  const double now = (double)std::clock() / CLOCKS_PER_SEC + (double)std::time(nullptr);
  if (game != keptGame || now - savedStamp() > 0.5 || now < savedStamp()) {
    kept.all = parseSaved(fileText(configDir() + "/config.ini"));
    kept.game = parseGame(fileText(configDir() + "/games.ini"), game);
    keptGame = game, savedStamp() = now;
  }
  return kept;
}

/* one change. False and Neural Forge's own words in `why` if it does not take it (or is not installed) */
inline bool set(const std::string &game, const std::string &name, const std::string &value, std::string *why = nullptr) {
  const std::string program = cli();
  if (program.empty()) {
    if (why) *why = "neural-forge-cli";
    return false;
  }
  std::string order = "timeout 5 " + quoted(program);
  for (const std::string &a : setArgs(game, name, value)) order += " " + quoted(a);
  std::string said;
  const int code = runCapture(order + " 2>&1", said);
  savedStamp() = -10.0;   /* what is shown is read again */
  if (code != 0 && why) *why = trimmed(said.substr(0, said.find('\n')));
  return code == 0;
}

/* what the game that runs is doing, looked at no more often than every `every` seconds */
inline Status status(double every = 2.0) {
  static Status kept;
  static double at = -10.0;
  const double now = (double)std::time(nullptr);
  if (now - at < every && now >= at) return kept;
  at = now;
  kept = {};
  const std::string program = cli();
  std::string said;
  if (!program.empty() && runCapture("timeout 5 " + quoted(program) + " shmctl status 2>/dev/null", said) == 0) kept = parseStatus(said);
  return kept;
}

} // namespace nfctl
