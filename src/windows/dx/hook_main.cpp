/* hook_main.cpp — spatialhub-dx.dll, the DirectX hook as the launcher injects it (inject.cpp): loaded into the game while it
   is still suspended, then SpatialHubDxInstall runs in a thread of its own (outside the loader lock, where DXGI and D3D12 can
   be called) before the game's first instruction. Windows only. */
#include "hooks.h"

extern "C" __declspec(dllexport) DWORD WINAPI SpatialHubDxInstall(void *) { return dxhook::install(nullptr, true) ? 1u : 0u; }

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, void *) {
  if (reason == DLL_PROCESS_ATTACH) {
    DisableThreadLibraryCalls(module);
    /* the game's vtables will point into this DLL: it must never be unloaded */
    HMODULE pinned = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCWSTR)(void *)&DllMain, &pinned);
  }
  return TRUE;
}
