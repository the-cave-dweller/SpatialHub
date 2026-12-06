// CPU-only check of SpatialHub's own neural rendering settings (src/neural_plugin_ctl.h) and its launch rule
// (src/launch_decision.h, ownNeural). Everything it writes goes to a temporary folder named in the environment it sets.
//   c++ -std=c++17 -O2 tools/test_neural_plugin.cpp -o /tmp/test_neural_plugin && /tmp/test_neural_plugin
#include "../src/launch_decision.h"
#include "../src/neural_in_game.h"
#include "../src/neural_plugin_ctl.h"
#include "../src/neural_where.h"

#include <cmath>
#include <cstdio>
#include <stdexcept>

namespace {
void require(bool ok, const std::string &message) {
  if (!ok) throw std::runtime_error(message);
}
void put(const std::string &path, const std::string &text) {
  std::ofstream(path, std::ios::binary | std::ios::trunc) << text;
}
}  // namespace

int main() {
  try {
    char tmpl[] = "/tmp/spatialhub-neural-test.XXXXXX";
    const char *dir = mkdtemp(tmpl);
    require(dir != nullptr, "no temporary folder");
    const std::string root = dir;
    setenv("HOME", root.c_str(), 1);
    setenv("XDG_CONFIG_HOME", (root + "/config").c_str(), 1);
    setenv("XDG_DATA_HOME", (root + "/data").c_str(), 1);
    unsetenv("SPATIALHUB_NEURAL_PLUGIN");

    // the rule: ours only where it is installed, chosen and the layer is not inert; Neural Forge never with it
    using launchdecision::ownNeural;
    for (int bits = 0; bits < 16; bits++) {
      launchdecision::OwnNeuralInput in;
      in.pluginInstalled = bits & 1, in.chosen = bits & 2, in.anticheat = bits & 4, in.neuralForge = bits & 8;
      const launchdecision::OwnNeuralDecision d = ownNeural(in);
      require(d.on == (in.pluginInstalled && in.chosen && !in.anticheat), "ownNeural: on");
      require(d.neuralForgeOut == (d.on && in.neuralForge), "ownNeural: Neural Forge goes out exactly where ours goes in");
    }

    // nothing installed, nothing set
    require(neuralown::installedLibrary().empty(), "a plugin was found in an empty home");
    require(!neuralown::read("730390").enabled && !neuralown::read("").enabled, "enabled without a file");
    require(neuralown::configPath() == root + "/config/spatialhub/plugins/neural.conf", "the settings file's place");

    // the file as text: lines before any section are the default ones, a game's own rule over them
    const std::string text = "# comment\n enabled = 1\nplacement=both\n\n[default]\nintensity = 0.4\n[730390]\nplacement = after\ncompare = split\n"
                             "compare_split = 0.25\ndebug = insets\nunknown = 3\n[1091500]\nenabled = 0\n";
    const neuralown::Settings all = neuralown::parse(text, ""), raji = neuralown::parse(text, "730390"), cyber = neuralown::parse(text, "1091500"),
                              other = neuralown::parse(text, "42");
    require(all.enabled && all.placement == 2 && std::fabs(all.intensity - 0.4f) < 1e-4f && !all.compare && !all.own, "the default section");
    require(raji.enabled && raji.placement == 1 && std::fabs(raji.intensity - 0.4f) < 1e-4f && raji.compare && std::fabs(raji.split - 0.25f) < 1e-4f &&
                raji.debug == "insets" && raji.own,
            "a game's own lines over the default ones");
    require(!cyber.enabled && cyber.placement == 2 && cyber.own, "another game's own");
    require(other.enabled && other.placement == 2 && !other.own, "a game without a section gets the default");
    require(neuralown::parse("placement = sideways\nstrength = 7\ndebug = rm -rf\n", "").placement == 0, "an unknown placement is «before»");
    require(neuralown::parse("intensity = 7\n", "").intensity == 2.0f && neuralown::parse("debug = other\n", "").debug == "tint", "values out of range");
    // the strength presets carry Neural Forge's names and numbers; a preset sets the intensity, and a later line may change it
    {
      const neuralown::Settings d = neuralown::parse("", ""), over = neuralown::parse("preset = overdrive\n", ""), kill = neuralown::parse("preset = overkill\n", ""),
                                light = neuralown::parse("preset = light\nintensity = 0.9\nstyle = cinematic\n", ""), bad = neuralown::parse("preset = turbo\nstyle = noir\n", "");
      require(d.preset == 2 && d.intensity == 1.0f && d.style == 0, "the default is Reference, NVIDIA's own values");
      require(over.preset == 3 && std::fabs(over.intensity - 1.30f) < 1e-4f && kill.preset == 3 && std::fabs(kill.intensity - 1.30f) < 1e-4f, "overdrive, also said overkill");
      require(light.preset == 0 && std::fabs(light.intensity - 0.9f) < 1e-4f && light.style == 2, "a preset, its intensity changed, and a style");
      require(bad.preset == 2 && bad.style == 0, "unknown names change nothing");
      require(std::fabs(neuralown::kPresets[4].tone - 0.30f) < 1e-4f && neuralown::kPresets[2].skin < 0.0f, "Remix's local tone; Reference's skin follows the structure");
      const neuralown::Settings again = neuralown::parse(neuralown::withSection("", "", light), "");
      require(again.preset == 0 && std::fabs(again.intensity - 0.9f) < 1e-2f && again.style == 2, "written and read back");
    }

    // (2.7.3) placement `auto`, and the network's own settings: the resolution, the passes with their scales and strengths, the history
    {
      using namespace neuralown;
      const Settings fresh = parse("", "");
      require(fresh.placement == 3 && fresh.modelResolution == 1.0f && fresh.passes == 1 && fresh.pass2Scale == 0.0f && fresh.pass3Scale == 0.0f &&
                  fresh.pass2Intensity == 1.0f && fresh.pass3Intensity == 1.0f && fresh.history,
              "a game that never had a section: auto, the whole picture, one pass, the history on");
      require(std::string(placementWord(0)) == "before" && std::string(placementWord(1)) == "after" && std::string(placementWord(2)) == "both" &&
                  std::string(placementWord(3)) == "auto",
              "the placements' words: 0, 1 and 2 as they were, 3 is auto");
      require(parse("placement = auto\n", "").placement == 3 && parse("placement = before\n", "").placement == 0 && parse("placement = after\n", "").placement == 1 &&
                  parse("placement = both\n", "").placement == 2 && parse("placement = sideways\n", "").placement == 0,
              "auto is read, the other words as before, and an unknown one is still «before»");
      const Settings n = parse("placement = auto\nmodel_resolution = 0.5\npasses = 3\npass2_scale = 0.667\npass3_scale = 0.333\npass2_intensity = 0.6\n"
                               "pass3_intensity = 1.5\nhistory = 0\n",
                               "");
      require(n.modelResolution == 0.5f && n.passes == 3 && std::fabs(n.pass2Scale - 0.667f) < 1e-4f && std::fabs(n.pass3Scale - 0.333f) < 1e-4f &&
                  std::fabs(n.pass2Intensity - 0.6f) < 1e-4f && std::fabs(n.pass3Intensity - 1.5f) < 1e-4f && !n.history,
              "the network's settings are read");
      const Settings wild = parse("model_resolution = 7\npasses = 9\npass2_scale = 4\npass2_intensity = 9\npass3_intensity = -2\n", "");
      const Settings tiny = parse("model_resolution = 0\npasses = 0\n", "");
      require(wild.modelResolution == 1.0f && wild.passes == 3 && wild.pass2Scale == 1.0f && wild.pass2Intensity == 2.0f && wild.pass3Intensity == 0.0f &&
                  tiny.modelResolution == 0.25f && tiny.passes == 1,
              "values out of range are held to what the plugin takes");
      require(resolutionOf(1.0f) == 0 && resolutionOf(0.667f) == 1 && resolutionOf(0.58f) == 2 && resolutionOf(0.5f) == 3 && resolutionOf(0.333f) == 4 &&
                  resolutionOf(0.6f) == 2 && resolutionOf(0.25f) == 4 && shortNumber(1.0f) == "1" && shortNumber(0.667f) == "0.667" && shortNumber(0.58f) == "0.58" &&
                  shortNumber(0.0f) == "0",
              "the resolutions are Neural Forge's five, and the file keeps them short");
      // written, read back, and carried by a look
      Settings w = n;
      w.enabled = true, w.placement = 3;
      const std::string text = withSection("", "730390", w);
      require(text.find("placement = auto") != std::string::npos && text.find("model_resolution = 0.5\n") != std::string::npos &&
                  text.find("passes = 3") != std::string::npos && text.find("pass2_scale = 0.667") != std::string::npos && text.find("pass3_intensity = 1.50") != std::string::npos &&
                  text.find("history = 0") != std::string::npos,
              "written as the plugin reads them: " + text);
      const Settings back = parse(text, "730390");
      require(back.placement == 3 && back.modelResolution == 0.5f && back.passes == 3 && std::fabs(back.pass2Scale - 0.667f) < 1e-3f && !back.history &&
                  std::fabs(back.pass3Intensity - 1.5f) < 1e-3f,
              "and read back");
      Settings carried;
      wear(carried, look(w));
      require(carried.placement == 3 && carried.modelResolution == 0.5f && carried.passes == 3 && std::fabs(carried.pass2Scale - 0.667f) < 1e-3f &&
                  std::fabs(carried.pass3Scale - 0.333f) < 1e-3f && std::fabs(carried.pass2Intensity - 0.6f) < 1e-2f && !carried.history && !carried.enabled,
              "a look carries all of them, and never switches the page on");
      // a section written by 2.7.2, with none of the new lines: its own placement stays, and what is not there takes the plugin's defaults
      const Settings old = parse("[730390]\nenabled = 1\nplacement = before\nstyle = natural\nunknown = 3\n", "730390");
      require(old.placement == 0 && old.passes == 1 && old.history && old.modelResolution == 1.0f, "a section from before keeps its «before»");
      const std::string kept = withSection("[730390]\nenabled = 1\nplacement = after\nunknown = 3\nexposure = 1.40\n", "730390", old);
      require(kept.find("unknown = 3") != std::string::npos && kept.find("exposure = 1.40") != std::string::npos && kept.find("history = 1") != std::string::npos,
              "the lines of a later version stay, and the new ones are written");
      // the general profile Rodolfo likes, as it is kept on his machine (neural_profiles.h): it loads with the new keys, and `exposure` is not ours
      const Lines liked = {{"placement", "before"}, {"preset", "remix"}, {"intensity", "1.00"}, {"style", "natural"}, {"compare", "off"},
                           {"compare_split", "0.50"}, {"debug", "tint"}, {"model_resolution", "1"}, {"passes", "1"}, {"history", "1"}, {"exposure", "1.00"}};
      Settings page;
      page.enabled = true, page.placement = 3, page.passes = 2, page.modelResolution = 0.5f, page.history = false;
      wear(page, liked);
      require(page.enabled && page.placement == 0 && page.preset == 4 && page.style == 1 && std::fabs(page.intensity - 1.0f) < 1e-4f && page.modelResolution == 1.0f &&
                  page.passes == 1 && page.history,
              "«SpatialHub», the liked general profile, puts its look back, and leaves the page on");
    }

    // writing one section leaves the others, and the lines it does not know
    neuralown::Settings mine = raji;
    mine.placement = 0, mine.intensity = 0.8f;
    const std::string rewritten = neuralown::withSection(text, "730390", mine);
    require(neuralown::parse(rewritten, "730390").placement == 0 && std::fabs(neuralown::parse(rewritten, "730390").intensity - 0.8f) < 1e-2f, "the section written");
    require(neuralown::parse(rewritten, "").placement == 2 && !neuralown::parse(rewritten, "1091500").enabled, "the other sections kept");
    require(rewritten.find("unknown = 3") != std::string::npos, "a line of a later version is kept");

    // the file itself
    std::string err;
    neuralown::Settings everyone;
    everyone.enabled = true, everyone.placement = 1;
    require(neuralown::write("", everyone, &err), "write default: " + err);
    require(neuralown::read("730390").enabled && neuralown::read("730390").placement == 1 && !neuralown::read("730390").own, "everyone's settings reach a game");
    neuralown::Settings off;
    off.enabled = false;
    require(neuralown::write("730390", off, &err), "write game: " + err);
    require(!neuralown::read("730390").enabled && neuralown::read("730390").own, "a game's own section rules");
    require(neuralown::read("1091500").enabled && neuralown::read("").enabled, "another game still gets everyone's");

    // the plugin, where the layer looks for it: its folder, with a manifest that says it is ours and of this interface
    const std::string folder = root + "/data/spatialhub/plugins/neural";
    require(system(("mkdir -p '" + folder + "'").c_str()) == 0, "mkdir");
    put(folder + "/layer.so", "");
    require(neuralown::installedLibrary().empty(), "a module without a manifest is not a plugin");
    put(folder + "/plugin.conf", "id = neural\nabi = 2\nversion = 9.9\n");
    require(neuralown::installedLibrary().empty(), "another interface's version is left out");
    put(folder + "/plugin.conf", "id = other\nabi = 1\n");
    require(neuralown::installedLibrary().empty(), "another plugin's manifest is left out");
    put(folder + "/plugin.conf", "# SpatialHub plugin\nid = neural\nabi = 1\nversion = 0.1.0\nrequires = layer\n");
    require(neuralown::installedLibrary() == folder + "/layer.so", "the default module's name");
    put(folder + "/plugin.conf", "id = neural\nabi = 1\nlayer = ../evil.so\n");
    require(neuralown::installedLibrary().empty(), "a module outside the folder is refused");
    put(folder + "/plugin.conf", "id = neural\nabi = 1\nlayer = libspatialhub_neural.so\n");
    require(neuralown::installedLibrary().empty(), "a named module that is not there");
    put(folder + "/libspatialhub_neural.so", "");
    require(neuralown::installedLibrary() == folder + "/libspatialhub_neural.so", "the module the manifest names");
    setenv("SPATIALHUB_NEURAL_PLUGIN", "/nonexistent/plugin.so", 1);
    require(neuralown::installedLibrary() == folder + "/libspatialhub_neural.so", "a named plugin that is not there falls through");
    setenv("SPATIALHUB_NEURAL_PLUGIN", (folder + "/layer.so").c_str(), 1);
    require(neuralown::installedLibrary() == folder + "/layer.so", "a module named outright");

    // (2.7.0) which side of the compare line carries the edit, and the panel's preview line for the layer in the game
    {
      using namespace neuralown;
      require(!parse("[default]\ncompare = split\n", "").editRight && parse("[default]\ncompare_side = right\n", "").editRight &&
                  !parse("[default]\ncompare_side = left\n", "").editRight, "the edit is left of the line unless the file says right");
      Settings s = parse("", "");
      s.editRight = true;
      const std::string right = withSection("", "", s);
      require(right.find("compare_side = right") != std::string::npos && parse(right, "").editRight, "written when it is the right side");
      s.editRight = false;
      require(withSection("", "", s).find("compare_side") == std::string::npos && withSection(right, "", s).find("compare_side = left") != std::string::npos,
              "not written for the left side, unless the line is there to be put back");
      float at = -1.0f;
      require(lineText(0.4375f) == "0.4375\n" && parseLine(lineText(0.4375f), &at) && std::fabs(at - 0.4375f) < 1e-6f, "the line's place, as the layer reads it");
      require(lineText(7.0f) == "1.0000\n" && !parseLine("", &at) && !parseLine("nonsense", &at) && !parseLine("1.5", &at), "kept within the picture, and nonsense refused");
      setenv("SPATIALHUB_NEURAL_LINE", (root + "/neural-line").c_str(), 1);
      require(linePath() == root + "/neural-line" && writeLine(0.25f), "the line's file");
      std::string text;
      require(readFile(linePath(), &text) && parseLine(text, &at) && std::fabs(at - 0.25f) < 1e-6f, "written whole");
      dropLine();
      require(!readFile(linePath(), &text), "and gone with the line");
      unsetenv("SPATIALHUB_NEURAL_LINE");
      require(linePath().rfind("/tmp/odysseyvk-capa-", 0) == 0, "by default in the layer's own folder, which Steam's container shares");
      require(std::string(kInstallCommand).find("/the-cave-dweller/spatialhub-neural/main/install.sh | sh") != std::string::npos &&
                  std::string(kInstallCommand).find("sudo") == std::string::npos,
              "how to install it: its repository's one-line installer, for one user");
    }

    // (2.7.1) no permanent compare any more: the panel reads it as off, and takes it off the file wherever a section holds it
    {
      using namespace neuralown;
      const std::string left = "# mine\n[default]\nenabled = 1\ncompare = off\n\n[730390]\n  compare=split \ncompare_split = 0.25\nunknown = 3\n[42]\ncompare = split\n";
      require(holdsPermanentCompare(left) && !holdsPermanentCompare("[default]\ncompare = off\ncompare_split = 0.5\n") && !holdsPermanentCompare(""),
              "a section that asks for a permanent compare is found, wherever it is");
      const std::string off = withoutPermanentCompare(left);
      require(!holdsPermanentCompare(off) && off.find("# mine") == 0 && off.find("unknown = 3") != std::string::npos && off.find("compare_split = 0.25") != std::string::npos &&
                  parse(off, "730390").split == 0.25f && !parse(off, "730390").compare && !parse(off, "42").compare && parse(off, "").enabled,
              "every one becomes off, and the rest of the file is as it was: " + off);
      require(withoutPermanentCompare("[default]\ncompare = off\n") == "[default]\ncompare = off\n", "a file without one is the same file");
      require(!settlePermanentCompare(), "no file, nothing to settle");
      require(writeWhole(left) && settlePermanentCompare() && !holdsPermanentCompare([&] { std::string t; readFile(configPath(), &t); return t; }()),
              "settled in the file");
      struct stat before {}, after {};
      require(::stat(configPath().c_str(), &before) == 0, "the file is there");
      usleep(20000);
      require(!settlePermanentCompare() && ::stat(configPath().c_str(), &after) == 0 && before.st_mtim.tv_nsec == after.st_mtim.tv_nsec &&
                  before.st_mtim.tv_sec == after.st_mtim.tv_sec, "and not written again when there is nothing to take off");
      // the section the panel writes says off, as it reads compare as off
      Settings mine = read("730390");
      mine.compare = false;
      require(write("730390", mine) && parse([&] { std::string t; readFile(configPath(), &t); return t; }(), "730390").compare == false, "a written section says off");
    }

    // (2.7.1) what a running game has loaded, from its environment and the layer's log (neural_in_game.h)
    {
      using namespace neuralingame;
      const auto env = [](std::string text) {
        for (char &c : text)
          if (c == '\n') c = '\0';
        return text;
      };
      const std::string came = "[neural-plugin] SpatialHub Neural 0.1.0 loaded from /home/u/.local/share/spatialhub/plugins/neural/layer.so (interface 1)\n",
                        notInstalled = "[neural-plugin] SPATIALHUB_NEURAL=1 but no «neural» plugin is installed (/x): the game runs as without it\n";
      // Raji as it ran on 6 Dec 2026: only ours
      Loaded raji = loadedFrom(env("SteamAppId=730390\nODYSSEYVK=1\nSPATIALHUB_NEURAL=1\n"), came, true);
      require(raji.known && raji.ours && !raji.forge, "a game opened with only ours: ours is in, Neural Forge is not");
      Loaded forge = loadedFrom(env("SteamAppId=730390\nODYSSEYVK=1\nNEURAL_FORGE_ENABLE=1\n"), "", false);
      require(forge.known && forge.forge && !forge.ours, "a game opened with Neural Forge: its layer is in");
      Loaded both = loadedFrom(env("ODYSSEYVK=1\nNEURAL_FORGE_ENABLE=1\nSPATIALHUB_NEURAL=1\n"), came, true);
      require(both.forge && !both.ours, "never both: with Neural Forge in, ours stays out");
      require(!loadedFrom(env("NEURAL_FORGE_ENABLE=1\nNEURAL_FORGE_DISABLE=1\n"), "", false).forge, "Neural Forge switched off for the game");
      Loaded plain = loadedFrom(env("SteamAppId=730390\nODYSSEYVK=1\n"), came, true);
      require(plain.known && !plain.forge && !plain.ours, "a game opened with neither: nothing is in");
      require(!loadedFrom(env("ODYSSEYVK=1\nSPATIALHUB_NEURAL=1\n"), notInstalled, true).ours, "asked for, and the layer says its plugin was not there");
      require(loadedFrom(env("ODYSSEYVK=1\nSPATIALHUB_NEURAL=1\n"), "", false).ours, "a log that cannot be read leaves the environment to say");
      require(!loadedFrom(env("SPATIALHUB_NEURAL=1\n"), came, true).ours && !loadedFrom(env("ODYSSEYVK=1\nODYSSEYVK_DISABLE=1\nSPATIALHUB_NEURAL=1\n"), came, true).ours,
              "without SpatialHub's layer in the game there is no plugin either");
      require(!loadedFrom("", came, true).known && !loadedFrom("", came, true).forge, "an environment that could not be read says nothing");
      require(!variableIs(env("XNEURAL_FORGE_ENABLE=1\nNEURAL_FORGE_ENABLE=10\n"), "NEURAL_FORGE_ENABLE", "1"), "whole names and values only");
      require(layerLogPath(603964) == "/tmp/odysseyvk-capa-" + std::to_string((long)::getuid()) + "/capa-603964.log", "the layer's log of a game");
    }
    // (2.7.3) where neural rendering acts, for the labels of the depth source (neural_where.h): SpatialHub's plugin when it holds the
    // game's frames, else Neural Forge's own status, and nothing on the finished frame or when nobody works
    {
      using neuralwhere::At;
      neuralswitch::Plugin none, before, after, idle;
      before.found = before.holding = true, before.placementNow = "before";
      after.found = after.holding = true, after.placementNow = "after";
      idle.found = true, idle.holding = false, idle.placementNow = "before";   /* in the game, holding nothing: paused, or Neural Forge acts */
      nfctl::Now nobody, forgeBefore, forgeAfter, forgeBoth, forgeFinished, forgePaused, forgeOff;
      forgeBefore.acting = nfctl::Acting::BeforeDlss, forgeAfter.acting = nfctl::Acting::AfterDlss, forgeBoth.acting = nfctl::Acting::BeforeAndAfter;
      forgeFinished.acting = nfctl::Acting::FinishedFrame, forgePaused.acting = nfctl::Acting::Paused, forgeOff.acting = nfctl::Acting::Off;
      require(neuralwhere::decide(before, nobody) == At::Before && neuralwhere::decide(after, nobody) == At::After,
              "SpatialHub's plugin, holding: where its status says it acts (Auto's choice and the fall to after DLSS are in that word)");
      require(neuralwhere::decide(none, forgeBefore) == At::Before && neuralwhere::decide(none, forgeAfter) == At::After && neuralwhere::decide(none, forgeBoth) == At::Both,
              "Neural Forge: before the upscaler, after DLSS, both");
      require(neuralwhere::decide(none, forgeFinished) == At::Off && neuralwhere::decide(none, forgePaused) == At::Off && neuralwhere::decide(none, forgeOff) == At::Off &&
                  neuralwhere::decide(none, nobody) == At::Off,
              "the finished frame, a pause, the model off, nobody: the labels stay as they were");
      require(neuralwhere::decide(idle, forgeAfter) == At::After && neuralwhere::decide(idle, nobody) == At::Off && neuralwhere::decide(before, forgeAfter) == At::Before,
              "a plugin that holds nothing leaves it to Neural Forge; one that holds is the one that works");
    }
    require(system(("rm -rf '" + root + "'").c_str()) == 0, "cleanup");
    std::puts("test_neural_plugin: passed");
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "test_neural_plugin: FAILED: %s\n", e.what());
    return 1;
  }
}
