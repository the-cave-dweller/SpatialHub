#pragma once
/* fx_common.h — what the in-game effects runtimes (fx_runtime_d3d12.cpp, fx_runtime_d3d11.cpp, fx_runtime_d3d9.cpp) do the
   same whatever the API:

     - the chain routed to the game, from the game's effects settings (or `all.conf`), read again within a second of the
       file changing; values change without compiling, the chain or the macros make a new key (Chain);
     - the compile job, in a thread of its own so the game goes on with the previous chain: each .fx through reshadefx's
       HLSL generator at the runtime's shader model and d3dcompiler_47.dll, and the images of its `source` textures read
       through the Windows Imaging Component (compileJob);
     - the clock for the special uniforms.
   The parts that are not D3D are the viewer's own (effects_core.h, effects_compile.h, effects_uniforms.h). Windows only. */
#include "hlsl_compile.h"

#include "../../effects_compile.h"
#include "../../effects_uniforms.h"

#include <wincodec.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace dxhook {
namespace fx {

namespace fs = std::filesystem;

inline double nowS() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

/* an image file (a LUT, a noise texture) as 8-bit RGBA (or BGRA, D3D9's A8R8G8B8 in memory), through WIC */
inline bool loadImage(const std::string &path, bool bgra, std::vector<uint8_t> &pixels, uint32_t &w, uint32_t &h) {
  Com<IWICImagingFactory> wic;
  if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IWICImagingFactory), wic.putVoid()))) return false;
  Com<IWICBitmapDecoder> dec;
  Com<IWICBitmapFrameDecode> frame;
  Com<IWICFormatConverter> conv;
  if (FAILED(wic->CreateDecoderFromFilename(wide(path).c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, dec.put())) ||
      FAILED(dec->GetFrame(0, frame.put())) || FAILED(wic->CreateFormatConverter(conv.put())) ||
      FAILED(conv->Initialize(frame.get(), bgra ? GUID_WICPixelFormat32bppBGRA : GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0,
                              WICBitmapPaletteTypeCustom)))
    return false;
  UINT iw = 0, ih = 0;
  conv->GetSize(&iw, &ih);
  if (!iw || !ih || iw > 16384 || ih > 16384) return false;
  pixels.resize((size_t)iw * ih * 4);
  if (FAILED(conv->CopyPixels(nullptr, iw * 4, (UINT)pixels.size(), pixels.data()))) return false;
  w = iw, h = ih;
  return true;
}

/* ---- what the compile thread makes ---- */
struct Built {
  std::string name;
  efectos::Efecto settings;
  efectos::core::Compiled compiled;
  std::map<std::string, Com<ID3DBlob>> bytecode;   /* entry point -> bytecode */
  std::map<int, std::vector<uint8_t>> images;      /* module texture -> the pixels of its `source` file */
  std::map<int, std::pair<uint32_t, uint32_t>> imageSizes;
  std::string error;
};
struct Job {
  std::string key;
  int w = 0, h = 0;
  bool reversed = false;
  unsigned renderer = efectos::core::kRendererD3D11;
  unsigned shaderModel = 50;   /* 50: vs_5_0 and ps_5_0; 30: vs_3_0 and ps_3_0 */
  bool bgra = false;           /* the images as BGRA */
  unsigned colorFormat = 28;   /* the back buffer's, as BUFFER_COLOR_FORMAT */
  int colorBits = 8;
  std::vector<efectos::Efecto> list;
  std::vector<std::string> includeFolders, textureFolders;
  std::vector<std::shared_ptr<Built>> built;
  std::atomic<bool> ready{false};
};

inline void compileJob(const std::shared_ptr<Job> &job, const std::map<std::string, std::string> &files) {
  const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
  const std::string vsTarget = job->shaderModel >= 50 ? "vs_5_0" : "vs_3_0", psTarget = job->shaderModel >= 50 ? "ps_5_0" : "ps_3_0";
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
    in.renderer = job->renderer, in.width = job->w, in.height = job->h, in.depthReversed = job->reversed;
    in.colorFormat = job->colorFormat, in.colorBits = job->colorBits;
    auto gen = efectos::core::hlslGenerator(job->shaderModel);
    b->compiled = efectos::core::compile(file->second, in, e.defs, job->includeFolders, *gen);
    if (!b->compiled.ok) {
      b->error = b->compiled.error.substr(0, 300);
      job->built.push_back(b);
      continue;
    }
    for (const auto &[entry, type] : b->compiled.module.entry_points) {
      if (type == reshadefx::shader_type::compute) continue;
      std::string err;
      Com<ID3DBlob> blob = compileHlsl(b->compiled.code[entry], entry.c_str(),
                                       (type == reshadefx::shader_type::vertex ? vsTarget : psTarget).c_str(), e.nombre.c_str(), err);
      if (!blob) {
        b->error = "HLSL of " + entry + ": " + err;
        break;
      }
      b->bytecode[entry] = blob;
    }
    const reshadefx::effect_module &m = b->compiled.module;
    for (size_t t = 0; t < m.textures.size() && b->error.empty(); t++)
      if (const auto *src = efectos::uniforms::annotation(m.textures[t].annotations, "source")) {
        auto exists = [](const std::string &p) {
          std::error_code ec;
          return fs::is_regular_file(p, ec);
        };
        const std::string path = efectos::core::findTexture(src->value.string_data, job->textureFolders, [&] { return job->includeFolders; }, exists);
        uint32_t w = 0, h = 0;
        if (path.empty() || !loadImage(path, job->bgra, b->images[(int)t], w, h)) b->error = "texture " + src->value.string_data + " missing or unreadable";
        else b->imageSizes[(int)t] = {w, h};
      }
    job->built.push_back(b);
  }
  if (SUCCEEDED(co)) CoUninitialize();
  job->ready = true;
}

/* ---- the chain routed to the game, from its settings ---- */
struct Chain {
  efectos::Ajustes settings;
  fs::file_time_type stamp{};
  std::string settingsPath;
  double lastCheck = -10.0;
  std::vector<efectos::Efecto> list;   /* the effects routed to the game, in order */
  std::map<std::string, std::string> files;
  std::vector<std::string> includeFolders, textureFolders;

  /* At most once a second: the settings again if their file changed. True when they did (the caller refreshes the values
     of what it built) */
  bool read() {
    const double t = nowS();
    if (t - lastCheck < 1.0) return false;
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
    if (path == settingsPath && now == stamp) return false;
    settingsPath = path, stamp = now;
    settings = efectos::Ajustes{};
    if (!path.empty()) {
      std::ifstream in(fs::path(wide(path)));
      efectos::core::parse(in, settings);
    }
    includeFolders = efectos::core::folderTree(cfg.effectsFolder + "/Shaders");
    textureFolders = efectos::core::folderTree(cfg.effectsFolder + "/Textures");
    files = efectos::core::fxFiles(includeFolders);
    list.clear();
    if (settings.algoQueAplicar()) {
      /* the hook was launched with the game's route at «game» (SPATIALHUB_DX_EFFECTS=game); our runtime has the depth, so no
         effect is held back for it */
      const efectos::EffectPartition plan = efectos::core::plan(settings.lista, efectos::EffectRoute::Game, files, {});
      if (!plan.valid()) log("effects: the route plan stops at %s", plan.effect.c_str());
      for (const std::string &n : plan.game)
        if (const efectos::Efecto *e = settings.buscar(n)) list.push_back(*e);
    }
    log("effects in the game: %zu from %s", list.size(), path.empty() ? "(no settings file)" : path.c_str());
    return true;
  }

  /* what a built chain was built for: empty when there is nothing to run */
  std::string keyFor(int w, int h, bool reversed, unsigned format) const {
    if (list.empty()) return {};
    std::string k = std::to_string(w) + "x" + std::to_string(h) + (reversed ? "r" : "n") + "f" + std::to_string(format);
    for (const efectos::Efecto &e : list) {
      k += "|" + e.nombre;
      for (const auto &d : e.defs) k += "@" + d.first + "=" + d.second;
    }
    return k;
  }
};

/* the chain's cost, logged every 600 frames as the numbers to hold against ReShade's statistics page */
struct Cost {
  double gpuSum = 0.0, cpuSum = 0.0;
  uint32_t gpuCount = 0, cpuCount = 0;
  void gpu(double ms) { gpuSum += ms, gpuCount++; }
  void cpu(double ms) { cpuSum += ms, cpuCount++; }
  void maybeLog() {
    if (cpuCount < 600) return;
    log("effects: %.3f ms a frame on the card, %.3f ms on the processor (average of %u frames)", gpuCount ? gpuSum / gpuCount : -1.0, cpuSum / cpuCount,
        cpuCount);
    reset();
  }
  void reset() { gpuSum = cpuSum = 0.0, gpuCount = cpuCount = 0; }
};

}  // namespace fx
}  // namespace dxhook
