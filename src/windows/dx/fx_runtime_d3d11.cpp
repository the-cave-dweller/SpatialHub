/* fx_runtime_d3d11.cpp — our ReShade FX runtime on D3D11 (fx_runtime_d3d11.h). Written from scratch on reshadefx's module
   description; the parts that are not D3D11 are the viewer's own (effects_core.h, effects_compile.h, effects_uniforms.h).
   Windows only. */
#include "fx_runtime_d3d11.h"

#include "formats.h"

#include "../../effects_compile.h"
#include "../../effects_uniforms.h"

#include <d3dcompiler.h>
#include <wincodec.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <thread>

namespace dxhook {
namespace {

namespace fs = std::filesystem;
using reshadefx::effect_module;

using D3DCompileFn = HRESULT(WINAPI *)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO *, ID3DInclude *, LPCSTR, LPCSTR, UINT, UINT,
                                       ID3DBlob **, ID3DBlob **);

D3DCompileFn compiler() {
  static D3DCompileFn fn = [] {
    HMODULE m = LoadLibraryW(L"d3dcompiler_47.dll");
    return m ? (D3DCompileFn)(void *)GetProcAddress(m, "D3DCompile") : nullptr;
  }();
  return fn;
}

double nowS() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

/* ---- what reshadefx describes, as D3D11 takes it ---- */
struct TexFormat {
  DXGI_FORMAT storage = DXGI_FORMAT_R8G8B8A8_TYPELESS, unorm = DXGI_FORMAT_R8G8B8A8_UNORM, srgb = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
};
TexFormat texFormat(reshadefx::texture_format f) {
  using F = reshadefx::texture_format;
  auto same = [](DXGI_FORMAT d) { return TexFormat{d, d, d}; };
  switch (f) {
    case F::r8: return same(DXGI_FORMAT_R8_UNORM);
    case F::r16f: return same(DXGI_FORMAT_R16_FLOAT);
    case F::r16: return same(DXGI_FORMAT_R16_UNORM);
    case F::r32f: return same(DXGI_FORMAT_R32_FLOAT);
    case F::r32u: return same(DXGI_FORMAT_R32_UINT);
    case F::r32i: return same(DXGI_FORMAT_R32_SINT);
    case F::rg8: return same(DXGI_FORMAT_R8G8_UNORM);
    case F::rg16f: return same(DXGI_FORMAT_R16G16_FLOAT);
    case F::rg16: return same(DXGI_FORMAT_R16G16_UNORM);
    case F::rg32f: return same(DXGI_FORMAT_R32G32_FLOAT);
    case F::rgba16f: return same(DXGI_FORMAT_R16G16B16A16_FLOAT);
    case F::rgba16: return same(DXGI_FORMAT_R16G16B16A16_UNORM);
    case F::rgba32f: return same(DXGI_FORMAT_R32G32B32A32_FLOAT);
    case F::rgba32u: return same(DXGI_FORMAT_R32G32B32A32_UINT);
    case F::rgba32i: return same(DXGI_FORMAT_R32G32B32A32_SINT);
    case F::rgb10a2: return same(DXGI_FORMAT_R10G10B10A2_UNORM);
    case F::rg11b10f: return same(DXGI_FORMAT_R11G11B10_FLOAT);
    default: return TexFormat{};   /* rgba8 */
  }
}
D3D11_BLEND blendOf(reshadefx::blend_factor b) {
  using B = reshadefx::blend_factor;
  switch (b) {
    case B::zero: return D3D11_BLEND_ZERO;
    case B::one: return D3D11_BLEND_ONE;
    case B::source_color: return D3D11_BLEND_SRC_COLOR;
    case B::one_minus_source_color: return D3D11_BLEND_INV_SRC_COLOR;
    case B::dest_color: return D3D11_BLEND_DEST_COLOR;
    case B::one_minus_dest_color: return D3D11_BLEND_INV_DEST_COLOR;
    case B::source_alpha: return D3D11_BLEND_SRC_ALPHA;
    case B::one_minus_source_alpha: return D3D11_BLEND_INV_SRC_ALPHA;
    case B::dest_alpha: return D3D11_BLEND_DEST_ALPHA;
    case B::one_minus_dest_alpha: return D3D11_BLEND_INV_DEST_ALPHA;
  }
  return D3D11_BLEND_ONE;
}
const reshadefx::annotation *annotation(const std::vector<reshadefx::annotation> &v, const char *n) {
  return efectos::uniforms::annotation(v, n);
}
int textureIndex(const effect_module &m, const std::string &name) {
  for (size_t i = 0; i < m.textures.size(); i++)
    if (m.textures[i].unique_name == name) return (int)i;
  return -1;
}

/* an image file (a LUT, a noise texture) as RGBA8, through the Windows Imaging Component */
bool loadImage(const std::string &path, std::vector<uint8_t> &rgba, uint32_t &w, uint32_t &h) {
  Com<IWICImagingFactory> wic;
  if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IWICImagingFactory), wic.putVoid()))) return false;
  Com<IWICBitmapDecoder> dec;
  Com<IWICBitmapFrameDecode> frame;
  Com<IWICFormatConverter> conv;
  if (FAILED(wic->CreateDecoderFromFilename(wide(path).c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, dec.put())) ||
      FAILED(dec->GetFrame(0, frame.put())) || FAILED(wic->CreateFormatConverter(conv.put())) ||
      FAILED(conv->Initialize(frame.get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
    return false;
  UINT iw = 0, ih = 0;
  conv->GetSize(&iw, &ih);
  if (!iw || !ih || iw > 16384 || ih > 16384) return false;
  rgba.resize((size_t)iw * ih * 4);
  if (FAILED(conv->CopyPixels(nullptr, iw * 4, (UINT)rgba.size(), rgba.data()))) return false;
  w = iw, h = ih;
  return true;
}

/* ---- what the compile thread makes ---- */
struct Built {
  std::string name;
  efectos::Efecto settings;
  efectos::core::Compiled compiled;
  std::map<std::string, Com<ID3DBlob>> bytecode;   /* entry point → DXBC */
  std::map<int, std::vector<uint8_t>> images;      /* module texture → RGBA8 of its `source` file */
  std::map<int, std::pair<uint32_t, uint32_t>> imageSizes;
  std::string error;
};
struct Job {
  std::string key;
  int w = 0, h = 0;
  bool reversed = false;
  unsigned colorFormat = 28;   /* the back buffer's, as BUFFER_COLOR_FORMAT */
  int colorBits = 8;
  std::vector<efectos::Efecto> list;
  std::vector<std::string> includeFolders, textureFolders;
  std::vector<std::shared_ptr<Built>> built;
  std::atomic<bool> ready{false};
};

void compileJob(const std::shared_ptr<Job> &job, const std::map<std::string, std::string> &files) {
  const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  for (const efectos::Efecto &e : job->list) {
    auto b = std::make_shared<Built>();
    b->name = e.nombre, b->settings = e;
    const auto file = files.find(e.nombre);
    if (file == files.end()) {
      b->error = "not in the effects folder";
      job->built.push_back(b);
      continue;
    }
    efectos::core::MacroInput in;
    in.renderer = efectos::core::kRendererD3D11, in.width = job->w, in.height = job->h, in.depthReversed = job->reversed;
    in.colorFormat = job->colorFormat, in.colorBits = job->colorBits;
    auto gen = efectos::core::hlslGenerator();
    b->compiled = efectos::core::compile(file->second, in, e.defs, job->includeFolders, *gen);
    if (!b->compiled.ok) {
      b->error = b->compiled.error.substr(0, 300);
      job->built.push_back(b);
      continue;
    }
    const D3DCompileFn d3dCompile = compiler();
    for (const auto &[entry, type] : b->compiled.module.entry_points) {
      if (type == reshadefx::shader_type::compute) continue;
      const std::string &code = b->compiled.code[entry];
      Com<ID3DBlob> blob, errors;
      const char *target = type == reshadefx::shader_type::vertex ? "vs_5_0" : "ps_5_0";
      if (!d3dCompile || FAILED(d3dCompile(code.data(), code.size(), e.nombre.c_str(), nullptr, nullptr, entry.c_str(), target,
                                           D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, blob.put(), errors.put()))) {
        b->error = d3dCompile ? std::string("HLSL of ") + entry + ": " +
                                    (errors ? std::string((const char *)errors->GetBufferPointer(), errors->GetBufferSize()).substr(0, 300) : "")
                              : "no d3dcompiler_47.dll";
        break;
      }
      b->bytecode[entry] = blob;
    }
    const effect_module &m = b->compiled.module;
    for (size_t t = 0; t < m.textures.size() && b->error.empty(); t++)
      if (const auto *src = annotation(m.textures[t].annotations, "source")) {
        auto exists = [](const std::string &p) {
          std::error_code ec;
          return fs::is_regular_file(p, ec);
        };
        const std::string path = efectos::core::findTexture(src->value.string_data, job->textureFolders,
                                                            [&] { return job->includeFolders; }, exists);
        uint32_t w = 0, h = 0;
        if (path.empty() || !loadImage(path, b->images[(int)t], w, h)) b->error = "texture " + src->value.string_data + " missing or unreadable";
        else b->imageSizes[(int)t] = {w, h};
      }
    job->built.push_back(b);
  }
  if (SUCCEEDED(co)) CoUninitialize();
  job->ready = true;
}

/* ---- the context's state our passes change, put back as the game left it ---- */
struct StateBlock {
  static constexpr UINT kSlots = 16;
  D3D11_PRIMITIVE_TOPOLOGY topology{};
  Com<ID3D11InputLayout> layout;
  Com<ID3D11VertexShader> vs;
  Com<ID3D11PixelShader> ps;
  Com<ID3D11GeometryShader> gs;
  Com<ID3D11HullShader> hs;
  Com<ID3D11DomainShader> ds;
  ID3D11Buffer *vsCb = nullptr, *psCb = nullptr;
  ID3D11ShaderResourceView *vsSrv[kSlots] = {}, *psSrv[kSlots] = {};
  ID3D11SamplerState *vsSamp[kSlots] = {}, *psSamp[kSlots] = {};
  ID3D11RenderTargetView *rtv[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {};
  ID3D11DepthStencilView *dsv = nullptr;
  Com<ID3D11BlendState> blend;
  FLOAT blendFactor[4] = {};
  UINT sampleMask = 0, stencilRef = 0, viewports = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
  Com<ID3D11DepthStencilState> depth;
  Com<ID3D11RasterizerState> raster;
  D3D11_VIEWPORT vp[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE] = {};

  void save(ID3D11DeviceContext *c) {
    c->IAGetPrimitiveTopology(&topology);
    c->IAGetInputLayout(layout.put());
    c->VSGetShader(vs.put(), nullptr, nullptr);
    c->PSGetShader(ps.put(), nullptr, nullptr);
    c->GSGetShader(gs.put(), nullptr, nullptr);
    c->HSGetShader(hs.put(), nullptr, nullptr);
    c->DSGetShader(ds.put(), nullptr, nullptr);
    c->VSGetConstantBuffers(0, 1, &vsCb);
    c->PSGetConstantBuffers(0, 1, &psCb);
    c->VSGetShaderResources(0, kSlots, vsSrv);
    c->PSGetShaderResources(0, kSlots, psSrv);
    c->VSGetSamplers(0, kSlots, vsSamp);
    c->PSGetSamplers(0, kSlots, psSamp);
    c->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rtv, &dsv);
    c->OMGetBlendState(blend.put(), blendFactor, &sampleMask);
    c->OMGetDepthStencilState(depth.put(), &stencilRef);
    c->RSGetState(raster.put());
    c->RSGetViewports(&viewports, vp);
  }
  void restore(ID3D11DeviceContext *c) {
    c->IASetPrimitiveTopology(topology);
    c->IASetInputLayout(layout.get());
    c->VSSetShader(vs.get(), nullptr, 0);
    c->PSSetShader(ps.get(), nullptr, 0);
    c->GSSetShader(gs.get(), nullptr, 0);
    c->HSSetShader(hs.get(), nullptr, 0);
    c->DSSetShader(ds.get(), nullptr, 0);
    c->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rtv, dsv);
    c->VSSetConstantBuffers(0, 1, &vsCb);
    c->PSSetConstantBuffers(0, 1, &psCb);
    c->VSSetShaderResources(0, kSlots, vsSrv);
    c->PSSetShaderResources(0, kSlots, psSrv);
    c->VSSetSamplers(0, kSlots, vsSamp);
    c->PSSetSamplers(0, kSlots, psSamp);
    c->OMSetBlendState(blend.get(), blendFactor, sampleMask);
    c->OMSetDepthStencilState(depth.get(), stencilRef);
    c->RSSetState(raster.get());
    c->RSSetViewports(viewports, vp);
    /* the Get* calls handed out references */
    auto drop = [](IUnknown *p) {
      if (p) p->Release();
    };
    drop(vsCb), drop(psCb), drop(dsv);
    for (UINT i = 0; i < kSlots; i++) drop(vsSrv[i]), drop(psSrv[i]), drop(vsSamp[i]), drop(psSamp[i]);
    for (ID3D11RenderTargetView *r : rtv) drop(r);
  }
};

}  // namespace

struct FxRuntimeD3D11::Impl {
  struct Tex {
    Com<ID3D11Texture2D> tex;
    Com<ID3D11ShaderResourceView> srv[2];   /* [0] linear, [1] sRGB */
    Com<ID3D11RenderTargetView> rtv[2];
    uint32_t w = 0, h = 0, levels = 1;
  };
  struct Pass {
    Com<ID3D11VertexShader> vs;
    Com<ID3D11PixelShader> ps;
    Com<ID3D11BlendState> blend;
    std::vector<int> targets;   /* indices into the effect's textures; empty: the back buffer */
    bool srgb = false, clear = false, copyBefore = false, mips = false;
    D3D11_PRIMITIVE_TOPOLOGY topology = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
    UINT vertices = 3, vw = 0, vh = 0;
    struct Bind {
      UINT slot;
      int texture;   /* the effect's texture, -1 the back buffer (COLOR), -2 the depth */
      bool srgb;
    };
    std::vector<Bind> textures;
    std::vector<std::pair<UINT, Com<ID3D11SamplerState>>> samplers;
  };
  struct Effect {
    std::shared_ptr<Built> built;
    std::vector<Tex> textures;
    std::vector<int> textureOf;   /* per module texture: index into textures, -1 COLOR, -2 DEPTH */
    Com<ID3D11Buffer> constants;
    std::vector<uint8_t> data;
    bool sources = false, dirty = true;
    std::vector<Pass> passes;
  };

  ID3D11Device *device = nullptr;   /* the one the objects below were made on */
  /* the settings, read again when their file changes */
  efectos::Ajustes settings;
  fs::file_time_type stamp{};
  std::string settingsPath;
  double lastCheck = -10.0;
  std::vector<efectos::Efecto> chain;   /* the effects routed to the game, in order */
  std::map<std::string, std::string> files;
  std::vector<std::string> includeFolders, textureFolders;
  bool depthWanted = false;
  /* the compile job and the built chain */
  std::shared_ptr<Job> job;
  std::string builtKey;
  std::vector<Effect> effects;
  Tex a, b;
  DXGI_FORMAT backFamily = DXGI_FORMAT_UNKNOWN;
  Com<ID3D11RasterizerState> raster;
  Com<ID3D11DepthStencilState> noDepth;
  double t0 = -1.0, last = -1.0;
  uint64_t frames = 0;
  /* the chain's time on the card (timestamp queries, read back a few frames later) and on the processor, logged as an average
     every 600 frames: the numbers to hold against ReShade's statistics page */
  struct Timing {
    Com<ID3D11Query> disjoint, begin, end;
    bool pending = false;
  };
  Timing timing[4];
  int timingNext = 0;
  double gpuSum = 0.0, cpuSum = 0.0;
  uint32_t gpuCount = 0, cpuCount = 0;
  std::mt19937 rng{12345};
  bool loggedFormat = false;

  /* ---- settings ---- */
  void readSettings() {
    const double t = nowS();
    if (t - lastCheck < 1.0) return;
    lastCheck = t;
    const Settings &cfg = dxhook::settings();
    std::string path;
    for (const std::string &id : {cfg.appid, std::string()}) {
      const std::string p = cfg.configDir + "/effects/" + (id.empty() ? std::string("all") : id) + ".conf";
      std::error_code ec;
      if (fs::is_regular_file(p, ec)) {
        path = p;
        break;
      }
    }
    std::error_code ec;
    const fs::file_time_type now = path.empty() ? fs::file_time_type{} : fs::last_write_time(path, ec);
    if (path == settingsPath && now == stamp) return;
    settingsPath = path, stamp = now;
    settings = efectos::Ajustes{};
    if (!path.empty()) {
      std::ifstream in(fs::path(wide(path)));
      efectos::core::parse(in, settings);
    }
    includeFolders = efectos::core::folderTree(cfg.effectsFolder + "/Shaders");
    textureFolders = efectos::core::folderTree(cfg.effectsFolder + "/Textures");
    files = efectos::core::fxFiles(includeFolders);
    chain.clear();
    if (settings.algoQueAplicar()) {
      /* the hook was launched with the game's route at «game» (SPATIALHUB_DX_EFFECTS=game); our runtime has the depth, so no
         effect is held back for it */
      const efectos::EffectPartition plan = efectos::core::plan(settings.lista, efectos::EffectRoute::Game, files, {});
      if (!plan.valid()) log("effects: the route plan stops at %s", plan.effect.c_str());
      for (const std::string &n : plan.game)
        if (const efectos::Efecto *e = settings.buscar(n)) chain.push_back(*e);
    }
    /* values change without compiling: the next frame carries them */
    for (Effect &e : effects)
      for (const efectos::Efecto &s : chain)
        if (s.nombre == e.built->name) {
          e.built->settings = s;
          efectos::uniforms::fillValues(e.data, e.built->compiled.module, s);
          e.dirty = true;
        }
    log("effects in the game: %zu from %s", chain.size(), path.empty() ? "(no settings file)" : path.c_str());
  }
  std::string keyFor(int w, int h, bool reversed, DXGI_FORMAT family) const {
    if (chain.empty()) return {};
    std::string k = std::to_string(w) + "x" + std::to_string(h) + (reversed ? "r" : "n") + "f" + std::to_string((unsigned)family);
    for (const efectos::Efecto &e : chain) {
      k += "|" + e.nombre;
      for (const auto &d : e.defs) k += "@" + d.first + "=" + d.second;
    }
    return k;
  }

  /* ---- device objects ---- */
  bool makeTex(Tex &t, uint32_t w, uint32_t h, uint32_t levels, const TexFormat &f, bool target, const std::vector<uint8_t> *pixels) {
    t = Tex{};
    D3D11_TEXTURE2D_DESC td{};
    td.Width = w, td.Height = h, td.MipLevels = levels, td.ArraySize = 1, td.Format = f.storage, td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT, td.BindFlags = D3D11_BIND_SHADER_RESOURCE | (target || levels > 1 ? D3D11_BIND_RENDER_TARGET : 0);
    td.MiscFlags = levels > 1 ? D3D11_RESOURCE_MISC_GENERATE_MIPS : 0;
    if (FAILED(device->CreateTexture2D(&td, nullptr, t.tex.put()))) return false;
    for (int s = 0; s < 2; s++) {
      D3D11_SHADER_RESOURCE_VIEW_DESC sv{};
      sv.Format = s ? f.srgb : f.unorm, sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D, sv.Texture2D.MipLevels = levels;
      device->CreateShaderResourceView(t.tex.get(), &sv, t.srv[s].put());
      if (td.BindFlags & D3D11_BIND_RENDER_TARGET) {
        D3D11_RENDER_TARGET_VIEW_DESC rv{};
        rv.Format = s ? f.srgb : f.unorm, rv.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
        device->CreateRenderTargetView(t.tex.get(), &rv, t.rtv[s].put());
      }
    }
    t.w = w, t.h = h, t.levels = levels;
    if (pixels) {
      Com<ID3D11DeviceContext> ctx;
      device->GetImmediateContext(ctx.put());
      ctx->UpdateSubresource(t.tex.get(), 0, nullptr, pixels->data(), w * 4, 0);
      if (levels > 1) ctx->GenerateMips(t.srv[0].get());
    }
    return true;
  }

  bool buildEffect(Effect &e, std::string &err) {
    const effect_module &m = e.built->compiled.module;
    if (m.techniques.empty()) return err = "no technique", false;
    const reshadefx::technique &tech = m.techniques[0];   /* the first technique, as the viewer */
    for (const auto &p : tech.passes)
      if (!p.cs_entry_point.empty()) return err = "has compute passes (they do not run here)", false;
    e.textureOf.assign(m.textures.size(), -1);
    for (size_t t = 0; t < m.textures.size(); t++) {
      const reshadefx::texture &tx = m.textures[t];
      if (tx.semantic == "COLOR") continue;
      if (tx.semantic == "DEPTH") {
        e.textureOf[t] = -2;
        continue;
      }
      if (tx.type != reshadefx::texture_type::texture_2d) return err = "texture " + tx.name + " is not 2D", false;
      uint32_t all = 1;
      for (uint32_t s = std::max(tx.width, tx.height); s > 1; s /= 2) all++;
      const auto img = e.built->images.find((int)t);
      uint32_t w = tx.width, h = tx.height;
      if (img != e.built->images.end()) w = e.built->imageSizes[(int)t].first, h = e.built->imageSizes[(int)t].second;
      Tex tex;
      const TexFormat f = img != e.built->images.end() ? TexFormat{} : texFormat(tx.format);
      if (!makeTex(tex, w, h, std::min<uint32_t>(std::max<uint32_t>(1, tx.levels), all), f, tx.render_target,
                   img != e.built->images.end() ? &img->second : nullptr))
        return err = "could not make texture " + tx.name, false;
      e.textureOf[t] = (int)e.textures.size();
      e.textures.push_back(std::move(tex));
    }
    D3D11_BUFFER_DESC bd{};
    bd.ByteWidth = efectos::uniforms::bufferSize(m), bd.Usage = D3D11_USAGE_DEFAULT, bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (bd.ByteWidth > D3D11_REQ_CONSTANT_BUFFER_ELEMENT_COUNT * 16) return err = "uniforms over 64 KiB", false;
    if (FAILED(device->CreateBuffer(&bd, nullptr, e.constants.put()))) return err = "could not make the constant buffer", false;
    e.data.assign(bd.ByteWidth, 0);
    efectos::uniforms::fillValues(e.data, m, e.built->settings);
    e.sources = efectos::uniforms::hasSources(m);
    for (const reshadefx::pass &pa : tech.passes) {
      Pass p;
      const auto vs = e.built->bytecode.find(pa.vs_entry_point), ps = e.built->bytecode.find(pa.ps_entry_point);
      if (vs == e.built->bytecode.end() || ps == e.built->bytecode.end()) return err = "pass " + pa.name + " lacks a shader", false;
      device->CreateVertexShader(vs->second->GetBufferPointer(), vs->second->GetBufferSize(), nullptr, p.vs.put());
      device->CreatePixelShader(ps->second->GetBufferPointer(), ps->second->GetBufferSize(), nullptr, p.ps.put());
      p.srgb = pa.srgb_write_enable, p.clear = pa.clear_render_targets, p.vertices = pa.num_vertices;
      p.topology = (D3D11_PRIMITIVE_TOPOLOGY)pa.topology;   /* reshadefx numbers them as D3D11 does */
      for (int r = 0; r < 8 && !pa.render_target_names[r].empty(); r++) {
        const int t = textureIndex(m, pa.render_target_names[r]);
        if (t < 0 || e.textureOf[t] < 0) return err = "pass " + pa.name + " draws to " + pa.render_target_names[r] + ", not a texture of its own", false;
        p.targets.push_back(e.textureOf[t]);
        if (e.textures[e.textureOf[t]].levels > 1 && pa.generate_mipmaps) p.mips = true;
      }
      const uint32_t tw = p.targets.empty() ? a.w : e.textures[p.targets[0]].w, th = p.targets.empty() ? a.h : e.textures[p.targets[0]].h;
      p.vw = pa.viewport_width ? pa.viewport_width : tw, p.vh = pa.viewport_height ? pa.viewport_height : th;
      if (p.targets.empty())
        p.copyBefore = pa.blend_enable[0] || pa.num_vertices != 3 || pa.topology != reshadefx::primitive_topology::triangle_list ||
                       p.vw != tw || p.vh != th;
      D3D11_BLEND_DESC bl{};
      bl.IndependentBlendEnable = TRUE;
      for (int r = 0; r < 8; r++) {
        D3D11_RENDER_TARGET_BLEND_DESC &rt = bl.RenderTarget[r];
        rt.BlendEnable = pa.blend_enable[r];
        rt.SrcBlend = blendOf(pa.source_color_blend_factor[r]), rt.DestBlend = blendOf(pa.dest_color_blend_factor[r]);
        rt.BlendOp = (D3D11_BLEND_OP)pa.color_blend_op[r];   /* the same numbers */
        rt.SrcBlendAlpha = blendOf(pa.source_alpha_blend_factor[r]), rt.DestBlendAlpha = blendOf(pa.dest_alpha_blend_factor[r]);
        rt.BlendOpAlpha = (D3D11_BLEND_OP)pa.alpha_blend_op[r];
        rt.RenderTargetWriteMask = pa.render_target_write_mask[r] & 0xF;
      }
      device->CreateBlendState(&bl, p.blend.put());
      /* shader model 5: textures at t-registers and sampler states at s-registers, as the generator bound them */
      for (const reshadefx::texture_binding &tb : pa.texture_bindings) {
        if (tb.index >= m.samplers.size()) continue;
        const int t = textureIndex(m, m.samplers[tb.index].texture_name);
        p.textures.push_back({tb.entry_point_binding, t < 0 ? -1 : e.textureOf[t], tb.srgb});
      }
      for (const reshadefx::sampler_binding &sb : pa.sampler_bindings) {
        if (sb.index >= m.samplers.size()) continue;
        const reshadefx::sampler &sm = m.samplers[sb.index];
        D3D11_SAMPLER_DESC sd{};
        sd.Filter = (D3D11_FILTER)sm.filter;   /* reshadefx's filter modes are D3D11's numbers */
        sd.AddressU = (D3D11_TEXTURE_ADDRESS_MODE)sm.address_u, sd.AddressV = (D3D11_TEXTURE_ADDRESS_MODE)sm.address_v;
        sd.AddressW = (D3D11_TEXTURE_ADDRESS_MODE)sm.address_w;
        sd.MipLODBias = sm.lod_bias, sd.MinLOD = sm.min_lod, sd.MaxLOD = sm.max_lod, sd.MaxAnisotropy = 16;
        sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
        Com<ID3D11SamplerState> state;
        device->CreateSamplerState(&sd, state.put());
        p.samplers.emplace_back(sb.entry_point_binding, state);
      }
      e.passes.push_back(std::move(p));
    }
    return true;
  }

  void build(Job &j, DXGI_FORMAT family) {
    effects.clear();
    const ColorFormat cf = colorFormat(family);
    TexFormat back;
    back.storage = cf.family;
    back.unorm = cf.copy;
    back.srgb = cf.family == DXGI_FORMAT_R8G8B8A8_TYPELESS   ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB
                : cf.family == DXGI_FORMAT_B8G8R8A8_TYPELESS ? DXGI_FORMAT_B8G8R8A8_UNORM_SRGB
                : cf.family == DXGI_FORMAT_B8G8R8X8_TYPELESS ? DXGI_FORMAT_B8G8R8X8_UNORM_SRGB
                                                            : cf.copy;
    if (!makeTex(a, (uint32_t)j.w, (uint32_t)j.h, 1, back, true, nullptr) || !makeTex(b, (uint32_t)j.w, (uint32_t)j.h, 1, back, true, nullptr)) {
      log("effects: could not make the back buffer copies");
      return;
    }
    backFamily = family;
    if (!raster) {
      D3D11_RASTERIZER_DESC rd{};
      rd.FillMode = D3D11_FILL_SOLID, rd.CullMode = D3D11_CULL_NONE, rd.DepthClipEnable = TRUE;
      device->CreateRasterizerState(&rd, raster.put());
      D3D11_DEPTH_STENCIL_DESC dd{};
      device->CreateDepthStencilState(&dd, noDepth.put());
    }
    std::string summary;
    depthWanted = false;
    for (const std::shared_ptr<Built> &bt : j.built) {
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
      for (int t : e.textureOf) depthWanted = depthWanted || t == -2;
      summary += (summary.empty() ? "" : " -> ") + bt->name + " (" + std::to_string(e.passes.size()) + " passes)";
      effects.push_back(std::move(e));
    }
    builtKey = j.key;
    log("effects running in the game: %s over %dx%d", summary.empty() ? "none" : summary.c_str(), j.w, j.h);
  }

  /* ---- the chain's cost ---- */
  void readTimings(ID3D11DeviceContext *c) {
    for (Timing &tm : timing) {
      if (!tm.pending) continue;
      D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dj{};
      UINT64 t0q = 0, t1q = 0;
      if (c->GetData(tm.disjoint.get(), &dj, sizeof dj, D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK ||
          c->GetData(tm.begin.get(), &t0q, sizeof t0q, D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK ||
          c->GetData(tm.end.get(), &t1q, sizeof t1q, D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK)
        continue;
      tm.pending = false;
      if (dj.Disjoint || !dj.Frequency || t1q < t0q) continue;
      gpuSum += (double)(t1q - t0q) * 1000.0 / (double)dj.Frequency, gpuCount++;
    }
    if (cpuCount >= 600) {
      log("effects: %.3f ms a frame on the card, %.3f ms on the processor (average of %u frames)", gpuCount ? gpuSum / gpuCount : -1.0,
          cpuSum / cpuCount, cpuCount);
      gpuSum = cpuSum = 0.0, gpuCount = cpuCount = 0;
    }
  }
  /* the slot this frame's queries go in, or null while it still waits for the card */
  Timing *startTiming(ID3D11DeviceContext *c) {
    Timing &tm = timing[timingNext];
    if (tm.pending) return nullptr;
    if (!tm.disjoint) {
      D3D11_QUERY_DESC qd{};
      qd.Query = D3D11_QUERY_TIMESTAMP_DISJOINT;
      if (FAILED(device->CreateQuery(&qd, tm.disjoint.put()))) return nullptr;
      qd.Query = D3D11_QUERY_TIMESTAMP;
      if (FAILED(device->CreateQuery(&qd, tm.begin.put())) || FAILED(device->CreateQuery(&qd, tm.end.put()))) return nullptr;
    }
    timingNext = (timingNext + 1) % 4;
    c->Begin(tm.disjoint.get());
    c->End(tm.begin.get());
    return &tm;
  }

  /* ---- a frame ---- */
  void draw(ID3D11DeviceContext *c, ID3D11Texture2D *back, ID3D11ShaderResourceView *depth) {
    const auto cpuStart = std::chrono::steady_clock::now();
    readTimings(c);
    Timing *tm = startTiming(c);
    const double t = nowS();
    if (t0 < 0.0) t0 = t;
    efectos::uniforms::Frame fr;
    fr.sinceStart = t - t0, fr.delta = last < 0.0 ? 1.0 / 60.0 : std::max(0.0, t - last), fr.count = ++frames, fr.depthReady = depth != nullptr;
    last = t;
    StateBlock saved;
    saved.save(c);
    c->CopyResource(a.tex.get(), back);
    c->IASetInputLayout(nullptr);
    c->GSSetShader(nullptr, nullptr, 0), c->HSSetShader(nullptr, nullptr, 0), c->DSSetShader(nullptr, nullptr, 0);
    c->RSSetState(raster.get());
    c->OMSetDepthStencilState(noDepth.get(), 0);
    Tex *buffers[2] = {&a, &b};
    int cur = 0;
    ID3D11ShaderResourceView *none[StateBlock::kSlots] = {};
    for (Effect &e : effects) {
      if (e.sources) efectos::uniforms::fillSources(e.data, e.built->compiled.module, fr, rng), e.dirty = true;
      if (e.dirty) c->UpdateSubresource(e.constants.get(), 0, nullptr, e.data.data(), 0, 0), e.dirty = false;
      ID3D11Buffer *cb = e.constants.get();
      c->VSSetConstantBuffers(0, 1, &cb);
      c->PSSetConstantBuffers(0, 1, &cb);
      for (const Pass &p : e.passes) {
        const bool toBack = p.targets.empty();
        const int other = 1 - cur;
        if (toBack && p.copyBefore) c->CopyResource(buffers[other]->tex.get(), buffers[cur]->tex.get());
        c->PSSetShaderResources(0, StateBlock::kSlots, none);   /* nothing bound for reading is drawn to */
        c->VSSetShaderResources(0, StateBlock::kSlots, none);
        ID3D11RenderTargetView *rtv[8] = {};
        UINT n = 0, rw = a.w, rh = a.h;
        if (toBack) {
          rtv[n++] = buffers[other]->rtv[p.srgb ? 1 : 0].get();
        } else {
          for (int ti : p.targets) rtv[n++] = e.textures[ti].rtv[p.srgb ? 1 : 0].get();
          rw = e.textures[p.targets[0]].w, rh = e.textures[p.targets[0]].h;
        }
        c->OMSetRenderTargets(n, rtv, nullptr);
        if (p.clear) {
          const FLOAT zero[4] = {0, 0, 0, 0};
          for (UINT i = 0; i < n; i++) c->ClearRenderTargetView(rtv[i], zero);
        }
        D3D11_VIEWPORT vp{0.0f, 0.0f, (float)p.vw, (float)p.vh, 0.0f, 1.0f};
        c->RSSetViewports(1, &vp);
        (void)rw, (void)rh;
        c->OMSetBlendState(p.blend.get(), nullptr, 0xFFFFFFFF);
        c->VSSetShader(p.vs.get(), nullptr, 0);
        c->PSSetShader(p.ps.get(), nullptr, 0);
        for (const Pass::Bind &bnd : p.textures) {
          ID3D11ShaderResourceView *v = bnd.texture == -1   ? buffers[cur]->srv[bnd.srgb ? 1 : 0].get()
                                        : bnd.texture == -2 ? depth
                                                            : e.textures[bnd.texture].srv[bnd.srgb ? 1 : 0].get();
          c->VSSetShaderResources(bnd.slot, 1, &v);
          c->PSSetShaderResources(bnd.slot, 1, &v);
        }
        for (const auto &[slot, state] : p.samplers) {
          ID3D11SamplerState *s = state.get();
          c->VSSetSamplers(slot, 1, &s);
          c->PSSetSamplers(slot, 1, &s);
        }
        c->IASetPrimitiveTopology(p.topology);
        c->Draw(p.vertices, 0);
        c->OMSetRenderTargets(0, nullptr, nullptr);
        if (!toBack && p.mips)
          for (int ti : p.targets)
            if (e.textures[ti].levels > 1) c->GenerateMips(e.textures[ti].srv[0].get());
        if (toBack) cur = other;
      }
    }
    c->CopyResource(back, buffers[cur]->tex.get());
    saved.restore(c);
    if (tm) {
      c->End(tm->end.get());
      c->End(tm->disjoint.get());
      tm->pending = true;
    }
    cpuSum += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - cpuStart).count(), cpuCount++;
  }
};

FxRuntimeD3D11::FxRuntimeD3D11() : d_(new Impl) {}
FxRuntimeD3D11::~FxRuntimeD3D11() = default;

bool FxRuntimeD3D11::wantsDepth() const { return d_->depthWanted && !d_->effects.empty(); }

void FxRuntimeD3D11::release() {
  d_->effects.clear();
  for (Impl::Timing &tm : d_->timing) tm = Impl::Timing{};
  d_->gpuSum = d_->cpuSum = 0.0, d_->gpuCount = d_->cpuCount = 0;
  d_->a = Impl::Tex{}, d_->b = Impl::Tex{};
  d_->raster.reset(), d_->noDepth.reset();
  d_->builtKey.clear();
  d_->device = nullptr;
}

void FxRuntimeD3D11::run(ID3D11Device *device, ID3D11DeviceContext *context, ID3D11Texture2D *backBuffer, ID3D11ShaderResourceView *depth,
                         bool depthReversed) {
  Impl &d = *d_;
  if (device != d.device) release(), d.device = device;
  d.readSettings();
  D3D11_TEXTURE2D_DESC bd{};
  backBuffer->GetDesc(&bd);
  const ColorFormat cf = colorFormat(bd.Format);
  if (cf.family == DXGI_FORMAT_UNKNOWN || cf.family == DXGI_FORMAT_R16G16B16A16_TYPELESS || bd.SampleDesc.Count > 1) {
    if (!d.loggedFormat) log("effects: back buffer format %u (or multisampled) is not handled yet", (unsigned)bd.Format);
    d.loggedFormat = true;
    return;
  }
  const std::string key = d.keyFor((int)bd.Width, (int)bd.Height, depthReversed, cf.family);
  if (key.empty()) {
    if (!d.effects.empty()) release(), d.device = device;
    return;
  }
  if (d.job && d.job->ready.load()) {
    std::shared_ptr<Job> j = d.job;
    d.job.reset();
    if (j->key == key) d.build(*j, cf.family);
  }
  if (key != d.builtKey && !d.job) {
    auto j = std::make_shared<Job>();
    j->key = key, j->w = (int)bd.Width, j->h = (int)bd.Height, j->reversed = depthReversed, j->list = d.chain;
    /* BUFFER_COLOR_FORMAT and BUFFER_COLOR_BIT_DEPTH as ReShade gives them: the back buffer's typed format */
    j->colorFormat = (unsigned)cf.copy, j->colorBits = cf.family == DXGI_FORMAT_R10G10B10A2_TYPELESS ? 10 : 8;
    j->includeFolders = d.includeFolders, j->textureFolders = d.textureFolders;
    d.job = j;
    std::thread([j, files = d.files] { compileJob(j, files); }).detach();
  }
  if (d.effects.empty() || d.builtKey != key || d.a.w != bd.Width || d.a.h != bd.Height || d.backFamily != cf.family) return;
  d.draw(context, backBuffer, depth);
}

}  // namespace dxhook
