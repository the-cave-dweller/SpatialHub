// CPU-only check of SpatialHub's own neural rendering settings (src/neural_plugin_ctl.h) and its launch rule
// (src/launch_decision.h, ownNeural). Everything it writes goes to a temporary folder named in the environment it sets.
//   c++ -std=c++17 -O2 tools/test_neural_plugin.cpp -o /tmp/test_neural_plugin && /tmp/test_neural_plugin
#include "../src/launch_decision.h"
#include "../src/neural_in_game.h"
#include "../src/neural_compare.h"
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

    // the rule (2.7.5): ours in every game where it is installed and the layer is not inert, armed with its model off unless chosen;
    // without the live switch never with Neural Forge, which goes out only where ours was chosen
    using launchdecision::ownNeural;
    for (int bits = 0; bits < 64; bits++) {
      launchdecision::OwnNeuralInput in;
      in.pluginInstalled = bits & 1, in.chosen = bits & 2, in.anticheat = bits & 4, in.neuralForge = bits & 8, in.forgeInstalled = bits & 16,
      in.liveSwitch = bits & 32;
      const launchdecision::OwnNeuralDecision d = ownNeural(in);
      const bool ours = in.pluginInstalled && !in.anticheat;
      const bool both = ours && in.liveSwitch && in.forgeInstalled && (in.chosen || in.neuralForge);
      require(d.both == both, "ownNeural: both only with the live switch and Neural Forge installed, where either is asked for");
      require(d.on == (ours && (both || in.chosen || !in.neuralForge)), "ownNeural: on");
      require(d.armed == (d.on && !in.chosen), "ownNeural: armed is in and not chosen");
      require(!d.both || d.startsOurs == in.chosen, "ownNeural: the chosen one starts");
      require(d.neuralForgeOut == (!both && d.on && in.chosen && in.neuralForge), "ownNeural: Neural Forge goes out only where ours is chosen without the switch");
      require(!(d.on && !d.both && in.neuralForge && !d.neuralForgeOut), "ownNeural: never both without the switch");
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
      require(d.preset == 4 && d.intensity == 2.0f && d.style == 1 && d.placement == 0 && std::fabs(d.tone - 0.30f) < 1e-4f && std::fabs(d.structure - 0.70f) < 1e-4f &&
                  std::fabs(d.skin - 0.50f) < 1e-4f && d.model == "auto" && !d.enabled,
              "(3.1.2) the default is the factory look: Remix at intensity 2, natural, before DLSS");
      require(over.preset == 3 && std::fabs(over.intensity - 1.30f) < 1e-4f && kill.preset == 3 && std::fabs(kill.intensity - 1.30f) < 1e-4f, "overdrive, also said overkill");
      require(light.preset == 0 && std::fabs(light.intensity - 0.9f) < 1e-4f && light.style == 2, "a preset, its intensity changed, and a style");
      require(bad.preset == 4 && bad.style == 1, "unknown names change nothing");
      require(std::fabs(neuralown::kPresets[4].tone - 0.30f) < 1e-4f && neuralown::kPresets[2].skin < 0.0f, "Remix's local tone; Reference's skin follows the structure");
      const neuralown::Settings again = neuralown::parse(neuralown::withSection("", "", light), "");
      require(again.preset == 0 && std::fabs(again.intensity - 0.9f) < 1e-2f && again.style == 2, "written and read back");
    }

    // (2.7.3) placement `auto`, and the network's own settings: the resolution, the passes with their scales and strengths, the history
    {
      using namespace neuralown;
      const Settings fresh = parse("", "");
      require(fresh.placement == 0 && fresh.modelResolution == 1.0f && fresh.passes == 1 && fresh.pass2Scale == 0.0f && fresh.pass3Scale == 0.0f &&
                  fresh.pass2Intensity == 1.0f && fresh.pass3Intensity == 1.0f && fresh.history,
              "a game that never had a section: before DLSS, the whole picture, one pass, the history on");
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
                  text.find("history = 1") != std::string::npos && text.find("model_interval = 1") != std::string::npos,
              "written as the plugin reads them, with the history always on and the network on every frame (3.2): " + text);
      const Settings back = parse(text, "730390");
      require(back.placement == 3 && back.modelResolution == 0.5f && back.passes == 3 && std::fabs(back.pass2Scale - 0.667f) < 1e-3f && back.history &&
                  std::fabs(back.pass3Intensity - 1.5f) < 1e-3f,
              "and read back");
      Settings carried;
      wear(carried, look(w));
      require(carried.placement == 3 && carried.modelResolution == 0.5f && carried.passes == 3 && std::fabs(carried.pass2Scale - 0.667f) < 1e-3f &&
                  std::fabs(carried.pass3Scale - 0.333f) < 1e-3f && std::fabs(carried.pass2Intensity - 0.6f) < 1e-2f && carried.history && !carried.enabled,
              "a look carries all of them (the history always on since 3.2), and never switches the page on");
      // (3.1) the later passes: following the first by default, or their own size, look, style, strength, tone and structure
      {
        const Settings plain = parse("", "");
        require(!laterOwn(laterOf(plain, 1)) && !laterOwn(laterOf(plain, 2)) && plain.passStyle[1] == -1 && plain.passTone[1] < 0.0f &&
                    plain.passStructure[2] < 0.0f,
                "a fresh page: the second and the third pass follow the first");
        const std::string following = withSection("", "", plain);
        require(following.find("pass2_preset = first") != std::string::npos && following.find("pass2_style = first") != std::string::npos &&
                    following.find("pass2_local_tone = 0.30") != std::string::npos && following.find("pass3_local_structure = 0.70") != std::string::npos &&
                    following.find("pass2_scale = 0\n") != std::string::npos && following.find("pass2_intensity = 1.00") != std::string::npos,
                "following the first: «first» where the plugin has the word, the first's tone and structure where it has not: " + following);
        Settings first = plain;   /* a first pass of Moderate, cinematic, at half the picture */
        first.preset = 1, first.intensity = kPresets[1].intensity, first.tone = kPresets[1].tone, first.structure = kPresets[1].structure, first.skin = kPresets[1].skin;
        first.style = 2, first.modelResolution = 0.5f;
        const Later copy = laterOwnFrom(firstOf(first));
        require(laterOwn(copy) && copy.preset == 1 && copy.style == 2 && copy.scale == 0.5f && copy.intensity == 1.0f && laterLook(copy, firstOf(first)) == 1,
                "«Propios» starts as a copy of the first");
        Settings mine = first;
        Later own = copy;
        own.preset = 3, own.tone = 1.5f, own.structure = -1.0f, own.style = 0, own.scale = 0.333f, own.intensity = 0.8f;   /* as the page does: a preset resets them */
        setLater(mine, 2, own);
        const std::string text2 = withSection("", "730390", mine);
        const size_t preset = text2.find("pass3_preset = overdrive"), tone = text2.find("pass3_local_tone = 1.50"),
                     structure = text2.find("pass3_local_structure = " + twoDecimals(kPresets[3].structure)), style = text2.find("pass3_style = default");
        require(preset != std::string::npos && tone != std::string::npos && structure != std::string::npos && style != std::string::npos && preset < tone &&
                    preset < structure && text2.find("pass3_scale = 0.333") != std::string::npos && text2.find("pass3_intensity = 0.80") != std::string::npos,
                "a pass of its own: its preset first, then what changes it: " + text2);
        const Settings read2 = parse(text2, "730390");
        const Later l3 = laterOf(read2, 2);
        require(laterOwn(l3) && l3.preset == 3 && l3.style == 0 && std::fabs(l3.tone - 1.5f) < 1e-4f && std::fabs(l3.scale - 0.333f) < 1e-4f &&
                    std::fabs(l3.intensity - 0.8f) < 1e-4f && laterLook(l3, firstOf(read2)) == -1 && !laterOwn(laterOf(read2, 1)),
                "and read back, its tone moved off its look; the second still the first's");
        // rewritten over a file whose tone line came before its preset (by hand): the tone goes after the preset again
        const std::string swapped = withSection("[730390]\npass3_local_tone = 0.20\npass3_preset = light\n", "730390", read2);
        require(swapped.find("pass3_preset = overdrive") < swapped.find("pass3_local_tone = 1.50") && swapped.find("0.20") == std::string::npos,
                "the plugin's order is kept: " + swapped);
        // a game's section that follows the first under a [default] whose pass is its own: nothing of the default's pass leaks in
        const std::string both = withSection(withSection("", "", mine), "730390", plain);
        std::string merged;
        for (const Section &sec : sections(both))
          if (sec.name == "default" || sec.name == "730390")
            for (const auto &[k, v] : sec.lines)
              if (k.rfind("pass3_", 0) == 0) merged += k + "=" + v + ";";
        require(merged.rfind("pass3_local_tone=0.30;") != std::string::npos && merged.rfind("pass3_preset=first;") > merged.find("pass3_preset=overdrive;"),
                "the game's own lines come after the default's and undo its pass: " + merged);
        Settings worn;
        wear(worn, look(mine));
        require(laterOf(worn, 2).preset == 3 && std::fabs(laterOf(worn, 2).tone - 1.5f) < 1e-4f && worn.passStyle[2] == 0, "a look carries a pass's own look");
        // a pass with its own size from before 3.1 (no look of its own): still its own, its look the first's
        const Later legacy = laterOf(parse("pass2_scale = 0.5\npass2_preset = first\n", ""), 1);
        require(laterOwn(legacy) && legacy.preset == -1 && laterScale(legacy, firstOf(plain)) == 0.5f && laterLook(legacy, firstOf(plain)) == plain.preset,
                "a size of its own from before: its own pass, with the first's look");
      }
      // a section written by 2.7.2, with none of the new lines: its own placement stays, and what is not there takes the plugin's defaults
      const Settings old = parse("[730390]\nenabled = 1\nplacement = before\nstyle = natural\nunknown = 3\n", "730390");
      require(old.placement == 0 && old.passes == 1 && old.history && old.modelResolution == 1.0f, "a section from before keeps its «before»");
      const std::string kept = withSection("[730390]\nenabled = 1\nplacement = after\nunknown = 3\ntone_curve = 1.40\n", "730390", old);
      require(kept.find("unknown = 3") != std::string::npos && kept.find("tone_curve = 1.40") != std::string::npos && kept.find("history = 1") != std::string::npos,
              "the lines of a later version stay, and the new ones are written");
      // the general profile Rodolfo likes, as it is kept on his machine (neural_profiles.h): it loads with the new keys (2.7.5: `exposure` is ours now)
      const Lines liked = {{"placement", "before"}, {"preset", "remix"}, {"intensity", "1.00"}, {"style", "natural"}, {"compare", "off"},
                           {"compare_split", "0.50"}, {"debug", "tint"}, {"model_resolution", "1"}, {"passes", "1"}, {"history", "1"}, {"exposure", "1.00"}};
      Settings page;
      page.enabled = true, page.placement = 3, page.passes = 2, page.modelResolution = 0.5f, page.history = false;
      wear(page, liked);
      require(page.enabled && page.placement == 0 && page.preset == 4 && page.style == 1 && std::fabs(page.intensity - 1.0f) < 1e-4f && page.modelResolution == 1.0f &&
                  page.passes == 1 && page.history,
              "«SpatialHub», the liked general profile, puts its look back, and leaves the page on");
    }

    // (2.7.5) every value of the look: the network's four with the preset, the mask, the exposure, the colour and the grade
    {
      using namespace neuralown;
      const Settings fresh = parse("", "");
      require(std::fabs(fresh.tone - 0.30f) < 1e-4f && std::fabs(fresh.structure - 0.70f) < 1e-4f && fresh.skin == 0.50f && fresh.autoMask && fresh.exposure == 1.0f && fresh.colorStrength == 1.0f &&
                  fresh.gradeShadows == 0.0f && fresh.gradeContrast == 0.0f && fresh.gradeSaturation == 0.0f && fresh.gradeWarmth == 0.0f,
              "the defaults: the factory Remix values, the mask on, exposure and colour at 1, no grade");
      // a preset sets the four values together, and a line after it changes one
      const Settings remix = parse("preset = remix\n", ""), moved = parse("preset = light\nlocal_tone = 0.9\nskin_structure = -0.3\n", "");
      require(remix.preset == 4 && remix.intensity == 1.0f && std::fabs(remix.tone - 0.30f) < 1e-4f && std::fabs(remix.structure - 0.70f) < 1e-4f &&
                  std::fabs(remix.skin - 0.50f) < 1e-4f,
              "Remix: 1, 0.30, 0.70, 0.50");
      require(moved.preset == 0 && std::fabs(moved.intensity - 0.45f) < 1e-4f && std::fabs(moved.tone - 0.9f) < 1e-4f && std::fabs(moved.structure - 0.25f) < 1e-4f &&
                  moved.skin == -1.0f,
              "Light, its tone moved after it, and a skin below 0 follows the structure");
      // the rest of the keys, held to what the plugin takes; nonsense does not break anything
      const Settings n = parse("auto_mask = 0\nexposure = 2.5\ncolor_strength = 0.4\ngrade_shadows = 0.35\ngrade_contrast = -0.2\ngrade_saturation = 0.5\n"
                               "grade_warmth = -1\nlocal_structure = 1.6\nskin_structure = 0.8\n",
                               "");
      require(!n.autoMask && std::fabs(n.exposure - 2.5f) < 1e-4f && std::fabs(n.colorStrength - 0.4f) < 1e-4f && std::fabs(n.gradeShadows - 0.35f) < 1e-4f &&
                  std::fabs(n.gradeContrast + 0.2f) < 1e-4f && std::fabs(n.gradeSaturation - 0.5f) < 1e-4f && n.gradeWarmth == -1.0f &&
                  std::fabs(n.structure - 1.6f) < 1e-4f && std::fabs(n.skin - 0.8f) < 1e-4f,
              "the new keys are read");
      const Settings wild = parse("local_tone = 9\nlocal_structure = -3\nskin_structure = 7\nexposure = 0\ncolor_strength = 4\ngrade_shadows = 5\ngrade_contrast = -5\n"
                                  "auto_mask = no\n",
                                  ""),
                     wilder = parse("exposure = 500\nlocal_tone = abc\ngrade_warmth = nan\nskin_structure = x\ngrade_saturation = \nauto_mask = yes\npreset = \n", "");
      require(wild.tone == 2.0f && wild.structure == 0.0f && wild.skin == 2.0f && std::fabs(wild.exposure - 0.05f) < 1e-6f && wild.colorStrength == 1.0f &&
                  wild.gradeShadows == 1.0f && wild.gradeContrast == -1.0f && !wild.autoMask,
              "values out of range are held");
      require(wilder.exposure == 20.0f && wilder.tone == 0.0f && wilder.gradeWarmth >= -1.0f && wilder.gradeWarmth <= 1.0f && wilder.skin == 0.0f &&
                  wilder.gradeSaturation == 0.0f && wilder.autoMask && wilder.preset == 4,
              "and garbage reads as a number in range, or changes nothing");
      // the preset a page's values are, if any
      require(presetOf(fresh) == -1 && presetOf(remix) == 4 && presetOf(parse("preset = overkill\n", "")) == 3 && presetOf(moved) == -1 &&
                  presetOf(parse("preset = moderate\nintensity = 0.703\n", "")) == 1 && presetOf(parse("preset = moderate\nintensity = 0.71\n", "")) == -1,
              "presetOf: the one whose four values match, within 0.006, or none");
      // written and read back, with the network's values after the preset and the grade's sign kept
      Settings w = moved;
      w.enabled = true, w.autoMask = false, w.exposure = 1.5f, w.colorStrength = 0.75f, w.gradeShadows = 0.35f, w.gradeContrast = -0.2f, w.gradeSaturation = -0.004f,
      w.gradeWarmth = 0.1f;
      const std::string text = withSection("", "", w);
      const Settings back = parse(text, "");
      require(back.preset == 0 && std::fabs(back.tone - 0.9f) < 1e-4f && std::fabs(back.structure - 0.25f) < 1e-4f && back.skin == -1.0f && !back.autoMask &&
                  std::fabs(back.exposure - 1.5f) < 1e-4f && std::fabs(back.colorStrength - 0.75f) < 1e-4f && std::fabs(back.gradeShadows - 0.35f) < 1e-4f &&
                  std::fabs(back.gradeContrast + 0.2f) < 1e-4f && back.gradeSaturation == 0.0f && std::fabs(back.gradeWarmth - 0.1f) < 1e-4f,
              "written and read back: " + text);
      require(text.find("skin_structure = -1\n") != std::string::npos && text.find("grade_contrast = -0.20\n") != std::string::npos &&
                  text.find("grade_saturation = 0.00\n") != std::string::npos && text.find("auto_mask = 0\n") != std::string::npos && text.find("-0.00") == std::string::npos &&
                  text.find("preset = light") < text.find("intensity = ") && text.find("preset = light") < text.find("local_tone = 0.90"),
              "as the plugin reads them, the four after the preset: " + text);
      // a look carries them in the same order, after the preset, and the grade after the style
      const Lines carried = look(w);
      const auto at = [&](const char *key) {
        for (size_t i = 0; i < carried.size(); i++)
          if (carried[i].first == key) return (int)i;
        return -1;
      };
      require(at("preset") == 1 && at("intensity") == 2 && at("local_tone") == 3 && at("local_structure") == 4 && at("skin_structure") == 5 && at("style") == 6 &&
                  at("auto_mask") == 7 && at("exposure") == 8 && at("color_strength") == 9 && at("grade_shadows") == 10 && at("grade_warmth") == 13 &&
                  at("compare") == 14 && at("model") == at("history") + 1 && at("model_interval") == at("model") + 1 && carried[(size_t)at("skin_structure")].second == "-1",
              "a look: the network's values after the preset, the rest after the style");
      // (2.7.5) the model, the compare model and the edit cache: read, written, and carried by a look
      {
        const Settings none = parse("[default]\nenabled = 1\n", "");
        require(none.model == "auto" && parse("[default]\nmodel = official\n", "").model == "official" && none.compareModel.empty() && none.modelInterval == 1,
                "no model line: the Re-Detailer (3.1.2), a saved `official` kept, no compare model, every frame");
        const std::string file = "[default]\nmodel = mine\nmodel_interval = 9\n\n[730390]\ncompare_model = other\nmodel_interval = 2\n";
        const Settings game = parse(file, "730390");
        require(game.model == "mine" && game.compareModel == "other" && game.modelInterval == 2 && parse(file, "").modelInterval == 4 && parse(file, "").compareModel.empty(),
                "the game's section over the default, an interval held to 1..4");
        const std::string out = withSection(file, "730390", game);
        require(out.find("model = mine") != std::string::npos && out.find("compare_model = other") != std::string::npos && out.find("model_interval = 1") != std::string::npos,
                "written back, the network on every frame since 3.2: " + out);
        require(withSection("", "5", Settings{}).find("compare_model") == std::string::npos && withSection("", "5", Settings{}).find("model = auto") != std::string::npos,
                "a section never set: the model, no compare model line");
        Settings cleared = game;
        cleared.compareModel.clear();
        require(withSection(out, "730390", cleared).find("compare_model = \n") != std::string::npos && parse(withSection(out, "730390", cleared), "730390").compareModel.empty(),
                "a compare model taken off is written empty where there was one");
      }
      // (2.7.11) a model on the line's other side (neural_compare.h). (3.0.32) Models only: 2.7.11's look (`compare_look`, `vs.` lines) is
      // read as nothing and dropped from the section written again; both sides wear the page's look
      {
        const std::string file = "[default]\ncompare_look = A\nvs.preset = light\nvs.style = natural\n\n[730390]\ncompare_model = other\ncompare_look = B\nvs.intensity = 0.50\ncompare_swap = 1\nunknown = 3\n";
        const Settings all = parse(file, ""), game = parse(file, "730390");
        require(all.compareModel.empty() && !all.compareSwap && all.preset == Settings{}.preset, "the default's old look counts for nothing");
        require(game.compareModel == "other" && game.compareSwap, "the game's model and swap");
        const std::string out = withSection(file, "730390", game);
        require(out.find("vs.intensity") == std::string::npos && out.find("compare_look = B") == std::string::npos && out.find("compare_model = other") != std::string::npos &&
                    out.find("unknown = 3") != std::string::npos && out.find("compare_look = A\nvs.preset = light") != std::string::npos && parse(out, "730390").compareSwap,
                "written again: the game's old look gone, the default's section untouched: " + out);
        Settings off = game;
        off.compareModel.clear(), off.compareSwap = false;
        const std::string none = withSection(out, "730390", off);
        require(parse(none, "730390").compareModel.empty() && !parse(none, "730390").compareSwap &&
                    withSection("", "5", Settings{}).find("compare_swap") == std::string::npos,
                "taken off, and never written where never chosen: " + none);
        require(neuralcompare::comparing("official", "neural-re-detailer") && neuralcompare::comparing("", "alpha") && neuralcompare::comparing("", "official") && !neuralcompare::comparing("", "neural-re-detailer") &&
                    !neuralcompare::comparing("alpha", "alpha") && !neuralcompare::comparing("alpha", ""),
                "two models are compared only when the other one is not the page's own");
        require(neuralcompare::title("official", "Oficial (DLSS)", neuralcompare::kKnownTitles) == "Oficial (DLSS)" &&
                    neuralcompare::title("neural-re-detailer", "Oficial (DLSS)", neuralcompare::kKnownTitles) == "Neural Re-Detailer" &&
                    neuralcompare::title("my-model", "Oficial (DLSS)", {{"my-model", "Mine"}}) == "Mine" && neuralcompare::title("folder", "O", {}) == "folder",
                "each model by its name: the official one, a curated one by its entry's name, one of the user's by its folder");
        require(neuralcompare::oldLookKey("compare_look") && neuralcompare::oldLookKey("vs.preset") && !neuralcompare::oldLookKey("compare_model"), "the old keys");
        std::string l, r;
        neuralcompare::sides("Oficial", "Re", true, false, &l, &r);
        require(l == "Re" && r == "Oficial", "the page's model right of the line");
        neuralcompare::sides("Oficial", "Re", true, true, &l, &r);
        require(l == "Oficial" && r == "Re", "and left when swapped");
        neuralcompare::sides("Oficial", "Original", false, false, &l, &r);
        require(l.empty() && r.empty(), "nothing compared: the usual signs");
      }
      // a section edited by hand with the network's values above its preset: written, they go below it, and they still count
      const std::string hand = "[730390]\nlocal_tone = 0.40\nintensity = 0.60\nunknown = 3\npreset = overdrive\nstyle = natural\n";
      const Settings read = parse(hand, "730390");
      require(read.preset == 3 && std::fabs(read.tone - 1.25f) < 1e-4f, "as the plugin reads it, the preset undoes the lines above it");
      Settings mine = read;
      mine.tone = 0.40f;
      const std::string fixed = withSection(hand, "730390", mine);
      const Settings again = parse(fixed, "730390");
      require(std::fabs(again.tone - 0.40f) < 1e-4f && again.preset == 3 && std::fabs(again.intensity - 1.30f) < 1e-4f && fixed.find("unknown = 3") != std::string::npos &&
                  fixed.find("preset = overdrive") < fixed.find("local_tone = 0.40") && fixed.find("preset = overdrive") < fixed.find("intensity = 1.30") &&
                  fixed.find("intensity = 0.60") == std::string::npos,
              "the tone written is the tone read, below the preset: " + fixed);
      // and a section with no preset yet: the values above where it goes are written after it
      const std::string bare = withSection("[default]\nintensity = 0.4\n", "", parse("[default]\nintensity = 0.4\n", ""));
      require(std::fabs(parse(bare, "").intensity - 0.4f) < 1e-4f && bare.find("preset = remix") < bare.find("intensity = 0.40"),
              "an intensity without a preset keeps its value once the preset is written: " + bare);
      // a file from before 2.7.5, with only the preset, the intensity and the style: as it read before
      const Settings old = parse("[default]\nenabled = 1\npreset = moderate\nintensity = 0.9\nstyle = cinematic\n", "");
      require(old.enabled && old.preset == 1 && std::fabs(old.intensity - 0.9f) < 1e-4f && old.style == 2 && std::fabs(old.tone - 0.80f) < 1e-4f &&
                  std::fabs(old.structure - 0.55f) < 1e-4f && std::fabs(old.skin - 0.40f) < 1e-4f && old.autoMask && old.exposure == 1.0f && old.gradeShadows == 0.0f &&
                  presetOf(old) == -1,
              "an older file: its preset, intensity and style, the rest the preset's or the default");
      // a profile is worn over the defaults: the liked «SpatialHub» gives the same look whatever was loaded before
      const Lines liked = {{"placement", "before"}, {"preset", "remix"}, {"intensity", "1.00"}, {"style", "natural"}, {"compare", "off"},
                           {"compare_split", "0.50"}, {"debug", "tint"}, {"model_resolution", "1"}, {"passes", "1"}, {"history", "1"}, {"exposure", "1.00"}};
      Settings page;
      page.enabled = true, page.forge = true, page.own = true, page.tone = 1.7f, page.structure = 0.1f, page.skin = 1.9f, page.autoMask = false;
      page.exposure = 3.0f, page.colorStrength = 0.2f, page.gradeShadows = 0.5f, page.gradeContrast = -0.6f, page.gradeSaturation = 0.7f, page.gradeWarmth = -0.8f;
      page.style = 2, page.passes = 3;
      Settings first;
      wear(page, liked), wear(first, liked);
      require(page.enabled && page.forge && page.own && page.placement == 0 && page.preset == 4 && std::fabs(page.tone - 0.30f) < 1e-4f &&
                  std::fabs(page.structure - 0.70f) < 1e-4f && std::fabs(page.skin - 0.50f) < 1e-4f && page.style == 1 && page.exposure == 1.0f && page.autoMask &&
                  page.colorStrength == 1.0f && page.gradeShadows == 0.0f && page.gradeContrast == 0.0f && page.gradeSaturation == 0.0f && page.gradeWarmth == 0.0f &&
                  page.passes == 1,
              "«SpatialHub» over a page with a grade and its own tone: Remix's values, natural, no grade, the mask on; the page stays on and keeps its switch");
      require(look(page) == look(first) && !first.enabled, "the same look as when it is the first one loaded");
      Settings kept;
      kept.placement = 2, kept.debug = "insets";
      wear(kept, {{"style", "cinematic"}});
      require(kept.placement == 2 && kept.debug == "insets" && kept.style == 2 && kept.preset == 4, "what a profile does not say of where it acts stays the page's");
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
      require(std::string(kInstallCommand).find("/the-cave-dweller/spatialhub-neural/main/install.sh | SPATIALHUB_PLUGIN_HOST_QUERY=1 sh") != std::string::npos &&
                  std::string(kInstallCommand).find("sudo") == std::string::npos,
              "how to install it: its repository's one-line installer, for one user");
    }

    // (3.2) history always on, the network on every frame and no zones' tint: the panel puts back what it no longer offers
    {
      using namespace neuralown;
      const std::string left = "# mine\n[default]\nhistory = 0\nmodel_interval = 3\n\n[730390]\n  history=0 \nfoveated_overlay = 1\n[desktop]\nhistory = still\nmodel_interval = 1\n";
      bool changed = false;
      const std::string fixed = withFixedLines(left, &changed);
      require(changed && fixed.find("# mine") == 0 && parse(fixed, "").history && parse(fixed, "").modelInterval == 1 && parse(fixed, "730390").history &&
                  fixed.find("foveated_overlay = 0") != std::string::npos && fixed.find("history = still") != std::string::npos,
              "history on, every frame and no tint, wherever a section said otherwise; the viewer's «still» stays: " + fixed);
      bool again = true;
      require(withFixedLines(fixed, &again) == fixed && !again, "a file already right is the same file");
      require(writeWhole(left) && settleFixedLines() && !settleFixedLines(), "settled in the file once, and not written again");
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
      // (4.0) the layer loaded for the direct frames alone (capa/direct_share.h): the game's own switch has it off, and the plugin never comes in
      require(!loadedFrom(env("ODYSSEYVK=1\nSPATIALHUB_LAYER_BRIDGE=1\nSPATIALHUB_NEURAL=1\n"), "", false).ours &&
                  loadedFrom(env("ODYSSEYVK=1\nSPATIALHUB_LAYER_BRIDGE=0\nSPATIALHUB_NEURAL=1\n"), "", false).ours,
              "a layer that is in for the frames alone brings no plugin");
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
