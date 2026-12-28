/* neural_in_game.h — (2.7.1) which neural rendering a RUNNING game has loaded.

   Where the model runs is decided when a game is opened, and the menu cannot change it afterwards: Neural Forge's layer is
   in the game's process when its environment says NEURAL_FORGE_ENABLE=1 (the Vulkan loader loads it), and SpatialHub's
   plugin when it says SPATIALHUB_NEURAL=1 (our layer loads it; never both: with Neural Forge in, ours stays out, see
   launch_decision.h, ownNeural). Rodolfo, in Raji opened with only ours: he switched Neural Forge on from the column and
   nothing happened, and nothing said why. `shmctl set` took the value (config.ini changed); there was no Neural Forge in that
   process to read it.

   What the process says is read as text here, and no process is started:
     - its environment (/proc/PID/environ): who was asked for;
     - the layer's log (/tmp/odysseyvk-capa-UID/capa-PID.log), whose first lines say «[neural-plugin] … loaded from …» when the
       plugin came in, and why not when it did not (it is not installed, the game has an anticheat).
   MEASURED on 6 Dec 2026 in Raji (the game's own process, the one that writes the depth): SPATIALHUB_NEURAL=1 and ODYSSEYVK=1
   in its environment, no NEURAL_FORGE_ENABLE, and that line as the first of its log.

   The caller finds the process (preferencias.cpp, neuralLoadedInGame) and asks one question of what it says: is the place a
   page chooses loaded in that game? When the game can switch live between the two, the same question gets its other answer
   there: both loaded, so switch; else it counts at the next opening. */
#pragma once

#include <string>

#include <unistd.h>

#include "../capa/direct_share.h"   /* SH_DIRECT_BRIDGE_ENV */
#include "forge_sink_path.h"

namespace neuralingame {

/* what a game's process has loaded. `known` is false when its environment could not be read: then nothing is said either way */
struct Loaded {
  bool known = false;
  bool forge = false;   /* Neural Forge's layer is in the process */
  bool ours = false;    /* SpatialHub's plugin is in the process */
  bool both = false;    /* (2.7.2) the two of them, for switching while the game runs (neural_switch.h): one acts at a time */
  bool sink = false;    /* (3.5.6) Neural Forge hands its finished frames to this viewer (NEURAL_FORGE_SECOND_GPU_SINK names our socket) */
};

/* a NUL-separated environment (the way /proc/PID/environ gives it) says NAME=VALUE */
inline bool variableIs(const std::string &environment, const char *name, const char *value) {
  const std::string wanted = std::string(name) + "=" + value;
  for (size_t a = 0; a < environment.size();) {
    const size_t b = environment.find('\0', a);
    const size_t end = b == std::string::npos ? environment.size() : b;
    if (environment.compare(a, end - a, wanted) == 0) return true;
    a = end + 1;
  }
  return false;
}

/* (3.5.6) the value of NAME in a NUL-separated environment; false when it is not there */
inline bool variableValue(const std::string &environment, const char *name, std::string &value) {
  const std::string prefix = std::string(name) + "=";
  for (size_t a = 0; a < environment.size();) {
    const size_t b = environment.find('\0', a);
    const size_t end = b == std::string::npos ? environment.size() : b;
    if (environment.compare(a, prefix.size(), prefix) == 0 && end - a >= prefix.size()) {
      value = environment.substr(a + prefix.size(), end - a - prefix.size());
      return true;
    }
    a = end + 1;
  }
  return false;
}

/* What the environment and the layer's log say. `logRead`: the log could be read at all; without it only the environment says.
   The log's start is enough: the layer says whether the plugin came in as the game opens. `sinkSocket`: where this viewer
   listens for Neural Forge's finished frames (empty: forgesink::socketPath()) */
inline Loaded loadedFrom(const std::string &environment, const std::string &layerLog, bool logRead, std::string sinkSocket = std::string()) {
  Loaded l;
  if (environment.empty()) return l;
  l.known = true;
  l.forge = variableIs(environment, "NEURAL_FORGE_ENABLE", "1") && !variableIs(environment, "NEURAL_FORGE_DISABLE", "1");
  /* (4.0) not a layer the launcher loaded for the direct frames alone (direct_arm.h): it opens no plugin */
  const bool layerOn = variableIs(environment, "ODYSSEYVK", "1") && !variableIs(environment, "ODYSSEYVK_DISABLE", "1") &&
                       !variableIs(environment, SH_DIRECT_BRIDGE_ENV, "1");
  const bool cameIn = !logRead || (layerLog.find("[neural-plugin]") != std::string::npos && layerLog.find(" loaded from ") != std::string::npos);
  /* with Neural Forge in, ours comes in only when the launch says both go, to be switched between (SPATIALHUB_NEURAL_SWITCH=1) */
  const bool switching = variableIs(environment, "SPATIALHUB_NEURAL_SWITCH", "1");
  l.ours = layerOn && variableIs(environment, "SPATIALHUB_NEURAL", "1") && (!l.forge || switching) && cameIn;
  l.both = l.ours && l.forge;
  std::string sink;
  if (sinkSocket.empty()) sinkSocket = forgesink::socketPath();
  l.sink = l.forge && variableValue(environment, forgesink::kForgeSinkEnv, sink) && sink == sinkSocket;
  return l;
}

/* the layer's log of the game with process `pid` */
inline std::string layerLogPath(long pid) {
  return "/tmp/odysseyvk-capa-" + std::to_string((long)::getuid()) + "/capa-" + std::to_string(pid) + ".log";
}

}  // namespace neuralingame
