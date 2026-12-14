/* proxy_d3d9.cpp — the fallback for a D3D9 game the launcher did not start (or that loads d3d9.dll in a way the injected hook
   does not see): a d3d9.dll placed next to the game's executable (docs/PORT-WINDOWS.md, M5). The game takes this one instead
   of the system's; it carries the whole hook and hands every export on to the system's d3d9.dll.

   Direct3DCreate9 and Direct3DCreate9Ex are ours: they call the system's and put the hook in on the object the game just got
   (d3d9_hook.cpp swaps its CreateDevice). Every other export (D3DPERF_*, Direct3DShaderValidatorCreate9, Direct3DCreate9On12
   and the rest) is a jump to the system's function (proxy_thunk.h). Built for x86 and x64. Windows only. */
#include "hooks.h"
#include "proxy_thunk.h"

/* d3d9.h declares the two functions this DLL defines with its own linkage: its declarations are renamed out of the way */
#define Direct3DCreate9 shSystemDirect3DCreate9
#define Direct3DCreate9Ex shSystemDirect3DCreate9Ex
#include <d3d9.h>
#undef Direct3DCreate9
#undef Direct3DCreate9Ex

using dxproxy::Thunk;

namespace {

HMODULE g_system = nullptr;

HMODULE systemD3D9() {
  if (!g_system) g_system = dxproxy::systemModule(L"d3d9.dll");
  return g_system;
}

extern "C" HRESULT WINAPI missingExport() { return E_NOTIMPL; }

}  // namespace

#pragma section(".shthk", read, execute)
#define SH_THUNK(name) extern "C" __declspec(allocate(".shthk")) Thunk thunk_##name = SH_THUNK_INIT;
SH_THUNK(D3DPERF_BeginEvent)
SH_THUNK(D3DPERF_EndEvent)
SH_THUNK(D3DPERF_GetStatus)
SH_THUNK(D3DPERF_QueryRepeatFrame)
SH_THUNK(D3DPERF_SetMarker)
SH_THUNK(D3DPERF_SetOptions)
SH_THUNK(D3DPERF_SetRegion)
SH_THUNK(DebugSetLevel)
SH_THUNK(DebugSetMute)
SH_THUNK(Direct3D9EnableMaximizedWindowedModeShim)
SH_THUNK(Direct3DCreate9On12)
SH_THUNK(Direct3DCreate9On12Ex)
SH_THUNK(Direct3DShaderValidatorCreate9)
SH_THUNK(PSGPError)
SH_THUNK(PSGPSampleTexture)
#undef SH_THUNK

namespace {

void fillThunks() {
  HMODULE sys = systemD3D9();
  struct Entry {
    const char *name;
    Thunk *thunk;
  };
#define SH_ENTRY(name) {#name, &thunk_##name}
  const Entry entries[] = {SH_ENTRY(D3DPERF_BeginEvent), SH_ENTRY(D3DPERF_EndEvent), SH_ENTRY(D3DPERF_GetStatus), SH_ENTRY(D3DPERF_QueryRepeatFrame),
                           SH_ENTRY(D3DPERF_SetMarker), SH_ENTRY(D3DPERF_SetOptions), SH_ENTRY(D3DPERF_SetRegion), SH_ENTRY(DebugSetLevel),
                           SH_ENTRY(DebugSetMute), SH_ENTRY(Direct3D9EnableMaximizedWindowedModeShim), SH_ENTRY(Direct3DCreate9On12),
                           SH_ENTRY(Direct3DCreate9On12Ex), SH_ENTRY(Direct3DShaderValidatorCreate9), SH_ENTRY(PSGPError),
                           SH_ENTRY(PSGPSampleTexture)};
#undef SH_ENTRY
  for (const Entry &e : entries) dxproxy::fill(e.thunk, sys ? (void *)GetProcAddress(sys, e.name) : nullptr);
}

}  // namespace

extern "C" IDirect3D9 *WINAPI Direct3DCreate9(UINT sdkVersion) {
  using Fn = IDirect3D9 *(WINAPI *)(UINT);
  static const Fn fn = systemD3D9() ? (Fn)(void *)GetProcAddress(systemD3D9(), "Direct3DCreate9") : nullptr;
  if (!fn) return nullptr;
  IDirect3D9 *d3d = fn(sdkVersion);
  if (d3d) dxhook::d3d9::install(d3d);
  return d3d;
}

extern "C" HRESULT WINAPI Direct3DCreate9Ex(UINT sdkVersion, IDirect3D9Ex **out) {
  using Fn = HRESULT(WINAPI *)(UINT, IDirect3D9Ex **);
  static const Fn fn = systemD3D9() ? (Fn)(void *)GetProcAddress(systemD3D9(), "Direct3DCreate9Ex") : nullptr;
  if (!fn) return D3DERR_NOTAVAILABLE;
  const HRESULT hr = fn(sdkVersion, out);
  if (SUCCEEDED(hr) && out && *out) dxhook::d3d9::install(*out);
  return hr;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, void *) {
  if (reason == DLL_PROCESS_ATTACH) {
    DisableThreadLibraryCalls(module);
    HMODULE pinned = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCWSTR)(void *)&DllMain, &pinned);
    /* LoadLibrary of a system DLL from DllMain is allowed; nothing else that could take the loader lock is done here */
    fillThunks();
  }
  return TRUE;
}
