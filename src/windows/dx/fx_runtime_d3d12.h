#pragma once
/* fx_runtime_d3d12.h — our ReShade FX runtime inside a D3D12 game, for the effects the settings route to the game: the D3D11
   runtime (fx_runtime_d3d11.h) with D3D12's objects. It shares the settings, the route plan, the compile thread and the cost
   log with the D3D9 and D3D11 runtimes (fx_common.h), and the rest with the viewer (effects_core.h, effects_compile.h,
   effects_uniforms.h): reshadefx's HLSL at shader model 5.0 (`__RENDERER__` 0xc000), DXBC that D3D12 takes as it is.

   What is D3D12's own:
     - the card's objects are made in the compile thread, right after the compile (D3D12's device is free-threaded): one root
       signature for the chain (a root CBV at b0 for the effect's uniforms, a table of SRVs t0..tN and one of samplers
       s0..sM, N and M the most any pass binds), a pipeline state per pass, the textures (a `source` image staged in an upload
       buffer), the descriptors. The game's thread never waits for a driver compile;
     - the chain is recorded into the hook's own command list for the frame (d3d12_hook.cpp), run on the game's queue just
       before Present and before the frame copy for the viewer, behind the same fence; nothing waits for the card;
     - each frame slot of the hook has its own part of an upload buffer (the uniforms, at 256-byte steps) and of the
       shader-visible descriptor heap (the SRV tables of the passes that read the depth, copied from a staging heap with this
       frame's depth); the passes that do not read it use fixed tables. The hook gives a slot again only after the card ran
       its last list;
     - the states: the back buffer from PRESENT to COPY_SOURCE (copied to A) and on to what the caller asks for (PRESENT, or
       COPY_SOURCE for its copy that follows); A, B and the effects' textures move between shader resource, RENDER_TARGET and
       the copy states, tracked across frames (one queue runs our lists in order) and batched; the depth (the hook's copy, in
       COPY_DEST between copies) is a shader resource during the chain and goes back to COPY_DEST;
     - the chain's last pass draws straight into the back buffer when it covers it whole without blending (one copy less, as
       in the D3D9 runtime); a chain that never draws to the back buffer copies nothing back;
     - mipmaps (D3D12 has no GenerateMips): a pixel-shader downsample per level, a pipeline state per format;
     - a chain made for another size, chain or format stays until the new one is ready, and what the card may still use is
       freed when the fence passes its last frame; ResizeBuffers needs nothing (no back buffer is held between presents).
   Not here (skipped and logged, as in D3D11): compute passes, 3D textures, the stencil, 16-bit HDR back buffers.
   Windows only. */
#include "common.h"

#include <d3d12.h>

#include <memory>

namespace dxhook {

class FxRuntimeD3D12 {
public:
  static constexpr unsigned kSlots = 4;   /* the most frame slots a caller may use */

  struct Frame {
    ID3D12CommandQueue *queue = nullptr;        /* the game's, which runs `list` */
    ID3D12GraphicsCommandList *list = nullptr;  /* ours, open */
    unsigned slot = 0;                          /* the caller's frame slot (< kSlots): the card has run its last list */
    ID3D12Fence *fence = nullptr;
    uint64_t fenceValue = 0;                    /* what `fence` reaches once `list` has run */
    ID3D12Resource *backBuffer = nullptr;       /* in PRESENT */
    D3D12_RESOURCE_STATES backAfter = D3D12_RESOURCE_STATE_PRESENT;   /* the state the chain leaves it in */
    ID3D12Resource *depth = nullptr;            /* the hook's depth copy, in COPY_DEST and left there; or null */
  };

  FxRuntimeD3D12();
  ~FxRuntimeD3D12();
  FxRuntimeD3D12(const FxRuntimeD3D12 &) = delete;
  FxRuntimeD3D12 &operator=(const FxRuntimeD3D12 &) = delete;

  /* Before the game's Present, cheap: reads the settings, starts a compile when the chain or the back buffer changed and
     takes a finished one. True when there is a chain to record over a back buffer of this description */
  bool ready(ID3D12Device *device, const D3D12_RESOURCE_DESC &backBuffer, bool depthReversed);
  /* the chain, recorded into `f.list` (after ready() said true). False when nothing was recorded: the back buffer is still in
     PRESENT */
  bool record(const Frame &f);
  /* the swapchain or the device is going: let go of everything (the caller waits for the card before it frees the device) */
  void release();
  /* some effect of the chain reads the depth */
  bool wantsDepth() const;

private:
  struct Impl;
  std::unique_ptr<Impl> d_;
};

}  // namespace dxhook
