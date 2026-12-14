#pragma once
/* fx_runtime_d3d9.h — our ReShade FX runtime inside a D3D9 game, for the effects the settings route to the game: the same
   settings files, folders, route plan, macros and uniform values as the D3D11 runtime and the viewer (effects_core.h,
   effects_compile.h, effects_uniforms.h); reshadefx's HLSL generator at shader model 3.0 and D3D9 objects of its own.

   As ReShade's D3D9 runtime, which is the bar for the picture:
     - each uniform sits in float constant registers from c0 (shader model 3 has no constant buffers; ints and bools are
       written as floats), uploaded to the vertex and the pixel shader; a texture with a semantic (COLOR, DEPTH) has its
       pixel size in the register the generator gave it, and __TEXEL_SIZE__ (c255) undoes D3D9's half-pixel offset;
     - a sampler is one register sN for a texture and its states; sRGB reads are D3DSAMP_SRGBTEXTURE and sRGB writes
       D3DRS_SRGBWRITEENABLE (D3D9 has no sRGB formats);
     - the vertex ID comes from a vertex buffer of 0, 1, 2... (d3d9_kit.h);
     - the back buffer is copied (StretchRect, which also resolves a multisampled one) to a texture of ours, A, in the back
       buffer's format; passes to the back buffer read one of A and B and write the other, and the last of them draws
       straight into the game's back buffer when it covers it whole without blending (one copy less than going back
       through A or B), otherwise the result is copied back;
     - the DEPTH texture is the game's own depth (d3d9_hook.cpp's R32F copy of the chosen INTZ surface), with
       RESHADE_DEPTH_INPUT_IS_REVERSED as the tracker found it;
     - render targets with mipmaps get D3DUSAGE_AUTOGENMIPMAP; formats D3D9 does not have, or the card does not render
       to, fall back to the nearest wider one (rg8 to rgba8, rg11b10f to rgba16f...), as ReShade does.
   The caller (d3d9_hook.cpp) saves the game's state, opens a scene and sets the base states before `draw`, and puts it all
   back after (d3d9_kit.h). Not here, skipped and logged: compute passes, storage, 3D textures, the stencil; more render
   targets in a pass than the card has; an effect whose uniforms do not fit 224 registers. Its cost goes to the log every
   600 frames as in D3D11 (timestamp queries on the card, the clock on the processor). Windows only. */
#include "common.h"
#include "d3d9_kit.h"

#include <memory>

namespace dxhook {

class FxRuntimeD3D9 {
public:
  FxRuntimeD3D9();
  ~FxRuntimeD3D9();
  FxRuntimeD3D9(const FxRuntimeD3D9 &) = delete;
  FxRuntimeD3D9 &operator=(const FxRuntimeD3D9 &) = delete;

  /* Before the game's Present, cheap: reads the settings, starts a compile when the chain or the back buffer changed and
     takes a finished one. True when there is a chain to draw over a back buffer of this description */
  bool ready(IDirect3DDevice9 *device, const D3DSURFACE_DESC &back, bool depthReversed);
  /* the chain over `backBuffer` (inside the caller's scene, the game's state saved). `depth`: the game's depth as an R32F
     texture, or null */
  void draw(IDirect3DDevice9 *device, IDirect3DSurface9 *backBuffer, IDirect3DTexture9 *depth, d3d9kit::VertexIds &ids);
  /* a Reset is coming, or the device is going: let go of everything made on it */
  void release();
  /* some effect of the chain reads the depth */
  bool wantsDepth() const;

private:
  struct Impl;
  std::unique_ptr<Impl> d_;
};

}  // namespace dxhook
