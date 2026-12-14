// test_gamescope_device.cpp — src/gamescope_device.h: the card a gamescope command line asks for.
// g++ -std=c++17 -I src tools/test_gamescope_device.cpp -o /tmp/test_gamescope_device && /tmp/test_gamescope_device
#include "gamescope_device.h"

#include <unistd.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

static int fails = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  fails += ok ? 0 : 1;
}

int main() {
  using namespace gamescopedevice;
  check(fromArgs({"gamescope", "-f", "--prefer-vk-device", "10de:2684", "--", "env", "game"}) == "10de:2684", "separate value");
  check(fromArgs({"/usr/bin/gamescope", "--prefer-vk-device=10DE:2C02", "--", "game"}) == "10de:2c02", "joined value, lower case");
  check(fromArgs({"gamescope", "-f", "--", "game", "--prefer-vk-device", "10de:2684"}).empty(), "the game's own arguments after -- do not count");
  check(fromArgs({"gamescope", "--prefer-vk-device", "--", "game"}).empty(), "a flag without value is ignored");
  check(fromArgs({"gamescope", "-w", "3840"}).empty(), "no device");
  check(fromOptions("-S fsr  --prefer-vk-device 10de:2684 --adaptive-sync") == "10de:2684", "the hub's gamescope options");
  check(fromOptions("").empty(), "empty options");
  check(isGamescope("gamescope") && isGamescope("/usr/bin/gamescope"), "gamescope by name or path");
  check(!isGamescope("gamescopereaper") && !isGamescope("/usr/bin/gamescope-wsi"), "not the reaper or another tool");
  /* a fake /proc: game 40 → env 30 → gamescopereaper 20 → gamescope 10 → 1 */
  namespace fs = std::filesystem;
  const fs::path root = fs::temp_directory_path() / ("gamescope-device-test-" + std::to_string(::getpid()));
  auto proc = [&](int pid, int parent, std::vector<std::string> argv) {
    fs::create_directories(root / std::to_string(pid));
    std::ofstream c(root / std::to_string(pid) / "cmdline", std::ios::binary);
    for (const auto &a : argv) c << a << '\0';
    std::ofstream(root / std::to_string(pid) / "stat") << pid << " (" << argv[0].substr(argv[0].rfind('/') + 1) << ") S " << parent << " 1 1\n";
  };
  proc(10, 1, {"gamescope", "-f", "--prefer-vk-device", "10de:2684", "--", "env", "X=1", "spatialhub", "game"});
  proc(20, 10, {"gamescopereaper", "--", "env", "X=1", "spatialhub", "game"});
  proc(30, 20, {"/usr/bin/env", "X=1", "spatialhub", "game"});
  proc(40, 30, {"/usr/local/bin/spatialhub", "game", "--prefer-vk-device", "10de:2c02"});
  check(runningDevice(30, root.string()) == "10de:2684", "found three parents up, past the reaper");
  check(runningDevice(40, root.string()) == "10de:2684", "the game's own arguments do not count");
  proc(50, 1, {"/usr/bin/bash"});
  check(runningDevice(50, root.string()).empty(), "no gamescope among the parents");
  check(runningDevice(99, root.string()).empty(), "a process that is gone");
  fs::remove_all(root);
  std::printf("%s\n", fails ? "FAILED" : "all passed");
  return fails ? 1 : 0;
}
