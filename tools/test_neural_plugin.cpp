// CPU-only check of SpatialHub's own neural rendering settings (src/neural_plugin_ctl.h) and its launch rule
// (src/launch_decision.h, ownNeural). Everything it writes goes to a temporary folder named in the environment it sets.
//   c++ -std=c++17 -O2 tools/test_neural_plugin.cpp -o /tmp/test_neural_plugin && /tmp/test_neural_plugin
#include "../src/launch_decision.h"
#include "../src/neural_plugin_ctl.h"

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
      require(std::string(kInstallCommand).find("tools/install-user.sh") != std::string::npos && std::string(kInstallCommand).find("sudo") == std::string::npos,
              "how to install it: its own script, for one user");
    }

    require(system(("rm -rf '" + root + "'").c_str()) == 0, "cleanup");
    std::puts("test_neural_plugin: passed");
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "test_neural_plugin: FAILED: %s\n", e.what());
    return 1;
  }
}
