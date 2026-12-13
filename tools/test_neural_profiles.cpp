// CPU-only check of the neural rendering section's named profiles (src/neural_profiles.h). Everything it writes goes to a
// temporary folder named in the environment it sets.
//   c++ -std=c++17 -O2 tools/test_neural_profiles.cpp -o /tmp/test_neural_profiles && /tmp/test_neural_profiles
#include "../src/neural_plugin_ctl.h"
#include "../src/neural_profiles.h"
#include "../src/neural_fovea.h"

#include <cmath>
#include <map>
#include <stdexcept>

namespace {
void require(bool ok, const std::string &message) {
  if (!ok) throw std::runtime_error(message);
}
}  // namespace

int main() {
  try {
    using namespace neuralprofiles;
    char tmpl[] = "/tmp/spatialhub-neural-profiles.XXXXXX";
    const char *made = mkdtemp(tmpl);
    require(made != nullptr, "no temporary folder");
    const std::string home = made;
    setenv("HOME", home.c_str(), 1);
    setenv("XDG_CONFIG_HOME", (home + "/config").c_str(), 1);
    require(root() == home + "/config/spatialhub/plugins/neural/profiles", "where they are kept");

    // names
    require(cleanName("  Noche lluviosa  ") == "Noche lluviosa" && cleanName("Ñandú 4K") == "Ñandú 4K", "a name with spaces and accents");
    for (const char *bad : {"", "   ", "a/b", "a\\b", "a:b", "a.b", "..", "a|b", "a\tb", "12345678901234567890123456789012345678901"})
      require(cleanName(bad).empty(), std::string("a name that will not do: ") + bad);
    require(validOwner("730390") && validOwner("default") && validOwner("heroic-abc_1") && !validOwner("") && !validOwner("../x") && !validOwner("a b"), "owners");

    // nothing saved
    require(list(kOurs, "730390").empty() && list(kForge, kEveryone).empty(), "an empty home has no profiles");
    Values got;
    require(!load(kOurs, "730390", "Nada", &got) && !remove(kOurs, "730390", "Nada"), "what is not there");

    // save, list, load: each backend and each owner apart
    const Values soft = {{"placement", "before"}, {"preset", "light"}, {"intensity", "0.45"}, {"style", "natural"}};
    const Values hard = {{"placement", "both"}, {"preset", "overdrive"}, {"intensity", "1.30"}, {"style", "cinematic"}};
    std::string err;
    require(save(kOurs, "730390", "Suave", soft, &err) && save(kOurs, "730390", "Fuerte", hard, &err), "save: " + err);
    require(save(kOurs, kEveryone, "Para todos", soft, &err) && save(kForge, "730390", "Suave", {{"intensity", "0.7"}}, &err), "save elsewhere: " + err);
    require(list(kOurs, "730390") == std::vector<std::string>({"Fuerte", "Suave"}), "a game's own, in order");
    require(list(kOurs, kEveryone) == std::vector<std::string>({"Para todos"}) && list(kForge, "730390") == std::vector<std::string>({"Suave"}) &&
                list(kOurs, "1091500").empty(),
            "each backend and each owner apart");
    require(load(kOurs, "730390", "Fuerte", &got) && got == hard, "what was saved comes back");
    require(save(kOurs, "730390", "Suave", hard, &err) && load(kOurs, "730390", "Suave", &got) && got == hard, "saving again under a name replaces it");
    require(!save(kOurs, "730390", "a/b", soft) && !save(kOurs, "../x", "Suave", soft), "a bad name or owner is refused");

    // rename and remove
    require(rename(kOurs, "730390", "Suave", "Tarde") && list(kOurs, "730390") == std::vector<std::string>({"Fuerte", "Tarde"}), "rename");
    require(!rename(kOurs, "730390", "Tarde", "Fuerte") && !rename(kOurs, "730390", "Tarde", "x/y") && !rename(kOurs, "730390", "Nada", "Otro"),
            "a taken name, a bad one, or nothing to rename");
    require(remove(kOurs, "730390", "Tarde") && list(kOurs, "730390") == std::vector<std::string>({"Fuerte"}), "remove");

    // a file touched by hand
    require(parse("# x\n intensity = 0.5 \nbroken line\n = 3\nstyle=2\n") == Values({{"intensity", "0.5"}, {"style", "2"}}), "comments and broken lines");

    // (2.7.3) a profile of ours carries the network's own settings too (neural_plugin_ctl.h, look and wear): the resolution, the passes
    // with their scales and strengths, and the history; and one written by hand or by an older version still loads
    {
      neuralown::Settings page;
      page.enabled = true, page.placement = 3, page.preset = 4, page.style = 1, page.modelResolution = 0.58f, page.passes = 2;
      page.pass2Scale = 0.5f, page.pass2Intensity = 0.4f, page.history = false;
      require(save(kOurs, "730390", "Con pases", neuralown::look(page), &err), "save a look with the new keys: " + err);
      require(load(kOurs, "730390", "Con pases", &got), "and load it");
      neuralown::Settings other;
      other.enabled = true, other.passes = 3, other.history = true, other.modelResolution = 1.0f;
      neuralown::wear(other, got);
      require(other.enabled && other.placement == 3 && other.preset == 4 && other.style == 1 && std::fabs(other.modelResolution - 0.58f) < 1e-3f && other.passes == 2 &&
                  std::fabs(other.pass2Scale - 0.5f) < 1e-3f && std::fabs(other.pass2Intensity - 0.4f) < 1e-2f && other.history,
              "the page wears all of it, and stays on (the history always on since 3.2)");
      // «SpatialHub», the general profile kept by hand with `exposure`, a key this program does not know: it loads, and is left as it is
      const std::string liked = "placement = before\npreset = remix\nintensity = 1.00\nstyle = natural\ncompare = off\ncompare_split = 0.50\ndebug = tint\n"
                                "model_resolution = 1\npasses = 1\nhistory = 1\nexposure = 1.00\n";
      require(save(kOurs, kEveryone, "SpatialHub", parse(liked), &err) && load(kOurs, kEveryone, "SpatialHub", &got) && got.size() == 11, "the liked profile is kept as it was written");
      neuralown::Settings third;
      third.enabled = false, third.passes = 3, third.modelResolution = 0.5f;
      neuralown::wear(third, got);
      require(!third.enabled && third.preset == 4 && third.style == 1 && third.passes == 1 && third.modelResolution == 1.0f && third.history && third.placement == 0,
              "and puts a page's look back without turning it on");
    }

    // (2.7.5) the profiles the plugin comes with, in its own folder: sorted by their `order`, then by name; a name that will not do is
    // left out, `order` is not a value, and a missing or empty folder has none
    {
      const std::string folder = home + "/plugin/profiles";
      require(builtins("").empty() && builtins(folder).empty(), "no folder, no built-ins");
      require(system(("mkdir -p '" + folder + "/Carpeta.conf'").c_str()) == 0, "mkdir");
      require(builtins(folder).empty(), "an empty folder (a folder named like a profile is not one)");
      const auto put = [&](const std::string &file, const std::string &text) { std::ofstream(folder + "/" + file, std::ios::binary | std::ios::trunc) << text; };
      put("Fiel.conf", "# faithful\norder = 10\npreset = reference\nstyle = natural\n");
      put("Luz cálida.conf", "order = 20\npreset = remix\ngrade_warmth = 0.30\n");
      put("Detalle.conf", "order = 20\nlocal_structure = 1.40\n");
      put("Sin orden.conf", "preset = light\n");
      put("Mal orden.conf", "order = pronto\npreset = moderate\n");
      put("a.b.conf", "preset = overdrive\n");
      put("notas.txt", "not a profile\n");
      put(".conf", "preset = overdrive\n");
      const std::vector<Builtin> got = builtins(folder);
      std::vector<std::string> names;
      for (const Builtin &b : got) names.push_back(b.name);
      require(names == std::vector<std::string>({"Fiel", "Detalle", "Luz cálida", "Mal orden", "Sin orden"}),
              "sorted by order then name, the bad names and other files left out");
      require(got[0].order == 10 && got[0].values == Values({{"preset", "reference"}, {"style", "natural"}}) && got[1].order == 20 &&
                  got[1].values == Values({{"local_structure", "1.40"}}) && got[2].values == Values({{"preset", "remix"}, {"grade_warmth", "0.30"}}) &&
                  got[3].order == 100 && got[3].values == Values({{"preset", "moderate"}}) && got[4].order == 100,
              "`order` sorts them and is not one of their values; without a number it is 100");
      require(list(kOurs, kEveryone) == std::vector<std::string>({"Para todos", "SpatialHub"}) && root().find(folder) == std::string::npos,
              "they are not the user's: listing the user's general profiles does not see them");
      require(system(("rm -rf '" + home + "/plugin'").c_str()) == 0 && builtins(folder).empty(), "the folder gone, none");
    }

    // Neural Forge: what a page shows, and what to send to put a profile back
    std::map<std::string, std::string> saved = {{"placement", "1"}, {"intensity", "1"}, {"local_tone", "0.3"}, {"style", "0"}, {"enabled", "1"}, {"mask_sky", "1"}};
    const auto now = [&](const std::string &k) { return saved.count(k) ? saved[k] : std::string(); };
    const Values shot = forgeSnapshot(now);
    require(shot == Values({{"placement", "1"}, {"intensity", "1"}, {"local_tone", "0.3"}, {"style", "0"}, {"mask_sky", "1"}}),
            "the section's settings in its order, without the model's switch and without what has no value");
    require(forgeChanges(shot, now).empty(), "putting back what is there sends nothing");
    saved["intensity"] = "1.0", saved["style"] = "2", saved["local_tone"] = "0.80";
    require(forgeChanges(shot, now) == Values({{"local_tone", "0.3"}, {"style", "0"}}), "only what differs; 1 and 1.0 are the same value");
    require(forgeChanges({{"enabled", "0"}, {"rm", "-rf"}, {"intensity", ""}, {"passes", "2"}}, now) == Values({{"passes", "2"}}),
            "a profile cannot switch the model, nor send what the section does not edit, nor an empty value");

    // (3.1.2) THE PRESETS: a page's whole state kept, put back, picked, renamed and deleted (the panel's rows are in test_neural_section)
    {
      neuralown::Settings page;
      page.preset = 3, page.intensity = 1.3f, page.style = 1, page.passes = 2, page.modelResolution = 0.5f, page.history = false, page.model = "mine";
      page.pass2Scale = 0.75f, page.modelInterval = 2;
      neuralfovea::Settings area;
      area.on = true, area.follow = neuralfovea::Middle, area.size = 2, area.scale = 1.5f, area.passArea[1] = false;
      Values all = neuralown::look(page);
      for (auto &line : neuralfovea::profileLines(area)) all.push_back(line);
      require(save(kOurs, "730390", "Noche", all) && save(kOurs, kEveryone, "Para todos 2", neuralown::look(neuralown::Settings())), "two presets saved");
      // put back over a page with other values: its look, its cost and passes, and «Detalle donde miras»
      Values got;
      require(load(kOurs, "730390", "Noche", &got) && got == all, "kept as it was");
      neuralown::Settings other;
      other.enabled = true, other.style = 2, other.passes = 1, other.history = true;
      neuralown::wear(other, got);
      require(other.enabled && other.preset == 3 && std::fabs(other.intensity - 1.3f) < 1e-6f && other.style == 1 && other.passes == 2 &&
                  std::fabs(other.modelResolution - 0.5f) < 1e-6f && other.history && other.model == "mine" && other.modelInterval == 1 &&
                  std::fabs(other.pass2Scale - 0.75f) < 1e-6f,
              "worn: the look, the model, the passes and the resolution (history on and every frame since 3.2); the switch stays the page's");
      neuralfovea::Settings back;
      require(neuralfovea::inProfile(got) && !neuralfovea::inProfile(neuralown::look(page)), "it says something of the area; a look alone does not");
      neuralfovea::take(back, got);
      require(back.on && back.follow == neuralfovea::Middle && back.size == 2 && std::fabs(back.scale - 1.5f) < 1e-6f && back.faces && back.passArea[0] &&
                  !back.passArea[1] && back.passArea[2] && back.contour == area.contour,
              "«Detalle donde miras» back as it was");
      for (const auto &kv : neuralfovea::profileLines(area))
        require(kv.first.find("panel") == std::string::npos && kv.first.find("webcam") == std::string::npos && kv.first.find("overlay") == std::string::npos,
                "nothing of the monitor's own in it: " + kv.first);
      // the picker: the game's own first, then the ones for every game; and which one the page shows now
      const std::vector<Pick> picked = picks(kOurs, "730390", kEveryone);
      const size_t mine = list(kOurs, "730390").size(), general = list(kOurs, kEveryone).size();
      const auto noche = std::find(picked.begin(), picked.end(), Pick{"730390", "Noche"});
      require(picked.size() == mine + general && noche != picked.end() && picked[mine - 1].owner == "730390" && picked[mine].owner == kEveryone &&
                  picks(kOurs, kEveryone, kEveryone).size() == general,
              "the game's own first, then everybody's; on everybody's page, once");
      Values shown = neuralown::look(other);
      for (auto &line : neuralfovea::profileLines(back)) shown.push_back(line);
      require(matches(got, shown) && shownNow(kOurs, picked, shown) == (int)(noche - picked.begin()), "worn, the page shows it");
      for (auto &kv : shown)
        if (kv.first == "intensity") kv.second = "1.0";
      require(!matches(got, shown) && shownNow(kOurs, picked, shown) == -1, "one value moved: none is shown");
      require(matches({{"intensity", "1"}}, {{"intensity", "1.00"}}) && !matches({}, shown) && !matches({{"nothing", "1"}}, shown),
              "numbers as numbers; an empty profile, or one sharing nothing, is not shown");
      neuralviewer::Settings viewerLook;
      require(save(kViewer, "video", "Legacy", {{"style", "default"}, {"model_interval", "2"}}), "save a legacy viewer look");
      const std::vector<Pick> viewerPicks = {{"video", "Legacy"}};
      require(shownNow(kViewer, viewerPicks, neuralviewer::look(viewerLook)) == 0, "the old look matches with reuse off");
      viewerLook.reuseEdits = true;
      require(shownNow(kViewer, viewerPicks, neuralviewer::look(viewerLook)) == -1, "the old look does not match with reuse on");
      require(save(kViewer, "video", "Reuse", neuralviewer::look(viewerLook)), "save a viewer look with explicit reuse");
      Values savedReuse;
      require(load(kViewer, "video", "Reuse", &savedReuse), "read the opted-in viewer look");
      viewerLook.reuseEdits = false;
      neuralviewer::wear(viewerLook, savedReuse);
      require(viewerLook.reuseEdits, "the named viewer look restores reuse");
      // renamed and deleted
      const auto listed = [&](const char *n) {
        const std::vector<std::string> l = list(kOurs, "730390");
        return std::find(l.begin(), l.end(), n) != l.end();
      };
      require(rename(kOurs, "730390", "Noche", "Noche fría") && listed("Noche fría") && !listed("Noche") && list(kOurs, "730390").size() == mine, "renamed");
      require(save(kOurs, "730390", "Otra", all) && !rename(kOurs, "730390", "Noche fría", "Otra") && !rename(kOurs, "730390", "Otra", "a/b"),
              "not over another, nor to a name that will not do");
      require(load(kOurs, "730390", "Noche fría", &got) && got == all, "the same values under the new name");
      require(remove(kOurs, "730390", "Noche fría") && remove(kOurs, "730390", "Otra") && list(kOurs, "730390").size() == mine - 1 &&
                  remove(kOurs, kEveryone, "Para todos 2"),
              "deleted");
    }

    // Persist every selector mode through the host file and a named profile. Switching away
    // from Depth must also clear the prototype switch for plugins that still read it.
    {
      const std::string screen = "FOVEA-TEST", owner = "123456", scope = "app:" + owner;
      for (const double aspect : {4.0 / 3.0, 16.0 / 9.0, 21.0 / 9.0, 32.0 / 9.0}) {
        const auto fresh = neuralfovea::initialFor(aspect);
        const int expected = aspect > 2.1 ? neuralfovea::Head : neuralfovea::Depth;
        require(fresh.on && fresh.passArea[0] && fresh.faces && fresh.follow == expected,
                "the first pass starts by area with screen-appropriate steering and face detail");
      }
      for (const auto &[mode, word] : std::vector<std::pair<int, std::string>>{
               {neuralfovea::Depth, "depth"},
               {neuralfovea::Middle, "middle"}, {neuralfovea::Head, "head"}}) {
        neuralfovea::Settings area;
        area.on = true;
        area.follow = mode;
        require(neuralfovea::writeScope("", area, true, screen) && neuralfovea::read(screen).follow == mode,
                "monitor mode on disk: " + word);
        require(neuralfovea::writeScope(scope, area, true, screen), "write game mode: " + word);
        std::string text;
        require(neuralown::readFile(neuralown::configPath(), &text), "read host settings");
        const auto lines = neuralfovea::sectionLines(text, owner + "@" + screen);
        for (const auto &key : Values{{"foveated_follow", word}, {"foveated_near", mode == neuralfovea::Depth ? "1" : "0"}})
          require(std::count(lines.begin(), lines.end(), key) == 1, "host " + key.first + " for " + word);
        require(neuralfovea::readScope(scope, screen).follow == mode, "read game mode: " + word);
        const auto profile = neuralfovea::profileLines(area);
        require(save(kOurs, owner, word, profile) && load(kOurs, owner, word, &got) && neuralfovea::inProfile(got),
                "save and load mode profile: " + word);
        neuralfovea::Settings restored;
        restored.follow = mode == neuralfovea::Depth ? neuralfovea::Middle : neuralfovea::Depth;
        neuralfovea::take(restored, got);
        require(restored.follow == mode && restored.on && matches(got, neuralfovea::profileLines(restored)), "wear mode profile: " + word);
      }

      neuralfovea::Settings worn;
      worn.follow = neuralfovea::Middle;
      neuralfovea::take(worn, {{"foveated_near", "1"}});
      require(worn.follow == neuralfovea::Depth, "prototype near switch alone selects Depth");
      neuralfovea::take(worn, {{"foveated", "1"}, {"foveated_faces", "0"}});
      require(worn.follow == neuralfovea::Depth && worn.faces, "a partial older profile keeps the chosen mode");
      for (const auto &word : {"motion", "middle", "head"}) {
        const Values legacy = {{"foveated", "1"}, {"foveated_follow", word}};
        worn.follow = neuralfovea::Depth;
        neuralfovea::take(worn, legacy);
        const std::string expected = std::string(word) == "motion" ? "depth" : word;
        require(neuralfovea::followWord(worn.follow) == expected && matches(legacy, neuralfovea::profileLines(worn)),
                std::string("legacy mode applies over Depth and still matches: ") + word);
      }

      const std::string prototype = "[viewer]\nfoveated = 1\nfoveated_near = 1\nfoveated_follow = motion\n";
      require(neuralown::writeWhole(prototype) && neuralviewer::needsFaceDetection(neuralviewer::linesOf(prototype, "viewer")) && !neuralfovea::wantsHead("*"),
              "a fresh selective viewer profile requests scene faces without head tracking");
      require(neuralfovea::readScope("sec:viewer", screen).follow == neuralfovea::Depth,
              "the prototype near switch wins over its old follow key in the same section");
      const auto facesNeeded = [&](const std::string &extra) { return neuralviewer::needsFaceDetection(neuralviewer::linesOf(prototype + extra, "viewer")); };
      require(facesNeeded("foveated_faces = 0\n"),
              "legacy face opt-outs still preserve detected faces");
      require(!facesNeeded("passes = 1\npass1_coverage = whole\npass2_coverage = area\n") &&
                  facesNeeded("passes = 2\npass1_coverage = whole\npass2_coverage = area\n") &&
                  !facesNeeded("passes = 2\npass1_coverage = whole\npass2_coverage = whole\n") &&
                  !facesNeeded("foveated = 0\n") && !facesNeeded("foveated = 0\n[video]\nfoveated = 1\n"),
              "face detection considers only active passes and the active page");
      // An old per-game choice can sit above a prototype or modern general viewer section.
      const std::string inherited = "[viewer]\nfoveated_follow = depth\nfoveated_near = 1\n"
                                    "[viewer:123456]\nfoveated_follow = middle\n";
      require(neuralown::writeWhole(inherited), "write inherited viewer settings");
      require(neuralfovea::readScope("sec:viewer:123456", screen).follow == neuralfovea::Middle &&
                  neuralfovea::readScope("sec:viewer:456789", screen).follow == neuralfovea::Depth,
              "a legacy game override wins; its sibling inherits Depth");
      const auto effective = parse(neuralviewer::moduleLines(inherited, "viewer:123456"));
      std::string near = "0";
      for (const auto &[key, value] : effective)
        if (key == "foveated_near") near = value;
      require(near == "0", "the plugin also clears inherited Depth for the legacy game override");
    }

    require(system(("rm -rf '" + home + "'").c_str()) == 0, "cleanup");
    std::puts("test_neural_profiles: passed");
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "test_neural_profiles: FAILED: %s\n", e.what());
    return 1;
  }
}
