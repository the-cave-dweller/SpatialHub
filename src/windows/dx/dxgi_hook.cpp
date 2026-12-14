/* dxgi_hook.cpp — the DirectX hook's entry: DXGI's factory and swapchains (hooks.h). Windows only. */
#include "hooks.h"
#include "publisher.h"

#include <dxgi1_2.h>

#include <atomic>

namespace dxhook {
namespace {

using CreateSwapChainFn = HRESULT(STDMETHODCALLTYPE *)(IDXGIFactory *, IUnknown *, DXGI_SWAP_CHAIN_DESC *, IDXGISwapChain **);
using CreateForHwndFn = HRESULT(STDMETHODCALLTYPE *)(IDXGIFactory2 *, IUnknown *, HWND, const DXGI_SWAP_CHAIN_DESC1 *,
                                                    const DXGI_SWAP_CHAIN_FULLSCREEN_DESC *, IDXGIOutput *, IDXGISwapChain1 **);
using CreateForCoreWindowFn = HRESULT(STDMETHODCALLTYPE *)(IDXGIFactory2 *, IUnknown *, IUnknown *, const DXGI_SWAP_CHAIN_DESC1 *,
                                                          IDXGIOutput *, IDXGISwapChain1 **);
using CreateForCompositionFn = HRESULT(STDMETHODCALLTYPE *)(IDXGIFactory2 *, IUnknown *, const DXGI_SWAP_CHAIN_DESC1 *, IDXGIOutput *,
                                                           IDXGISwapChain1 **);
using PresentFn = HRESULT(STDMETHODCALLTYPE *)(IDXGISwapChain *, UINT, UINT);
using Present1Fn = HRESULT(STDMETHODCALLTYPE *)(IDXGISwapChain1 *, UINT, UINT, const DXGI_PRESENT_PARAMETERS *);
using ResizeBuffersFn = HRESULT(STDMETHODCALLTYPE *)(IDXGISwapChain *, UINT, UINT, UINT, DXGI_FORMAT, UINT);
using ResizeBuffers1Fn = HRESULT(STDMETHODCALLTYPE *)(IDXGISwapChain3 *, UINT, UINT, UINT, DXGI_FORMAT, UINT, const UINT *, IUnknown *const *);
using ReleaseFn = ULONG(STDMETHODCALLTYPE *)(IUnknown *);

CreateSwapChainFn g_createSwapChain = nullptr;
CreateForHwndFn g_createForHwnd = nullptr;
CreateForCoreWindowFn g_createForCoreWindow = nullptr;
CreateForCompositionFn g_createForComposition = nullptr;
PresentFn g_present = nullptr;
Present1Fn g_present1 = nullptr;
ResizeBuffersFn g_resizeBuffers = nullptr;
ResizeBuffers1Fn g_resizeBuffers1 = nullptr;
ReleaseFn g_release = nullptr;

std::atomic<bool> g_installed{false};

/* keep the first original a swap handed back: a second swap of the same vtable returns null */
template <class F>
void keep(F &slot, void *original) {
  if (original && !slot) slot = (F)original;
}

/* before each present: which backend owns this swapchain */
void beforePresent(IDXGISwapChain *swap, UINT flags) {
  if (OwnCalls::active() || (flags & DXGI_PRESENT_TEST)) return;
  if (d3d11::owns(swap)) d3d11::present(swap, flags);
  else if (d3d12::owns(swap)) d3d12::present(swap, flags);
}

HRESULT STDMETHODCALLTYPE hookPresent(IDXGISwapChain *swap, UINT sync, UINT flags) {
  beforePresent(swap, flags);
  return g_present(swap, sync, flags);
}
HRESULT STDMETHODCALLTYPE hookPresent1(IDXGISwapChain1 *swap, UINT sync, UINT flags, const DXGI_PRESENT_PARAMETERS *params) {
  beforePresent(swap, flags);
  return g_present1(swap, sync, flags, params);
}
HRESULT STDMETHODCALLTYPE hookResizeBuffers(IDXGISwapChain *swap, UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT flags) {
  if (d3d11::owns(swap)) d3d11::resize(swap);
  else if (d3d12::owns(swap)) d3d12::resize(swap);
  return g_resizeBuffers(swap, n, w, h, f, flags);
}
HRESULT STDMETHODCALLTYPE hookResizeBuffers1(IDXGISwapChain3 *swap, UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT flags, const UINT *nodes,
                                             IUnknown *const *queues) {
  if (d3d11::owns(swap)) d3d11::resize(swap);
  else if (d3d12::owns(swap)) d3d12::resize(swap);
  return g_resizeBuffers1(swap, n, w, h, f, flags, nodes, queues);
}
/* the swapchain's last reference: its backend lets go of what it made for it (which would keep the game's device alive) */
ULONG STDMETHODCALLTYPE hookRelease(IUnknown *object) {
  auto *swap = (IDXGISwapChain *)object;
  const bool tracked = !OwnCalls::active() && (d3d11::owns(swap) || d3d12::owns(swap));
  const ULONG left = g_release(object);
  if (tracked && left == 0) {
    d3d11::released(swap);
    d3d12::released(swap);
  }
  return left;
}

/* a swapchain the game just made: its methods, and its device to the backend */
void adopt(IUnknown *device, IDXGISwapChain *swap) {
  if (!swap || !device) return;
  keep(g_present, swapMethod(swap, vt::kPresent, (void *)&hookPresent));
  keep(g_resizeBuffers, swapMethod(swap, vt::kResizeBuffers, (void *)&hookResizeBuffers));
  keep(g_release, swapMethod(swap, vt::kRelease, (void *)&hookRelease));
  if (Com<IDXGISwapChain1> s1 = Com<IDXGISwapChain>(swap, true).as<IDXGISwapChain1>())
    keep(g_present1, swapMethod(s1.get(), vt::kPresent1, (void *)&hookPresent1));
  if (Com<IDXGISwapChain3> s3 = Com<IDXGISwapChain>(swap, true).as<IDXGISwapChain3>())
    keep(g_resizeBuffers1, swapMethod(s3.get(), vt::kResizeBuffers1, (void *)&hookResizeBuffers1));
  Com<IUnknown> dev(device, true);
  if (Com<ID3D12CommandQueue> queue = dev.as<ID3D12CommandQueue>()) {
    d3d12::attach(swap, queue.get());
  } else if (Com<ID3D11Device> d11 = dev.as<ID3D11Device>()) {
    d3d11::attach(swap, d11.get());
  } else {
    log("a swapchain of a device that is neither D3D11 nor D3D12 (D3D10?): left alone");
  }
}

HRESULT STDMETHODCALLTYPE hookCreateSwapChain(IDXGIFactory *f, IUnknown *device, DXGI_SWAP_CHAIN_DESC *desc, IDXGISwapChain **out) {
  const HRESULT hr = g_createSwapChain(f, device, desc, out);
  if (SUCCEEDED(hr) && out && !OwnCalls::active()) adopt(device, *out);
  return hr;
}
HRESULT STDMETHODCALLTYPE hookCreateForHwnd(IDXGIFactory2 *f, IUnknown *device, HWND hwnd, const DXGI_SWAP_CHAIN_DESC1 *desc,
                                            const DXGI_SWAP_CHAIN_FULLSCREEN_DESC *fs, IDXGIOutput *output, IDXGISwapChain1 **out) {
  const HRESULT hr = g_createForHwnd(f, device, hwnd, desc, fs, output, out);
  if (SUCCEEDED(hr) && out && !OwnCalls::active()) adopt(device, *out);
  return hr;
}
HRESULT STDMETHODCALLTYPE hookCreateForCoreWindow(IDXGIFactory2 *f, IUnknown *device, IUnknown *window, const DXGI_SWAP_CHAIN_DESC1 *desc,
                                                  IDXGIOutput *output, IDXGISwapChain1 **out) {
  const HRESULT hr = g_createForCoreWindow(f, device, window, desc, output, out);
  if (SUCCEEDED(hr) && out && !OwnCalls::active()) adopt(device, *out);
  return hr;
}
HRESULT STDMETHODCALLTYPE hookCreateForComposition(IDXGIFactory2 *f, IUnknown *device, const DXGI_SWAP_CHAIN_DESC1 *desc, IDXGIOutput *output,
                                                   IDXGISwapChain1 **out) {
  const HRESULT hr = g_createForComposition(f, device, desc, output, out);
  if (SUCCEEDED(hr) && out && !OwnCalls::active()) adopt(device, *out);
  return hr;
}

}  // namespace

bool install(IDXGIFactory *given, bool probeD3D12) {
  const Settings &s = settings();
  if (s.disabled) {
    log("SPATIALHUB_DX=0: not installing");
    return false;
  }
  if (!s.anticheat.empty()) {
    log("the game's folder carries %s: the hook stays out of it", s.anticheat.c_str());
    return false;
  }
  if (g_installed.exchange(true)) return true;
  /* one hook per process: the injected DLL and a proxy dxgi.dll left next to the game would each copy every frame */
  const std::wstring marker = L"Local\\spatialhub-dx-hook-" + std::to_wstring(GetCurrentProcessId());
  HANDLE mark = CreateMutexW(nullptr, FALSE, marker.c_str());
  if (mark && GetLastError() == ERROR_ALREADY_EXISTS) {
    CloseHandle(mark);
    log("another copy of the hook is already in this game: this one stays out");
    return false;
  }
  Com<IDXGIFactory> factory(given, true);
  if (!factory) {
    using CreateFactory1Fn = HRESULT(WINAPI *)(REFIID, void **);
    HMODULE dxgi = LoadLibraryW(L"dxgi.dll");
    auto create = dxgi ? (CreateFactory1Fn)(void *)GetProcAddress(dxgi, "CreateDXGIFactory1") : nullptr;
    if (!create || FAILED(create(__uuidof(IDXGIFactory1), factory.putVoid()))) {
      log("no DXGI factory: not installing");
      g_installed = false;
      return false;
    }
  }
  keep(g_createSwapChain, swapMethod(factory.get(), vt::kCreateSwapChain, (void *)&hookCreateSwapChain));
  if (Com<IDXGIFactory2> f2 = factory.as<IDXGIFactory2>()) {
    keep(g_createForHwnd, swapMethod(f2.get(), vt::kCreateSwapChainForHwnd, (void *)&hookCreateForHwnd));
    keep(g_createForCoreWindow, swapMethod(f2.get(), vt::kCreateSwapChainForCoreWindow, (void *)&hookCreateForCoreWindow));
    keep(g_createForComposition, swapMethod(f2.get(), vt::kCreateSwapChainForComposition, (void *)&hookCreateForComposition));
  }
  if (!g_createSwapChain) {
    log("could not swap the factory's methods: not installed");
    g_installed = false;
    return false;
  }
  if (probeD3D12) d3d12::probe();
  log("installed (effects in the game: %s, copies to the viewer: %s, game %s)", s.effects ? "yes" : "no", s.copies ? "yes" : "no",
      s.appid.empty() ? "unknown" : s.appid.c_str());
  return true;
}

}  // namespace dxhook
