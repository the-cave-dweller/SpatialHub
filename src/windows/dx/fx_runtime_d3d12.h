#pragma once
/* fx_runtime_d3d12.h — the in-game ReShade FX runtime for D3D12 games: the interface, and the plan. NOT WRITTEN YET; D3D12 games
   get their effects in the viewer meanwhile (docs/PORT-WINDOWS.md, «Effects in the game»).

   It is the D3D11 runtime (fx_runtime_d3d11.cpp) with D3D12's objects, and shares the same neutral parts: settings, route
   plan, folders and macros (effects_core.h), compile steps (effects_compile.h; HLSL from reshadefx, then D3DCompile to DXBC,
   which D3D12 takes up to shader model 5.1, or dxcompiler for 6.x) and uniform values (effects_uniforms.h). What changes:
     - one root signature for every pass: a root CBV for the effect's constants (b0), a descriptor table of SRVs (t0..t15,
       the pass's texture_bindings) and a table of samplers (s0..s15, its sampler_bindings); D3D12's register spaces are 0;
     - a pipeline state per pass (its blend, its render target formats, sRGB writes by the RTV's format, no depth);
     - two shader-visible descriptor heaps of our own (CBV/SRV/UAV and samplers), ring-allocated per frame, and an RTV heap;
     - the back buffer is in PRESENT when present() runs: our list transitions it to COPY_SOURCE, copies into A, runs the
       passes (A and B in RENDER_TARGET / PIXEL_SHADER_RESOURCE as they are written and read), copies the output back
       (COPY_DEST), and returns the back buffer to PRESENT; executed on the game's queue before the frame copy for the viewer
       (d3d12_hook.cpp), with one fence for both;
     - the depth: d3d12_hook.cpp's depth copy, in COPY_DEST between copies, read as an SRV (PIXEL_SHADER_RESOURCE) by the
       passes, then back to COPY_DEST;
     - textures with a `source` file are uploaded through an upload heap once, at build time.
   Order of work, when it is taken up: the root signature and one pass to the back buffer (a plain colour effect), then own
   render targets and mips, then blending and the depth, then the source textures. Windows only. */
#include "common.h"

#include <d3d12.h>

#include <memory>

namespace dxhook {

class FxRuntimeD3D12 {
public:
  /* Before the game's Present, recorded into `list` (ours, open, on the game's queue): the chain over `backBuffer`, which is in
     PRESENT and is left in PRESENT. `depth`: our depth copy in COPY_DEST, or null */
  virtual void record(ID3D12Device *device, ID3D12GraphicsCommandList *list, ID3D12Resource *backBuffer, ID3D12Resource *depth,
                      bool depthReversed) = 0;
  virtual void release() = 0;
  virtual bool wantsDepth() const = 0;
  virtual ~FxRuntimeD3D12() = default;
};

/* null until it is written */
inline std::unique_ptr<FxRuntimeD3D12> makeFxRuntimeD3D12() { return nullptr; }

}  // namespace dxhook
