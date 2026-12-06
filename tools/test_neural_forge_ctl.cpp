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
    // (2.7.0) Neural Forge paints its compare only where it pastes its edit over the presented frame (measured in Raji: the header)
    {
      const auto composing = [](const char *state, const char *up) {
        nfctl::Status s = nfctl::parseStatus(std::string("# live status\nlayer_frames=5120\npreupscale_state=") + state + "\n" + up + "# settings\nenabled=1\nplacement=3\n");
        s.alive = true;
        return nfctl::nowOf(s);
      };
      require(!nfctl::comparePaints(composing("2 (holding before the upscaler)", "layer_composition_up=0\n")) &&
                  !nfctl::comparePaints(composing("3 (holding after DLSS)", "layer_composition_up=0\n")),
              "a hold before or after DLSS: no compare to see");
      require(nfctl::comparePaints(composing("0 (off)", "layer_composition_up=1\n")) && nfctl::comparePaints(composing("0 (off)", "")),
              "the finished frame, composing (or a status that does not say): its compare is painted");
      require(!nfctl::comparePaints(composing("5 (DLSS input identified, not holding)", "layer_composition_up=0\n")) && !nfctl::comparePaints(nfctl::Now()),
              "the finished frame chosen where the layer does not compose (a 10-bit SDR swapchain), or no game: nothing painted");
      require(nfctl::linePlace(0.4f) == "0.4" && nfctl::linePlace(0.6251f) == "0.625" && nfctl::linePlace(7.0f) == "1" && nfctl::linePlace(-1.0f) == "0",
              "the line's place as it is sent, in half hundredths");
    }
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
      // (2.6.31) the switch and the Placement, for all games and as a game's own, and the game that runs
      const std::string log = std::getenv("NFCTL_FIXTURE"), scope = std::getenv("NFCTL_SCOPE");
      const auto sent = [&] {
        const std::string all = nfctl::fileText(log);
        std::ofstream(log, std::ios::trunc);
        return all;
      };
      const auto channel = [&](const char *name) {
        const nfctl::Status s = nfctl::status(0.0);
        const auto it = s.settings.find(name);
        return it == s.settings.end() ? std::string() : it->second;
      };
      sent();
      nfctl::Done done = nfctl::change("", "enabled", "0", false);
      require(done.ok && !done.live && !done.liveOnly && sent() == "shmctl set enabled 0\n" && nfctl::saved("").value("enabled") == "0" && channel("enabled") == "0",
              "the switch off for all games: one order, saved and in the channel");
      done = nfctl::change("", "enabled", "1", true);
      require(done.ok && done.live && sent() == "shmctl set enabled 1\n" && nfctl::saved("").value("enabled") == "1", "and on again, with a game running: live");
      done = nfctl::change("", "placement", "upscaled", true);
      require(done.ok && nfctl::placementOf(nfctl::saved("").value("placement")) == 2 && nfctl::placementOf(channel("placement")) == 2 &&
                  sent() == "shmctl set placement upscaled\n", "the Placement for all games: there and back");
      require(nfctl::change("", "placement", "auto", true).ok && nfctl::saved("").value("placement") == "0" && sent() == "shmctl set placement auto\n",
              "and back to Auto");
      // an empty value never reaches the command line, and an empty game is «all games», not an empty argument
      done = nfctl::change("", "placement", "", true);
      require(!done.ok && !done.why.empty() && sent().empty() && !nfctl::change("730390", "enabled", "", true).ok && sent().empty() &&
                  !nfctl::change("", "", "1", true).ok && sent().empty(), "nothing is sent with an empty name or value");
      // a game opened without settings of its own runs on everybody's channel: its own change is saved, Neural Forge leaves the
      // channel alone, and the value goes to the channel by itself, without config.ini (which is everybody's)
      done = nfctl::change("730390", "enabled", "0", true);
      require(done.ok && done.live && done.liveOnly && sent() == "game-settings set 730390 enabled 0\nalone: shmctl set enabled 0\n",
              "a game's own switch, with that game running: saved, then the channel alone");
      require(nfctl::saved("730390").own("enabled") && nfctl::saved("730390").value("enabled") == "0" && nfctl::saved("").value("enabled") == "1" &&
                  channel("enabled") == "0", "the game's own is off, everybody's still on, and the game that runs has it off");
      require(nfctl::overrides().count("enabled") == 1 && nfctl::overrides().at("enabled").all == "1" && nfctl::overrides().at("enabled").live == "0" &&
                  nfctl::overrides().at("enabled").game == "730390", "what was put in the channel alone is remembered");
      // a change for all games saves the whole channel: the game's value comes off first and goes back afterwards
      done = nfctl::change("", "placement", "before", true);
      // (first Neural Forge is given the game's own value once more: its answer says whether the channel is that game's own)
      require(done.ok && sent() == "game-settings set 730390 enabled 0\nshmctl set enabled 1\nshmctl set placement before\nalone: shmctl set enabled 0\n",
              "around a change for all games the game's value is off the channel");
      require(nfctl::saved("").value("enabled") == "1" && nfctl::saved("").value("placement") == "1" && channel("enabled") == "0" && channel("placement") == "1",
              "everybody's switch is still on in config.ini, and the game that runs keeps its own");
      // the same page without that game running: only saved, and said so
      done = nfctl::change("1091500", "enabled", "0", false);
      require(done.ok && !done.live && sent() == "game-settings set 1091500 enabled 0\n", "another game's own switch: saved for its next start");
      // back on in the game's page: equal to everybody's, so Neural Forge removes the game's own, and the channel follows
      done = nfctl::change("730390", "enabled", "1", true);
      require(done.ok && done.live && !nfctl::saved("730390").own("enabled") && channel("enabled") == "1" && nfctl::overrides().empty() &&
                  sent() == "game-settings set 730390 enabled 1\nalone: shmctl set enabled 1\n", "the game's switch back on: nothing of its own left, nothing to remember");
      // the game closed with its value still in the channel: a change for all games takes it off, and it does not go back
      require(nfctl::change("730390", "enabled", "0", true).liveOnly && !sent().empty(), "off again in the game's page");
      done = nfctl::change("", "style", "2", false);
      require(done.ok && sent() == "game-settings set 730390 enabled 0\nshmctl set enabled 1\nshmctl set style 2\n" && channel("enabled") == "1" && nfctl::saved("").value("enabled") == "1" &&
                  nfctl::overrides().empty(), "with no game running the channel goes back to everybody's");
      // the game opened again with that setting as its own: the channel holds the game's settings, Neural Forge applies its
      // own changes itself, and what is there is not ours to take off
      require(nfctl::change("730390", "enabled", "0", true).liveOnly && nfctl::overrides().count("enabled") == 1 && !sent().empty(), "remembered once more");
      std::ofstream(scope) << "730390";
      done = nfctl::change("", "style", "1", true);
      require(done.ok && sent() == "game-settings set 730390 enabled 0\nshmctl set style 1\n" && channel("enabled") == "0" && nfctl::overrides().empty(),
              "a channel that is the game's own: asked of Neural Forge, and left as it is");
      done = nfctl::change("730390", "hold_frame", "1", true);
      require(done.ok && done.live && !done.liveOnly && sent() == "game-settings set 730390 hold_frame 1\n" && channel("hold_frame") == "1",
              "and there a game's own change is live by Neural Forge itself: nothing else is sent");
      std::remove(scope.c_str());
      require(nfctl::channelOf("binaries=\n shm = /run/user/1000/nf.bin \nset_x=1\n").empty() && nfctl::channelOf("shm=/tmp/a b/shm.bin\n") == "/tmp/a b/shm.bin" &&
                  nfctl::channelOf("shm=\n").empty(), "the channel the user's config.ini names");
      require(nfctl::sameValue("placement", "1", "before") && !nfctl::sameValue("placement", "2", "before") && nfctl::sameValue("intensity", "1.30", "1.3") &&
                  !nfctl::sameValue("enabled", "0", "1") && nfctl::sameValue("pass2_placement", "3", "present") && nfctl::valueWord("placement", "2") == "upscaled" &&
                  nfctl::valueWord("enabled", "0") == "0", "values as the files, the status and `set` say them");
      require(setenv("ODYSSEYVK_NEURAL_FORGE_CLI", "-", 1) == 0 && nfctl::cli().empty() && !nfctl::set("", "enabled", "1", &why) &&
                  !nfctl::status(0.0).channel && !nfctl::change("", "enabled", "1", true).ok, "not installed: nothing runs");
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
      // (2.6.31) the switch and the Placement there and back, as the menu sends them (nfctl::change)
      const auto channel = [&](const char *name) {
        const nfctl::Status s = nfctl::status(0.0);
        const auto it = s.settings.find(name);
        return it == s.settings.end() ? std::string() : it->second;
      };
      const std::string everybody = nfctl::configDir() + "/config.ini";
      nfctl::Done done = nfctl::change("", "enabled", "0", false);
      require(done.ok && nfctl::saved("").value("enabled") == "0" && channel("enabled") == "0", "the switch off for all games, saved and in the channel: " + done.why);
      done = nfctl::change("", "enabled", "1", false);
      require(done.ok && nfctl::saved("").value("enabled") == "1" && channel("enabled") == "1", "and on again: " + done.why);
      require(nfctl::change("", "placement", "before", false).ok && nfctl::saved("").value("placement") == "1" && channel("placement") == "1",
              "the Placement before DLSS for all games");
      require(nfctl::change("", "placement", "auto", false).ok && nfctl::saved("").value("placement") == "0" && channel("placement") == "0", "and Auto again");
      const std::string before = nfctl::fileText(everybody);
      done = nfctl::change("", "placement", "", false);
      require(!done.ok && nfctl::fileText(everybody) == before && channel("placement") == "0", "an empty value is not sent, and nothing changes");
      // a game's own switch with the channel holding everybody's settings (no game put its own there): Neural Forge saves it
      // and leaves the channel alone, so it goes to the channel by itself, and config.ini is not written
      done = nfctl::change("730390", "enabled", "0", true);
      require(done.ok && done.live && done.liveOnly, "a game's own switch, that game taken as running: " + done.why);
      require(nfctl::saved("730390").own("enabled") && nfctl::saved("730390").value("enabled") == "0", "games.ini has it as the game's own");
      require(channel("enabled") == "0", "the channel has it: the game that runs would take it now");
      require(nfctl::fileText(everybody) == before && nfctl::saved("").value("enabled") == "1", "and everybody's config.ini was not written");
      // a change for all games afterwards does not carry the game's value into config.ini; with no game running it leaves the channel
      done = nfctl::change("", "placement", "upscaled", false);
      require(done.ok && nfctl::saved("").value("enabled") == "1" && nfctl::saved("").value("placement") == "2" && channel("enabled") == "1" &&
                  channel("placement") == "2" && nfctl::overrides().empty(), "everybody's switch stays on after a change for all games");
      require(nfctl::saved("730390").value("enabled") == "0", "and the game keeps its own for its next start");
      done = nfctl::change("730390", "enabled", "1", false);
      require(done.ok && !nfctl::saved("730390").own("enabled"), "on again in the game's page: equal to everybody's, so nothing of its own is left");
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
