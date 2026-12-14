#pragma once
/* inject.h — starting a game with the DirectX hook in it, for `spatialhub game %command%` on Windows (Steam's launch options
   take the same line as on Linux) and, until the program itself builds on Windows, spatialhub-dx-launch.exe
   (tools/windows/dx_launch.cpp): `spatialhub-dx-launch.exe %command%`.

   How. The game is started suspended (CreateProcessW with CREATE_SUSPENDED), spatialhub-dx.dll is loaded into it by a thread
   of ours running LoadLibraryW there, then a second thread runs the DLL's SpatialHubDxInstall, which swaps DXGI's methods
   before the game's first instruction; then the game's main thread is let go. The launcher waits for the game and returns its
   exit code, as Steam expects of what it launched.

   When not. Nothing is injected (the game just starts) when its folder carries an anticheat (capa/anticheat.h, the same list
   as Linux: the viewer then takes the game through Windows Graphics Capture), when the game is 32-bit (the hook is 64-bit
   only for now), when SPATIALHUB_DX=0, or when the DLL is not found. The reason goes to the log and back to the caller.

   The hook's settings go in the game's environment: SPATIALHUB_APPID (Steam's SteamAppId when not given), SPATIALHUB_CONFIG,
   SPATIALHUB_EFFECTS_FOLDER and SPATIALHUB_DX_EFFECTS=game when the game's effects route is the game. Windows only. */
#include <windows.h>

#include <string>
#include <vector>

namespace dxinject {

struct Options {
  std::wstring hookDll;          /* spatialhub-dx.dll; empty: next to the running executable */
  std::string appid;             /* empty: SteamAppId from the environment */
  std::string configDir;         /* %APPDATA%\spatialhub when empty */
  std::string effectsFolder;     /* <configDir>\reshade when empty */
  bool effectsInGame = false;    /* SPATIALHUB_DX_EFFECTS=game */
  bool copies = true;            /* frames and depth to the viewer */
};

struct Result {
  bool started = false;          /* the game runs */
  bool injected = false;         /* with the hook in it */
  DWORD pid = 0;
  HANDLE process = nullptr;      /* the caller closes it */
  std::string reason;            /* why not injected, or why not started */
};

/* `command`: the game's executable and its arguments, as Steam passes %command% */
Result launch(const std::vector<std::wstring> &command, const Options &options);

/* a command line with Windows' quoting rules (CommandLineToArgvW reads it back the same) */
std::wstring commandLine(const std::vector<std::wstring> &args);

}  // namespace dxinject
