/* fx_runtime_d3d12.cpp — our ReShade FX runtime on D3D12 (fx_runtime_d3d12.h). Written from scratch on reshadefx's module
   description; what is not D3D12 is shared with the D3D9 and D3D11 runtimes (fx_common.h) and the viewer (effects_core.h,
   effects_compile.h, effects_uniforms.h). Windows only. */
#include "fx_runtime_d3d12.h"

#include "formats.h"
#include "fx_common.h"

#include <algorithm>
#include <climits>
#include <cstring>
#include <deque>
#include <random>
#include <thread>

namespace dxhook {
namespace {

using reshadefx::effect_module;
using fx::Built;
using fx::Job;

constexpr D3D12_RESOURCE_STATES kRead =
    (D3D12_RESOURCE_STATES)((int)D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | (int)D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
constexpr int kColor = -1, kDepth = -2;   /* a pass's texture that is the back buffer (A or B) or the depth */
constexpr UINT kAll = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;

/* ---- what reshadefx describes, as D3D12 takes it ---- */
struct TexFormat {
  DXGI_FORMAT storage = DXGI_FORMAT_R8G8B8A8_TYPELESS, unorm = DXGI_FORMAT_R8G8B8A8_UNORM, srgb = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
  bool integer = false;   /* no filtering: its mips are not made */
};
TexFormat texFormat(reshadefx::texture_format f) {
  using F = reshadefx::texture_format;
  auto same = [](DXGI_FORMAT d, bool integer = false) { return TexFormat{d, d, d, integer}; };
  switch (f) {
    case F::r8: return same(DXGI_FORMAT_R8_UNORM);
    case F::r16f: return same(DXGI_FORMAT_R16_FLOAT);
    case F::r16: return same(DXGI_FORMAT_R16_UNORM);
    case F::r32f: return same(DXGI_FORMAT_R32_FLOAT);
    case F::r32u: return same(DXGI_FORMAT_R32_UINT, true);
    case F::r32i: return same(DXGI_FORMAT_R32_SINT, true);
    case F::rg8: return same(DXGI_FORMAT_R8G8_UNORM);
    case F::rg16f: return same(DXGI_FORMAT_R16G16_FLOAT);
    case F::rg16: return same(DXGI_FORMAT_R16G16_UNORM);
    case F::rg32f: return same(DXGI_FORMAT_R32G32_FLOAT);
    case F::rgba16f: return same(DXGI_FORMAT_R16G16B16A16_FLOAT);
    case F::rgba16: return same(DXGI_FORMAT_R16G16B16A16_UNORM);
    case F::rgba32f: return same(DXGI_FORMAT_R32G32B32A32_FLOAT);
    case F::rgba32u: return same(DXGI_FORMAT_R32G32B32A32_UINT, true);
    case F::rgba32i: return same(DXGI_FORMAT_R32G32B32A32_SINT, true);
    case F::rgb10a2: return same(DXGI_FORMAT_R10G10B10A2_UNORM);
    case F::rg11b10f: return same(DXGI_FORMAT_R11G11B10_FLOAT);
    default: return TexFormat{};   /* rgba8 */
  }
}
D3D12_BLEND blendOf(reshadefx::blend_factor b) {
  using B = reshadefx::blend_factor;
  switch (b) {
    case B::zero: return D3D12_BLEND_ZERO;
    case B::one: return D3D12_BLEND_ONE;
    case B::source_color: return D3D12_BLEND_SRC_COLOR;
    case B::one_minus_source_color: return D3D12_BLEND_INV_SRC_COLOR;
    case B::dest_color: return D3D12_BLEND_DEST_COLOR;
    case B::one_minus_dest_color: return D3D12_BLEND_INV_DEST_COLOR;
    case B::source_alpha: return D3D12_BLEND_SRC_ALPHA;
    case B::one_minus_source_alpha: return D3D12_BLEND_INV_SRC_ALPHA;
    case B::dest_alpha: return D3D12_BLEND_DEST_ALPHA;
    case B::one_minus_dest_alpha: return D3D12_BLEND_INV_DEST_ALPHA;
  }
  return D3D12_BLEND_ONE;
}
D3D12_PRIMITIVE_TOPOLOGY_TYPE topologyType(reshadefx::primitive_topology t) {
  using T = reshadefx::primitive_topology;
  switch (t) {
    case T::point_list: return D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT;
    case T::line_list:
    case T::line_strip: return D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE;
    default: return D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
  }
}
int textureIndex(const effect_module &m, const std::string &name) {
  for (size_t i = 0; i < m.textures.size(); i++)
    if (m.textures[i].unique_name == name) return (int)i;
  return -1;
}

/* ---- the downsample that makes the mipmaps: a triangle over the level, sampling the one above it ---- */
struct MipShaders {
  Com<ID3DBlob> vs, ps;
};
const MipShaders &mipShaders() {
  static const MipShaders m = [] {
    static const char kCode[] =
        "Texture2D src : register(t0);\n"
        "SamplerState linearClamp : register(s0);\n"
        "void vs(uint id : SV_VertexID, out float4 pos : SV_Position, out float2 uv : TEXCOORD0) {\n"
        "  uv = float2((id << 1) & 2, id & 2);\n"
        "  pos = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);\n"
        "}\n"
        "float4 ps(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target { return src.SampleLevel(linearClamp, uv, 0.0); }\n";
    MipShaders s;
    std::string err;
    s.vs = compileHlsl(kCode, "vs", "vs_5_0", "mipmaps", err);
    s.ps = compileHlsl(kCode, "ps", "ps_5_0", "mipmaps", err);
    return s;
  }();
  return m;
}

/* ---- transitions, gathered and sent together ---- */
struct Barriers {
  ID3D12GraphicsCommandList *list = nullptr;
  D3D12_RESOURCE_BARRIER b[16] = {};
  UINT n = 0;
  void add(ID3D12Resource *r, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to, UINT sub = kAll) {
    if (from == to) return;
    if (n == 16) flush();
    D3D12_RESOURCE_BARRIER &x = b[n++];
    x = D3D12_RESOURCE_BARRIER{};
    x.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    x.Transition.pResource = r, x.Transition.Subresource = sub;
    x.Transition.StateBefore = from, x.Transition.StateAfter = to;
  }
  void flush() {
    if (n) list->ResourceBarrier(n, b);
    n = 0;
  }
};

/* ---- everything a chain needs on the card, for one back buffer description; made in the compile thread ---- */
struct Tex {
  Com<ID3D12Resource> res;
  DXGI_FORMAT unorm = DXGI_FORMAT_UNKNOWN, srgb = DXGI_FORMAT_UNKNOWN;
  uint32_t w = 0, h = 0, levels = 1;
  bool target = false;   /* it has render target views */
  bool mips = false;     /* its levels below the first are made here (more than one level, a format that filters) */
  D3D12_RESOURCE_STATES state = kRead;   /* every subresource's, between our commands */
  UINT srv = 0;          /* staging heap: the whole chain of levels as UNORM, then as sRGB */
  UINT rtv = 0;          /* RTV heap: level 0 as UNORM, as sRGB, then levels 1.. as UNORM */
  UINT mipTables = 0;    /* shader-visible heap: the draw into level i reads the table at mipTables + (i - 1) * nSrv */
  /* a `source` image waiting to be copied in at the first frame */
  Com<ID3D12Resource> upload;
  D3D12_PLACED_SUBRESOURCE_FOOTPRINT foot{};
};
struct Pass {
  Com<ID3D12PipelineState> pso;
  std::vector<int> targets;   /* indices into the effect's textures; empty: the back buffer */
  bool srgb = false, clear = false, copyBefore = false, mips = false, direct = false;
  int color = 0;              /* what COLOR reads: A (0) or B (1); a pass to the back buffer writes the other one */
  D3D_PRIMITIVE_TOPOLOGY topology = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
  UINT vertices = 3, vw = 0, vh = 0;
  struct Bind {
    UINT slot;
    int texture;   /* the effect's texture, kColor or kDepth */
    bool srgb;
  };
  std::vector<Bind> binds;
  std::vector<int> reads;       /* the effect's textures it reads */
  std::vector<UINT> depthSlots; /* the entries of its SRV table that are the depth */
  UINT table = 0;               /* staging heap: its SRV table */
  UINT fixed = 0;               /* shader-visible heap: its table, when it does not read the depth */
  UINT ring = 0;                /* otherwise its place among the tables written each frame */
};
struct Effect {
  std::shared_ptr<Built> built;
  std::vector<Tex> textures;
  std::vector<int> textureOf;   /* per module texture: index into textures, kColor or kDepth */
  std::vector<uint8_t> data;    /* the uniforms */
  UINT cbOffset = 0;            /* in a slot's part of the upload buffer */
  bool sources = false;
  uint64_t version = 1, written[FxRuntimeD3D12::kSlots] = {};   /* the uniforms changed; what each slot holds */
  UINT samplers = 0;            /* sampler heap: its table */
  std::vector<Pass> passes;
};
struct Gpu {
  std::string key;
  uint32_t w = 0, h = 0;
  DXGI_FORMAT family = DXGI_FORMAT_UNKNOWN;
  std::vector<Effect> effects;
  Tex a, b;
  Com<ID3D12RootSignature> root;
  UINT nSrv = 1, nSamp = 1;
  Com<ID3D12DescriptorHeap> staging, visible, samplers, rtvs;
  UINT srvStep = 0, sampStep = 0, rtvStep = 0;
  D3D12_CPU_DESCRIPTOR_HANDLE stagingCpu{}, visibleCpu{}, samplerCpu{}, rtvCpu{};
  D3D12_GPU_DESCRIPTOR_HANDLE visibleGpu{}, samplerGpu{};
  UINT ringPasses = 0;          /* passes that read the depth: a slot's part of the shader-visible heap is ringPasses * nSrv */
  UINT nullSrv = 0, depthSrv = 0, mipSampler = 0;
  std::map<DXGI_FORMAT, Com<ID3D12PipelineState>> mipPso;
  Com<ID3D12Resource> constants;   /* upload heap, kSlots parts of slotBytes, mapped for good */
  uint8_t *mapped = nullptr;
  UINT slotBytes = 0;
  bool depthWanted = false, uploads = false, ok = false;
  uint64_t lastUse = 0;         /* the fence value of the last frame that used it */
  std::vector<std::string> notes;   /* for the log, written on the game's thread */
  std::string summary;
  std::atomic<bool> done{false};

  D3D12_CPU_DESCRIPTOR_HANDLE stage(UINT i) const { return {stagingCpu.ptr + (SIZE_T)i * srvStep}; }
  D3D12_CPU_DESCRIPTOR_HANDLE vis(UINT i) const { return {visibleCpu.ptr + (SIZE_T)i * srvStep}; }
  D3D12_GPU_DESCRIPTOR_HANDLE visGpu(UINT i) const { return {visibleGpu.ptr + (UINT64)i * srvStep}; }
  D3D12_CPU_DESCRIPTOR_HANDLE samp(UINT i) const { return {samplerCpu.ptr + (SIZE_T)i * sampStep}; }
  D3D12_GPU_DESCRIPTOR_HANDLE sampGpu(UINT i) const { return {samplerGpu.ptr + (UINT64)i * sampStep}; }
  D3D12_CPU_DESCRIPTOR_HANDLE rtv(UINT i) const { return {rtvCpu.ptr + (SIZE_T)i * rtvStep}; }
};

/* ---- making it ---- */
D3D12_HEAP_PROPERTIES heapOf(D3D12_HEAP_TYPE t) {
  D3D12_HEAP_PROPERTIES hp{};
  hp.Type = t;
  return hp;
}
D3D12_RESOURCE_DESC bufferDesc(UINT64 bytes) {
  D3D12_RESOURCE_DESC rd{};
  rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER, rd.Width = bytes, rd.Height = 1, rd.DepthOrArraySize = 1, rd.MipLevels = 1;
  rd.SampleDesc.Count = 1, rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
  return rd;
}

bool makeTex(ID3D12Device *dev, Tex &t, uint32_t w, uint32_t h, uint32_t levels, const TexFormat &f, bool target, bool mips,
             D3D12_RESOURCE_STATES initial) {
  t = Tex{};
  const D3D12_HEAP_PROPERTIES hp = heapOf(D3D12_HEAP_TYPE_DEFAULT);
  D3D12_RESOURCE_DESC rd{};
  rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D, rd.Width = w, rd.Height = h, rd.DepthOrArraySize = 1, rd.MipLevels = (UINT16)levels;
  rd.Format = f.storage, rd.SampleDesc.Count = 1, rd.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
  t.target = target || mips;
  rd.Flags = t.target ? D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET : D3D12_RESOURCE_FLAG_NONE;
  D3D12_CLEAR_VALUE cv{};
  cv.Format = f.unorm;   /* the passes clear to zero */
  if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, initial, t.target ? &cv : nullptr, __uuidof(ID3D12Resource),
                                          t.res.putVoid())))
    return false;
  t.unorm = f.unorm, t.srgb = f.srgb, t.w = w, t.h = h, t.levels = levels, t.mips = mips, t.state = initial;
  return true;
}

/* a `source` image into an upload buffer, copied into `t` (in COPY_DEST) at the first frame */
bool stageImage(ID3D12Device *dev, Tex &t, const std::vector<uint8_t> &pixels) {
  const D3D12_RESOURCE_DESC rd = t.res->GetDesc();
  UINT rows = 0;
  UINT64 rowBytes = 0, total = 0;
  dev->GetCopyableFootprints(&rd, 0, 1, 0, &t.foot, &rows, &rowBytes, &total);
  const D3D12_HEAP_PROPERTIES hp = heapOf(D3D12_HEAP_TYPE_UPLOAD);
  const D3D12_RESOURCE_DESC bd = bufferDesc(total);
  if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, __uuidof(ID3D12Resource),
                                          t.upload.putVoid())))
    return false;
  uint8_t *p = nullptr;
  const D3D12_RANGE none{0, 0};
  if (FAILED(t.upload->Map(0, &none, (void **)&p))) return false;
  const size_t row = (size_t)t.w * 4;
  for (UINT y = 0; y < rows && (size_t)(y + 1) * row <= pixels.size(); y++)
    std::memcpy(p + t.foot.Offset + (size_t)y * t.foot.Footprint.RowPitch, pixels.data() + (size_t)y * row, row);
  t.upload->Unmap(0, nullptr);
  return true;
}

bool makeRoot(Gpu &g, ID3D12Device *dev) {
  static const PFN_D3D12_SERIALIZE_ROOT_SIGNATURE serialize = [] {
    HMODULE m = GetModuleHandleW(L"d3d12.dll");   /* the game's: loaded */
    return m ? (PFN_D3D12_SERIALIZE_ROOT_SIGNATURE)(void *)GetProcAddress(m, "D3D12SerializeRootSignature") : nullptr;
  }();
  if (!serialize) return false;
  D3D12_DESCRIPTOR_RANGE ranges[2] = {};
  ranges[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV, ranges[0].NumDescriptors = g.nSrv;
  ranges[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER, ranges[1].NumDescriptors = g.nSamp;
  D3D12_ROOT_PARAMETER params[3] = {};
  params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV, params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
  for (int i = 1; i < 3; i++) {
    params[i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE, params[i].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    params[i].DescriptorTable.NumDescriptorRanges = 1, params[i].DescriptorTable.pDescriptorRanges = &ranges[i - 1];
  }
  D3D12_ROOT_SIGNATURE_DESC rd{};
  rd.NumParameters = 3, rd.pParameters = params;
  rd.Flags = (D3D12_ROOT_SIGNATURE_FLAGS)((int)D3D12_ROOT_SIGNATURE_FLAG_DENY_HULL_SHADER_ROOT_ACCESS |
                                          (int)D3D12_ROOT_SIGNATURE_FLAG_DENY_DOMAIN_SHADER_ROOT_ACCESS |
                                          (int)D3D12_ROOT_SIGNATURE_FLAG_DENY_GEOMETRY_SHADER_ROOT_ACCESS);
  Com<ID3DBlob> blob, err;
  if (FAILED(serialize(&rd, D3D_ROOT_SIGNATURE_VERSION_1, blob.put(), err.put()))) return false;
  return SUCCEEDED(dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), __uuidof(ID3D12RootSignature), g.root.putVoid()));
}

/* a pass's (or the downsample's) pipeline: no depth, no culling, its blend and its targets' formats */
Com<ID3D12PipelineState> makePso(ID3D12Device *dev, ID3D12RootSignature *root, ID3DBlob *vs, ID3DBlob *ps, const reshadefx::pass *pa,
                                 const DXGI_FORMAT *formats, UINT n, D3D12_PRIMITIVE_TOPOLOGY_TYPE type) {
  D3D12_GRAPHICS_PIPELINE_STATE_DESC pd{};
  pd.pRootSignature = root;
  pd.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
  pd.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
  pd.BlendState.IndependentBlendEnable = TRUE;
  for (int r = 0; r < 8; r++) {
    D3D12_RENDER_TARGET_BLEND_DESC &rt = pd.BlendState.RenderTarget[r];
    rt.SrcBlend = rt.SrcBlendAlpha = D3D12_BLEND_ONE, rt.DestBlend = rt.DestBlendAlpha = D3D12_BLEND_ZERO;
    rt.BlendOp = rt.BlendOpAlpha = D3D12_BLEND_OP_ADD, rt.LogicOp = D3D12_LOGIC_OP_NOOP;
    rt.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    if (!pa) continue;
    rt.BlendEnable = pa->blend_enable[r];
    rt.SrcBlend = blendOf(pa->source_color_blend_factor[r]), rt.DestBlend = blendOf(pa->dest_color_blend_factor[r]);
    rt.BlendOp = (D3D12_BLEND_OP)pa->color_blend_op[r];   /* reshadefx numbers them as D3D does */
    rt.SrcBlendAlpha = blendOf(pa->source_alpha_blend_factor[r]), rt.DestBlendAlpha = blendOf(pa->dest_alpha_blend_factor[r]);
    rt.BlendOpAlpha = (D3D12_BLEND_OP)pa->alpha_blend_op[r];
    rt.RenderTargetWriteMask = (UINT8)(pa->render_target_write_mask[r] & 0xF);
  }
  pd.SampleMask = UINT_MAX;
  pd.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID, pd.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
  pd.RasterizerState.DepthClipEnable = TRUE;
  pd.DepthStencilState.DepthEnable = FALSE, pd.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
  pd.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
  const D3D12_DEPTH_STENCILOP_DESC keep{D3D12_STENCIL_OP_KEEP, D3D12_STENCIL_OP_KEEP, D3D12_STENCIL_OP_KEEP, D3D12_COMPARISON_FUNC_ALWAYS};
  pd.DepthStencilState.FrontFace = pd.DepthStencilState.BackFace = keep;
  pd.PrimitiveTopologyType = type;
  pd.NumRenderTargets = n;
  for (UINT i = 0; i < n; i++) pd.RTVFormats[i] = formats[i];
  pd.SampleDesc.Count = 1;
  Com<ID3D12PipelineState> pso;
  dev->CreateGraphicsPipelineState(&pd, __uuidof(ID3D12PipelineState), pso.putVoid());
  return pso;
}

bool buildEffect(Gpu &g, Effect &e, ID3D12Device *dev, std::string &err) {
  const effect_module &m = e.built->compiled.module;
  if (m.techniques.empty()) return err = "no technique", false;
  const reshadefx::technique &tech = m.techniques[0];   /* the first technique, as the viewer */
  for (const auto &p : tech.passes)
    if (!p.cs_entry_point.empty()) return err = "has compute passes (they do not run here)", false;
  e.textureOf.assign(m.textures.size(), kColor);
  for (size_t t = 0; t < m.textures.size(); t++) {
    const reshadefx::texture &tx = m.textures[t];
    if (tx.semantic == "COLOR") continue;
    if (tx.semantic == "DEPTH") {
      e.textureOf[t] = kDepth;
      continue;
    }
    if (tx.type != reshadefx::texture_type::texture_2d) return err = "texture " + tx.name + " is not 2D", false;
    uint32_t all = 1;
    for (uint32_t s = std::max(tx.width, tx.height); s > 1; s /= 2) all++;
    const auto img = e.built->images.find((int)t);
    const bool fromFile = img != e.built->images.end();
    uint32_t w = tx.width, h = tx.height;
    if (fromFile) w = e.built->imageSizes[(int)t].first, h = e.built->imageSizes[(int)t].second;
    const TexFormat f = fromFile ? TexFormat{} : texFormat(tx.format);
    const uint32_t levels = std::min<uint32_t>(std::max<uint32_t>(1, tx.levels), all);
    Tex tex;
    if (!makeTex(dev, tex, w, h, levels, f, tx.render_target, levels > 1 && !f.integer,
                 fromFile ? D3D12_RESOURCE_STATE_COPY_DEST : kRead))
      return err = "could not make texture " + tx.name, false;
    if (fromFile) {
      if (!stageImage(dev, tex, img->second)) return err = "could not stage the image of " + tx.name, false;
      g.uploads = true;
    }
    e.textureOf[t] = (int)e.textures.size();
    e.textures.push_back(std::move(tex));
  }
  const uint32_t size = efectos::uniforms::bufferSize(m);
  if (size > D3D12_REQ_CONSTANT_BUFFER_ELEMENT_COUNT * 16) return err = "uniforms over 64 KiB", false;
  e.data.assign(size, 0);
  efectos::uniforms::fillValues(e.data, m, e.built->settings);
  e.sources = efectos::uniforms::hasSources(m);
  for (const reshadefx::pass &pa : tech.passes) {
    Pass p;
    const auto vs = e.built->bytecode.find(pa.vs_entry_point), ps = e.built->bytecode.find(pa.ps_entry_point);
    if (vs == e.built->bytecode.end() || ps == e.built->bytecode.end()) return err = "pass " + pa.name + " lacks a shader", false;
    p.srgb = pa.srgb_write_enable, p.clear = pa.clear_render_targets, p.vertices = pa.num_vertices;
    p.topology = (D3D_PRIMITIVE_TOPOLOGY)pa.topology;   /* reshadefx numbers them as D3D does */
    DXGI_FORMAT formats[8] = {};
    UINT n = 0;
    for (int r = 0; r < 8 && !pa.render_target_names[r].empty(); r++) {
      const int t = textureIndex(m, pa.render_target_names[r]);
      if (t < 0 || e.textureOf[t] < 0 || !e.textures[e.textureOf[t]].target)
        return err = "pass " + pa.name + " draws to " + pa.render_target_names[r] + ", not a texture of its own", false;
      const Tex &tex = e.textures[e.textureOf[t]];
      p.targets.push_back(e.textureOf[t]);
      formats[n++] = p.srgb ? tex.srgb : tex.unorm;
      if (tex.mips && pa.generate_mipmaps) p.mips = true;
    }
    if (p.targets.empty()) formats[n++] = p.srgb ? g.a.srgb : g.a.unorm;
    const uint32_t tw = p.targets.empty() ? g.w : e.textures[p.targets[0]].w, th = p.targets.empty() ? g.h : e.textures[p.targets[0]].h;
    p.vw = pa.viewport_width ? pa.viewport_width : tw, p.vh = pa.viewport_height ? pa.viewport_height : th;
    if (p.targets.empty())
      p.copyBefore = pa.blend_enable[0] || pa.num_vertices != 3 || pa.topology != reshadefx::primitive_topology::triangle_list ||
                     p.vw != tw || p.vh != th;
    p.pso = makePso(dev, g.root.get(), vs->second.get(), ps->second.get(), &pa, formats, n, topologyType(pa.topology));
    if (!p.pso) return err = "could not make the pipeline of pass " + pa.name, false;
    /* shader model 5: textures at t-registers and sampler states at s-registers, as the generator bound them */
    for (const reshadefx::texture_binding &tb : pa.texture_bindings) {
      if (tb.index >= m.samplers.size()) continue;
      const int t = textureIndex(m, m.samplers[tb.index].texture_name);
      p.binds.push_back({tb.entry_point_binding, t < 0 ? kColor : e.textureOf[t], tb.srgb});
    }
    e.passes.push_back(std::move(p));
  }
  return true;
}

void nullSrv(ID3D12Device *dev, D3D12_CPU_DESCRIPTOR_HANDLE h) {
  D3D12_SHADER_RESOURCE_VIEW_DESC sv{};
  sv.Format = DXGI_FORMAT_R8G8B8A8_UNORM, sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
  sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING, sv.Texture2D.MipLevels = 1;
  dev->CreateShaderResourceView(nullptr, &sv, h);
}
void linearClamp(ID3D12Device *dev, D3D12_CPU_DESCRIPTOR_HANDLE h) {
  D3D12_SAMPLER_DESC sd{};
  sd.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
  sd.AddressU = sd.AddressV = sd.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
  sd.MaxAnisotropy = 1, sd.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER, sd.MaxLOD = D3D12_FLOAT32_MAX;
  dev->CreateSampler(&sd, h);
}
Com<ID3D12DescriptorHeap> makeHeap(ID3D12Device *dev, D3D12_DESCRIPTOR_HEAP_TYPE type, UINT n, bool visible) {
  D3D12_DESCRIPTOR_HEAP_DESC hd{};
  hd.Type = type, hd.NumDescriptors = std::max<UINT>(1, n);
  hd.Flags = visible ? D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE : D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
  Com<ID3D12DescriptorHeap> h;
  dev->CreateDescriptorHeap(&hd, __uuidof(ID3D12DescriptorHeap), h.putVoid());
  return h;
}

/* the heaps and every descriptor that stays: texture views, the SRV tables of the passes, the samplers, the mipmaps' tables */
bool makeDescriptors(Gpu &g, ID3D12Device *dev) {
  std::vector<Tex *> all = {&g.a, &g.b};
  UINT passes = 0, mipDraws = 0, rtvCount = 2;   /* RTV 0 and 1: the back buffer, made each frame */
  for (Effect &e : g.effects) {
    for (Tex &t : e.textures) all.push_back(&t);
    for (Pass &p : e.passes) {
      passes++;
      for (const Pass::Bind &bd : p.binds)
        if (bd.texture == kDepth && bd.slot < g.nSrv) p.depthSlots.push_back(bd.slot);
      if (!p.depthSlots.empty()) p.ring = g.ringPasses++;
    }
  }
  for (Tex *t : all) {
    if (t->target) rtvCount += 2 + (t->mips ? t->levels - 1 : 0);
    if (t->mips) mipDraws += t->levels - 1;
  }
  const UINT stagingCount = 2 * (UINT)all.size() + passes * g.nSrv + 2;
  const UINT ringCount = FxRuntimeD3D12::kSlots * g.ringPasses * g.nSrv;
  const UINT visibleCount = ringCount + (passes - g.ringPasses + mipDraws) * g.nSrv;
  const UINT samplerCount = ((UINT)g.effects.size() + 1) * g.nSamp;
  if (samplerCount > D3D12_MAX_SHADER_VISIBLE_SAMPLER_HEAP_SIZE) return false;
  g.staging = makeHeap(dev, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, stagingCount, false);
  g.visible = makeHeap(dev, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, visibleCount, true);
  g.samplers = makeHeap(dev, D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER, samplerCount, true);
  g.rtvs = makeHeap(dev, D3D12_DESCRIPTOR_HEAP_TYPE_RTV, rtvCount, false);
  if (!g.staging || !g.visible || !g.samplers || !g.rtvs) return false;
  g.srvStep = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
  g.sampStep = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);
  g.rtvStep = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
  g.stagingCpu = g.staging->GetCPUDescriptorHandleForHeapStart();
  g.visibleCpu = g.visible->GetCPUDescriptorHandleForHeapStart(), g.visibleGpu = g.visible->GetGPUDescriptorHandleForHeapStart();
  g.samplerCpu = g.samplers->GetCPUDescriptorHandleForHeapStart(), g.samplerGpu = g.samplers->GetGPUDescriptorHandleForHeapStart();
  g.rtvCpu = g.rtvs->GetCPUDescriptorHandleForHeapStart();

  UINT st = 0, rt = 2, fixed = ringCount;
  for (Tex *t : all) {
    t->srv = st;
    for (int s = 0; s < 2; s++) {
      D3D12_SHADER_RESOURCE_VIEW_DESC sv{};
      sv.Format = s ? t->srgb : t->unorm, sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
      sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING, sv.Texture2D.MipLevels = t->levels;
      dev->CreateShaderResourceView(t->res.get(), &sv, g.stage(st++));
    }
    if (t->target) {
      t->rtv = rt;
      const UINT views = 2 + (t->mips ? t->levels - 1 : 0);
      for (UINT v = 0; v < views; v++) {
        D3D12_RENDER_TARGET_VIEW_DESC rv{};
        rv.Format = v == 1 ? t->srgb : t->unorm, rv.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
        rv.Texture2D.MipSlice = v < 2 ? 0 : v - 1;
        dev->CreateRenderTargetView(t->res.get(), &rv, g.rtv(rt++));
      }
    }
    if (t->mips) {
      t->mipTables = fixed;
      for (UINT i = 1; i < t->levels; i++) {
        D3D12_SHADER_RESOURCE_VIEW_DESC sv{};
        sv.Format = t->unorm, sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        sv.Texture2D.MostDetailedMip = i - 1, sv.Texture2D.MipLevels = 1;
        dev->CreateShaderResourceView(t->res.get(), &sv, g.vis(fixed));
        for (UINT k = 1; k < g.nSrv; k++) nullSrv(dev, g.vis(fixed + k));
        fixed += g.nSrv;
      }
      if (!g.mipPso.count(t->unorm)) {
        const MipShaders &ms = mipShaders();
        if (!ms.vs || !ms.ps) return false;
        g.mipPso[t->unorm] = makePso(dev, g.root.get(), ms.vs.get(), ms.ps.get(), nullptr, &t->unorm, 1, D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE);
        if (!g.mipPso[t->unorm]) return false;
      }
    }
  }
  g.nullSrv = st++, g.depthSrv = st++;
  nullSrv(dev, g.stage(g.nullSrv)), nullSrv(dev, g.stage(g.depthSrv));
  UINT sp = 0;
  for (Effect &e : g.effects) {
    for (Pass &p : e.passes) {
      p.table = st, st += g.nSrv;
      for (UINT k = 0; k < g.nSrv; k++) nullSrv(dev, g.stage(p.table + k));
      for (const Pass::Bind &bd : p.binds) {
        if (bd.slot >= g.nSrv || bd.texture == kDepth) continue;
        const bool target = std::find(p.targets.begin(), p.targets.end(), bd.texture) != p.targets.end();
        if (bd.texture >= 0 && target) continue;   /* not read where it is drawn to */
        const Tex &t = bd.texture == kColor ? (p.color ? g.b : g.a) : e.textures[bd.texture];
        dev->CopyDescriptorsSimple(1, g.stage(p.table + bd.slot), g.stage(t.srv + (bd.srgb ? 1 : 0)), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        if (bd.texture >= 0) p.reads.push_back(bd.texture);
      }
      if (p.depthSlots.empty()) {
        p.fixed = fixed;
        dev->CopyDescriptorsSimple(g.nSrv, g.vis(fixed), g.stage(p.table), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        fixed += g.nSrv;
      }
    }
    /* every pass of an effect has the same sampler states (reshadefx's optimize_bindings), the rest of the table a default */
    e.samplers = sp;
    for (UINT k = 0; k < g.nSamp; k++) linearClamp(dev, g.samp(sp + k));
    const effect_module &m = e.built->compiled.module;
    for (const reshadefx::pass &pa : m.techniques[0].passes)
      for (const reshadefx::sampler_binding &sb : pa.sampler_bindings) {
        if (sb.index >= m.samplers.size() || sb.entry_point_binding >= g.nSamp) continue;
        const reshadefx::sampler &sm = m.samplers[sb.index];
        D3D12_SAMPLER_DESC sd{};
        sd.Filter = (D3D12_FILTER)sm.filter;   /* reshadefx's filter modes are D3D's numbers */
        sd.AddressU = (D3D12_TEXTURE_ADDRESS_MODE)sm.address_u, sd.AddressV = (D3D12_TEXTURE_ADDRESS_MODE)sm.address_v;
        sd.AddressW = (D3D12_TEXTURE_ADDRESS_MODE)sm.address_w;
        sd.MipLODBias = sm.lod_bias, sd.MinLOD = sm.min_lod, sd.MaxLOD = sm.max_lod, sd.MaxAnisotropy = 16;
        sd.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
        dev->CreateSampler(&sd, g.samp(sp + sb.entry_point_binding));
      }
    sp += g.nSamp;
  }
  g.mipSampler = sp;
  for (UINT k = 0; k < g.nSamp; k++) linearClamp(dev, g.samp(sp + k));
  return true;
}

void buildGpu(Gpu &g, const Job &j, ID3D12Device *dev) {
  for (const std::shared_ptr<Built> &bt : j.built) {
    if (!bt->error.empty() || bt->compiled.module.techniques.empty()) continue;
    for (const reshadefx::pass &pa : bt->compiled.module.techniques[0].passes) {
      for (const reshadefx::texture_binding &tb : pa.texture_bindings) g.nSrv = std::max<UINT>(g.nSrv, tb.entry_point_binding + 1);
      for (const reshadefx::sampler_binding &sb : pa.sampler_bindings) g.nSamp = std::max<UINT>(g.nSamp, sb.entry_point_binding + 1);
    }
  }
  if (!makeRoot(g, dev)) {
    g.notes.push_back("could not make the root signature");
    return;
  }
  const ColorFormat cf = colorFormat(g.family);
  TexFormat back;
  back.storage = cf.family, back.unorm = cf.copy;
  back.srgb = cf.family == DXGI_FORMAT_R8G8B8A8_TYPELESS   ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB
              : cf.family == DXGI_FORMAT_B8G8R8A8_TYPELESS ? DXGI_FORMAT_B8G8R8A8_UNORM_SRGB
              : cf.family == DXGI_FORMAT_B8G8R8X8_TYPELESS ? DXGI_FORMAT_B8G8R8X8_UNORM_SRGB
                                                          : cf.copy;
  if (!makeTex(dev, g.a, g.w, g.h, 1, back, true, false, kRead) || !makeTex(dev, g.b, g.w, g.h, 1, back, true, false, kRead)) {
    g.notes.push_back("could not make the back buffer copies");
    return;
  }
  for (const std::shared_ptr<Built> &bt : j.built) {
    if (!bt->error.empty()) {
      g.notes.push_back(bt->name + " skipped: " + bt->error);
      continue;
    }
    Effect e;
    e.built = bt;
    std::string err;
    if (!buildEffect(g, e, dev, err)) {
      g.notes.push_back(bt->name + " skipped: " + err);
      continue;
    }
    for (int t : e.textureOf) g.depthWanted = g.depthWanted || t == kDepth;
    g.summary += (g.summary.empty() ? "" : " -> ") + bt->name + " (" + std::to_string(e.passes.size()) + " passes)";
    g.effects.push_back(std::move(e));
  }
  if (g.effects.empty()) return;
  /* the last pass draws straight into the back buffer when it covers it whole without blending and nothing comes after */
  if (!g.effects.back().passes.empty()) {
    Pass &last = g.effects.back().passes.back();
    last.direct = last.targets.empty() && !last.copyBefore;
  }
  /* which of A and B each pass reads as COLOR: a pass to the back buffer writes the other, which is then the frame */
  int cur = 0;
  for (Effect &e : g.effects)
    for (Pass &p : e.passes) {
      p.color = cur;
      if (p.targets.empty() && !p.direct) cur = 1 - cur;
    }
  if (!makeDescriptors(g, dev)) {
    g.notes.push_back("could not make the descriptors");
    g.effects.clear();
    return;
  }
  for (Effect &e : g.effects) e.cbOffset = g.slotBytes, g.slotBytes += ((UINT)e.data.size() + 255u) & ~255u;
  const D3D12_HEAP_PROPERTIES hp = heapOf(D3D12_HEAP_TYPE_UPLOAD);
  const D3D12_RESOURCE_DESC bd = bufferDesc((UINT64)g.slotBytes * FxRuntimeD3D12::kSlots);
  const D3D12_RANGE none{0, 0};
  if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, __uuidof(ID3D12Resource),
                                          g.constants.putVoid())) ||
      FAILED(g.constants->Map(0, &none, (void **)&g.mapped))) {
    g.notes.push_back("could not make the uniforms' buffer");
    g.effects.clear();
    return;
  }
  g.ok = true;
}

}  // namespace

struct FxRuntimeD3D12::Impl {
  Com<ID3D12Device> device;
  Com<ID3D12Fence> fence;    /* the caller's, to know when retired objects are free */
  fx::Chain chain;           /* the settings and the effects routed to the game */
  std::shared_ptr<Gpu> gpu;  /* the chain in use */
  std::shared_ptr<Gpu> pending;   /* compiling and being made in the compile thread */
  std::deque<std::shared_ptr<Gpu>> retired;   /* what the card may still use, freed when the fence passes its lastUse */
  double t0 = -1.0, last = -1.0;
  uint64_t frames = 0;
  std::mt19937 rng{12345};
  bool loggedFormat = false;
  /* the chain's time on the card: a timestamp at each end in every slot, read when the slot comes round again */
  Com<ID3D12QueryHeap> queries;
  Com<ID3D12Resource> stamps;
  bool timingTried = false, stampPending[kSlots] = {};
  double ticksPerMs = 0.0;
  fx::Cost cost;

  void collect() {
    const uint64_t done = fence ? fence->GetCompletedValue() : UINT64_MAX;
    while (!retired.empty() && retired.front()->lastUse <= done) retired.pop_front();
  }
  void retire(std::shared_ptr<Gpu> &g) {
    if (!g) return;
    if (fence && g->lastUse > fence->GetCompletedValue()) retired.push_back(std::move(g));
    g.reset();
  }

  /* the settings again within a second of their file changing; values change without compiling */
  void readSettings() {
    if (!chain.read() || !gpu) return;
    refreshValues(*gpu);
  }
  void refreshValues(Gpu &g) {
    for (Effect &e : g.effects)
      for (const efectos::Efecto &s : chain.list)
        if (s.nombre == e.built->name) {
          e.built->settings = s;
          efectos::uniforms::fillValues(e.data, e.built->compiled.module, s);
          e.version++;
        }
  }

  void take(std::shared_ptr<Gpu> &g) {
    for (const std::string &n : g->notes) log("effects: %s", n.c_str());
    retire(gpu);
    gpu = std::move(g);
    refreshValues(*gpu);   /* the settings may have changed while it was made */
    log("effects running in the game: %s over %ux%u (D3D12)", gpu->summary.empty() ? "none" : gpu->summary.c_str(), gpu->w, gpu->h);
  }

  /* ---- the chain's cost ---- */
  void startTiming(ID3D12GraphicsCommandList *list, ID3D12CommandQueue *queue, unsigned slot) {
    if (!timingTried && queue) {
      timingTried = true;
      UINT64 freq = 0;
      D3D12_QUERY_HEAP_DESC qd{};
      qd.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP, qd.Count = 2 * kSlots;
      const D3D12_HEAP_PROPERTIES hp = heapOf(D3D12_HEAP_TYPE_READBACK);
      const D3D12_RESOURCE_DESC bd = bufferDesc(16 * kSlots);
      if (FAILED(queue->GetTimestampFrequency(&freq)) || !freq ||
          FAILED(device->CreateQueryHeap(&qd, __uuidof(ID3D12QueryHeap), queries.putVoid())) ||
          FAILED(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, __uuidof(ID3D12Resource),
                                                 stamps.putVoid()))) {
        queries.reset(), stamps.reset();
        log("effects: no timestamps on this queue, the cost on the card is not logged");
      }
      ticksPerMs = (double)freq / 1000.0;
    }
    if (!queries) return;
    if (stampPending[slot]) {   /* the card ran this slot's last list: its stamps are in */
      const D3D12_RANGE r{(SIZE_T)slot * 16, (SIZE_T)slot * 16 + 16}, none{0, 0};
      uint8_t *p = nullptr;
      if (SUCCEEDED(stamps->Map(0, &r, (void **)&p))) {
        uint64_t t[2];
        std::memcpy(t, p + slot * 16, sizeof t);
        stamps->Unmap(0, &none);
        if (t[1] >= t[0]) cost.gpu((double)(t[1] - t[0]) / ticksPerMs);
      }
      stampPending[slot] = false;
    }
    list->EndQuery(queries.get(), D3D12_QUERY_TYPE_TIMESTAMP, slot * 2);
  }
  void endTiming(ID3D12GraphicsCommandList *list, unsigned slot) {
    if (!queries) return;
    list->EndQuery(queries.get(), D3D12_QUERY_TYPE_TIMESTAMP, slot * 2 + 1);
    list->ResolveQueryData(queries.get(), D3D12_QUERY_TYPE_TIMESTAMP, slot * 2, 2, stamps.get(), (UINT64)slot * 16);
    stampPending[slot] = true;
  }

  /* ---- a frame ---- */
  void to(Barriers &bar, Tex &t, D3D12_RESOURCE_STATES s) {
    bar.add(t.res.get(), t.state, s);
    t.state = s;
  }

  /* `t`'s levels below the first from the first: each drawn from the one above, which is then read; all left readable */
  void makeMips(Gpu &g, ID3D12GraphicsCommandList *list, Barriers &bar, Tex &t) {
    const auto pso = g.mipPso.find(t.unorm);
    if (pso == g.mipPso.end()) return;
    to(bar, t, D3D12_RESOURCE_STATE_RENDER_TARGET);
    bar.flush();
    bar.add(t.res.get(), D3D12_RESOURCE_STATE_RENDER_TARGET, kRead, 0);
    list->SetPipelineState(pso->second.get());
    list->SetGraphicsRootDescriptorTable(2, g.sampGpu(g.mipSampler));
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    for (UINT i = 1; i < t.levels; i++) {
      if (i > 1) bar.add(t.res.get(), D3D12_RESOURCE_STATE_RENDER_TARGET, kRead, i - 1);
      bar.flush();
      const D3D12_CPU_DESCRIPTOR_HANDLE rtv = g.rtv(t.rtv + 1 + i);
      list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
      const UINT w = std::max<UINT>(1, t.w >> i), h = std::max<UINT>(1, t.h >> i);
      const D3D12_VIEWPORT vp{0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f};
      const D3D12_RECT sc{0, 0, (LONG)w, (LONG)h};
      list->RSSetViewports(1, &vp);
      list->RSSetScissorRects(1, &sc);
      list->SetGraphicsRootDescriptorTable(1, g.visGpu(t.mipTables + (i - 1) * g.nSrv));
      list->DrawInstanced(3, 1, 0, 0);
    }
    bar.add(t.res.get(), D3D12_RESOURCE_STATE_RENDER_TARGET, kRead, t.levels - 1);
    t.state = kRead;
  }

  /* the `source` images, copied in once at the first frame; their upload buffers go when the card is done with this frame */
  void uploads(Gpu &g, ID3D12GraphicsCommandList *list, Barriers &bar) {
    bar.flush();
    for (Effect &e : g.effects)
      for (Tex &t : e.textures) {
        if (!t.upload) continue;
        D3D12_TEXTURE_COPY_LOCATION dst{}, src{};
        dst.pResource = t.res.get(), dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, dst.SubresourceIndex = 0;
        src.pResource = t.upload.get(), src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, src.PlacedFootprint = t.foot;
        list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        auto keep = std::make_shared<Gpu>();   /* only to hold the upload buffer until the fence passes */
        keep->a.upload = std::move(t.upload);
        keep->lastUse = g.lastUse;
        retired.push_back(std::move(keep));
        if (t.mips) makeMips(g, list, bar, t);
        else to(bar, t, kRead);
      }
    g.uploads = false;
  }

  void record(Gpu &g, const Frame &f) {
    const auto cpuStart = std::chrono::steady_clock::now();
    ID3D12GraphicsCommandList *list = f.list;
    const unsigned slot = f.slot;
    g.lastUse = f.fenceValue;
    Barriers bar;
    bar.list = list;
    startTiming(list, f.queue, slot);
    ID3D12DescriptorHeap *heaps[2] = {g.visible.get(), g.samplers.get()};
    list->SetDescriptorHeaps(2, heaps);
    list->SetGraphicsRootSignature(g.root.get());
    const D3D12_GPU_VIRTUAL_ADDRESS slotAddress = g.constants->GetGPUVirtualAddress() + (UINT64)slot * g.slotBytes;
    list->SetGraphicsRootConstantBufferView(0, slotAddress);   /* every root parameter set before the first draw */
    if (g.uploads) uploads(g, list, bar);

    const double t = fx::nowS();
    if (t0 < 0.0) t0 = t;
    const bool depthOn = f.depth && g.depthWanted;
    efectos::uniforms::Frame fr;
    fr.sinceStart = t - t0, fr.delta = last < 0.0 ? 1.0 / 60.0 : std::max(0.0, t - last), fr.count = ++frames, fr.depthReady = depthOn;
    last = t;
    if (depthOn) {   /* this frame's depth, copied into the tables of the passes that read it */
      const D3D12_RESOURCE_DESC dd = f.depth->GetDesc();
      D3D12_SHADER_RESOURCE_VIEW_DESC sv{};
      sv.Format = depthFormat(dd.Format).read, sv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
      sv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING, sv.Texture2D.MipLevels = 1;
      device->CreateShaderResourceView(f.depth, &sv, g.stage(g.depthSrv));
      bar.add(f.depth, D3D12_RESOURCE_STATE_COPY_DEST, kRead);
    }
    /* the frame into A */
    bar.add(f.backBuffer, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_SOURCE);
    D3D12_RESOURCE_STATES backState = D3D12_RESOURCE_STATE_COPY_SOURCE;
    to(bar, g.a, D3D12_RESOURCE_STATE_COPY_DEST);
    bar.flush();
    list->CopyResource(g.a.res.get(), f.backBuffer);
    Tex *buffers[2] = {&g.a, &g.b};
    int cur = 0;
    bool wroteBack = false, drewDirect = false;
    const UINT ringBase = slot * g.ringPasses * g.nSrv;
    uint8_t *slotData = g.mapped + (size_t)slot * g.slotBytes;
    for (Effect &e : g.effects) {
      if (e.sources) efectos::uniforms::fillSources(e.data, e.built->compiled.module, fr, rng), e.version++;
      if (e.written[slot] != e.version) std::memcpy(slotData + e.cbOffset, e.data.data(), e.data.size()), e.written[slot] = e.version;
      for (Pass &p : e.passes) {
        const bool toBack = p.targets.empty();
        const int other = 1 - cur;
        if (toBack && p.copyBefore) {
          to(bar, *buffers[other], D3D12_RESOURCE_STATE_COPY_DEST);
          to(bar, *buffers[cur], D3D12_RESOURCE_STATE_COPY_SOURCE);
          bar.flush();
          list->CopyResource(buffers[other]->res.get(), buffers[cur]->res.get());
        }
        to(bar, *buffers[cur], kRead);
        for (int ti : p.reads) to(bar, e.textures[ti], kRead);
        D3D12_CPU_DESCRIPTOR_HANDLE rtv[8];
        UINT n = 0;
        if (toBack && p.direct) {
          D3D12_RENDER_TARGET_VIEW_DESC rv{};
          rv.Format = p.srgb ? g.a.srgb : g.a.unorm, rv.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
          rtv[n] = g.rtv(p.srgb ? 1 : 0);
          device->CreateRenderTargetView(f.backBuffer, &rv, rtv[n++]);
          bar.add(f.backBuffer, backState, D3D12_RESOURCE_STATE_RENDER_TARGET);
          backState = D3D12_RESOURCE_STATE_RENDER_TARGET;
        } else if (toBack) {
          to(bar, *buffers[other], D3D12_RESOURCE_STATE_RENDER_TARGET);
          rtv[n++] = g.rtv(buffers[other]->rtv + (p.srgb ? 1 : 0));
        } else {
          for (int ti : p.targets) {
            to(bar, e.textures[ti], D3D12_RESOURCE_STATE_RENDER_TARGET);
            rtv[n++] = g.rtv(e.textures[ti].rtv + (p.srgb ? 1 : 0));
          }
        }
        bar.flush();
        D3D12_GPU_DESCRIPTOR_HANDLE table;
        if (p.depthSlots.empty()) {
          table = g.visGpu(p.fixed);
        } else {   /* this slot's copy of its table, with the depth (or a null view) in */
          const UINT at = ringBase + p.ring * g.nSrv;
          device->CopyDescriptorsSimple(g.nSrv, g.vis(at), g.stage(p.table), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
          if (depthOn)
            for (UINT s : p.depthSlots) device->CopyDescriptorsSimple(1, g.vis(at + s), g.stage(g.depthSrv), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
          table = g.visGpu(at);
        }
        list->OMSetRenderTargets(n, rtv, FALSE, nullptr);
        if (p.clear) {
          const FLOAT zero[4] = {0, 0, 0, 0};
          for (UINT i = 0; i < n; i++) list->ClearRenderTargetView(rtv[i], zero, 0, nullptr);
        }
        const D3D12_VIEWPORT vp{0.0f, 0.0f, (float)p.vw, (float)p.vh, 0.0f, 1.0f};
        const D3D12_RECT sc{0, 0, (LONG)p.vw, (LONG)p.vh};
        list->RSSetViewports(1, &vp);
        list->RSSetScissorRects(1, &sc);
        list->SetPipelineState(p.pso.get());
        list->SetGraphicsRootConstantBufferView(0, slotAddress + e.cbOffset);
        list->SetGraphicsRootDescriptorTable(1, table);
        list->SetGraphicsRootDescriptorTable(2, g.sampGpu(e.samplers));
        list->IASetPrimitiveTopology(p.topology);
        list->DrawInstanced(p.vertices, 1, 0, 0);
        if (!toBack && p.mips)
          for (int ti : p.targets)
            if (e.textures[ti].mips) makeMips(g, list, bar, e.textures[ti]);
        if (toBack) {
          wroteBack = true;
          if (p.direct) drewDirect = true;
          else cur = other;
        }
      }
    }
    /* the result back into the game's back buffer, unless the last pass drew there */
    if (wroteBack && !drewDirect) {
      bar.add(f.backBuffer, backState, D3D12_RESOURCE_STATE_COPY_DEST);
      backState = D3D12_RESOURCE_STATE_COPY_DEST;
      to(bar, *buffers[cur], D3D12_RESOURCE_STATE_COPY_SOURCE);
      bar.flush();
      list->CopyResource(f.backBuffer, buffers[cur]->res.get());
    }
    bar.add(f.backBuffer, backState, f.backAfter);
    if (depthOn) bar.add(f.depth, kRead, D3D12_RESOURCE_STATE_COPY_DEST);
    bar.flush();
    endTiming(list, slot);
    cost.cpu(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - cpuStart).count());
    cost.maybeLog();
  }
};

FxRuntimeD3D12::FxRuntimeD3D12() : d_(new Impl) {}
FxRuntimeD3D12::~FxRuntimeD3D12() = default;

bool FxRuntimeD3D12::wantsDepth() const { return d_->gpu && d_->gpu->ok && d_->gpu->depthWanted; }

void FxRuntimeD3D12::release() {
  Impl &d = *d_;
  d.retire(d.gpu);
  d.pending.reset();   /* the compile thread holds its own reference */
  for (bool &p : d.stampPending) p = false;
  d.cost.reset();
}

bool FxRuntimeD3D12::ready(ID3D12Device *device, const D3D12_RESOURCE_DESC &bd, bool depthReversed) {
  Impl &d = *d_;
  if (device != d.device.get()) {
    release();
    d.retired.clear();   /* another device: the old one's objects are no longer the card's business here */
    d.queries.reset(), d.stamps.reset(), d.fence.reset();
    d.timingTried = false;
    d.device = Com<ID3D12Device>(device, true);
  }
  d.collect();
  d.readSettings();
  const ColorFormat cf = colorFormat(bd.Format);
  if (cf.family == DXGI_FORMAT_UNKNOWN || cf.family == DXGI_FORMAT_R16G16B16A16_TYPELESS || bd.SampleDesc.Count > 1 ||
      bd.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D) {
    if (!d.loggedFormat) log("effects: back buffer format %u (or multisampled) is not handled yet", (unsigned)bd.Format);
    d.loggedFormat = true;
    return false;
  }
  const std::string key = d.chain.keyFor((int)bd.Width, (int)bd.Height, depthReversed, (unsigned)cf.family);
  if (key.empty()) {   /* nothing routed to the game now */
    d.retire(d.gpu);
    return false;
  }
  if (d.pending && d.pending->done.load(std::memory_order_acquire)) {
    std::shared_ptr<Gpu> g = std::move(d.pending);
    if (g->key == key) d.take(g);   /* otherwise the card never saw it: it goes now */
  }
  if ((!d.gpu || d.gpu->key != key) && !d.pending) {
    auto j = std::make_shared<Job>();
    j->key = key, j->w = (int)bd.Width, j->h = (int)bd.Height, j->reversed = depthReversed, j->list = d.chain.list;
    j->renderer = efectos::core::kRendererD3D12, j->shaderModel = 50;
    /* BUFFER_COLOR_FORMAT and BUFFER_COLOR_BIT_DEPTH as ReShade gives them: the back buffer's typed format */
    j->colorFormat = (unsigned)cf.copy, j->colorBits = cf.family == DXGI_FORMAT_R10G10B10A2_TYPELESS ? 10 : 8;
    j->includeFolders = d.chain.includeFolders, j->textureFolders = d.chain.textureFolders;
    auto g = std::make_shared<Gpu>();
    g->key = key, g->w = (uint32_t)bd.Width, g->h = bd.Height, g->family = cf.family;
    d.pending = g;
    /* the compile, then the card's objects (D3D12's device is free-threaded): the game goes on with what it has meanwhile */
    std::thread([j, g, files = d.chain.files, dev = d.device] {
      OwnCalls own;
      fx::compileJob(j, files);
      buildGpu(*g, *j, dev.get());
      g->done.store(true, std::memory_order_release);
    }).detach();
  }
  return d.gpu && d.gpu->ok && d.gpu->key == key;
}

bool FxRuntimeD3D12::record(const Frame &f) {
  Impl &d = *d_;
  Gpu *g = d.gpu.get();
  if (!g || !g->ok || !f.list || !f.backBuffer || f.slot >= kSlots) return false;
  const D3D12_RESOURCE_DESC bd = f.backBuffer->GetDesc();
  if (bd.Width != g->w || bd.Height != g->h || colorFormat(bd.Format).family != g->family) return false;
  if (f.fence && f.fence != d.fence.get()) d.fence = Com<ID3D12Fence>(f.fence, true);
  d.record(*g, f);
  return true;
}

}  // namespace dxhook
