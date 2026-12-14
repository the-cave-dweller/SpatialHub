/* fx_runtime_d3d9.cpp — our ReShade FX runtime on D3D9 (fx_runtime_d3d9.h). Written from scratch on reshadefx's module
   description; what is not D3D9 is shared with the D3D11 runtime (fx_common.h) and the viewer. Windows only. */
#include "fx_runtime_d3d9.h"

#include "fx_common.h"

#include <cstring>
#include <random>
#include <thread>

namespace dxhook {
namespace {

using reshadefx::effect_module;
using namespace d3d9kit;

constexpr UINT kPixelRegisters = 224;   /* ps_3_0's float constants */
constexpr int kColor = -1, kDepth = -2;   /* a pass's texture that is the back buffer's copy, or the game's depth */

int textureIndex(const effect_module &m, const std::string &name) {
  for (size_t i = 0; i < m.textures.size(); i++)
    if (m.textures[i].unique_name == name) return (int)i;
  return -1;
}

/* reshadefx's texture formats as D3D9 has them, each with what to fall back to when the card does not take it */
std::vector<D3DFORMAT> formatChoices(reshadefx::texture_format f) {
  using F = reshadefx::texture_format;
  switch (f) {
    case F::r8: return {D3DFMT_L8, D3DFMT_A8R8G8B8};
    case F::r16f: return {D3DFMT_R16F, D3DFMT_A16B16G16R16F};
    case F::r16: return {D3DFMT_L16, D3DFMT_G16R16, D3DFMT_A16B16G16R16};
    case F::r32f:
    case F::r32u:
    case F::r32i: return {D3DFMT_R32F, D3DFMT_A32B32G32R32F};
    case F::rg8: return {D3DFMT_A8R8G8B8};
    case F::rg16f: return {D3DFMT_G16R16F, D3DFMT_A16B16G16R16F};
    case F::rg16: return {D3DFMT_G16R16, D3DFMT_A16B16G16R16};
    case F::rg32f: return {D3DFMT_G32R32F, D3DFMT_A32B32G32R32F};
    case F::rgba16f: return {D3DFMT_A16B16G16R16F};
    case F::rgba16: return {D3DFMT_A16B16G16R16, D3DFMT_A16B16G16R16F};
    case F::rgba32f:
    case F::rgba32u:
    case F::rgba32i: return {D3DFMT_A32B32G32R32F};
    case F::rgb10a2: return {D3DFMT_A2B10G10R10, D3DFMT_A2R10G10B10, D3DFMT_A16B16G16R16F};
    case F::rg11b10f: return {D3DFMT_A16B16G16R16F};
    default: return {D3DFMT_A8R8G8B8};   /* rgba8 */
  }
}

DWORD blendOf(reshadefx::blend_factor b) {
  using B = reshadefx::blend_factor;
  switch (b) {
    case B::zero: return D3DBLEND_ZERO;
    case B::one: return D3DBLEND_ONE;
    case B::source_color: return D3DBLEND_SRCCOLOR;
    case B::one_minus_source_color: return D3DBLEND_INVSRCCOLOR;
    case B::dest_color: return D3DBLEND_DESTCOLOR;
    case B::one_minus_dest_color: return D3DBLEND_INVDESTCOLOR;
    case B::source_alpha: return D3DBLEND_SRCALPHA;
    case B::one_minus_source_alpha: return D3DBLEND_INVSRCALPHA;
    case B::dest_alpha: return D3DBLEND_DESTALPHA;
    case B::one_minus_dest_alpha: return D3DBLEND_INVDESTALPHA;
  }
  return D3DBLEND_ONE;
}

UINT primitives(D3DPRIMITIVETYPE t, UINT vertices) {
  switch (t) {
    case D3DPT_POINTLIST: return vertices;
    case D3DPT_LINELIST: return vertices / 2;
    case D3DPT_LINESTRIP: return vertices > 1 ? vertices - 1 : 0;
    case D3DPT_TRIANGLESTRIP:
    case D3DPT_TRIANGLEFAN: return vertices > 2 ? vertices - 2 : 0;
    default: return vertices / 3;
  }
}

DWORD floatBits(float f) {
  DWORD d;
  std::memcpy(&d, &f, 4);
  return d;
}

}  // namespace

struct FxRuntimeD3D9::Impl {
  struct Tex {
    Com<IDirect3DTexture9> tex;
    Com<IDirect3DSurface9> surface;   /* its top level, to draw to */
    uint32_t w = 0, h = 0;
    bool mips = false;                /* D3DUSAGE_AUTOGENMIPMAP */
  };
  struct Sampler {
    DWORD reg = 0;
    int texture = kColor;   /* the effect's texture, kColor or kDepth */
    DWORD srgb = FALSE, addressU = D3DTADDRESS_CLAMP, addressV = D3DTADDRESS_CLAMP, addressW = D3DTADDRESS_CLAMP;
    DWORD minFilter = D3DTEXF_LINEAR, magFilter = D3DTEXF_LINEAR, mipFilter = D3DTEXF_LINEAR, maxMip = 0, bias = 0;
  };
  struct Pass {
    Com<IDirect3DVertexShader9> vs;
    Com<IDirect3DPixelShader9> ps;
    std::vector<int> targets;   /* indices into the effect's textures; empty: the back buffer */
    bool srgb = false, clear = false, copyBefore = false, mips = false;
    BOOL blend = FALSE, separateAlpha = FALSE;
    DWORD srcBlend = D3DBLEND_ONE, destBlend = D3DBLEND_ZERO, blendOp = D3DBLENDOP_ADD;
    DWORD srcBlendAlpha = D3DBLEND_ONE, destBlendAlpha = D3DBLEND_ZERO, blendOpAlpha = D3DBLENDOP_ADD;
    DWORD writeMask[4] = {0xF, 0xF, 0xF, 0xF};
    D3DPRIMITIVETYPE type = D3DPT_TRIANGLELIST;
    UINT vertices = 3, prims = 1, vw = 0, vh = 0;
    std::vector<Sampler> samplers;
  };
  struct Effect {
    std::shared_ptr<fx::Built> built;
    std::vector<Tex> textures;
    std::vector<int> textureOf;   /* per module texture: index into textures, kColor, kDepth */
    std::vector<std::pair<UINT, int>> pixelSizes;   /* the registers of COLOR_PIXEL_SIZE and DEPTH_PIXEL_SIZE (kColor, kDepth) */
    std::vector<uint8_t> data;   /* the uniforms as floats, 16 bytes a register */
    UINT registers = 0;
    bool sources = false;
    std::vector<Pass> passes;
  };
  struct Timing {
    Com<IDirect3DQuery9> disjoint, begin, end, freq;
    bool pending = false;
  };

  IDirect3DDevice9 *device = nullptr;   /* the one the objects below were made on */
  Com<IDirect3D9> d3d;
  UINT adapter = 0;
  D3DDEVTYPE type = D3DDEVTYPE_HAL;
  D3DFORMAT adapterFormat = D3DFMT_X8R8G8B8;
  DWORD maxTargets = 1;
  fx::Chain chain;
  bool depthWanted = false;
  std::shared_ptr<fx::Job> job;
  std::string builtKey;
  std::vector<Effect> effects;
  Tex a, b;
  D3DFORMAT backFormat = D3DFMT_UNKNOWN;
  bool directLast = false;   /* the chain's very last pass draws straight into the game's back buffer */
  UINT maxVertices = 3;
  Com<IDirect3DVertexShader9> copyVs;
  Com<IDirect3DPixelShader9> copyPs;
  double t0 = -1.0, last = -1.0;
  uint64_t frames = 0;
  Timing timing[4];
  int timingNext = 0;
  bool timingFailed = false;
  fx::Cost cost;
  std::mt19937 rng{12345};
  bool loggedFormat = false;

  /* ---- the device ---- */
  void deviceInfo(IDirect3DDevice9 *d) {
    d3d.reset();
    d->GetDirect3D(d3d.put());
    D3DDEVICE_CREATION_PARAMETERS cp{};
    if (SUCCEEDED(d->GetCreationParameters(&cp))) adapter = cp.AdapterOrdinal, type = cp.DeviceType;
    D3DDISPLAYMODE mode{};
    adapterFormat = SUCCEEDED(d->GetDisplayMode(0, &mode)) && mode.Format != D3DFMT_UNKNOWN ? mode.Format : D3DFMT_X8R8G8B8;
    if (adapterFormat == D3DFMT_A8R8G8B8) adapterFormat = D3DFMT_X8R8G8B8;
    D3DCAPS9 caps{};
    maxTargets = SUCCEEDED(d->GetDeviceCaps(&caps)) ? std::max<DWORD>(1, std::min<DWORD>(4, caps.NumSimultaneousRTs)) : 1;
  }
  bool supports(D3DFORMAT f, DWORD usage) const {
    return d3d && d3d->CheckDeviceFormat(adapter, type, adapterFormat, usage, D3DRTYPE_TEXTURE, f) == D3D_OK;
  }

  /* ---- settings ---- */
  void readSettings() {
    if (!chain.read()) return;
    /* values change without compiling: the next frame carries them */
    for (Effect &e : effects)
      for (const efectos::Efecto &s : chain.list)
        if (s.nombre == e.built->name) {
          e.built->settings = s;
          efectos::uniforms::fillValues(e.data, e.built->compiled.module, s, true);
        }
  }

  /* ---- device objects ---- */
  bool makeTex(Tex &t, uint32_t w, uint32_t h, bool mips, const std::vector<D3DFORMAT> &choices, bool target, const std::vector<uint8_t> *bgra) {
    t = Tex{};
    DWORD usage = target ? D3DUSAGE_RENDERTARGET : 0;
    D3DFORMAT f = D3DFMT_UNKNOWN;
    for (D3DFORMAT c : choices)
      if (supports(c, usage)) {
        f = c;
        break;
      }
    if (f == D3DFMT_UNKNOWN) return false;
    const bool autogen = mips && supports(f, usage | D3DUSAGE_AUTOGENMIPMAP);
    if (autogen) usage |= D3DUSAGE_AUTOGENMIPMAP;
    if (FAILED(device->CreateTexture(w, h, autogen ? 0 : 1, usage, f, D3DPOOL_DEFAULT, t.tex.put(), nullptr)) ||
        FAILED(t.tex->GetSurfaceLevel(0, t.surface.put())))
      return false;
    t.w = w, t.h = h, t.mips = autogen;
    if (bgra) {
      /* a D3DPOOL_DEFAULT texture cannot be locked: the pixels go through a system memory one */
      Com<IDirect3DTexture9> sys;
      D3DLOCKED_RECT lr{};
      if (FAILED(device->CreateTexture(w, h, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, sys.put(), nullptr)) || FAILED(sys->LockRect(0, &lr, nullptr, 0)))
        return false;
      for (uint32_t y = 0; y < h; y++) std::memcpy((uint8_t *)lr.pBits + (size_t)y * lr.Pitch, bgra->data() + (size_t)y * w * 4, (size_t)w * 4);
      sys->UnlockRect(0);
      if (FAILED(device->UpdateTexture(sys.get(), t.tex.get()))) return false;
      if (autogen) t.tex->GenerateMipSubLevels();
    }
    return true;
  }

  bool buildEffect(Effect &e, std::string &err) {
    const effect_module &m = e.built->compiled.module;
    if (m.techniques.empty()) return err = "no technique", false;
    const reshadefx::technique &tech = m.techniques[0];   /* the first technique, as the viewer */
    for (const auto &p : tech.passes)
      if (!p.cs_entry_point.empty()) return err = "has compute passes (they do not run here)", false;
    e.textureOf.assign(m.textures.size(), kColor);
    for (size_t t = 0; t < m.textures.size(); t++) {
      const reshadefx::texture &tx = m.textures[t];
      if (tx.semantic == "COLOR" || tx.semantic == "DEPTH") {
        e.textureOf[t] = tx.semantic == "COLOR" ? kColor : kDepth;
        if (tx.semantic_binding < kPixelRegisters) e.pixelSizes.emplace_back(tx.semantic_binding, e.textureOf[t]);
        continue;
      }
      if (tx.type != reshadefx::texture_type::texture_2d) return err = "texture " + tx.name + " is not 2D", false;
      const auto img = e.built->images.find((int)t);
      const bool mips = tx.levels > 1;
      Tex tex;
      const bool ok = img != e.built->images.end()
                          ? makeTex(tex, e.built->imageSizes[(int)t].first, e.built->imageSizes[(int)t].second, mips, {D3DFMT_A8R8G8B8}, false, &img->second)
                          : makeTex(tex, tx.width, tx.height, mips, formatChoices(tx.format), tx.render_target, nullptr);
      if (!ok) return err = "could not make texture " + tx.name, false;
      e.textureOf[t] = (int)e.textures.size();
      e.textures.push_back(std::move(tex));
    }
    const uint32_t bytes = efectos::uniforms::bufferSize(m);
    e.registers = bytes / 16;
    if (e.registers > kPixelRegisters) return err = "uniforms over 224 registers", false;
    e.data.assign(bytes, 0);
    efectos::uniforms::fillValues(e.data, m, e.built->settings, true);
    e.sources = efectos::uniforms::hasSources(m);
    for (const reshadefx::pass &pa : tech.passes) {
      Pass p;
      const auto vs = e.built->bytecode.find(pa.vs_entry_point), ps = e.built->bytecode.find(pa.ps_entry_point);
      if (vs == e.built->bytecode.end() || ps == e.built->bytecode.end()) return err = "pass " + pa.name + " lacks a shader", false;
      if (FAILED(device->CreateVertexShader((const DWORD *)vs->second->GetBufferPointer(), p.vs.put())) ||
          FAILED(device->CreatePixelShader((const DWORD *)ps->second->GetBufferPointer(), p.ps.put())))
        return err = "pass " + pa.name + ": the card did not take its shaders", false;
      p.srgb = pa.srgb_write_enable, p.clear = pa.clear_render_targets;
      for (int r = 0; r < 8 && !pa.render_target_names[r].empty(); r++) {
        const int t = textureIndex(m, pa.render_target_names[r]);
        if (t < 0 || e.textureOf[t] < 0) return err = "pass " + pa.name + " draws to " + pa.render_target_names[r] + ", not a texture of its own", false;
        p.targets.push_back(e.textureOf[t]);
        if (e.textures[e.textureOf[t]].mips && pa.generate_mipmaps) p.mips = true;
      }
      if (p.targets.size() > maxTargets) return err = "pass " + pa.name + " draws to more targets than the card has", false;
      const uint32_t tw = p.targets.empty() ? a.w : e.textures[p.targets[0]].w, th = p.targets.empty() ? a.h : e.textures[p.targets[0]].h;
      p.vw = pa.viewport_width ? pa.viewport_width : tw, p.vh = pa.viewport_height ? pa.viewport_height : th;
      p.type = (D3DPRIMITIVETYPE)pa.topology;   /* reshadefx numbers them as D3D9 does */
      p.vertices = pa.num_vertices, p.prims = primitives(p.type, pa.num_vertices);
      maxVertices = std::max(maxVertices, p.vertices);
      if (p.targets.empty())
        p.copyBefore = pa.blend_enable[0] || pa.num_vertices != 3 || pa.topology != reshadefx::primitive_topology::triangle_list ||
                       p.vw != tw || p.vh != th;
      /* D3D9 blends every target as the first one */
      p.blend = pa.blend_enable[0];
      p.srcBlend = blendOf(pa.source_color_blend_factor[0]), p.destBlend = blendOf(pa.dest_color_blend_factor[0]);
      p.blendOp = (DWORD)pa.color_blend_op[0];   /* the same numbers */
      p.srcBlendAlpha = blendOf(pa.source_alpha_blend_factor[0]), p.destBlendAlpha = blendOf(pa.dest_alpha_blend_factor[0]);
      p.blendOpAlpha = (DWORD)pa.alpha_blend_op[0];
      p.separateAlpha = p.srcBlendAlpha != p.srcBlend || p.destBlendAlpha != p.destBlend || p.blendOpAlpha != p.blendOp;
      for (int r = 0; r < 4; r++) p.writeMask[r] = pa.render_target_write_mask[r] & 0xF;
      /* shader model 3: one register sN for each sampler and its texture, as the generator bound them */
      for (const reshadefx::sampler_binding &sb : pa.sampler_bindings) {
        if (sb.index >= m.samplers.size()) continue;
        const reshadefx::sampler &sm = m.samplers[sb.index];
        Sampler s;
        s.reg = sb.entry_point_binding;
        const int t = textureIndex(m, sm.texture_name);
        s.texture = t < 0 ? kColor : e.textureOf[t];
        s.srgb = sm.srgb ? TRUE : FALSE;
        s.addressU = (DWORD)sm.address_u, s.addressV = (DWORD)sm.address_v, s.addressW = (DWORD)sm.address_w;   /* D3D9's numbers */
        const unsigned f = (unsigned)sm.filter;
        if (sm.filter == reshadefx::filter_mode::anisotropic) {
          s.minFilter = s.magFilter = D3DTEXF_ANISOTROPIC, s.mipFilter = D3DTEXF_LINEAR;
        } else {
          s.mipFilter = (f & 0x01) ? D3DTEXF_LINEAR : D3DTEXF_POINT;
          s.magFilter = (f & 0x04) ? D3DTEXF_LINEAR : D3DTEXF_POINT;
          s.minFilter = (f & 0x10) ? D3DTEXF_LINEAR : D3DTEXF_POINT;
        }
        s.maxMip = sm.min_lod > 0.0f ? (DWORD)sm.min_lod : 0;
        s.bias = floatBits(sm.lod_bias);
        p.samplers.push_back(s);
      }
      e.passes.push_back(std::move(p));
    }
    return true;
  }

  void releaseObjects() {
    effects.clear();
    a = Tex{}, b = Tex{};
    builtKey.clear();
    directLast = false, maxVertices = 3;
    for (Timing &tm : timing) tm = Timing{};
    timingFailed = false;
    cost.reset();
  }

  void build(fx::Job &j, D3DFORMAT format) {
    releaseObjects();
    /* A and B: the back buffer's format where the card renders to a texture of it */
    const std::vector<D3DFORMAT> back = {format, D3DFMT_A8R8G8B8};
    if (!makeTex(a, (uint32_t)j.w, (uint32_t)j.h, false, back, true, nullptr) || !makeTex(b, (uint32_t)j.w, (uint32_t)j.h, false, back, true, nullptr)) {
      log("effects: could not make the back buffer copies");
      return;
    }
    backFormat = format;
    std::string summary;
    depthWanted = false;
    for (const std::shared_ptr<fx::Built> &bt : j.built) {
      if (!bt->error.empty()) {
        log("effects: %s skipped: %s", bt->name.c_str(), bt->error.c_str());
        continue;
      }
      Effect e;
      e.built = bt;
      std::string err;
      if (!buildEffect(e, err)) {
        log("effects: %s skipped: %s", bt->name.c_str(), err.c_str());
        continue;
      }
      for (int t : e.textureOf) depthWanted = depthWanted || t == kDepth;
      summary += (summary.empty() ? "" : " -> ") + bt->name + " (" + std::to_string(e.passes.size()) + " passes)";
      effects.push_back(std::move(e));
    }
    /* the last pass draws straight into the back buffer when it covers it whole without blending and nothing comes after */
    directLast = !effects.empty() && !effects.back().passes.empty() && effects.back().passes.back().targets.empty() &&
                 !effects.back().passes.back().copyBefore;
    builtKey = j.key;
    log("effects running in the game: %s over %dx%d (shader model 3, depth %s)", summary.empty() ? "none" : summary.c_str(), j.w, j.h,
        j.reversed ? "reversed" : "normal");
  }

  /* ---- the chain's cost ---- */
  void readTimings() {
    for (Timing &tm : timing) {
      if (!tm.pending) continue;
      BOOL dj = TRUE;
      UINT64 freq = 0, t0q = 0, t1q = 0;
      if (tm.disjoint->GetData(&dj, sizeof dj, 0) != S_OK || tm.freq->GetData(&freq, sizeof freq, 0) != S_OK ||
          tm.begin->GetData(&t0q, sizeof t0q, 0) != S_OK || tm.end->GetData(&t1q, sizeof t1q, 0) != S_OK)
        continue;
      tm.pending = false;
      if (dj || !freq || t1q < t0q) continue;
      cost.gpu((double)(t1q - t0q) * 1000.0 / (double)freq);
    }
    cost.maybeLog();
  }
  Timing *startTiming() {
    if (timingFailed) return nullptr;
    Timing &tm = timing[timingNext];
    if (tm.pending) return nullptr;
    if (!tm.disjoint) {
      if (FAILED(device->CreateQuery(D3DQUERYTYPE_TIMESTAMPDISJOINT, tm.disjoint.put())) || FAILED(device->CreateQuery(D3DQUERYTYPE_TIMESTAMP, tm.begin.put())) ||
          FAILED(device->CreateQuery(D3DQUERYTYPE_TIMESTAMP, tm.end.put())) || FAILED(device->CreateQuery(D3DQUERYTYPE_TIMESTAMPFREQ, tm.freq.put()))) {
        tm = Timing{};
        timingFailed = true;
        log("effects: no timestamp queries on this device: the card's time is not logged");
        return nullptr;
      }
    }
    timingNext = (timingNext + 1) % 4;
    tm.disjoint->Issue(D3DISSUE_BEGIN);
    tm.begin->Issue(D3DISSUE_END);
    return &tm;
  }

  /* the result in `src` into the back buffer, when it did not end there: a copy by the card, or a draw when the back buffer
     is multisampled (StretchRect cannot write into one) */
  void copyBack(IDirect3DSurface9 *back, Tex &src, VertexIds &ids, UINT w, UINT h) {
    if (SUCCEEDED(device->StretchRect(src.surface.get(), nullptr, back, nullptr, D3DTEXF_NONE))) return;
    if (!copyVs) {
      std::string err;
      Com<ID3DBlob> vs = compileHlsl(kFullscreenVs, "main", "vs_3_0", "spatialhub-copy-vs", err);
      Com<ID3DBlob> ps = vs ? compileHlsl(kCopyColorPs, "main", "ps_3_0", "spatialhub-copy-color", err) : Com<ID3DBlob>();
      if (!vs || !ps || FAILED(device->CreateVertexShader((const DWORD *)vs->GetBufferPointer(), copyVs.put())) ||
          FAILED(device->CreatePixelShader((const DWORD *)ps->GetBufferPointer(), copyPs.put()))) {
        copyVs.reset(), copyPs.reset();
        return;
      }
    }
    device->SetRenderTarget(0, back);
    for (DWORD i = 1; i < maxTargets; i++) device->SetRenderTarget(i, nullptr);
    const D3DVIEWPORT9 vp{0, 0, w, h, 0.0f, 1.0f};
    device->SetViewport(&vp);
    texelSize(device, w, h);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    device->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
    device->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
    ids.bind(device);
    device->SetVertexShader(copyVs.get());
    device->SetPixelShader(copyPs.get());
    device->SetTexture(0, src.tex.get());
    pointSampler(device, 0);
    device->DrawPrimitive(D3DPT_TRIANGLELIST, 0, 1);
  }

  /* ---- a frame ---- */
  void draw(IDirect3DSurface9 *back, IDirect3DTexture9 *depth, VertexIds &ids) {
    const auto cpuStart = std::chrono::steady_clock::now();
    readTimings();
    if (!ids.ensure(device, maxVertices)) return;
    Timing *tm = startTiming();
    const double t = fx::nowS();
    if (t0 < 0.0) t0 = t;
    efectos::uniforms::Frame fr;
    fr.sinceStart = t - t0, fr.delta = last < 0.0 ? 1.0 / 60.0 : std::max(0.0, t - last), fr.count = ++frames, fr.depthReady = depth != nullptr;
    last = t;
    D3DSURFACE_DESC dd{};
    if (depth) depth->GetLevelDesc(0, &dd);
    const float colorSize[4] = {1.0f / (float)a.w, 1.0f / (float)a.h, 0.0f, 0.0f};
    const float depthSize[4] = {1.0f / (float)(depth ? dd.Width : a.w), 1.0f / (float)(depth ? dd.Height : a.h), 0.0f, 0.0f};
    device->StretchRect(back, nullptr, a.surface.get(), nullptr, D3DTEXF_NONE);   /* also resolves a multisampled one */
    ids.bind(device);
    Tex *buffers[2] = {&a, &b};
    int cur = 0;
    bool wroteBack = false, drewDirect = false;
    std::vector<DWORD> bound;   /* the sampler registers the last pass set: nothing read may stay bound to a target */
    for (size_t ei = 0; ei < effects.size(); ei++) {
      Effect &e = effects[ei];
      if (e.sources) efectos::uniforms::fillSources(e.data, e.built->compiled.module, fr, rng, true);
      device->SetVertexShaderConstantF(0, (const float *)e.data.data(), e.registers);
      device->SetPixelShaderConstantF(0, (const float *)e.data.data(), e.registers);
      for (const auto &[reg, which] : e.pixelSizes) {
        const float *c = which == kColor ? colorSize : depthSize;
        device->SetVertexShaderConstantF(reg, c, 1);
        device->SetPixelShaderConstantF(reg, c, 1);
      }
      for (size_t pi = 0; pi < e.passes.size(); pi++) {
        const Pass &p = e.passes[pi];
        const bool toBack = p.targets.empty();
        const bool direct = toBack && directLast && ei + 1 == effects.size() && pi + 1 == e.passes.size();
        const int other = 1 - cur;
        for (DWORD reg : bound) {
          device->SetTexture(reg, nullptr);
          if (reg < 4) device->SetTexture(D3DVERTEXTEXTURESAMPLER0 + reg, nullptr);
        }
        bound.clear();
        if (toBack && p.copyBefore) device->StretchRect(buffers[cur]->surface.get(), nullptr, buffers[other]->surface.get(), nullptr, D3DTEXF_NONE);
        IDirect3DSurface9 *rt[4] = {};
        UINT n = 0;
        if (toBack) rt[n++] = direct ? back : buffers[other]->surface.get();
        else
          for (int ti : p.targets) rt[n++] = e.textures[ti].surface.get();
        for (DWORD i = 0; i < maxTargets; i++) device->SetRenderTarget(i, i < n ? rt[i] : nullptr);
        if (p.clear)
          for (UINT i = 0; i < n; i++) device->ColorFill(rt[i], nullptr, 0);
        const D3DVIEWPORT9 vp{0, 0, p.vw, p.vh, 0.0f, 1.0f};
        device->SetViewport(&vp);
        texelSize(device, p.vw, p.vh);
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, p.blend);
        device->SetRenderState(D3DRS_SRCBLEND, p.srcBlend);
        device->SetRenderState(D3DRS_DESTBLEND, p.destBlend);
        device->SetRenderState(D3DRS_BLENDOP, p.blendOp);
        device->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, p.separateAlpha);
        device->SetRenderState(D3DRS_SRCBLENDALPHA, p.srcBlendAlpha);
        device->SetRenderState(D3DRS_DESTBLENDALPHA, p.destBlendAlpha);
        device->SetRenderState(D3DRS_BLENDOPALPHA, p.blendOpAlpha);
        device->SetRenderState(D3DRS_COLORWRITEENABLE, p.writeMask[0]);
        device->SetRenderState(D3DRS_COLORWRITEENABLE1, p.writeMask[1]);
        device->SetRenderState(D3DRS_COLORWRITEENABLE2, p.writeMask[2]);
        device->SetRenderState(D3DRS_COLORWRITEENABLE3, p.writeMask[3]);
        device->SetRenderState(D3DRS_SRGBWRITEENABLE, p.srgb ? TRUE : FALSE);
        device->SetVertexShader(p.vs.get());
        device->SetPixelShader(p.ps.get());
        for (const Sampler &s : p.samplers) {
          IDirect3DBaseTexture9 *tex = s.texture == kColor   ? buffers[cur]->tex.get()
                                       : s.texture == kDepth ? depth
                                                             : e.textures[s.texture].tex.get();
          for (const DWORD stage : {s.reg, s.reg < 4 ? D3DVERTEXTEXTURESAMPLER0 + s.reg : ~0u}) {
            if (stage == ~0u) continue;
            device->SetTexture(stage, tex);
            device->SetSamplerState(stage, D3DSAMP_ADDRESSU, s.addressU);
            device->SetSamplerState(stage, D3DSAMP_ADDRESSV, s.addressV);
            device->SetSamplerState(stage, D3DSAMP_ADDRESSW, s.addressW);
            device->SetSamplerState(stage, D3DSAMP_MINFILTER, s.minFilter);
            device->SetSamplerState(stage, D3DSAMP_MAGFILTER, s.magFilter);
            device->SetSamplerState(stage, D3DSAMP_MIPFILTER, s.mipFilter);
            device->SetSamplerState(stage, D3DSAMP_MAXMIPLEVEL, s.maxMip);
            device->SetSamplerState(stage, D3DSAMP_MIPMAPLODBIAS, s.bias);
            device->SetSamplerState(stage, D3DSAMP_MAXANISOTROPY, 16);
            device->SetSamplerState(stage, D3DSAMP_SRGBTEXTURE, s.srgb);
          }
          bound.push_back(s.reg);
        }
        device->DrawPrimitive(p.type, 0, p.prims);
        if (!toBack && p.mips)
          for (int ti : p.targets)
            if (e.textures[ti].mips) e.textures[ti].tex->GenerateMipSubLevels();
        if (toBack) {
          wroteBack = true, drewDirect = direct;
          if (!direct) cur = other;
        }
      }
    }
    for (DWORD reg : bound) {
      device->SetTexture(reg, nullptr);
      if (reg < 4) device->SetTexture(D3DVERTEXTEXTURESAMPLER0 + reg, nullptr);
    }
    if (wroteBack && !drewDirect) copyBack(back, *buffers[cur], ids, a.w, a.h);
    if (tm) {
      tm->end->Issue(D3DISSUE_END);
      tm->disjoint->Issue(D3DISSUE_END);
      tm->freq->Issue(D3DISSUE_END);
      tm->pending = true;
    }
    cost.cpu(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - cpuStart).count());
  }
};

FxRuntimeD3D9::FxRuntimeD3D9() : d_(new Impl) {}
FxRuntimeD3D9::~FxRuntimeD3D9() = default;

bool FxRuntimeD3D9::wantsDepth() const { return d_->depthWanted && !d_->effects.empty(); }

void FxRuntimeD3D9::release() {
  d_->releaseObjects();
  d_->copyVs.reset(), d_->copyPs.reset();
  d_->d3d.reset();
  d_->device = nullptr;
}

bool FxRuntimeD3D9::ready(IDirect3DDevice9 *device, const D3DSURFACE_DESC &back, bool depthReversed) {
  Impl &d = *d_;
  if (device != d.device) release(), d.device = device, d.deviceInfo(device);
  d.readSettings();
  const BackFormat bf = backFormat(back.Format);
  if (!bf.dxgi) {
    if (!d.loggedFormat) log("effects: back buffer format %u is not handled", (unsigned)back.Format);
    d.loggedFormat = true;
    return false;
  }
  const std::string key = d.chain.keyFor((int)back.Width, (int)back.Height, depthReversed, (unsigned)back.Format);
  if (key.empty()) {
    if (!d.effects.empty()) d.releaseObjects();
    return false;
  }
  if (d.job && d.job->ready.load()) {
    std::shared_ptr<fx::Job> j = d.job;
    d.job.reset();
    if (j->key == key) d.build(*j, back.Format);
  }
  if (key != d.builtKey && !d.job) {
    auto j = std::make_shared<fx::Job>();
    j->key = key, j->w = (int)back.Width, j->h = (int)back.Height, j->reversed = depthReversed, j->list = d.chain.list;
    j->renderer = efectos::core::kRendererD3D9, j->shaderModel = 30, j->bgra = true;
    /* BUFFER_COLOR_FORMAT and BUFFER_COLOR_BIT_DEPTH as ReShade gives them: the DXGI format with the back buffer's bytes */
    j->colorFormat = bf.dxgi, j->colorBits = bf.bits;
    j->includeFolders = d.chain.includeFolders, j->textureFolders = d.chain.textureFolders;
    d.job = j;
    std::thread([j, files = d.chain.files] { fx::compileJob(j, files); }).detach();
  }
  return !d.effects.empty() && d.builtKey == key && d.a.w == back.Width && d.a.h == back.Height && d.backFormat == back.Format;
}

void FxRuntimeD3D9::draw(IDirect3DDevice9 *device, IDirect3DSurface9 *backBuffer, IDirect3DTexture9 *depth, VertexIds &ids) {
  if (device != d_->device || d_->effects.empty()) return;
  d_->draw(backBuffer, depth, ids);
}

}  // namespace dxhook
