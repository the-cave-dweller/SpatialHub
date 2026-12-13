// CPU-only fixture. Link src/json_mini.cpp and src/util.cpp; pass a private temporary directory.
#include "../src/reflex_notice.h"
#include "../capa/reflex_state.h"

#include <iostream>

static int failed;
static void check(bool value, const char *message) {
  if (!value) { std::cerr << message << '\n'; ++failed; }
}

static std::string document(std::string reflex, std::string master, std::string dlss, std::string extra = "") {
  return R"({"data":[{"group_name":"/video/display","options":[{"name":"ReflexMode","value":)" + reflex +
         R"(,"values":["Enabled","Enabled + Boost"]}]},{"group_name":"/graphics/presets","options":[{"name":"FrameGeneration","value":)" +
         master + R"(},{"name":"DLSSFrameGen","value":)" + dlss + "}" + extra + "]}]}";
}

int main(int argc, char **argv) {
  if (argc != 2) return 2;
  using reflexnotice::compatibleSettings;
  const std::string on = R"("Enabled")", off = R"("Off")";
  check(compatibleSettings(document(on, off, "false")), "Enabled without frame generation");
  check(compatibleSettings(document(R"("Enabled + Boost")", off, "false")), "Boost without frame generation");
  check(!compatibleSettings(document(R"("Disabled")", off, "false")), "A supported option is not an enabled option");
  check(!compatibleSettings(document(on, R"("DLSS")", "true")), "Active native DLSS frame generation");
  check(!compatibleSettings(document(on, off, "true")), "Conflicting frame generation settings");
  check(!compatibleSettings(document(on, "null", "false")) && !compatibleSettings(document(on, off, "null")), "Unknown generation state");
  check(!compatibleSettings(document(on, off, R"("false")")), "An unrecognized type cannot mean disabled");
  check(!compatibleSettings(document(on, off, "false", R"(,{"name":"XESS_FrameGeneration","value":true})")), "Another active in-game generator");
  check(!compatibleSettings("{\"data\":[]}") && !compatibleSettings("{"), "Missing or unreadable settings");
  const uint64_t first = 0x100000008ull, second = 0x100000018ull;
  auto native = reflexstate::signal(reflexstate::Boost, first);
  check(reflexstate::split(native, second) && !reflexstate::split(native, first) && !reflexstate::split(native, 0), "Both device identities matter");
  std::map<std::string, std::string> viewer{{"game_reflex", "boost"}, {"game_reflex_split", "1"}, {"fg_exe", "Cyberpunk2077.exe"}, {"game_reflex_pid", "42"}};
  check(reflexnotice::sourcePid(viewer) == 42, "Presenting process identified");
  for (const auto &bad : std::vector<std::pair<std::string, std::string>>{{"game_reflex", "off"}, {"game_reflex", "unknown"}, {"game_reflex_split", "0"}, {"fg_exe", "REDlauncher.exe"}, {"game_reflex_pid", "42x"}}) {
    auto copy = viewer; copy[bad.first] = bad.second;
    check(!reflexnotice::sourcePid(copy), "Wrong process, route or native state");
  }
  const auto path = std::filesystem::path(argv[1]) / "reflex-hint";
  check(reflexnotice::claim(path) && !reflexnotice::claim(path), "Persistent one-time delivery");
  return failed ? 1 : 0;
}
