#pragma once
/* d3d9_kit.h — what the D3D9 hook (d3d9_hook.cpp) and its effects runtime (fx_runtime_d3d9.cpp) both draw with:

     - the game's state around our draws: a D3DSBT_ALL state block captured before and applied after, plus the render
       targets and the depth-stencil surface, which a state block does not hold (put back first: setting a render target
       resets the viewport, which the state block then restores);
     - the states our passes need whatever the game left (no depth test, no blending, no alpha test, no scissor, no
       culling, no clip planes, no sRGB write, no texture coordinate wrapping...), set once before them;
     - the vertex IDs: shader model 3 has no SV_VertexID, so reshadefx's generator reads it from TEXCOORD0 and the runtime
       gives a vertex buffer of 0, 1, 2... as floats (as ReShade's D3D9 runtime does);
     - shader model 3 compiles through d3dcompiler_47.dll, loaded at run time (hlsl_compile.h);
     - the half-pixel offset of D3D9's rasterizer: reshadefx's generator moves each vertex by __TEXEL_SIZE__ (c255), which
       the runtime sets to (-1/width, 1/height) of the viewport, as ReShade does.

   Everything here is made on the game's device and is D3DPOOL_DEFAULT where it has a pool: it goes before a Reset and is
   made again after. Windows only. */
#include "hlsl_compile.h"

#include <d3d9.h>

#include <algorithm>
#include <string>

namespace dxhook {
namespace d3d9kit {

/* IID_IDirect3DTexture9: the container of a depth surface, when it is a texture we can sample */
inline const GUID kIidTexture9 = {0x85c31227, 0x3de5, 0x4f00, {0x9b, 0x3a, 0xf1, 0x1a, 0xc3, 0x8c, 0x18, 0xb5}};

constexpr D3DFORMAT kIntz = (D3DFORMAT)MAKEFOURCC('I', 'N', 'T', 'Z');
constexpr D3DFORMAT kDf24 = (D3DFORMAT)MAKEFOURCC('D', 'F', '2', '4');
constexpr D3DFORMAT kDf16 = (D3DFORMAT)MAKEFOURCC('D', 'F', '1', '6');
constexpr int kTexelSizeRegister = 255;

/* a depth format whose texture samples as its depth (INTZ, and ATI's DF24 and DF16) */
inline bool readableDepth(D3DFORMAT f) { return f == kIntz || f == kDf24 || f == kDf16; }

/* the depth formats a game's depth-stencil surface comes in that an INTZ texture can stand in for */
inline bool replaceableDepth(D3DFORMAT f) {
  return f == D3DFMT_D24S8 || f == D3DFMT_D24X8 || f == D3DFMT_D24X4S4 || f == D3DFMT_D16 || f == D3DFMT_D32 || f == D3DFMT_D15S1;
}

/* the game's state around our draws */
struct SavedState {
  Com<IDirect3DSurface9> rt[4];
  Com<IDirect3DSurface9> ds;
  DWORD targets = 1;
  void save(IDirect3DDevice9 *d, IDirect3DStateBlock9 *block, DWORD maxTargets) {
    targets = std::min<DWORD>(4, std::max<DWORD>(1, maxTargets));
    if (block) block->Capture();
    for (DWORD i = 0; i < targets; i++) d->GetRenderTarget(i, rt[i].put());
    d->GetDepthStencilSurface(ds.put());
  }
  void restore(IDirect3DDevice9 *d, IDirect3DStateBlock9 *block) {
    if (rt[0]) d->SetRenderTarget(0, rt[0].get());
    for (DWORD i = 1; i < targets; i++) d->SetRenderTarget(i, rt[i].get());
    d->SetDepthStencilSurface(ds.get());
    if (block) block->Apply();
  }
};

/* the states a full-screen pass of ours needs, whatever the game left */
inline void baseStates(IDirect3DDevice9 *d) {
  static const struct {
    D3DRENDERSTATETYPE state;
    DWORD value;
  } states[] = {{D3DRS_ZENABLE, D3DZB_FALSE},
                {D3DRS_ZWRITEENABLE, FALSE},
                {D3DRS_STENCILENABLE, FALSE},
                {D3DRS_TWOSIDEDSTENCILMODE, FALSE},
                {D3DRS_ALPHATESTENABLE, FALSE},
                {D3DRS_ALPHABLENDENABLE, FALSE},
                {D3DRS_SEPARATEALPHABLENDENABLE, FALSE},
                {D3DRS_BLENDOP, D3DBLENDOP_ADD},
                {D3DRS_SRCBLEND, D3DBLEND_ONE},
                {D3DRS_DESTBLEND, D3DBLEND_ZERO},
                {D3DRS_COLORWRITEENABLE, 0xF},
                {D3DRS_COLORWRITEENABLE1, 0xF},
                {D3DRS_COLORWRITEENABLE2, 0xF},
                {D3DRS_COLORWRITEENABLE3, 0xF},
                {D3DRS_SRGBWRITEENABLE, FALSE},
                {D3DRS_CULLMODE, D3DCULL_NONE},
                {D3DRS_FILLMODE, D3DFILL_SOLID},
                {D3DRS_SCISSORTESTENABLE, FALSE},
                {D3DRS_CLIPPLANEENABLE, 0},
                {D3DRS_CLIPPING, TRUE},
                {D3DRS_FOGENABLE, FALSE},
                {D3DRS_LIGHTING, FALSE},
                {D3DRS_MULTISAMPLEANTIALIAS, FALSE},
                {D3DRS_ANTIALIASEDLINEENABLE, FALSE},
                {D3DRS_DEPTHBIAS, 0},
                {D3DRS_SLOPESCALEDEPTHBIAS, 0},
                {D3DRS_POINTSPRITEENABLE, FALSE},
                {D3DRS_DITHERENABLE, FALSE},
                {D3DRS_SHADEMODE, D3DSHADE_GOURAUD},
                {D3DRS_WRAP0, 0},
                {D3DRS_WRAP1, 0},
                {D3DRS_WRAP2, 0},
                {D3DRS_WRAP3, 0},
                {D3DRS_WRAP4, 0},
                {D3DRS_WRAP5, 0},
                {D3DRS_WRAP6, 0},
                {D3DRS_WRAP7, 0}};
  for (const auto &s : states) d->SetRenderState(s.state, s.value);
  d->SetStreamSourceFreq(0, 1);
  d->SetIndices(nullptr);
}

/* the vertex IDs (TEXCOORD0, a float each) and their declaration */
struct VertexIds {
  Com<IDirect3DVertexDeclaration9> decl;   /* survives a Reset */
  Com<IDirect3DVertexBuffer9> buffer;      /* D3DPOOL_DEFAULT */
  UINT count = 0;
  /* ready for `n` vertices; false if they could not be made */
  bool ensure(IDirect3DDevice9 *d, UINT n) {
    if (!decl) {
      const D3DVERTEXELEMENT9 elements[] = {{0, 0, D3DDECLTYPE_FLOAT1, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0}, D3DDECL_END()};
      if (FAILED(d->CreateVertexDeclaration(elements, decl.put()))) return false;
    }
    if (buffer && count >= n) return true;
    n = std::max<UINT>(n, 3);
    buffer.reset();
    if (FAILED(d->CreateVertexBuffer(n * sizeof(float), D3DUSAGE_WRITEONLY, 0, D3DPOOL_DEFAULT, buffer.put(), nullptr))) return false;
    float *v = nullptr;
    if (FAILED(buffer->Lock(0, 0, (void **)&v, 0))) {
      buffer.reset();
      return false;
    }
    for (UINT i = 0; i < n; i++) v[i] = (float)i;
    buffer->Unlock();
    count = n;
    return true;
  }
  void bind(IDirect3DDevice9 *d) const {
    d->SetVertexDeclaration(decl.get());
    d->SetStreamSource(0, buffer.get(), 0, sizeof(float));
  }
  void releaseDefault() { buffer.reset(), count = 0; }
};

/* __TEXEL_SIZE__ for a viewport of w x h */
inline void texelSize(IDirect3DDevice9 *d, UINT w, UINT h) {
  const float c[4] = {-1.0f / (float)std::max<UINT>(1, w), 1.0f / (float)std::max<UINT>(1, h), 0.0f, 0.0f};
  d->SetVertexShaderConstantF(kTexelSizeRegister, c, 1);
}

/* a triangle covering the target, from the vertex IDs; the copy shaders below */
inline constexpr const char *kFullscreenVs =
    "float2 texel : register(c255);\n"
    "void main(float id : TEXCOORD0, out float4 pos : POSITION, out float2 uv : TEXCOORD0) {\n"
    "  uv = float2(id == 2.0 ? 2.0 : 0.0, id == 1.0 ? 2.0 : 0.0);\n"
    "  pos = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);\n"
    "  pos.xy += texel * pos.ww;\n"
    "}\n";
/* a depth texture (INTZ and the like sample as their depth) into an R32F target */
inline constexpr const char *kCopyDepthPs =
    "sampler2D s : register(s0);\n"
    "float4 main(float2 uv : TEXCOORD0) : COLOR { return tex2D(s, uv).rrrr; }\n";
/* a color texture as it is */
inline constexpr const char *kCopyColorPs =
    "sampler2D s : register(s0);\n"
    "float4 main(float2 uv : TEXCOORD0) : COLOR { return tex2D(s, uv); }\n";

/* point sampling, clamped, no sRGB, the top level only */
inline void pointSampler(IDirect3DDevice9 *d, DWORD stage) {
  d->SetSamplerState(stage, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
  d->SetSamplerState(stage, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
  d->SetSamplerState(stage, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
  d->SetSamplerState(stage, D3DSAMP_MINFILTER, D3DTEXF_POINT);
  d->SetSamplerState(stage, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
  d->SetSamplerState(stage, D3DSAMP_SRGBTEXTURE, FALSE);
  d->SetSamplerState(stage, D3DSAMP_MAXMIPLEVEL, 0);
}

/* D3D9's back buffer formats as the rest of SpatialHub names them: the DXGI format with the same bytes (BUFFER_COLOR_FORMAT
   and capa/dx_share.h's dxgiFormat), and whether capa/direct_share.h's slots take it */
struct BackFormat {
  unsigned dxgi = 0;
  int bits = 8;
  bool hostable = false;
};
inline BackFormat backFormat(D3DFORMAT f) {
  switch (f) {
    case D3DFMT_A8R8G8B8: return {87, 8, true};    /* DXGI_FORMAT_B8G8R8A8_UNORM */
    case D3DFMT_X8R8G8B8: return {88, 8, true};    /* DXGI_FORMAT_B8G8R8X8_UNORM */
    case D3DFMT_A2R10G10B10: return {24, 10, false};
    case D3DFMT_A2B10G10R10: return {24, 10, false};
    case D3DFMT_R5G6B5: return {85, 5, false};
    case D3DFMT_A16B16G16R16F: return {10, 16, false};
    default: return {0, 8, false};
  }
}

}  // namespace d3d9kit
}  // namespace dxhook
