#pragma once
/* hooks.h — how the DirectX hook is put together (docs/PORT-WINDOWS.md, M5):

     dxgi_hook.cpp   the entry: Install() swaps the methods of DXGI's factory (CreateSwapChain and its ...ForHwnd,
                     ...ForCoreWindow, ...ForComposition forms) so every swapchain the game makes passes through it; each new
                     swapchain gets Present, Present1, ResizeBuffers, ResizeBuffers1 and Release swapped, and its device goes
                     to its backend. For D3D12, which names depth views by descriptor handles, the device's and command list's
                     methods are swapped up front from a small device of our own (the game's objects share those vtables).
     d3d11_hook.cpp  the immediate context: OMSetRenderTargets (and ...AndUnorderedAccessViews), the draw calls and
                     ClearDepthStencilView feed capa/depth_pick.h; at each present the effects run on the back buffer, the
                     chosen depth and the frame are copied, and publisher.cpp hands them to the viewer.
     d3d12_hook.cpp  the same through command lists: OMSetRenderTargets, ClearDepthStencilView, ResourceBarrier (the depth's
                     state), the draws and Close are recorded per list, replayed into the tracker when the queue executes
                     them, and the copies go in the game's own lists (depth) and in a list of ours before Present (the
                     effects, then the frame).
     d3d9_hook.cpp   D3D9 and D3D9Ex, in 32-bit and 64-bit games: Direct3DCreate9(Ex)'s CreateDevice(Ex) swaps the device's
                     methods; the game's depth-stencil surfaces (its automatic one too) are made readable INTZ textures, the
                     draws, depth bindings, clears and depth tests feed the tracker, and at each present the effects run and
                     the frame and depth go to the viewer through host memory without waiting for the card.
     fx_runtime_d3d12.cpp, fx_runtime_d3d11.cpp, fx_runtime_d3d9.cpp  our ReShade FX runtime on D3D12, D3D11 and D3D9, for
                     the effects routed to the game.
     publisher.cpp   the channels: capa/dx_share.h, capa/direct_share.h's slots, capa/protocolo.h's depth.

   Method indices are the interfaces' declaration order (the same in every SDK since they are COM ABI; D3D9's were checked
   against the headers' C vtables for x86 and x64). Windows only. */
#include "common.h"

#include <d3d11.h>
#include <d3d12.h>
#include <dxgi1_4.h>

namespace dxhook {

/* the entry, from the injector's remote thread (inject.cpp) or the proxy dxgi.dll (proxy_dxgi.cpp): true when the
   factory hooks are in (or D3D9's, in a D3D9 game). `factory`: one the caller already has (the proxy), or null to make one */
bool install(IDXGIFactory *factory, bool probeD3D12);

/* ---- vtable indices ---- */
namespace vt {
/* IDXGIFactory / IDXGIFactory2 */
constexpr int kCreateSwapChain = 10, kCreateSwapChainForHwnd = 15, kCreateSwapChainForCoreWindow = 16, kCreateSwapChainForComposition = 24;
/* IUnknown */
constexpr int kRelease = 2;
/* IDXGISwapChain, IDXGISwapChain1, IDXGISwapChain3 */
constexpr int kPresent = 8, kGetBuffer = 9, kResizeBuffers = 13, kPresent1 = 22, kResizeBuffers1 = 39;
/* ID3D11DeviceContext */
constexpr int kDrawIndexed = 12, kDraw = 13, kDrawIndexedInstanced = 20, kDrawInstanced = 21, kOMSetRenderTargets = 33,
              kOMSetRenderTargetsAndUAVs = 34, kOMSetDepthStencilState = 36, kDrawAuto = 38, kDrawIndexedInstancedIndirect = 39, kDrawInstancedIndirect = 40,
              kClearDepthStencilView11 = 53;
/* ID3D12GraphicsCommandList */
constexpr int kClose = 9, kReset = 10, kDrawInstanced12 = 12, kDrawIndexedInstanced12 = 13, kResourceBarrier = 26, kOMSetRenderTargets12 = 46,
              kClearDepthStencilView12 = 47, kExecuteIndirect = 59;
/* ID3D12CommandQueue */
constexpr int kExecuteCommandLists = 10;
/* ID3D12Device */
constexpr int kCreateDepthStencilView = 21;
/* IDirect3D9, IDirect3D9Ex */
constexpr int kCreateDevice9 = 16, kCreateDeviceEx9 = 20;
/* IDirect3DDevice9, IDirect3DDevice9Ex */
constexpr int kReset9 = 16, kPresent9 = 17, kCreateTexture9 = 23, kCreateDepthStencilSurface9 = 29, kSetDepthStencilSurface9 = 39,
              kBeginScene9 = 41, kEndScene9 = 42, kClear9 = 43, kSetRenderState9 = 57, kDrawPrimitive9 = 81, kDrawIndexedPrimitive9 = 82,
              kDrawPrimitiveUP9 = 83, kDrawIndexedPrimitiveUP9 = 84, kPresentEx9 = 121, kCreateDepthStencilSurfaceEx9 = 131, kResetEx9 = 132;
/* IDirect3DSwapChain9 */
constexpr int kSwapPresent9 = 3;
}  // namespace vt

/* ---- the backends ---- */
namespace d3d11 {
void attach(IDXGISwapChain *swap, ID3D11Device *device);   /* a swapchain of this device was made */
void present(IDXGISwapChain *swap, UINT flags);             /* before the game's present goes on */
void resize(IDXGISwapChain *swap);                          /* before ResizeBuffers: let go of what holds the back buffers */
void released(IDXGISwapChain *swap);                        /* the swapchain is gone */
bool owns(IDXGISwapChain *swap);
}  // namespace d3d11

namespace d3d12 {
void probe();                                               /* swap the device, list and queue methods from a device of ours */
void attach(IDXGISwapChain *swap, ID3D12CommandQueue *queue);
void present(IDXGISwapChain *swap, UINT flags);
void resize(IDXGISwapChain *swap);
void released(IDXGISwapChain *swap);
bool owns(IDXGISwapChain *swap);
}  // namespace d3d12

/* D3D9 (d3d9_hook.cpp): its entry is Direct3DCreate9's object, not DXGI */
namespace d3d9 {
/* the game uses D3D9: d3d9.dll is loaded, or the game's executable imports it (and in a 32-bit game, always) */
bool wanted();
/* swap CreateDevice and CreateDeviceEx in the vtables of IDirect3D9 and IDirect3D9Ex, from objects of our own (null) or from
   the one the proxy d3d9.dll just handed the game. True when they are in */
bool install(IUnknown *given);
}  // namespace d3d9

/* the adapter's LUID as capa/dx_share.h keeps it */
inline uint64_t luidOf(const LUID &l) { return (uint64_t)l.LowPart | ((uint64_t)(uint32_t)l.HighPart << 32); }

}  // namespace dxhook
