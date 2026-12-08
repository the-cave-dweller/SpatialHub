// Which processes the layer stands aside in (capa/process_role.h): launchers and helpers out, the game always in.
// g++ -std=c++20 -O1 -Wall -o /tmp/test_process_role tools/test_process_role.cpp && /tmp/test_process_role
#include "../capa/process_role.h"

#include <cstdio>

static int fails = 0;
static void expect(bool helper, const std::vector<std::string> &names, const std::string &game, const char *what) {
  const procrole::Role r = procrole::classify(names, game);
  if (r.helper != helper) {
    std::printf("FAIL %s: helper %d, expected %d (name «%s», %s)\n", what, r.helper, helper, r.name.c_str(), r.reason.c_str());
    fails++;
  }
}

int main() {
  // argv as Wine leaves it, and the program behind Wine's own loaders
  if (procrole::programName({"C:\\Program Files (x86)\\Steam\\steamapps\\common\\Cyberpunk 2077\\REDprelauncher.exe", "--launcher-skip"}) !=
      "redprelauncher.exe")
    std::printf("FAIL Windows path\n"), fails++;
  if (procrole::programName({"/usr/lib/wine/wine64-preloader", "Z:\\mnt\\games\\Game.exe"}) != "game.exe")
    std::printf("FAIL behind wine64-preloader\n"), fails++;
  if (procrole::programName({"/home/u/.local/share/Steam/steamapps/common/Foo/foo.x86_64"}) != "foo.x86_64")
    std::printf("FAIL native path\n"), fails++;

  // the measured case: Cyberpunk 2077 through REDprelauncher, under Proton
  expect(true, {"REDprelauncher.exe", "REDprelauncher."}, "Cyberpunk2077.exe", "REDprelauncher");
  expect(true, {"REDlauncher.exe", "REDlauncher.exe"}, "Cyberpunk2077.exe", "REDlauncher");
  expect(true, {"QtWebEngineProcess.exe", "QtWebEngineProc"}, "Cyberpunk2077.exe", "QtWebEngineProcess");
  expect(true, {"xalia.exe"}, "", "Proton's xalia");
  expect(false, {"Cyberpunk2077.exe", "Cyberpunk2077.e"}, "Cyberpunk2077.exe", "the game");
  expect(false, {"", "Cyberpunk2077.e"}, "C:\\Games\\Cyberpunk 2077\\bin\\x64\\Cyberpunk2077.exe", "the game by its comm alone");
  expect(false, {"Cyberpunk2077.exe"}, "", "the game without the launcher's word");

  // the store launchers and helpers by name or pattern
  expect(true, {"EADesktop.exe"}, "", "EA app");
  expect(true, {"upc.exe"}, "", "Ubisoft Connect");
  expect(true, {"UbisoftGameLauncher64.exe"}, "", "Ubisoft's game launcher");
  expect(true, {"EpicGamesLauncher.exe"}, "", "Epic");
  expect(true, {"Launcher.exe"}, "GTA5.exe", "Rockstar's launcher");
  expect(true, {"PlayGTAV.exe"}, "GTA5.exe", "Rockstar's bootstrapper");
  expect(true, {"dowser.exe"}, "", "Paradox");
  expect(true, {"ParadoxLauncher.exe"}, "", "Paradox launcher");
  expect(true, {"MassEffectLauncher.exe"}, "MassEffect1.exe", "a game's own launcher");
  expect(true, {"CefSharp.BrowserSubprocess.exe"}, "", "CEF");
  expect(true, {"steamwebhelper"}, "", "Steam's web helper");
  expect(true, {"CrashReportClient.exe"}, "", "Unreal's crash reporter");
  expect(true, {"UnityCrashHandler64.exe"}, "", "Unity's crash handler");
  expect(true, {"start_protected_game.exe"}, "", "EAC bootstrapper");
  expect(true, {"EasyAntiCheat_EOS_Setup.exe"}, "", "EAC setup");
  expect(true, {"DayZ_BE.exe"}, "DayZ_x64.exe", "BattlEye bootstrapper");
  expect(true, {"vc_redist.x64.exe"}, "", "redistributable");

  // games stay games
  expect(false, {"Raji.exe"}, "", "Raji");
  expect(false, {"Stray-Win64-Shipping.exe"}, "", "Stray");
  expect(false, {"GTA5.exe"}, "GTA5.exe", "GTA V");
  expect(false, {"eldenring.exe"}, "", "Elden Ring");
  expect(false, {"vkcube"}, "", "vkcube");
  expect(false, {}, "", "no name at all");
  // the game's own executable wins over any pattern its name carries
  expect(false, {"GameLauncher.exe"}, "GameLauncher.exe", "a game named like a launcher");
  expect(false, {"GameLauncher.exe", "GameLauncher.ex"}, "Z:\\games\\gamelauncher.exe", "the same, by path and case");

  if (fails) {
    std::printf("%d failure(s)\n", fails);
    return 1;
  }
  std::printf("process_role: ok\n");
  return 0;
}
