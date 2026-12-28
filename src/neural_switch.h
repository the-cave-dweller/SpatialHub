/* neural_switch.h — (2.7.2) switching between Neural Forge and SpatialHub's own renderer in a game that runs with BOTH.

   Rodolfo: «sería genial si se pudiera cambiar entre los 2 activamente»; and, after he switched Neural Forge on from the
   column in a game opened with only ours: «Neural Forge no se está ejecutando en vivo».

   A game opened with both (launch_decision.h, ownNeural: SPATIALHUB_NEURAL_SWITCH=1 next to NEURAL_FORGE_ENABLE=1) has the
   two layers in it and exactly one of them acting. What makes that safe was MEASURED on 6 Dec 2026 in Raji, with a layer
   below both that writes down what reaches the driver (the plugin's tests/spy_layer.cpp):
     - Neural Forge with its model off in the channel records NOTHING in DLSS's command buffer (390 of 390 evaluates in five
       seconds clean, from the second frame after the change; with the model on, every one carries its copies, its passes
       and 224 network launches), and its status says «not holding», `native_running=0`;
     - our layer is nearer the game than Neural Forge's, so what Neural Forge records never passes our hooks;
     - ours, with the switch file not naming the game's process, calls its plugin for nothing (capa/neural_hook.h).

   THE ORDER IS THE GUARD: never both on, and a switcher that dies half way leaves both off.
     to ours:          Neural Forge's model off (its own command line; saved for that game, and in the running channel) →
                       its status says off and not running → a moment for the frames in flight → ours on in its settings →
                       the switch file names the game's process.
     to Neural Forge:  the switch file says so (the layer stops calling the plugin within a tenth of a second) → the
                       plugin's status says it holds nothing (no command buffer of its own is waiting to run) → ours off
                       in its settings → Neural Forge's model on.
   Neural Forge's channel is its own format and is not read here: only its command line speaks (neural_forge_ctl.h).
   The choice is the one «Dónde corre» keeps (ours on or off in the game's settings); Neural Forge's own switch for that
   game follows it, so that the game opens next time with the same one acting.

   What the plugin says about itself is its status file, /tmp/odysseyvk-capa-<uid>/neural-status-<pid>: `key = value`
   lines written once a second and whenever `holding` changes. */
#pragma once

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

#include "neural_forge_ctl.h"
#include "neural_in_game.h"
#include "neural_plugin_ctl.h"

namespace neuralswitch {

inline std::string stateDir() {
  if (const char *e = std::getenv("SPATIALHUB_NEURAL_STATE"); e && e[0]) return e;   /* another folder, for the tests */
  return "/tmp/odysseyvk-capa-" + std::to_string((long)::getuid());
}
inline std::string switchPath() { return stateDir() + "/neural-switch"; }

/* what a running game's plugin says of itself */
struct Plugin {
  bool found = false;
  long pid = 0;
  std::string app, network, reason, placementNow, placementReason, networkSize, pass;
  bool holding = false, enabled = false, autoPlacement = false, history = false;
  double networkMs = 0.0, holdMs = 0.0, passMs[3] = {0, 0, 0}, modelResolution = 1.0, age = 0.0;
  int passes = 0;
  /* (2.7.5) the model in use and the one on the line's other side, why the chosen one cannot run (empty when it can), and the edit cache */
  std::string model, compareModel, modelReason;
  int modelInterval = 1;
  long cached = 0;
  double cacheMs = 0.0, cacheDropped = 0.0;
  /* (2.7.9) plugin 0.4.0's foveation: on, off, standing-down or waiting; the part of the uniform pass's pixels it runs on; where
     its area is (0..1) and what steers it (head direction or position, motion, middle) */
  std::string foveated = "off", foveatedFollow, foveatedHead;
  double foveatedShare = -1.0, foveatedCenter[2] = {0.5, 0.5};
  std::string raw;   /* (3.0) the whole file, for what is read of it elsewhere (neural_offload.h) */
};
inline Plugin parsePlugin(const std::string &text) {
  Plugin p;
  p.raw = text;
  for (const neuralown::Section &sec : neuralown::sections(text))
    for (const auto &[k, v] : sec.lines) {
      if (k == "pid") p.pid = std::atol(v.c_str()), p.found = p.pid > 0;
      else if (k == "app") p.app = v;
      else if (k == "closing" && v == "1") p.found = false;
      else if (k == "holding") p.holding = v == "1";
      else if (k == "enabled") p.enabled = v == "1";
      else if (k == "pass") p.pass = v;
      else if (k == "network") p.network = v;
      else if (k == "reason") p.reason = v;
      else if (k == "network_size") p.networkSize = v;
      else if (k == "network_ms") p.networkMs = std::atof(v.c_str());
      else if (k == "hold_ms") p.holdMs = std::atof(v.c_str());
      else if (k == "placement") p.autoPlacement = v == "auto";
      else if (k == "placement_now") p.placementNow = v;
      else if (k == "placement_reason") p.placementReason = v;
      else if (k == "history") p.history = v == "1";
      else if (k == "passes") p.passes = std::atoi(v.c_str());
      else if (k == "pass_ms") std::sscanf(v.c_str(), "%lf,%lf,%lf", &p.passMs[0], &p.passMs[1], &p.passMs[2]);
      else if (k == "model_resolution") p.modelResolution = std::atof(v.c_str());
      else if (k == "model") p.model = v;
      else if (k == "compare_model") p.compareModel = v;
      else if (k == "model_reason") p.modelReason = v;
      else if (k == "model_interval") p.modelInterval = std::max(1, std::min(4, std::atoi(v.c_str())));
      else if (k == "cached") p.cached = std::atol(v.c_str());
      else if (k == "cache_ms") p.cacheMs = std::atof(v.c_str());
      else if (k == "cache_dropped") p.cacheDropped = std::atof(v.c_str());
      else if (k == "foveated") p.foveated = v;
      else if (k == "foveated_follow") p.foveatedFollow = v;
      else if (k == "foveated_share") p.foveatedShare = std::atof(v.c_str());
      else if (k == "foveated_head") p.foveatedHead = v;
      else if (k == "foveated_center") std::sscanf(v.c_str(), "%lf %lf", &p.foveatedCenter[0], &p.foveatedCenter[1]);
    }
  return p;
}
/* the plugin of the game that runs (of `app`, when one is named): the status file written last, if it is fresh. A game
   that closed leaves its file behind, with `closing = 1` or simply old */
inline Plugin pluginOf(const std::string &app = std::string(), double fresh = 3.0) {
  Plugin best;
  const std::string dir = stateDir();
  DIR *d = ::opendir(dir.c_str());
  if (!d) return best;
  const double now = (double)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count() / 1000.0;
  while (const dirent *e = ::readdir(d)) {
    const std::string name = e->d_name;
    if (name.rfind("neural-status-", 0) != 0 || name.find(".tmp") != std::string::npos) continue;
    struct stat st {};
    const std::string path = dir + "/" + name;
    if (::stat(path.c_str(), &st) != 0) continue;
    const double age = now - ((double)st.st_mtim.tv_sec + (double)st.st_mtim.tv_nsec * 1e-9);
    if (age > fresh) continue;
    std::string text;
    if (!neuralown::readFile(path, &text)) continue;
    Plugin p = parsePlugin(text);
    p.age = age;
    if (!p.found || (!app.empty() && p.app != app)) continue;
    if (!best.found || p.age < best.age) best = p;
  }
  ::closedir(d);
  return best;
}

/* what a game's process was opened with (its environment; neural_in_game.h). (2.7.3) SPATIALHUB_NEURAL_GAME_PROC names a folder
   with an `environ` file in place of /proc/PID, as the panel's tests have it for the game under the panel */
inline neuralingame::Loaded loadedIn(long pid) {
  std::string environment;
  if (const char *stand = std::getenv("SPATIALHUB_NEURAL_GAME_PROC"); stand && stand[0]) {
    if (!neuralown::readFile(std::string(stand) + "/environ", &environment)) return {};
  } else if (pid <= 0 || !neuralown::readFile("/proc/" + std::to_string(pid) + "/environ", &environment)) {
    return {};
  }
  return neuralingame::loadedFrom(environment, std::string(), false);
}

enum class Who { Nobody, Ours, Forge };
inline const char *name(Who w) { return w == Who::Ours ? "ours" : w == Who::Forge ? "forge" : "nobody"; }

/* who the switch file says acts in the game with process `pid`: ours only when it names that very process */
inline bool fileSaysOurs(long pid) {
  std::string text;
  if (!neuralown::readFile(switchPath(), &text)) return false;
  long named = -1;
  bool ours = false;
  for (const neuralown::Section &sec : neuralown::sections(text))
    for (const auto &[k, v] : sec.lines) {
      if (k == "pid") named = std::atol(v.c_str());
      else if (k == "active") ours = v == "ours";
    }
  return ours && named == pid && pid > 0;
}
/* (3.5.6) whose frames the viewer shows in the game with process `pid`, in Neural Forge's two-GPU route: the `frames` line
   when the file names that very process (`active` when it has none), Unknown otherwise. Readers that do not know the line
   ignore it */
enum class Frames { Unknown, Ours, Forge };
inline Frames framesIn(const std::string &text, long pid) {
  long named = -1;
  std::string frames, active;
  for (const neuralown::Section &sec : neuralown::sections(text))
    for (const auto &[k, v] : sec.lines) {
      if (k == "pid") named = std::atol(v.c_str());
      else if (k == "frames") frames = v;
      else if (k == "active") active = v;
    }
  if (pid <= 0 || named != pid) return Frames::Unknown;
  const std::string &say = frames.empty() ? active : frames;
  return say == "forge" ? Frames::Forge : say == "ours" ? Frames::Ours : Frames::Unknown;
}
inline Frames framesFor(long pid) {
  std::string text;
  if (!neuralown::readFile(switchPath(), &text)) return Frames::Unknown;
  return framesIn(text, pid);
}
/* `framesForge` (3.5.6): the viewer shows Neural Forge's finished frames in that game (its two-GPU route), not our bridge's */
inline bool writeFile(long pid, bool ours, bool framesForge = false) {
  const std::string path = switchPath(), tmp = path + ".tmp";
  ::mkdir(stateDir().c_str(), 0700);
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    f << "pid = " << pid << "\nactive = " << (ours ? "ours" : "forge") << "\nframes = " << (framesForge ? "forge" : "ours") << "\n";
    if (!f) return false;
  }
  return std::rename(tmp.c_str(), path.c_str()) == 0;
}

/* Neural Forge says, itself, that its model is off and that nothing of it runs */
inline bool forgeAside(const nfctl::Status &s) {
  const auto enabled = s.settings.find("enabled");
  const auto running = s.live.find("native_running");
  const auto state = s.live.find("preupscale_state");
  if (!s.channel || enabled == s.settings.end() || nfctl::number(enabled->second, 1.0f) >= 0.5f) return false;
  if (running != s.live.end() && nfctl::number(running->second, 0.0f) >= 0.5f) return false;
  /* 2 «holding before the upscaler», 3 and 4 its other holds: anything it calls holding, but «not holding» */
  if (state != s.live.end() && state->second.find("holding") != std::string::npos && state->second.find("not holding") == std::string::npos) return false;
  return true;
}
/* `lookEvery`: how old Neural Forge's status may be, in seconds. 0 asks it again (what a switch needs); a menu that looks once a
   second does not need to start its command line each time (2.7.3) */
inline Who acting(const Plugin &p, double lookEvery = 0.0) {
  if (p.found && fileSaysOurs(p.pid)) return Who::Ours;
  const nfctl::Status s = nfctl::status(lookEvery);
  return s.channel && !forgeAside(s) ? Who::Forge : Who::Nobody;
}

/* what a hand-over says when it stops half way, so that a menu can say it in its own language (2.7.3). The other reasons are
   Neural Forge's own words or a path, and are shown as they come */
inline constexpr const char *kWhyNoGame = "no game with SpatialHub's renderer in it is running";
inline constexpr const char *kWhyForgeStaysOn = "Neural Forge did not say its model is off and not running: ours stays off";
inline constexpr const char *kWhyOursStaysOn = "SpatialHub's renderer did not say it holds nothing: Neural Forge stays off";

struct Done {
  bool ok = false;
  std::string why;        /* when it did not: what was waited for */
  double seconds = 0.0;   /* how long the switch took */
};
inline void nap(double seconds) { std::this_thread::sleep_for(std::chrono::duration<double>(seconds)); }
inline double clock() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

/* ours acts in the game `p` runs in; Neural Forge stands aside first. The choice is written into the game's own section of the settings
   file, or (2.7.3, `forEveryone`) into the default one, for a page that speaks for every game that has no section of its own.
   (3.5.6) In Neural Forge's two-GPU route (the game armed for its finished frames) the viewer goes back to our bridge FIRST
   (frames = ours): our layer turns its bridge on again for the next frame, before Neural Forge stops */
inline Done toOurs(const Plugin &p, double patience = 4.0, bool forEveryone = false) {
  Done d;
  const double t0 = clock();
  if (!p.found) {
    d.why = kWhyNoGame;
    return d;
  }
  if (loadedIn(p.pid).sink && !writeFile(p.pid, false, false)) {
    d.why = "could not write " + switchPath();
    return d;
  }
  const nfctl::Done off = nfctl::change(p.app, "enabled", "0", true);
  if (!off.ok) {
    d.why = "Neural Forge did not take the change: " + off.why;
    return d;
  }
  bool aside = false;
  while (!(aside = forgeAside(nfctl::status(0.0))) && clock() - t0 < patience) nap(0.05);
  if (!aside) {
    d.why = kWhyForgeStaysOn;
    return d;
  }
  nap(0.15);   /* its frames in flight */
  const std::string section = forEveryone ? std::string() : p.app;
  neuralown::Settings s = neuralown::read(section);
  s.enabled = true, s.forge = false;
  if (!neuralown::write(section, s, &d.why)) return d;
  if (!writeFile(p.pid, true)) {
    d.why = "could not write " + switchPath();
    return d;
  }
  d.ok = true, d.seconds = clock() - t0;
  return d;
}

/* (3.5.6) Neural Forge has the two-GPU route's settings in the running game: second_gpu_present on, the finished-frame placement */
inline bool forgeSinkSettings(const nfctl::Status &s) {
  const auto present = s.settings.find("second_gpu_present");
  const auto placement = s.settings.find("placement");
  return s.channel && present != s.settings.end() && nfctl::secondPresentOn(present->second) && placement != s.settings.end() &&
         nfctl::placementOf(placement->second) == 3;
}
inline constexpr const char *kWhyForgeSinkSettings = "Neural Forge did not take the two-GPU route's settings (second_gpu_present, placement)";

/* Neural Forge acts; ours stands aside first, and is seen to. `forEveryone`: as toOurs.
   (3.5.6) In its two-GPU route Neural Forge gets second_gpu_present and the finished-frame placement first (seen in its status),
   then the usual order up to its model on, and only then does the switch file say its frames are shown (frames = forge). The
   viewer then stops our bridge, our layer answers the game's next acquire with OUT_OF_DATE, and the swapchain the game makes
   again reaches Neural Forge already set for the hand-over. Saying it last avoids a new swapchain before Neural Forge is ready */
inline Done toForge(const Plugin &p, double patience = 4.0, bool forEveryone = false) {
  Done d;
  const double t0 = clock();
  if (!p.found) {
    d.why = kWhyNoGame;
    return d;
  }
  const bool sink = loadedIn(p.pid).sink;
  if (sink) {
    const nfctl::Done present = nfctl::change(p.app, "second_gpu_present", "1", true);
    const nfctl::Done placement = present.ok ? nfctl::change(p.app, "placement", "present", true) : present;
    if (!placement.ok) {
      d.why = "Neural Forge did not take the change: " + placement.why;
      return d;
    }
    bool set = false;
    while (!(set = forgeSinkSettings(nfctl::status(0.0))) && clock() - t0 < patience) nap(0.05);
    if (!set) {
      d.why = kWhyForgeSinkSettings;
      return d;
    }
  }
  if (!writeFile(p.pid, false)) {
    d.why = "could not write " + switchPath();
    return d;
  }
  nap(0.12);   /* the layer looks at the file ten times a second */
  bool aside = false;
  while (clock() - t0 < patience) {
    const Plugin now = pluginOf(p.app);
    if (now.found && now.pid == p.pid && !now.holding) {
      aside = true;
      break;
    }
    if (!now.found) break;   /* the game is gone */
    nap(0.03);
  }
  if (!aside) {
    d.why = kWhyOursStaysOn;
    return d;
  }
  const std::string section = forEveryone ? std::string() : p.app;
  neuralown::Settings s = neuralown::read(section);
  s.enabled = false, s.forge = true;   /* the next launch puts both in again, and Neural Forge starts */
  if (!neuralown::write(section, s, &d.why)) return d;
  const nfctl::Done on = nfctl::change(p.app, "enabled", "1", true);
  if (!on.ok) {
    d.why = "Neural Forge did not take the change: " + on.why;
    return d;
  }
  if (sink && !writeFile(p.pid, false, true)) {
    d.why = "could not write " + switchPath();
    return d;
  }
  d.ok = true, d.seconds = clock() - t0;
  return d;
}

/* a game with both in it runs (of `app`, when named): the switch can be made while it runs. (3.5.6) `twoGpus`: Neural Forge's
   route uses two GPUs, so the game must have been opened armed for its finished frames (Neural Forge reads that once per process) */
inline bool canSwitchLive(const Plugin &p, bool twoGpus = false) {
  if (!p.found) return false;
  const neuralingame::Loaded l = loadedIn(p.pid);
  return l.both && (!twoGpus || l.sink);
}

/* (3.5.6) Neural Forge's status says the second GPU does not show its frames: it fell back to the two-GPU round trip (an sRGB or
   10-bit swapchain, HDR, its pool's budget). Its own words follow the colon */
inline constexpr const char *kSecondCardRefused = "second GPU does not show the frames:";
inline bool secondCardRefused(const std::string &line, std::string *why = nullptr) {
  const size_t at = line.find(kSecondCardRefused);
  if (at == std::string::npos) return false;
  if (why) {
    std::string rest = line.substr(at + std::string(kSecondCardRefused).size());
    while (!rest.empty() && rest.front() == ' ') rest.erase(rest.begin());
    *why = rest;
  }
  return true;
}

}  // namespace neuralswitch
