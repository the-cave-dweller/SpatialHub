#pragma once
/* forge_sink_launch.h — (3.5.6) what the launcher puts in a game's environment for Neural Forge's two-GPU route
   (launch_decision.h, forgeRoute). Pure: the caller applies the list.

   On the sink route Neural Forge runs its model on the monitor's card (NEURAL_FORGE_OFFLOAD_GPU, its own placement trial off
   so that it keeps that card) and hands the finished frame to the viewer's socket; our layer writes the present map and keeps
   a longer depth ring for the depth of each finished frame. A blocked route takes all five out; an allowed one-GPU route
   takes out only the sink variable, which would otherwise point Neural Forge at a viewer that is not waiting.

   The sink route's five go in only once the launcher knows Neural Forge goes into the game (settledEnvironment): SpatialHub's
   own neural decision can leave it out, and so can a crash marker. Without it nothing uses the socket, and our layer would
   write the present map and keep an 8-slot depth ring for a game that has nothing to do with Neural Forge: such a launch
   takes all five out. */
#include <string>
#include <vector>

#include "forge_sink_path.h"
#include "launch_decision.h"

namespace forgesink {

struct EnvOp {
  std::string name;
  bool set = false;
  std::string value;
};

// The five out: a blocked route, or the sink route in a launch Neural Forge does not go into.
inline std::vector<EnvOp> offEnvironment() {
  return {{"NEURAL_FORGE_OFFLOAD_GPU", false, ""},
          {"NEURAL_FORGE_OFFLOAD_TRIAL", false, ""},
          {kForgeSinkEnv, false, ""},
          {"SPATIALHUB_PRESENT_MAP", false, ""},
          {"SPATIALHUB_DEPTH_SLOTS", false, ""}};
}

inline std::vector<EnvOp> launchEnvironment(const launchdecision::ForgeRoute &route, const std::string &socket, const std::string &offloadGpu) {
  if (route.allowed && route.sink)
    return {{"NEURAL_FORGE_OFFLOAD_GPU", true, offloadGpu},
            {"NEURAL_FORGE_OFFLOAD_TRIAL", true, "off"},
            {kForgeSinkEnv, true, socket},
            {"SPATIALHUB_PRESENT_MAP", true, "1"},
            {"SPATIALHUB_DEPTH_SLOTS", true, "8"}};
  if (route.allowed) return {{kForgeSinkEnv, false, ""}};
  return offEnvironment();
}

/* What a launch applies once Neural Forge's place in the game is settled. `forgeInGame`: NEURAL_FORGE_ENABLE=1 after
   SpatialHub's own neural decision, and no crash marker for the game */
inline std::vector<EnvOp> settledEnvironment(const launchdecision::ForgeRoute &route, bool forgeInGame, const std::string &socket,
                                             const std::string &offloadGpu) {
  if (route.allowed && route.sink && !forgeInGame) return offEnvironment();
  return launchEnvironment(route, socket, offloadGpu);
}

}  // namespace forgesink
