// CPU-only check of the neural rendering section's named profiles (src/neural_profiles.h). Everything it writes goes to a
// temporary folder named in the environment it sets.
//   c++ -std=c++17 -O2 tools/test_neural_profiles.cpp -o /tmp/test_neural_profiles && /tmp/test_neural_profiles
#include "../src/neural_profiles.h"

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

    require(system(("rm -rf '" + home + "'").c_str()) == 0, "cleanup");
    std::puts("test_neural_profiles: passed");
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "test_neural_profiles: FAILED: %s\n", e.what());
    return 1;
  }
}
