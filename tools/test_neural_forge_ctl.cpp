// CPU-only check of what the Efectos menu reads from and sends to Neural Forge (src/neural_forge_ctl.h), with a stand-in
// command line and a temporary home: Neural Forge itself is not run and the user's settings are not touched.
//   tools/test_neural_forge_ctl.sh
#include "../src/neural_forge_ctl.h"

#include <cstdio>
#include <stdexcept>

namespace {
void require(bool ok, const std::string &message) {
  if (!ok) throw std::runtime_error(message);
}
} // namespace

int main() {
  try {
    const nfctl::Values all = nfctl::parseSaved("binaries=\nshm=\nset_placement=0\n set_intensity = 1.3 \nset_=x\ntarget_exe_1=a.exe\n");
    require(all.size() == 2 && all.at("placement") == "0" && all.at("intensity") == "1.3", "only the set_ lines are settings");
    const std::string games = "[1091500]\nset_placement=3\nset_compare_mode=2\n\n[730390]\nset_enabled=0\n";
    const nfctl::Values own = nfctl::parseGame(games, "1091500");
    require(own.size() == 2 && own.at("placement") == "3" && nfctl::parseGame(games, "730390").at("enabled") == "0" &&
                nfctl::parseGame(games, "7").empty() && nfctl::parseGame(games, "").empty(), "a game's own section");
    require(nfctl::effective(all, own, "placement") == "3" && nfctl::effective(all, {}, "placement") == "0" &&
                nfctl::effective(all, own, "intensity") == "1.3" && nfctl::effective(all, own, "compare_split") == "0.5" &&
                nfctl::effective(all, own, "unknown").empty(), "own, then everybody's, then the default");

    const nfctl::Status none = nfctl::parseStatus("no channel at /tmp/neural-forge-1000/shm.bin: no game and no window has opened it\n");
    require(!none.channel && none.live.empty() && none.settings.empty(), "no channel, no lines");
    const nfctl::Status live = nfctl::parseStatus(
        "# live status\nserver_state=5 (stopped)\npreupscale_state=2 (holding before the upscaler)\npreupscale_reason=\n"
        "layer_reason=second GPU: the model runs on X before DLSS, its edit applied one frame later\n"
        "# settings (neural_forge_protocol::ShmHeader::persisted_settings)\nenabled=1\nplacement=1\ncompare_split=0.5\n");
    require(live.channel && live.live.size() == 4 && live.settings.size() == 3 && nfctl::word(live.live.at("preupscale_state")) == "2" &&
                live.live.at("layer_reason").find("one frame later") != std::string::npos && live.live.at("preupscale_reason").empty() &&
                live.settings.at("placement") == "1" && !live.live.count("placement"), "live fields and settings apart");

    require(std::string(nfctl::placementWord(1)) == "before" && std::string(nfctl::placementWord(2)) == "upscaled" &&
                std::string(nfctl::placementWord(3)) == "present" && std::string(nfctl::placementWord(9)) == "auto" &&
                nfctl::placementOf("3") == 3 && nfctl::placementOf("upscaled") == 2 && nfctl::placementOf("x") == 0, "placements");
    require(nfctl::strengthOf(1, 1, 1, -1) == 2 && nfctl::strengthOf(1.3f, 1.25f, 1.45f, 1.2f) == 3 &&
                nfctl::strengthOf(1, 0.3f, 0.7f, 0.5f) == 4 && nfctl::strengthOf(1, 1, 1, 0.5f) == -1, "strength presets");
    require(nfctl::scaleOf(0.667f) == 1 && nfctl::scaleOf(0.333f) == 4 && nfctl::scaleOf(0.9f) == -1, "model resolutions");
    require(nfctl::decimal(0.5f) == "0.5" && nfctl::decimal(1.0f) == "1" && nfctl::decimal(0.667f) == "0.667" &&
                nfctl::decimal(-1.0f) == "-1" && nfctl::decimal(1.45f) == "1.45", "numbers as Neural Forge takes them");
    require(nfctl::setArgs("", "placement", "before") == std::vector<std::string>({"shmctl", "set", "placement", "before"}) &&
                nfctl::setArgs("730390", "enabled", "0") ==
                    std::vector<std::string>({"game-settings", "set", "730390", "enabled", "0"}), "everybody's, or a game's own");
    require(nfctl::quoted("it's") == "'it'\\''s'", "quoting");

    // the stand-in command line of the script: it notes what it was asked and refuses a bad value in its own words
    if (std::getenv("NFCTL_FIXTURE")) {
      std::string why;
      require(nfctl::set("", "placement", "before", &why) && why.empty(), "a change for all games");
      require(nfctl::set("1091500", "compare_mode", "1"), "a game's own change");
      require(!nfctl::set("", "placement", "nonsense", &why) &&
                  why == "shmctl set: placement takes one of auto, before, upscaled, present, got \"nonsense\"", "its refusal, in its words: " + why);
      const std::string asked = nfctl::fileText(std::string(std::getenv("NFCTL_FIXTURE")));
      require(asked == "shmctl set placement before\ngame-settings set 1091500 compare_mode 1\nshmctl set placement nonsense\n",
              "what reached the command line: " + asked);
      const nfctl::Saved saved = nfctl::saved("1091500");
      require(saved.value("placement") == "1" && saved.value("compare_mode") == "1" && saved.own("compare_mode") && !saved.own("placement"),
              "what its files say afterwards");
      const nfctl::Status now = nfctl::status(0.0);
      require(now.channel && nfctl::word(now.live.at("preupscale_state")) == "2", "its status, parsed");
      require(setenv("ODYSSEYVK_NEURAL_FORGE_CLI", "-", 1) == 0 && nfctl::cli().empty() && !nfctl::set("", "enabled", "1", &why) &&
                  !nfctl::status(0.0).channel, "not installed: nothing runs");
    }
    std::puts("PASS neural forge control");
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "FAIL: %s\n", e.what());
    return 1;
  }
}
