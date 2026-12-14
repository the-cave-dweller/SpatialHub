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
                     them, and the copies go in the game's own lists (depth) and in a list of ours before Present (frame).
     fx_runtime_d3d11.cpp  our ReShade FX runtime on D3D11, for the effects routed to the game.
     publisher.cpp   the channels: capa/dx_share.h, capa/direct_share.h's slots, capa/protocolo.h's depth.

   Method indices are the interfaces' declaration order (the same in every SDK since they are COM ABI). Windows only. */
#include "common.h"

#include <d3d11.h>
#include <d3d12.h>
#include <dxgi1_4.h>

namespace dxhook {

/* the entry, from the injector's remote thread (inject.cpp) or the proxy dxgi.dll (proxy_dxgi.cpp): true when the
   factory hooks are in. `factory`: one the caller already has (the proxy), or null to make one */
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

/* the adapter's LUID as capa/dx_share.h keeps it */
inline uint64_t luidOf(const LUID &l) { return (uint64_t)l.LowPart | ((uint64_t)(uint32_t)l.HighPart << 32); }

}  // namespace dxhook
