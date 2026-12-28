// CPU-only check of the live switch on Neural Forge's two-GPU route (src/neural_switch.h): to Neural Forge, second_gpu_present
// and the finished-frame placement go first, then the usual order up to its model on, and only then `frames = forge`; back to
// ours, `frames = ours` goes first. Also canSwitchLive on that route and the watcher's sentence. Run by
// tools/test_neural_switch_sink.sh, which provides the stand-in command line, game process and plugin status.
#include "../src/neural_switch.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
int checks = 0;
void require(bool ok, const std::string &message) {
  checks++;
  if (!ok) throw std::runtime_error(message);
}
std::string env(const char *name) {
  const char *v = std::getenv(name);
  return v ? v : "";
}
std::vector<std::string> lines(const std::string &path) {
  std::ifstream f(path);
  std::vector<std::string> out;
  for (std::string l; std::getline(f, l);) out.push_back(l);
  return out;
}
void gameProcess(bool sink) {
  std::ofstream f(env("SPATIALHUB_NEURAL_GAME_PROC") + "/environ", std::ios::binary | std::ios::trunc);
  for (std::string v : {"NEURAL_FORGE_ENABLE=1", "ODYSSEYVK=1", "SPATIALHUB_NEURAL=1", "SPATIALHUB_NEURAL_SWITCH=1"}) f << v << '\0';
  if (sink) f << "NEURAL_FORGE_SECOND_GPU_SINK=" << env("SPATIALHUB_FORGE_SINK_SOCKET") << '\0';
}
void pluginStatus() {
  std::ofstream f(env("SPATIALHUB_NEURAL_STATE") + "/neural-status-4242", std::ios::trunc);
  f << "pid = 4242\napp = 1091500\nholding = 0\nenabled = 0\n";
}
std::string switchFile() {
  std::ifstream f(neuralswitch::switchPath());
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}
// the index of the first fixture line that contains `what`, from `from` on; -1 when none
int find(const std::vector<std::string> &asked, const std::string &what, int from = 0) {
  for (int i = from; i < (int)asked.size(); i++)
    if (asked[i].find(what) != std::string::npos) return i;
  return -1;
}
}  // namespace

int main() {
  try {
    const std::string fixture = env("NFCTL_FIXTURE");
    // to Neural Forge on the two-GPU route
    gameProcess(true);
    pluginStatus();
    neuralswitch::Plugin p = neuralswitch::pluginOf("1091500");
    require(p.found && p.pid == 4242, "the stand-in game's plugin");
    require(neuralswitch::loadedIn(p.pid).sink && neuralswitch::canSwitchLive(p, true), "armed for the sink: switchable live on two GPUs");
    neuralswitch::Done d = neuralswitch::toForge(p, 2.0);
    require(d.ok, "to Neural Forge: " + d.why);
    std::vector<std::string> asked = lines(fixture);
    const int present = find(asked, "second_gpu_present 1"), placement = find(asked, "placement present"), on = find(asked, "enabled 1");
    require(present >= 0 && placement > present && on > placement, "second_gpu_present, then placement, then the model on");
    for (int i : {present, placement, on}) require(asked[i].find("[frames=forge]") == std::string::npos, "frames = forge not yet: " + asked[i]);
    require(switchFile().find("frames = forge") != std::string::npos && switchFile().find("active = forge") != std::string::npos,
            "frames = forge is written last");
    require(neuralswitch::framesFor(4242) == neuralswitch::Frames::Forge, "the viewer reads Neural Forge's frames");

    // back to ours: frames = ours before Neural Forge is told anything
    std::ofstream(fixture, std::ios::trunc).close();
    pluginStatus();
    p = neuralswitch::pluginOf("1091500");
    d = neuralswitch::toOurs(p, 2.0);
    require(d.ok, "to ours: " + d.why);
    asked = lines(fixture);
    const int off = find(asked, "enabled 0");
    require(off == 0 && asked[off].find("[frames=ours]") != std::string::npos, "frames = ours before Neural Forge's model goes off");
    require(switchFile().find("active = ours") != std::string::npos && neuralswitch::framesFor(4242) == neuralswitch::Frames::Ours, "ours acts");

    // without the sink: nothing of the two-GPU route
    std::ofstream(fixture, std::ios::trunc).close();
    gameProcess(false);
    pluginStatus();
    p = neuralswitch::pluginOf("1091500");
    require(!neuralswitch::canSwitchLive(p, true) && neuralswitch::canSwitchLive(p, false), "a game not armed: not on two GPUs");
    d = neuralswitch::toForge(p, 2.0);
    require(d.ok, "to Neural Forge with one GPU: " + d.why);
    asked = lines(fixture);
    require(find(asked, "second_gpu_present") < 0 && find(asked, "placement") < 0, "one GPU: no route settings");
    require(neuralswitch::framesFor(4242) == neuralswitch::Frames::Ours, "one GPU: the frames stay ours");

    // the watcher's sentence
    std::string why;
    require(neuralswitch::secondCardRefused("second GPU does not show the frames: the swapchain is sRGB", &why) && why == "the swapchain is sRGB",
            "a refusal and its words");
    require(!neuralswitch::secondCardRefused("second GPU shows the frames on RTX 5080") && !neuralswitch::secondCardRefused(""), "no refusal");

    std::printf("PASS neural switch on the two-GPU route (%d checks)\n", checks);
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "FAIL: %s\n", e.what());
    return 1;
  }
}
