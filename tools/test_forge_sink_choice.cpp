// CPU-only check of where the viewer takes a game's frames from (src/forge_sink_choice.h), of how a running game says it is
// armed for Neural Forge's finished frames (src/neural_in_game.h, Loaded::sink) and of the switch file's `frames` line
// (src/neural_switch.h, framesIn). Nothing runs; no socket.
//   c++ -std=c++17 -O1 -Wall -Wextra -Isrc tools/test_forge_sink_choice.cpp src/util.cpp -o /tmp/test_forge_sink_choice && /tmp/test_forge_sink_choice
#include "../src/forge_sink_choice.h"
#include "../src/neural_switch.h"

#include <cstdio>
#include <stdexcept>
#include <string>

using namespace forgesink;

namespace {
int checks = 0;
void require(bool ok, const std::string &message) {
  checks++;
  if (!ok) throw std::runtime_error(message);
}
std::string env(std::initializer_list<const char *> vars) {
  std::string e;
  for (const char *v : vars) e += std::string(v) + '\0';
  return e;
}
ChoiceIn in(bool armed, bool both, bool framesForge, bool flowing, double since, bool direct, bool gaveUp = false) {
  ChoiceIn c;
  c.armed = armed, c.both = both, c.framesForge = framesForge, c.sinkFlowing = flowing, c.secondsSinceWanted = since, c.directRegionOpen = direct;
  c.gaveUp = gaveUp;
  return c;
}
}  // namespace

int main() {
  try {
    // the choice
    require(chooseGameFrames(in(false, false, false, false, 0, false)) == GameFrames::Window, "nothing armed, no region: the window");
    require(chooseGameFrames(in(false, false, false, false, 0, true)) == GameFrames::Direct, "not armed, region open: our bridge");
    require(chooseGameFrames(in(true, false, false, true, 9, true)) == GameFrames::ForgeSink, "armed and flowing");
    require(chooseGameFrames(in(true, false, false, false, 1.0, true)) == GameFrames::ForgeSink, "armed, within the grace");
    require(chooseGameFrames(in(true, false, false, false, 30.0, true)) == GameFrames::ForgeSink,
            "armed with the bridge's region, not flowing but not given up (the game did not present): still Neural Forge's");
    require(chooseGameFrames(in(true, false, false, false, 30.0, true, true)) == GameFrames::Direct,
            "armed, given up: our bridge, not the window across cards");
    require(chooseGameFrames(in(true, false, false, true, 30.0, true, true)) == GameFrames::Direct,
            "given up: a frame Neural Forge offers meanwhile (the window's first frame) does not bring it back");
    require(chooseGameFrames(in(true, false, false, false, 3.0, false)) == GameFrames::Window, "no region, not flowing after 3 s: the window");
    require(chooseGameFrames(in(true, false, false, true, 30.0, false, true)) == GameFrames::ForgeSink, "no region: flowing again is taken up");
    require(chooseGameFrames(in(true, true, false, true, 9, true)) == GameFrames::Direct, "both, ours chosen: our bridge");
    require(chooseGameFrames(in(true, true, false, false, 0, false)) == GameFrames::Window, "both, ours chosen, no region: the window");
    require(chooseGameFrames(in(true, true, true, true, 9, true)) == GameFrames::ForgeSink, "both, Neural Forge chosen");
    require(chooseGameFrames(in(true, true, true, false, 5, true, true)) == GameFrames::Direct, "both, Neural Forge chosen but silent: our bridge");
    require(chooseGameFrames(in(true, true, true, false, 5, false)) == GameFrames::Window, "both, Neural Forge silent, no region: the window");

    // giving up on Neural Forge's frames: only presents count
    {
      Stall s;
      double t = 0.0;
      for (int k = 0; k < 400; k++) s.step(t += 0.016, true, false, false);
      require(!s.gaveUp() && s.seconds() == 0.0,
              "a game that does not present yet, or whose presents the bridge still holds (6 s): nothing counted, Neural Forge kept");
      for (int k = 0; k < 150; k++) s.step(t += 0.016, true, false, true);
      require(!s.gaveUp() && s.seconds() > 2.0, "presenting for 2.4 s without frames: not yet");
      s.step(t += 0.016, true, true, true);
      require(s.seconds() == 0.0 && !s.gaveUp(), "a frame flows: the count starts again");
      for (int k = 0; k < 250; k++) s.step(t += 0.016, true, false, true);
      require(!s.gaveUp(), "4 s presenting without frames: not yet");
      for (int k = 0; k < 70; k++) s.step(t += 0.016, true, false, true);
      require(s.gaveUp(), "5 s presenting down to Neural Forge without frames: given up");
      s.step(t += 0.016, true, true, true);
      require(s.gaveUp(), "kept given up when a frame comes (the bridge sends Neural Forge only the window's first frame)");
      s.step(t += 0.016, false, false, true);
      require(!s.gaveUp() && s.seconds() == 0.0, "not wanted (ours chosen): forgotten, for the next switch to Neural Forge");
      s.step(t += 0.016, true, false, true);
      s.step(t += 30.0, true, false, true);
      require(!s.gaveUp() && s.seconds() <= 0.5, "a long gap between turns counts at most half a second");
      s.step(t - 100.0, true, false, true);
      require(!s.gaveUp(), "a clock that goes back counts nothing");
    }
    require(forgeWanted(in(true, false, false, false, 0, false)) && !forgeWanted(in(true, true, false, false, 0, false)) &&
                !forgeWanted(in(false, false, true, false, 0, false)),
            "forgeWanted");
    require(std::string(name(GameFrames::ForgeSink)) == "forge-sink", "names");

    // the game's window: no hand-over while Neural Forge's sink holds the game
    require(forgeHoldsGame(GameFrames::ForgeSink, true), "Neural Forge's frames, connected: the viewer stays");
    require(!forgeHoldsGame(GameFrames::ForgeSink, false), "not connected: its window is the game's own");
    require(!forgeHoldsGame(GameFrames::Direct, true) && !forgeHoldsGame(GameFrames::Window, true),
            "our bridge or the window: the screen can be handed over, the game goes back to its window");
    require(keepWhenHidden(true, 120.0), "not shown for two minutes, Neural Forge still connected: kept, paused");
    require(keepWhenHidden(false, 4.0) && !keepWhenHidden(false, 6.0), "not connected: the listener goes after 5 s");
    require(!keepWhenHidden(false, -1.0), "a clock that went back: not kept for that");

    // what a running game says
    const std::string sock = "/tmp/spatialhub-forge-1000/viewer.sock";
    auto loaded = [&](const std::string &e) { return neuralingame::loadedFrom(e, std::string(), false, sock); };
    neuralingame::Loaded l = loaded(env({"NEURAL_FORGE_ENABLE=1", "NEURAL_FORGE_SECOND_GPU_SINK=/tmp/spatialhub-forge-1000/viewer.sock"}));
    require(l.known && l.forge && l.sink && !l.both, "armed for the sink");
    l = loaded(env({"NEURAL_FORGE_ENABLE=1"}));
    require(l.forge && !l.sink, "Neural Forge without the sink");
    l = loaded(env({"NEURAL_FORGE_ENABLE=1", "NEURAL_FORGE_SECOND_GPU_SINK=/tmp/neural-forge-1000/viewer.sock"}));
    require(l.forge && !l.sink, "a sink elsewhere is not ours");
    l = loaded(env({"NEURAL_FORGE_SECOND_GPU_SINK=/tmp/spatialhub-forge-1000/viewer.sock"}));
    require(!l.forge && !l.sink, "no Neural Forge, no sink");
    l = loaded(env({"NEURAL_FORGE_ENABLE=1", "NEURAL_FORGE_DISABLE=1", "NEURAL_FORGE_SECOND_GPU_SINK=/tmp/spatialhub-forge-1000/viewer.sock"}));
    require(!l.sink, "Neural Forge disabled");
    l = loaded(env({"NEURAL_FORGE_ENABLE=1", "NEURAL_FORGE_SECOND_GPU_SINK=/tmp/spatialhub-forge-1000/viewer.sock", "ODYSSEYVK=1",
                    "SPATIALHUB_NEURAL=1", "SPATIALHUB_NEURAL_SWITCH=1"}));
    require(l.both && l.sink, "both renderers and the sink");
    l = loaded(env({"NEURAL_FORGE_ENABLE=1", "NEURAL_FORGE_SECOND_GPU_SINK="}));
    require(!l.sink, "an empty value");
    std::string v;
    require(neuralingame::variableValue(env({"A=1", "AB=2", "B=x=y"}), "B", v) && v == "x=y", "variableValue takes the first '='");
    require(!neuralingame::variableValue(env({"AB=2"}), "A", v), "a prefix is not the name");

    // the switch file's frames line
    require(neuralswitch::framesIn("pid = 42\nactive = forge\nframes = forge\n", 42) == neuralswitch::Frames::Forge, "frames = forge");
    require(neuralswitch::framesIn("pid = 42\nactive = ours\nframes = ours\n", 42) == neuralswitch::Frames::Ours, "frames = ours");
    require(neuralswitch::framesIn("pid = 42\nactive = forge\nframes = forge\n", 43) == neuralswitch::Frames::Unknown, "another process");
    require(neuralswitch::framesIn("pid = 42\nactive = forge\n", 42) == neuralswitch::Frames::Forge, "no frames line: the active one");
    require(neuralswitch::framesIn("pid = 42\nactive = ours\nframes = forge\n", 42) == neuralswitch::Frames::Forge, "frames rules over active");
    require(neuralswitch::framesIn("", 42) == neuralswitch::Frames::Unknown && neuralswitch::framesIn("pid = 0\n", 0) == neuralswitch::Frames::Unknown,
            "nothing named");

    std::printf("PASS forge sink choice (%d checks)\n", checks);
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "FAIL: %s\n", e.what());
    return 1;
  }
}
