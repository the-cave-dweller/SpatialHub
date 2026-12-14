/* game_library.cpp — (Windows, M8 of docs/PORT-WINDOWS.md) where Steam is, for src/game_library.h: the folder the registry
   names (HKCU\Software\Valve\Steam\SteamPath, else the machine's InstallPath), or SPATIALHUB_STEAM, as the anticheat check
   finds it (src/windows/anticheat_env.h). The libraries, the games and the covers are then read as on Linux. */
#include "game_library.h"

#include "windows/anticheat_env.h"

namespace gamelib {

std::vector<std::string> steamRoots() {
  std::vector<std::string> out;
  const std::filesystem::path root = anticheatwin::steamRoot();
  if (!root.empty()) out.push_back(textOf(root));
  return out;
}

}  // namespace gamelib
