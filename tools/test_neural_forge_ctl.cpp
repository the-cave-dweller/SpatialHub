// CPU-only check of what the Efectos menu reads from and sends to Neural Forge (src/neural_forge_ctl.h), with a stand-in
// command line and a temporary home: Neural Forge itself is not run and the user's settings are not touched.
//   tools/test_neural_forge_ctl.sh
// And against the real command line, where it is installed, in a home and a channel of the test's own (NFCTL_REAL=1):
//   tools/test_neural_forge_real.sh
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

    // (2.6.25) a game is there while its frame counter moves: a closed game's values stay in the channel
    {
      nfctl::Pulse pulse;
      require(!pulse.look("1200", 10.0, 6.0), "the first look cannot tell");
      require(!pulse.look("1200", 12.0, 6.0), "a counter that stands still: nobody is writing");
      require(pulse.look("1310", 14.0, 6.0) && pulse.look("1310", 19.0, 6.0), "it moved: a game is there, for a while after too");
      require(!pulse.look("1310", 21.0, 6.0), "and no more once it has stood still for the window");
      require(pulse.look("0", 23.0, 6.0), "a counter that starts again is a game too");
    }
    // where the model acts, from Neural Forge's status as its command line prints it (4.7.0)
    const auto told = [](const char *state, const char *reason, const char *settings, bool alive = true) {
      nfctl::Status s = nfctl::parseStatus(std::string("# live status\nserver_state=5 (stopped)\nlayer_frames=5120\npreupscale_state=") + state +
                                           "\npreupscale_reason=" + reason + "\nlayer_reason=\nsecond_gpu_present=0\nsecond_gpu_present_line=\n"
                                           "# settings (neural_forge_protocol::ShmHeader::persisted_settings)\n" + settings);
      s.alive = alive;
      return s;
    };
    using nfctl::Acting;
    require(nfctl::nowOf(told("2 (holding before the upscaler)", "", "enabled=1\nplacement=1\n", false)).acting == Acting::NoGame &&
                nfctl::nowOf(nfctl::Status()).acting == Acting::NoGame, "a closed game's values are not «now»");
    require(nfctl::nowOf(told("2 (holding before the upscaler)", "", "enabled=1\nplacement=0\n")).acting == Acting::BeforeDlss &&
                nfctl::nowOf(told("3 (holding after DLSS)", "", "enabled=1\nplacement=0\n")).acting == Acting::AfterDlss &&
                nfctl::nowOf(told("4 (holding before the upscaler and after DLSS)", "", "enabled=1\nplacement=0\n")).acting == Acting::BeforeAndAfter &&
                nfctl::nowOf(told("0 (off)", "", "enabled=1\nplacement=0\n")).acting == Acting::FinishedFrame &&
                nfctl::nowOf(told("1 (waiting for DLSS input)", "", "enabled=1\nplacement=1\n")).acting == Acting::FinishedFrame &&
                nfctl::nowOf(told("5 (DLSS input identified, not holding)", "why", "enabled=1\nplacement=1\n")).acting == Acting::FinishedFrame &&
                nfctl::nowOf(told("6 (paused with DLSS (a menu or loading screen); the model resumes with it)", "", "enabled=1\nplacement=1\n")).acting == Acting::Paused &&
                nfctl::nowOf(told("7 (off: this game uses DLSS but isn't on the Neural Forge Proton)", "", "enabled=1\nplacement=1\n")).acting == Acting::NoWrapper &&
                nfctl::nowOf(told("7 (off: this game uses DLSS but isn't on the Neural Forge Proton)", "", "enabled=1\nplacement=3\n")).acting == Acting::FinishedFrame &&
                nfctl::nowOf(told("2 (holding before the upscaler)", "", "enabled=0\nplacement=1\n")).acting == Acting::Off,
            "each state of its, to where the model acts");
    {
      const nfctl::Now now = nfctl::nowOf(told("5 (DLSS input identified, not holding)", "the colour input lacks the usage this mode needs", "enabled=1\nplacement=2\n"));
      require(now.placement == 2 && now.words == "the colour input lacks the usage this mode needs" && now.secondCard.empty(), "its Placement and its own words");
      nfctl::Status s = told("0 (off)", "", "enabled=1\nplacement=3\n");
      s.live["layer_reason"] = "second GPU: not used: the game's GPU is faster (18.6 ms vs 22.8 ms a frame)";
      s.live["second_gpu_present_line"] = "second GPU does not show the frames: Placement is not Finished frame for every pass";
      const nfctl::Now second = nfctl::nowOf(s);
      require(second.words.find("the game's GPU is faster") != std::string::npos && second.secondCard.find("does not show") != std::string::npos,
              "the layer's sentence first, and the second card's own line");
      require(nfctl::nowOf(told("2 (holding before the upscaler)", "", "enabled=1\n")).placement == -1, "a status without the Placement: not said");
    }
    // what runs against what the page has chosen
    {
      const auto vs = [&](int chosen, const char *state, const char *settings, bool alive = true) {
        return nfctl::against(chosen, nfctl::nowOf(told(state, "", settings, alive)));
      };
      nfctl::Against a = vs(2, "2 (holding before the upscaler)", "enabled=1\nplacement=1\n", false);
      require(!a.otherSettings && !a.resolved && !a.moved && a.placement == 2, "no game: nothing to say against the choice");
      a = vs(1, "2 (holding before the upscaler)", "enabled=1\nplacement=1\n");
      require(!a.otherSettings && !a.resolved && !a.moved, "it acts where it was chosen: nothing to say");
      a = vs(2, "2 (holding before the upscaler)", "enabled=1\nplacement=1\n");
      require(a.otherSettings && a.placement == 1 && !a.moved && !a.resolved, "the game that runs has another Placement than the page: its own settings");
      a = vs(0, "3 (holding after DLSS)", "enabled=1\nplacement=0\n");
      require(!a.otherSettings && a.resolved && !a.moved, "Auto, and where it landed");
      a = vs(0, "0 (off)", "enabled=1\nplacement=0\n");
      require(a.resolved && !a.moved, "Auto on the finished frame, in a game without DLSS");
      a = vs(1, "0 (off)", "enabled=1\nplacement=1\n");
      require(a.moved && !a.resolved && !a.otherSettings, "before DLSS chosen, the finished frame used (Ray Reconstruction, or no hold)");
      a = vs(2, "2 (holding before the upscaler)", "enabled=1\nplacement=2\n");
      require(a.moved, "after DLSS chosen where the output cannot be held: it acts where Auto would");
      a = vs(3, "0 (off)", "enabled=1\nplacement=3\n");
      require(!a.moved && !a.resolved, "the finished frame, as chosen");
      a = vs(1, "4 (holding before the upscaler and after DLSS)", "enabled=1\nplacement=1\n");
      require(!a.moved, "passes on both sides have placements of their own");
      a = vs(1, "6 (paused with DLSS (a menu or loading screen); the model resumes with it)", "enabled=1\nplacement=1\n");
      require(!a.moved && !a.resolved, "paused: it acts nowhere, and nothing was moved");
      a = vs(1, "2 (holding before the upscaler)", "enabled=1\n");
      require(!a.otherSettings && a.placement == 1, "a status that does not say its Placement: the page's is taken");
    }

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
      // the stand-in's frame counter moves at each look, as a running game's does
      require(!now.alive && nfctl::nowOf(now).acting == nfctl::Acting::NoGame, "one look does not say a game is there");
      const nfctl::Status next = nfctl::status(0.0);
      require(next.alive && nfctl::nowOf(next).acting == nfctl::Acting::BeforeDlss && nfctl::nowOf(next).placement == 1, "a second one does: a game, before DLSS");
      require(setenv("ODYSSEYVK_NEURAL_FORGE_CLI", "-", 1) == 0 && nfctl::cli().empty() && !nfctl::set("", "enabled", "1", &why) &&
                  !nfctl::status(0.0).channel, "not installed: nothing runs");
    }
    // Neural Forge's own command line, in a home and a channel of this test's (tools/test_neural_forge_real.sh): what the menu
    // sends is taken, what it writes is read back, and its status has the fields nowOf() reads. No game runs: nothing is «now»
    if (std::getenv("NFCTL_REAL")) {
      std::string why;
      require(nfctl::set("", "placement", "upscaled", &why), "placement for all games: " + why);
      require(nfctl::saved("").value("placement") == "2", "its config.ini says after DLSS: " + nfctl::saved("").value("placement"));
      require(nfctl::set("", "second_gpu_present", "1", &why), "the second card shows the frame, for all: " + why);
      require(nfctl::secondPresentOn(nfctl::saved("").value("second_gpu_present")), "and its config.ini says so");
      require(!nfctl::set("", "second_gpu_present", "2", &why) && why.find("second_gpu_present") != std::string::npos, "it refuses 2 in its own words: " + why);
      require(nfctl::set("1091500", "placement", "present", &why), "a game's own placement: " + why);
      require(nfctl::set("1091500", "second_gpu_present", "0", &why), "and its own second card setting: " + why);
      const nfctl::Saved game = nfctl::saved("1091500");
      require(game.own("placement") && game.value("placement") == "3" && game.own("second_gpu_present") && !nfctl::secondPresentOn(game.value("second_gpu_present")),
              "its games.ini has both as the game's own");
      require(nfctl::saved("").value("placement") == "2" && nfctl::secondPresentOn(nfctl::saved("").value("second_gpu_present")), "and everybody's is untouched");
      const nfctl::Status first = nfctl::status(0.0), second = nfctl::status(0.0);
      for (const char *field : {"layer_frames", "preupscale_state", "preupscale_reason", "layer_reason", "second_gpu_present_line"})
        require(second.live.count(field) == 1, std::string("its status has the live field ") + field);
      for (const char *field : {"placement", "enabled", "second_gpu_present"})
        require(second.settings.count(field) == 1, std::string("its status has the setting ") + field);
      require(first.channel && second.channel && !second.alive && nfctl::nowOf(second).acting == nfctl::Acting::NoGame,
              "a channel only the command line opened: no game is there");
      require(nfctl::placementOf(second.settings.at("placement")) == 2 && nfctl::word(second.live.at("preupscale_state")) == "0",
              "the channel holds everybody's Placement, and nothing is held");
      const nfctl::Against vs = nfctl::against(1, nfctl::nowOf(second));
      require(!vs.otherSettings && !vs.moved && !vs.resolved, "and without a game nothing is said against the page's choice");
      if (const char *layer = std::getenv("NFCTL_REAL_LAYER")) {
        const launchdecision::NfLayer l = nfctl::layerIn(nfctl::fileText(layer));
        require(l.known && l.offload, std::string("the installed layer is Neural Forge's and has a second card: ") + layer);
        std::printf("installed layer: after DLSS too %d · trial %d · pacing %d · the second card shows the frame %d\n", l.afterDlss, l.trial, l.pacing, l.secondPresent);
        // the command line and the layer are one build: a setting the layer has is one the command line takes
        require(l.secondPresent, "this layer has no second_gpu_present, yet its command line took it");
      }
      std::puts("PASS neural forge control, against the real command line");
      return 0;
    }
    std::puts("PASS neural forge control");
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "FAIL: %s\n", e.what());
    return 1;
  }
}
