// CPU-only check of Neural Forge's route with one or two GPUs (src/launch_decision.h, forgeRoute): every reason it blocks the
// two-GPU route for, the route that hands the finished frame to the viewer, the one-GPU rules as they were, that our bridge
// stays armed on the sink route (src/direct_arm.h), and the environment each route puts in the game (src/forge_sink_launch.h).
// Nothing runs.
//   c++ -std=c++17 -O1 -Wall -Wextra -Isrc tools/test_forge_route.cpp -o /tmp/test_forge_route && /tmp/test_forge_route
#include "../src/direct_arm.h"
#include "../src/forge_sink_launch.h"
#include "../src/launch_decision.h"

#include <cstdio>
#include <stdexcept>
#include <string>

using namespace launchdecision;

namespace {
int checks = 0;
void require(bool ok, const std::string &message) {
  checks++;
  if (!ok) throw std::runtime_error(message);
}
// everything the two-GPU route needs
ForgeRouteInput allPass() {
  ForgeRouteInput in;
  in.twoCards = true;
  in.layer.known = in.layer.offload = in.layer.secondPresent = in.layer.sink = true;
  in.targetOkForSink = in.outputIsNvidia = in.viewerShowsGame = true;
  return in;
}
void blocked(ForgeRouteInput in, ForgeWhy why, const std::string &what) {
  const ForgeRoute r = forgeRoute(in);
  require(!r.allowed && !r.sink && r.why == why, what + ": blocked with its reason");
  require(*text(why) != '\0', what + ": a sentence for the log");
}
}  // namespace

int main() {
  try {
    // two GPUs: the route that hands the finished frame to the viewer
    {
      const ForgeRoute r = forgeRoute(allPass());
      require(r.allowed && r.sink && r.why == ForgeWhy::SinkRoute, "everything holds: the sink route");
    }
    {
      ForgeRouteInput in = allPass();
      in.userSaid = "0";
      blocked(in, ForgeWhy::UserSaid, "SPATIALHUB_FORGE_SINK=0");
      in.userSaid = "1";
      require(forgeRoute(in).allowed, "SPATIALHUB_FORGE_SINK=1 changes nothing");
      in.userSaid = "";
      require(forgeRoute(in).allowed, "an empty value is as if it were not there");
    }
    {
      ForgeRouteInput in = allPass();
      in.layer = NfLayer{};
      blocked(in, ForgeWhy::NoLayer, "no layer");
    }
    {
      ForgeRouteInput in = allPass();
      in.layer.sink = false;
      blocked(in, ForgeWhy::OldLayer, "a 4.7 layer");
    }
    {
      ForgeRouteInput in = allPass();
      in.insideGamescope = true;
      blocked(in, ForgeWhy::Gamescope, "inside gamescope");
    }
    {
      ForgeRouteInput in = allPass();
      in.hdrWanted = true;
      blocked(in, ForgeWhy::Hdr, "HDR");
    }
    {
      ForgeRouteInput in = allPass();
      in.generatesInGame = true;
      blocked(in, ForgeWhy::InGameGenerator, "MAKO or lsfg-vk in the game");
    }
    {
      ForgeRouteInput in = allPass();
      in.viewerStageOnOther = true;
      blocked(in, ForgeWhy::ViewerStageMoved, "the viewer's work on another card");
    }
    {
      ForgeRouteInput in = allPass();
      in.targetOkForSink = false;
      blocked(in, ForgeWhy::OtherOffloadTarget, "the line names another card");
    }
    {
      ForgeRouteInput in = allPass();
      in.outputIsNvidia = false;
      blocked(in, ForgeWhy::OutputNotNvidia, "the monitor on a card that is not NVIDIA's");
    }
    {
      ForgeRouteInput in = allPass();
      in.viewerShowsGame = false;
      blocked(in, ForgeWhy::NoViewer, "no viewer shows the game");
    }
    {
      // the order: the first reason wins
      ForgeRouteInput in = allPass();
      in.layer.sink = false, in.insideGamescope = true, in.hdrWanted = true, in.viewerShowsGame = false;
      require(forgeRoute(in).why == ForgeWhy::OldLayer, "the layer is looked at before the rest");
      in.layer.sink = true;
      require(forgeRoute(in).why == ForgeWhy::Gamescope, "then gamescope");
      in.insideGamescope = false;
      require(forgeRoute(in).why == ForgeWhy::Hdr, "then HDR");
    }
    {
      // with two GPUs, the one-GPU rules do not unblock anything by themselves
      ForgeRouteInput in = allPass();
      in.nfOffloadWithoutGpu = true;
      require(forgeRoute(in).allowed, "rule c says nothing on the two-GPU route (the card is the monitor's)");
    }

    // one GPU: exactly the old rules c, d and e, and never the sink
    for (int mask = 0; mask < 8; mask++) {
      ForgeRouteInput in;
      in.nfOffloadWithoutGpu = mask & 1, in.otherTargetOneCard = mask & 2, in.viewerStageOnOther = mask & 4;
      in.layer.known = in.layer.sink = true;   // a sink-capable layer changes nothing here
      const ForgeRoute r = forgeRoute(in);
      const bool old = !(mask != 0);
      require(r.allowed == old && !r.sink && r.why == (old ? ForgeWhy::OneCardOk : ForgeWhy::OneCardBlocked),
              "one GPU, rules " + std::to_string(mask) + ": as before");
    }

    // our bridge on the sink route: armed as for any game drawn on another card (the sink route needs two cards, outside
    // gamescope and without a generator in the game), idle while Neural Forge's frames are the viewer's source
    {
      directarm::In in;
      in.cards = 2, in.desktopCard = "0000:02:00.0", in.gameCard = "0000:01:00.0";
      require(forgeRoute(allPass()).sink && directarm::decide(in).arm && directarm::decide(in).why == directarm::Why::Arm,
              "the sink route's game: the bridge armed, the fallback when Neural Forge's frames do not come");
      in.userSaid = "0";
      require(!directarm::decide(in).arm && directarm::decide(in).why == directarm::Why::UserSaid, "the user's line still rules");
    }

    // the environment
    {
      const auto find = [](const std::vector<forgesink::EnvOp> &ops, const std::string &name) -> const forgesink::EnvOp * {
        for (const auto &op : ops)
          if (op.name == name) return &op;
        return nullptr;
      };
      const auto sink = forgesink::launchEnvironment(forgeRoute(allPass()), "/tmp/spatialhub-forge-1000/viewer.sock", "10de:2c02@0000:02:00.0");
      require(sink.size() == 5, "the sink route sets five variables");
      require(find(sink, "NEURAL_FORGE_OFFLOAD_GPU")->set && find(sink, "NEURAL_FORGE_OFFLOAD_GPU")->value == "10de:2c02@0000:02:00.0",
              "the model on the monitor's card");
      require(find(sink, "NEURAL_FORGE_OFFLOAD_TRIAL")->value == "off", "its trial off: it keeps that card");
      require(find(sink, "NEURAL_FORGE_SECOND_GPU_SINK")->value == "/tmp/spatialhub-forge-1000/viewer.sock", "the viewer's socket");
      require(find(sink, "SPATIALHUB_PRESENT_MAP")->value == "1" && find(sink, "SPATIALHUB_DEPTH_SLOTS")->value == "8",
              "the layer's present map and an 8-slot depth ring");
      ForgeRouteInput no = allPass();
      no.hdrWanted = true;
      const auto blockedOps = forgesink::launchEnvironment(forgeRoute(no), "/x", "y");
      require(blockedOps.size() == 5, "blocked: the same five");
      for (const auto &op : blockedOps) require(!op.set, "blocked: " + op.name + " taken out");
      ForgeRouteInput one;
      const auto oneOps = forgesink::launchEnvironment(forgeRoute(one), "/x", "y");
      require(oneOps.size() == 1 && oneOps[0].name == "NEURAL_FORGE_SECOND_GPU_SINK" && !oneOps[0].set,
              "one GPU: only the sink variable goes, the user's offload variables stay");
      // once Neural Forge's place in the game is settled: the sink route's five only with it in the game
      const auto in = forgesink::settledEnvironment(forgeRoute(allPass()), true, "/s", "g");
      require(in.size() == 5 && find(in, "SPATIALHUB_PRESENT_MAP")->set && find(in, "NEURAL_FORGE_SECOND_GPU_SINK")->value == "/s",
              "sink route, Neural Forge in the game: the five go in");
      const auto out = forgesink::settledEnvironment(forgeRoute(allPass()), false, "/s", "g");
      require(out.size() == 5, "sink route without Neural Forge in the game: the same five");
      for (const auto &op : out) require(!op.set, "sink route without Neural Forge: " + op.name + " taken out");
      const auto blockedSettled = forgesink::settledEnvironment(forgeRoute(no), true, "/x", "y");
      require(blockedSettled.size() == 5 && !find(blockedSettled, "SPATIALHUB_DEPTH_SLOTS")->set, "blocked: out whatever was decided");
      const auto oneSettled = forgesink::settledEnvironment(forgeRoute(one), false, "/x", "y");
      require(oneSettled.size() == 1 && !oneSettled[0].set, "one GPU: only the sink variable, as before");
    }

    std::printf("PASS forge route (%d checks)\n", checks);
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "FAIL: %s\n", e.what());
    return 1;
  }
}
