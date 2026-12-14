/* dx_launch.cpp — spatialhub-dx-launch.exe: a game started with the DirectX hook in it (src/windows/dx/inject.h), until
   `spatialhub game %command%` builds on Windows. In Steam's launch options:

     "C:\...\SpatialHub\spatialhub-dx-launch.exe" [--effects] [--no-copies] [--appid N] %command%

   --effects     the effects routed to the game run in it (SPATIALHUB_DX_EFFECTS=game)
   --no-copies   no frames or depth to the viewer (only the effects)
   It waits for the game and returns its exit code. A 32-bit game takes spatialhub-dx32.dll through
   spatialhub-dx-inject32.exe, both next to this one. Windows only. */
#include "../../src/windows/dx/common.h"
#include "../../src/windows/dx/inject.h"

#include <cstdio>
#include <string>
#include <vector>

int wmain(int argc, wchar_t **argv) {
  dxinject::Options o;
  int i = 1;
  for (; i < argc; i++) {
    const std::wstring a = argv[i];
    if (a == L"--effects") o.effectsInGame = true;
    else if (a == L"--no-copies") o.copies = false;
    else if (a == L"--appid" && i + 1 < argc) o.appid = dxhook::narrow(argv[++i]);
    else if (a == L"--") {
      i++;
      break;
    } else break;
  }
  if (i >= argc) {
    std::fprintf(stderr, "usage: spatialhub-dx-launch [--effects] [--no-copies] [--appid N] GAME.exe [ARGS...]\n");
    return 2;
  }
  std::vector<std::wstring> command(argv + i, argv + argc);
  const dxinject::Result r = dxinject::launch(command, o);
  if (!r.started) {
    std::fprintf(stderr, "spatialhub-dx-launch: %s\n", r.reason.c_str());
    return 1;
  }
  if (!r.injected) std::fprintf(stderr, "spatialhub-dx-launch: without the hook: %s\n", r.reason.c_str());
  WaitForSingleObject(r.process, INFINITE);
  DWORD code = 0;
  GetExitCodeProcess(r.process, &code);
  CloseHandle(r.process);
  return (int)code;
}
