/* proxy_dxgi.cpp — the fallback when the game is not started by our launcher: a dxgi.dll placed next to the game's executable
   (docs/PORT-WINDOWS.md, M5). The game, and the d3d11.dll and d3d12.dll it loads, take this one instead of the system's; it
   carries the whole hook and hands every DXGI export on to the system's dxgi.dll.

   The three factory functions are ours: they call the system's and then put the hook in, on the factory the game just got
   (dxgi_hook.cpp needs no device of its own for that). D3D12's methods are taken from a small device only when d3d12.dll is
   already in the process: a D3D11 game never loads it.

   Every other export is a jump through an address filled in at load: six bytes of `jmp [rip+0]` and the eight-byte address of
   the system's function, in an executable section of our own, made writable only while DllMain fills the addresses in (MSVC
   ignores a `write` attribute on an executable section).
   No signature is needed, so the undocumented exports d3d11.dll uses pass through untouched. An export the system's dxgi.dll
   does not have answers E_NOTIMPL. Windows only. */
#include "hooks.h"

#include <dxgi1_3.h>

namespace {

HMODULE g_system = nullptr;

HMODULE systemDxgi() {
  if (g_system) return g_system;
  wchar_t dir[MAX_PATH];
  const UINT n = GetSystemDirectoryW(dir, MAX_PATH);
  if (n == 0 || n >= MAX_PATH) return nullptr;
  g_system = LoadLibraryW((std::wstring(dir, n) + L"\\dxgi.dll").c_str());
  return g_system;
}

extern "C" HRESULT WINAPI missingExport() { return E_NOTIMPL; }

#pragma pack(push, 1)
struct Thunk {
  unsigned char jump[6];   /* FF 25 00 00 00 00: jmp qword ptr [rip+0] */
  void *target;
};
#pragma pack(pop)

}  // namespace

#pragma section(".shthk", read, execute)
#define SH_THUNK(name) extern "C" __declspec(allocate(".shthk")) Thunk thunk_##name = {{0xFF, 0x25, 0, 0, 0, 0}, (void *)&missingExport};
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
  if (!sys) return;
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
  for (const Entry &e : entries) {
    FARPROC p = GetProcAddress(sys, e.name);
    DWORD old = 0;
    if (!p || !VirtualProtect(e.thunk, sizeof(Thunk), PAGE_EXECUTE_READWRITE, &old)) continue;
    e.thunk->target = (void *)p;
    VirtualProtect(e.thunk, sizeof(Thunk), old, &old);
    FlushInstructionCache(GetCurrentProcess(), e.thunk, sizeof(Thunk));
  }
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
