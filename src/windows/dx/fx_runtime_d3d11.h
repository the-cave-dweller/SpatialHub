#pragma once
/* fx_runtime_d3d11.h — our ReShade FX runtime inside a D3D11 game, for the effects the settings route to the game
   (`effectRoute[A] = game`, or the game's inherited route; efectos.h). On Linux that route goes to a third-party Vulkan layer;
   on Windows it is this, written from scratch (docs/PORT-WINDOWS.md, «Effects in the game»).

   What it shares with the viewer's Vulkan chain (efectos_vk.cpp): the settings files and their parser, the route plan, the
   .fx and texture lookup and the macros (effects_core.h), the compile steps (effects_compile.h, here with reshadefx's HLSL
   generator) and the uniform values (effects_uniforms.h). What is its own: the D3D11 objects. Like the viewer's chain:
     - the back buffer is copied to a texture of ours, A, of the back buffer's typeless family (so its UNORM and sRGB views
       both exist and the copies back and forth are plain CopyResource); passes that draw to the back buffer read one of A
       and B and write the other, and the last one written is copied back into the game's back buffer before Present;
     - the DEPTH texture is the game's own depth (the copy depth_pick.h chose), with RESHADE_DEPTH_INPUT_IS_REVERSED as the
       tracker found it, so ReShade.fxh's linearisation works as in ReShade; with no depth this frame it reads as far;
     - each effect's uniforms are one constant buffer, filled on the processor and updated when they change (or every frame
       if some uniform has a source); textures with a `source` annotation are loaded from the textures folder;
     - effects compile in another thread, and the game goes on with the previous chain meanwhile.
   Not here (skipped and logged, as in the viewer): compute passes, 3D textures, the stencil; HDR back buffers (16-bit float)
   are left alone for now.

   D3D12 games: fx_runtime_d3d12.h holds the plan and the interface; it is not written yet. Windows only. */
#include "common.h"

#include <d3d11.h>

#include <memory>

namespace dxhook {

class FxRuntimeD3D11 {
public:
  FxRuntimeD3D11();
  ~FxRuntimeD3D11();
  FxRuntimeD3D11(const FxRuntimeD3D11 &) = delete;
  FxRuntimeD3D11 &operator=(const FxRuntimeD3D11 &) = delete;

  /* Before the game's Present: the chain over `backBuffer`. `depth`: a shader view of the game's depth this frame, or null */
  void run(ID3D11Device *device, ID3D11DeviceContext *context, ID3D11Texture2D *backBuffer, ID3D11ShaderResourceView *depth,
           bool depthReversed);
  /* the back buffers are about to change size, or the device is going: let go of everything made on it */
  void release();
  /* the depth the chain wants: some effect reads it */
  bool wantsDepth() const;

private:
  struct Impl;
  std::unique_ptr<Impl> d_;
};

}  // namespace dxhook
