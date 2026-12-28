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
   The command line is found as integ::exesNeuralForge finds it (ODYSSEYVK_NEURAL_FORGE_CLI, its folder in the home, PATH).

   (2.6.31) A game's own change did not reach the game that runs. Rodolfo: «encender no hacía nada en Neural Forge desde el
   menú de Efectos». MEASURED in his log of 6 Dec 2026 (Raji, 730390, opened without settings of its own: its layer said
   «applied the saved settings from config.ini»): nine clicks on «Modelo encendido» in the game's page, each taken by
   `game-settings set 730390 enabled …` (games.ini changed each time), and the layer went on running the model for every
   frame («held 194, ran 194»); afterwards `shmctl status` still said enabled=1 with games.ini at enabled=0. Neural Forge's
   own help says why: a game's own setting is applied when the game starts, and at once only «while the channel holds
   GAME's settings», which it says with «applied to the live channel» (saidLive). A game that had none when it started runs
   on the channel of the settings for all games, and `game-settings set` leaves that channel alone.
   So change(), below, does what the page promises: after the game's own setting is saved, if Neural Forge did not put it in
   the channel and that game is the one that runs, the same value goes to the channel ALONE (setLive): `shmctl set` with a
   settings folder of our own, so the user's config.ini, which is everybody's, is not written. MEASURED with Neural Forge's
   command line 4.7.0 in a home of the test's: that changes the one value in the channel and nothing else of it, even with
   older values left in that folder. `shmctl set` saves the WHOLE channel, though, so a later change for all games would
   carry that value into config.ini (measured too): what was put in the channel alone is remembered (Override) and taken
   off it around such a change.

   (2.7.0) NEURAL FORGE'S COMPARE, AND THE PANEL'S PREVIEW LINE. Rodolfo: «Neural Forge tiene una opción de preview lado a
   lado, pero al parecer no funciona para nada en nuestro programa. Revisa que funcione y que esté enlazada con los gatillos».
   MEASURED on 6 Dec 2026 in Raji (730390, inside gamescope, Neural Forge 4.7.0, the game's picture read from gamescope, mean
   difference of 255 between two pictures): with the model holding before DLSS, and holding after it, `compare_mode` 1 and 2
   reach the channel (`shmctl status` shows them) and change nothing: the picture with the wipe on differs from the one with
   the model by 0.2-0.5 in both halves, the noise between two frames, and from the one without the model by 0.9-1.6 in both
   halves. Neural Forge paints its compare where it pastes its edit over the presented frame (`layer_composition_up`): its
   finished-frame placement. In a hold it writes the edit into DLSS's own input or output, and no picture without the model
   is left to show. And in that game the finished frame does not run either: gamescope gives the game a 10-bit SDR swapchain
   (A2B10G10R10, sRGB), which Neural Forge presents untouched (its layer: «is neither SDR 8-bit nor HDR10; it presents
   untouched»; server_eval_ms 0, the game at the same 52-55 frames a second as with the model off). The menu sent the right
   names and values to the right channel; nothing sent from outside makes Neural Forge compare in a hold.
   What line() does: while the panel shows its preview line over a game that runs with Neural Forge, the wipe goes into the
   channel ALONE at the line's place (compare_mode 2, compare_split, compare_swap 0), remembered as the other live-only values
   are so that a change for all games does not save it, and what is saved goes back when the line goes. Where Neural Forge
   composes, one line then divides its model and the viewer's effects; where it does not, the menu says so (comparePaints).
   NOT MEASURED: which side `compare_swap` 0 leaves without the model, as no game here composed (kLineSwap). */
#pragma once

#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <filesystem>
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
   meaning in brackets («2 (holding before the upscaler)»): `word` takes it off. Without a channel there are no lines.
   The settings are the channel's: those of the game that runs (its own from games.ini over everybody's), not the files' */
struct Status {
  bool channel = false;
  bool alive = false;   /* (2.6.25) a game's layer is writing there now: only status() can say it (Pulse) */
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

/* ---- (2.6.25) what the game that runs is really doing ----
   Rodolfo's render of the section said «Ahora: holding before the upscaler» with «Después de DLSS» chosen under it. In that
   render it was the test's stand-in command line, which answered the same whatever was set. But the section had the two ways
   of really saying it:
     - a game that closed leaves its last values in the channel until the computer restarts, and they were shown as «now»
       (it only asked for a frame count above zero). `shmctl status` does not print the layer's heartbeat, so what says a game
       is there is its frame counter moving between two looks (Pulse);
     - «Dónde actúa» is what is SAVED for the page being looked at, and the game that runs may be using something else: its
       own Placement over everybody's, Auto resolved to one place, or Neural Forge acting somewhere else than chosen (before
       DLSS with Ray Reconstruction goes to the finished frame; after DLSS, where the output cannot be held, to where Auto
       would). What it does is in `preupscale_state`, 0 to 7, READ in its protocol's notes and in the label its own Status
       tab makes of it: 2 holds DLSS's input, 3 its output, 4 both, 6 paused with the game's DLSS, 7 a DLSS game without its
       Proton (the model off, unless Placement is the finished frame), and with 0, 1 or 5 the model is on the finished frame. */
struct Pulse {
  bool seen = false;
  std::string frames;
  double movedAt = -1e9;
  /* one look, at `now` seconds: true while the counter moved within `window`. The first look cannot tell */
  bool look(const std::string &framesNow, double now, double window) {
    if (seen && framesNow != frames) movedAt = now;
    seen = true, frames = framesNow;
    return now - movedAt <= window;
  }
};
enum class Acting {
  NoGame,           /* no game is writing in the channel */
  Off,              /* the model is switched off */
  Paused,           /* the game stopped calling DLSS (a menu, a loading screen): it resumes with it */
  NoWrapper,        /* a DLSS game that is not on Neural Forge's Proton: the model is off */
  BeforeDlss,
  AfterDlss,
  BeforeAndAfter,   /* passes on both sides */
  FinishedFrame
};
struct Now {
  Acting acting = Acting::NoGame;
  int placement = -1;       /* the Placement that game runs with, 0 to 3; -1 = the status does not say */
  std::string words;        /* Neural Forge's own sentence: why it does not hold, which card runs the model */
  std::string secondCard;   /* and its sentence about the second card showing the frames */
  int composing = -1;       /* (2.7.0) `layer_composition_up`: 1 it pastes its edit over the presented frame, 0 it does not, -1 not said */
};
inline float number(const std::string &text, float fallback);
inline int placementOf(const std::string &value);
inline Now nowOf(const Status &s) {
  Now n;
  if (!s.channel || !s.alive) return n;
  const auto of = [](const Values &v, const char *k) {
    const auto it = v.find(k);
    return it == v.end() ? std::string() : it->second;
  };
  if (s.settings.count("placement")) n.placement = placementOf(of(s.settings, "placement"));
  n.words = !of(s.live, "layer_reason").empty() ? of(s.live, "layer_reason") : of(s.live, "preupscale_reason");
  n.secondCard = of(s.live, "second_gpu_present_line");
  if (s.live.count("layer_composition_up")) n.composing = number(of(s.live, "layer_composition_up"), 0.0f) >= 0.5f ? 1 : 0;
  const int state = (int)number(word(of(s.live, "preupscale_state")), 0.0f);
  const bool enabled = !s.settings.count("enabled") || number(of(s.settings, "enabled"), 1.0f) >= 0.5f;
  n.acting = !enabled ? Acting::Off
             : state == 2 ? Acting::BeforeDlss
             : state == 3 ? Acting::AfterDlss
             : state == 4 ? Acting::BeforeAndAfter
             : state == 6 ? Acting::Paused
             : state == 7 && n.placement != 3 ? Acting::NoWrapper
                                              : Acting::FinishedFrame;
  return n;
}
/* the model is at work somewhere in the frame */
inline bool acts(Acting a) { return a == Acting::BeforeDlss || a == Acting::AfterDlss || a == Acting::BeforeAndAfter || a == Acting::FinishedFrame; }
/* what the game that runs does against the Placement of the page being looked at (`chosen`, 0 to 3) */
struct Against {
  bool otherSettings = false;   /* that game runs with another Placement than the page's: its own settings, or another game's */
  int placement = 0;            /* the Placement it runs with (the page's when the status does not say) */
  bool resolved = false;        /* that one is Auto, and this is where it landed */
  bool moved = false;           /* that one names a place and the model acts somewhere else */
};
inline Against against(int chosen, const Now &now) {
  Against a;
  a.placement = now.placement >= 0 ? now.placement : chosen;
  if (now.acting == Acting::NoGame) return a;
  a.otherSettings = a.placement != chosen;
  if (!acts(now.acting)) return a;
  a.resolved = a.placement == 0;
  const Acting named = a.placement == 1 ? Acting::BeforeDlss : a.placement == 2 ? Acting::AfterDlss : Acting::FinishedFrame;
  a.moved = a.placement != 0 && now.acting != named && now.acting != Acting::BeforeAndAfter;   /* both sides: passes of their own */
  return a;
}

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
  l.sink = l.offload && l.secondPresent && has("NEURAL_FORGE_SECOND_GPU_SINK");   /* (3.5.6) 4.8's hand-over to the viewer */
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

/* (2.6.31) Neural Forge's answer to a game's own change says so when the game that runs took it */
inline bool saidLive(const std::string &said) { return said.find("applied to the live channel") != std::string::npos; }
/* config.ini's `shm=`: the channel, when the user moved it (empty = Neural Forge's own place for it) */
inline std::string channelOf(const std::string &ini) {
  std::istringstream f(ini);
  std::string line;
  while (std::getline(f, line)) {
    line = trimmed(line);
    if (line.rfind("shm=", 0) == 0) return trimmed(line.substr(4));
  }
  return {};
}
/* two values of a setting are the same one: the status and the files say a number where `set` takes a word or a decimal */
inline bool sameValue(const std::string &name, const std::string &a, const std::string &b) {
  if (name == "placement" || (name.size() > 10 && name.compare(name.size() - 10, 10, "_placement") == 0)) return placementOf(a) == placementOf(b);
  const float x = number(a, NAN), y = number(b, NAN);
  return std::isfinite(x) && std::isfinite(y) ? std::fabs(x - y) < 0.0005f : trimmed(a) == trimmed(b);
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

/* one change. False and Neural Forge's own words in `why` if it does not take it (or is not installed). `said`: everything it
   answered. `settings`: (2.6.31) a settings folder of our own instead of the user's (setLive) */
inline bool set(const std::string &game, const std::string &name, const std::string &value, std::string *why = nullptr, std::string *said = nullptr,
                const std::string &settings = std::string()) {
  const std::string program = cli();
  if (program.empty()) {
    if (why) *why = "neural-forge-cli";
    return false;
  }
  std::string order = "timeout 5 " + quoted(program);
  if (!settings.empty()) {
    /* the channel is the user's: the one his config.ini names, or the one the command line finds by itself */
    order = "env XDG_CONFIG_HOME=" + quoted(settings);
    if (const std::string channel = channelOf(fileText(configDir() + "/config.ini")); !channel.empty()) order += " NEURAL_FORGE_SHM=" + quoted(channel);
    order += " timeout 5 " + quoted(program);
  }
  for (const std::string &a : setArgs(game, name, value)) order += " " + quoted(a);
  std::string answer;
  const int code = runCapture(order + " 2>&1", answer);
  savedStamp() = -10.0;   /* what is shown is read again */
  if (code != 0 && why) *why = trimmed(answer.substr(0, answer.find('\n')));
  if (said) *said = answer;
  return code == 0;
}

/* what the game that runs is doing, looked at no more often than every `every` seconds. `alive` needs two looks: a closed
   game's values stay in the channel, and only its frame counter moving says a game is there (kPulseWindow seconds back) */
inline constexpr double kPulseWindow = 6.0;
inline Status status(double every = 2.0) {
  static Status kept;
  static double at = -1e9;
  static Pulse pulse;
  const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
  if (const char *asked = std::getenv("ODYSSEYVK_NEURAL_FORGE_POLL")) every = std::atof(asked);   /* the tests look at once */
  if (now - at < every) return kept;
  at = now;
  kept = {};
  const std::string program = cli();
  std::string said;
  if (!program.empty() && runCapture("timeout 5 " + quoted(program) + " shmctl status 2>/dev/null", said) == 0) kept = parseStatus(said);
  if (!kept.channel) pulse = Pulse();
  else if (const auto frames = kept.live.find("layer_frames"); frames != kept.live.end()) kept.alive = pulse.look(frames->second, now, kPulseWindow);
  return kept;
}

/* ---- (2.6.31) a change from a page of the menu, and the game that runs (the header says what was measured) ---- */

/* the settings folder of our own that the live-only changes go through, and where they are remembered: the user's alone */
inline std::string liveDir() {
  const char *run = std::getenv("XDG_RUNTIME_DIR");
  const std::string dir = (run && *run ? std::string(run) : "/tmp/spatialhub-" + std::to_string((long)::getuid())) + "/spatialhub/neural-forge-live";
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  std::filesystem::permissions(dir, std::filesystem::perms::owner_all, ec);
  return dir;
}
/* one value into the channel alone: the game that runs takes it, and config.ini is not written */
inline bool setLive(const std::string &name, const std::string &value, std::string *why = nullptr) {
  return set(std::string(), name, value, why, nullptr, liveDir());
}
/* what was put in the channel alone: the value everybody has for it, the one the channel was given, and whose game it is */
struct Override {
  std::string all, live, game;
};
using Overrides = std::map<std::string, Override>;
inline Overrides overrides() {
  Overrides out;
  std::istringstream f(fileText(liveDir() + "/overrides"));
  std::string line;
  while (std::getline(f, line)) {
    std::vector<std::string> field;
    for (size_t a = 0; a <= line.size();) {
      const size_t b = std::min(line.find('\t', a), line.size());
      field.push_back(line.substr(a, b - a));
      a = b + 1;
    }
    if (field.size() == 4 && !field[0].empty()) out[field[0]] = {field[1], field[2], field[3]};
  }
  return out;
}
inline void keepOverrides(const Overrides &all) {
  std::ofstream f(liveDir() + "/overrides", std::ios::trunc);
  for (const auto &[name, o] : all) f << name << '\t' << o.all << '\t' << o.live << '\t' << o.game << '\n';
}
/* a value as the files say it, the way `set` takes it (a Placement is a number there and a word here) */
inline std::string valueWord(const std::string &name, const std::string &value) {
  return name == "placement" || (name.size() > 10 && name.compare(name.size() - 10, 10, "_placement") == 0) ? std::string(placementWord(placementOf(value))) : value;
}

struct Done {
  bool ok = false;         /* Neural Forge took it */
  bool live = false;       /* and the game that runs has it now */
  bool liveOnly = false;   /* through the channel alone: Neural Forge keeps a game's own setting for its next start */
  std::string why;         /* Neural Forge's own words when it did not */
};
/* One change from a page of the menu: `game` empty = for all games. `running`: a game runs now and, in a game's page, it is
   that game (the panel is open over it).
     for all games   `shmctl set`: saved, and live. What was put in the channel alone is taken off it first, so that it is
                     not saved with it as everybody's, and goes back afterwards if a game still runs;
     a game's own    `game-settings set`: saved. If Neural Forge does not say the game took it and it is the one that
                     runs, the value goes to the channel alone.
   No value is ever sent empty: Neural Forge would take it for another order's argument */
inline Done change(const std::string &game, const std::string &name, const std::string &value, bool running) {
  Done d;
  if (name.empty() || value.empty()) {
    d.why = "an empty value";
    return d;
  }
  Overrides kept = overrides();
  if (game.empty()) {
    std::vector<std::pair<std::string, std::string>> back;
    if (!kept.empty()) {
      const Status channel = status(0.0);
      for (auto it = kept.begin(); it != kept.end();) {
        const auto has = channel.settings.find(it->first);
        bool there = has != channel.settings.end() && sameValue(it->first, has->second, it->second.live);
        if (there) {
          /* its game was opened again, and that value is in the channel as the game's own this time: Neural Forge says so
             when it is given the game's own value once more, and it is not ours to take off */
          const Values own = parseGame(fileText(configDir() + "/games.ini"), it->second.game);
          std::string said;
          if (const auto mine = own.find(it->first);
              mine != own.end() && set(it->second.game, it->first, valueWord(it->first, mine->second), nullptr, &said) && saidLive(said))
            there = false;
        }
        /* not there: it went with its game (the next one started from what is saved). The very setting this change is for:
           everybody's new value takes its place. The others come off, and go back only while a game runs */
        const bool off = there && it->first != name && set(std::string(), it->first, it->second.all);
        if (off && running) back.push_back({it->first, it->second.live}), ++it;
        else it = kept.erase(it);
      }
    }
    d.ok = set(std::string(), name, value, &d.why);
    d.live = d.ok && running;
    for (const auto &[n, v] : back)
      if (!setLive(n, v)) kept.erase(n);
    keepOverrides(kept);
    return d;
  }
  std::string said;
  d.ok = set(game, name, value, &d.why, &said);
  if (!d.ok) return d;
  d.live = saidLive(said);
  if (d.live) kept.erase(name);
  else if (running) {
    /* what everybody has for it, as the channel had it: to put back before a change for all games is saved */
    const std::string all = kept.count(name) ? kept[name].all : effective(parseSaved(fileText(configDir() + "/config.ini")), {}, name);
    if (setLive(name, value)) {
      d.live = d.liveOnly = true;
      if (sameValue(name, all, value)) kept.erase(name);
      else kept[name] = {all, value, game};
    }
  }
  keepOverrides(kept);
  return d;
}

/* ---- (2.7.0) the panel's preview line (the header says what was measured) ---- */

/* Neural Forge can paint its compare now: only while it pastes its edit over the presented frame. Where the status does not
   say whether it composes, the finished frame is taken to */
inline bool comparePaints(const Now &n) { return n.acting == Acting::FinishedFrame && n.composing != 0; }
/* the value of compare_swap that is taken to leave the picture WITHOUT the model left of the line, as the viewer shows it
   without effects there: Neural Forge's own default. Not measured (see the header): the one constant to turn if a game shows
   the model on the left */
inline constexpr const char *kLineSwap = "0";
/* the line's place as it is sent: in half hundredths, so that a line that barely moves is not sent again */
inline std::string linePlace(float split) { return decimal(std::round(std::max(0.0f, std::min(1.0f, split)) * 200.0f) / 200.0f); }
/* what is in the channel for the line now: empty = nothing of ours. Kept in a file too: a panel that dies leaves its wipe in the
   channel, and the next one takes it back */
inline std::string &lineSent() {
  static std::string place = trimmed(fileText(liveDir() + "/line"));
  return place;
}
inline void keepLine(const std::string &place) {
  const std::string path = liveDir() + "/line";
  if (place.empty()) ::unlink(path.c_str());
  else std::ofstream(path, std::ios::trunc) << place << '\n';
  lineSent() = place;
}
/* The line at `split` (0..1 of the picture's width) over the game that runs, `game`, or gone (`on` false): what is saved for
   that game goes back. True when something was sent. Each value is one run of Neural Forge's command line: the caller does
   not call this for every pixel the line moves (preferencias.cpp) */
inline bool line(const std::string &game, bool on, float split) {
  std::string &sent = lineSent();
  const std::string place = on ? linePlace(split) : std::string();
  if (place == sent) return false;
  Overrides kept = overrides();
  const Values all = parseSaved(fileText(configDir() + "/config.ini")), own = parseGame(fileText(configDir() + "/games.ini"), game);
  bool any = false;
  if (on) {
    const std::pair<const char *, std::string> values[3] = {{"compare_mode", "2"}, {"compare_split", place}, {"compare_swap", kLineSwap}};
    for (const auto &[name, value] : values) {
      if (!sent.empty() && std::string(name) != "compare_split") continue;   /* already there: only the line moved */
      if (!setLive(name, value)) continue;
      kept[name] = {effective(all, {}, name), value, game};
      any = true;
    }
    if (any) keepLine(place);
  } else {
    for (const char *name : {"compare_mode", "compare_split", "compare_swap"}) {
      any = setLive(name, effective(all, own, name)) || any;
      kept.erase(name);
    }
    keepLine(std::string());
  }
  keepOverrides(kept);
  return any;
}

} // namespace nfctl
