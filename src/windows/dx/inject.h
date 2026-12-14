#pragma once
/* inject.h — starting a game with the DirectX hook in it, for `spatialhub game %command%` on Windows (Steam's launch options
   take the same line as on Linux) and, until the program itself builds on Windows, spatialhub-dx-launch.exe
   (tools/windows/dx_launch.cpp): `spatialhub-dx-launch.exe %command%`.

   How. The game is started suspended (CreateProcessW with CREATE_SUSPENDED), spatialhub-dx.dll is loaded into it by a thread
   of ours running LoadLibraryW there, then a second thread runs the DLL's SpatialHubDxInstall, which swaps DXGI's methods
   before the game's first instruction; then the game's main thread is let go. The launcher waits for the game and returns its
   exit code, as Steam expects of what it launched.

   A 32-bit game (WOW64) gets spatialhub-dx32.dll, the same hook built for x86. A 64-bit launcher cannot do the remote
   LoadLibraryW itself there: the game was started suspended, so its 32-bit kernel32.dll is not even mapped yet, and the
   address the thread must start at is the 32-bit LoadLibraryW, which only a 32-bit process knows (32-bit system DLLs sit
   at the same address in every 32-bit process of a boot). So the launcher runs spatialhub-dx-inject32.exe <pid> <dll>,
   which does the same two remote threads as a 32-bit process and exits 0, or 1 with the reason on its standard error;
   the launcher resumes the game either way. Where SpatialHubDxInstall lies in the DLL is read from its export table on
   disk, so neither launcher has to load a DLL of the other architecture.

   When not. Nothing is injected (the game just starts) when its folder carries an anticheat (capa/anticheat.h, the same list
   as Linux: the viewer then takes the game through Windows Graphics Capture), when SPATIALHUB_DX=0, or when the DLL (or,
   for a 32-bit game, the helper) is not found. The reason goes to the log and back to the caller.

   The hook's settings go in the game's environment: SPATIALHUB_APPID (Steam's SteamAppId when not given), SPATIALHUB_CONFIG,
   SPATIALHUB_EFFECTS_FOLDER and SPATIALHUB_DX_EFFECTS=game when the game's effects route is the game. Windows only. */
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

namespace dxinject {

struct Options {
  std::wstring hookDll;          /* spatialhub-dx.dll; empty: next to the running executable */
  std::wstring hookDll32;        /* spatialhub-dx32.dll, for 32-bit games; empty: next to the running executable */
  std::wstring helper32;         /* spatialhub-dx-inject32.exe; empty: next to the running executable */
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

/* The hook into a process started suspended, of the caller's own architecture: LoadLibraryW of `dll` there, then its
   SpatialHubDxInstall. `reason` says why not (spatialhub-dx-inject32.exe runs this for a 32-bit game) */
bool injectInto(HANDLE process, const std::wstring &dll, std::string &reason);

/* a file next to the running executable */
std::wstring besideSelf(const wchar_t *name);

/* the RVA of an export of a DLL file, read from its export table on disk (PE32 or PE32+); 0 if it has none by that name */
uint32_t exportRva(const std::wstring &dll, const char *name);

}  // namespace dxinject
