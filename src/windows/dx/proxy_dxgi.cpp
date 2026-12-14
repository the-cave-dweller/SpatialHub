/* proxy_dxgi.cpp — the fallback when the game is not started by our launcher: a dxgi.dll placed next to the game's executable
   (docs/PORT-WINDOWS.md, M5). The game, and the d3d11.dll and d3d12.dll it loads, take this one instead of the system's; it
   carries the whole hook and hands every DXGI export on to the system's dxgi.dll.

   The three factory functions are ours: they call the system's and then put the hook in, on the factory the game just got
   (dxgi_hook.cpp needs no device of its own for that). D3D12's methods are taken from a small device only when d3d12.dll is
   already in the process: a D3D11 game never loads it.

   Every other export is a jump to the system's function through an address filled in at load (proxy_thunk.h), so the
   undocumented exports d3d11.dll uses pass through untouched. An export the system's dxgi.dll does not have answers
   E_NOTIMPL. Built for x64 and x86 (32-bit D3D10 and D3D11 games). Windows only. */
#include "hooks.h"
#include "proxy_thunk.h"

#include <dxgi1_3.h>

using dxproxy::Thunk;

namespace {

HMODULE g_system = nullptr;

HMODULE systemDxgi() {
  if (!g_system) g_system = dxproxy::systemModule(L"dxgi.dll");
  return g_system;
}

extern "C" HRESULT WINAPI missingExport() { return E_NOTIMPL; }

}  // namespace

#pragma section(".shthk", read, execute)
#define SH_THUNK(name) extern "C" __declspec(allocate(".shthk")) Thunk thunk_##name = SH_THUNK_INIT;
SH_THUNK(ApplyCompatResolutionQuirking)
SH_THUNK(CompatString)
SH_THUNK(CompatValue)
SH_THUNK(DXGID3D10CreateDevice)
SH_THUNK(DXGID3D10CreateLayeredDevice)
SH_THUNK(DXGID3D10GetLayeredDeviceSize)
SH_THUNK(DXGID3D10RegisterLayers)
SH_THUNK(DXGID3D10ETWRundown)
SH_THUNK(DXGIDeclareAdapterRemovalSupport)
SH_THUNK(DXGIDisableVBlankVirtualization)
SH_THUNK(DXGIDumpJournal)
SH_THUNK(DXGIGetDebugInterface1)
SH_THUNK(DXGIReportAdapterConfiguration)
SH_THUNK(PIXBeginCapture)
SH_THUNK(PIXEndCapture)
SH_THUNK(PIXGetCaptureState)
SH_THUNK(SetAppCompatStringPointer)
SH_THUNK(UpdateHMDEmulationStatus)
#undef SH_THUNK

namespace {

void fillThunks() {
  HMODULE sys = systemDxgi();
  struct Entry {
    const char *name;
    Thunk *thunk;
  };
#define SH_ENTRY(name) {#name, &thunk_##name}
  const Entry entries[] = {SH_ENTRY(ApplyCompatResolutionQuirking), SH_ENTRY(CompatString), SH_ENTRY(CompatValue),
                           SH_ENTRY(DXGID3D10CreateDevice), SH_ENTRY(DXGID3D10CreateLayeredDevice), SH_ENTRY(DXGID3D10GetLayeredDeviceSize),
                           SH_ENTRY(DXGID3D10RegisterLayers), SH_ENTRY(DXGID3D10ETWRundown), SH_ENTRY(DXGIDeclareAdapterRemovalSupport),
                           SH_ENTRY(DXGIDisableVBlankVirtualization), SH_ENTRY(DXGIDumpJournal), SH_ENTRY(DXGIGetDebugInterface1),
                           SH_ENTRY(DXGIReportAdapterConfiguration), SH_ENTRY(PIXBeginCapture), SH_ENTRY(PIXEndCapture),
                           SH_ENTRY(PIXGetCaptureState), SH_ENTRY(SetAppCompatStringPointer), SH_ENTRY(UpdateHMDEmulationStatus)};
#undef SH_ENTRY
  for (const Entry &e : entries) dxproxy::fill(e.thunk, sys ? (void *)GetProcAddress(sys, e.name) : nullptr);
}

template <class F>
F real(const char *name) {
  HMODULE sys = systemDxgi();
  return sys ? (F)(void *)GetProcAddress(sys, name) : nullptr;
}

void afterFactory(HRESULT hr, REFIID riid, void *factory) {
  if (FAILED(hr) || !factory) return;
  IUnknown *u = (IUnknown *)factory;
  dxhook::Com<IDXGIFactory> f;
  if (SUCCEEDED(u->QueryInterface(__uuidof(IDXGIFactory), f.putVoid())))
    dxhook::install(f.get(), GetModuleHandleW(L"d3d12.dll") != nullptr);
  (void)riid;
}

}  // namespace

extern "C" HRESULT WINAPI CreateDXGIFactory(REFIID riid, void **out) {
  using Fn = HRESULT(WINAPI *)(REFIID, void **);
  static const Fn fn = real<Fn>("CreateDXGIFactory");
  if (!fn) return E_NOTIMPL;
  const HRESULT hr = fn(riid, out);
  afterFactory(hr, riid, out ? *out : nullptr);
  return hr;
}
extern "C" HRESULT WINAPI CreateDXGIFactory1(REFIID riid, void **out) {
  using Fn = HRESULT(WINAPI *)(REFIID, void **);
  static const Fn fn = real<Fn>("CreateDXGIFactory1");
  if (!fn) return E_NOTIMPL;
  const HRESULT hr = fn(riid, out);
  afterFactory(hr, riid, out ? *out : nullptr);
  return hr;
}
extern "C" HRESULT WINAPI CreateDXGIFactory2(UINT flags, REFIID riid, void **out) {
  using Fn = HRESULT(WINAPI *)(UINT, REFIID, void **);
  static const Fn fn = real<Fn>("CreateDXGIFactory2");
  if (!fn) return E_NOTIMPL;
  const HRESULT hr = fn(flags, riid, out);
  afterFactory(hr, riid, out ? *out : nullptr);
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
