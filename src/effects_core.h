#pragma once
/* effects_core.h — the platform-neutral part of the ReShade effects (efectos.h): reading and writing the settings files,
   planning which effects run in the game and which in the viewer, finding the .fx files and their textures in given
   folders, and the preprocessor macros each runtime compiles with.

   Two runtimes share it: the viewer's (efectos.cpp and efectos_vk.cpp, Vulkan, on every system) and the in-game runtime of
   the Windows DirectX hook (src/windows/dx/fx_runtime*.cpp), which runs the effects routed to the game
   (`effectRoute[A] = game`) on the game's own frames. On Linux that route is a third-party Vulkan layer (vkDaedalus or
   vkBasalt) fed by textoCapa; on Windows it is ours. Both read the same files with the same rules, so a setting means the
   same in both.

   Header-only and without system calls or the util.cpp helpers, so the hook links none of the program's code; the
   functions here are the ones efectos.cpp had, moved as they were. tools/test_effects_core.cpp walks them. */
#include "efectos.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <istream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace efectos {

namespace core {

/* util.cpp's strTrim, the same rule: no byte up to the space at either end */
inline std::string trimmed(const std::string &s) {
  size_t a = 0, b = s.size();
  while (a < b && (unsigned char)s[a] <= ' ') a++;
  while (b > a && (unsigned char)s[b - 1] <= ' ') b--;
  return s.substr(a, b - a);
}

inline std::vector<std::string> split(const std::string &s, char sep) {
  std::vector<std::string> v;
  std::string t;
  std::stringstream ss(s);
  while (std::getline(ss, t, sep))
    if (!trimmed(t).empty()) v.push_back(trimmed(t));
  return v;
}

/* (v1.18) a number from the file, with a point or a comma; `fallback` if it is not one */
inline float number(const std::string &v, float fallback) {
  std::string t = v;
  for (char &c : t)
    if (c == ',') c = '.';
  char *end = nullptr;
  const float x = std::strtof(t.c_str(), &end);
  return (end && end != t.c_str()) ? x : fallback;
}

inline constexpr std::string_view kRoutePrefix = "effectRoute[";

/* a settings file's text (efectos.h: `effects = A:B`, `disabledEffects`, `A.Value`, `A@DEFINE`, `effectRoute[A]`,
   `puestos`, ShaderBeam's keys) into `a`, from scratch */
inline void parse(std::istream &f, Ajustes &a) {
  a = Ajustes{};
  std::vector<std::string> orden, apagados;
  std::map<std::string, Efecto> porNombre;
  std::string l, beamTiming;
  while (std::getline(f, l)) {
    l = trimmed(l);
    if (l.empty() || l[0] == '#') continue;
    const size_t ig = l.find('=');
    if (ig == std::string::npos) continue;
    const std::string k = trimmed(l.substr(0, ig)), v = trimmed(l.substr(ig + 1));
    if (k == "puestos") a.puestos = v == "si" || v == "1" || v == "true";
    /* (v1.18) ShaderBeam (haz.h), before the «Effect.Value» part */
    else if (k == "shaderbeam") {
      a.haz.enabledChoice = true;
      a.haz.puesto = v == "si" || v == "1" || v == "true";
    }
    else if (k == "shaderbeam.modo") a.haz.modo = v == "bfi" ? haz::BfiSimple : haz::Crt;
    else if (k == "shaderbeam.hz") a.haz.hz = haz::topar(number(v, a.haz.hz), haz::kHzMin, haz::kHzMax);
    else if (k == "shaderbeam.ganancia") a.haz.ganancia = haz::topar(number(v, a.haz.ganancia), haz::kGananciaMin, haz::kGananciaMax);
    else if (k == "shaderbeam.gamma") a.haz.gamma = haz::topar(number(v, a.haz.gamma), haz::kGammaMin, haz::kGammaMax);
    else if (k == "shaderbeam.barrido") a.haz.barrido = (int)haz::topar(number(v, (float)a.haz.barrido), 0.0f, 4.0f);
    else if (k == "shaderbeam.auto") a.haz.automatico = !(v == "no" || v == "0" || v == "false");   /* (v1.70) */
    else if (k == "shaderbeam.timing") beamTiming = v;
    else if (k == "shaderbeam.monitor") a.haz.monitor = !(v == "no" || v == "0" || v == "false");   /* (v1.71) */
    else if (k == "shaderbeam.depura") a.haz.depura = v == "si" || v == "1" || v == "true";
    else if (k == "effects") orden = split(v, ':');
    else if (k == "disabledEffects") apagados = split(v, ':');
    else if (k.compare(0, kRoutePrefix.size(), kRoutePrefix) == 0 && k.back() == ']') {
      const std::string name = k.substr(kRoutePrefix.size(), k.size() - kRoutePrefix.size() - 1);
      if (!name.empty() && (v == "game" || v == "viewer"))
        porNombre[name].route = v == "game" ? EffectRoute::Game : EffectRoute::Viewer;
    }
    else if (const size_t at = k.find('@'); at != std::string::npos && at > 0) porNombre[k.substr(0, at)].defs.push_back({k.substr(at + 1), v});
    else if (const size_t pt = k.find('.'); pt != std::string::npos && pt > 0) porNombre[k.substr(0, pt)].valores.push_back({k.substr(pt + 1), v});
    /* `CRT = /path/CRT.fx` (vkBasalt's way): the path is not needed, it is looked up by name in the folder */
  }
  if (beamTiming == "output" || beamTiming == "manual" || beamTiming == "bfi") {
    a.haz.timingChoice = true;
    a.haz.modo = beamTiming == "bfi" ? haz::BfiSimple : haz::Crt;
    if (beamTiming != "bfi") a.haz.automatico = beamTiming == "output";
  }
  for (const std::string &n : orden) {
    Efecto e = porNombre.count(n) ? porNombre[n] : Efecto{};
    e.nombre = n;
    e.activo = std::find(apagados.begin(), apagados.end(), n) == apagados.end();
    a.lista.push_back(std::move(e));
  }
}

/* the text a settings file is written with; `deQuien` goes in its first line («of game 1091500») */
inline std::string text(const std::string &deQuien, const Ajustes &a) {
  std::ostringstream o;
  o << "# OdysseyVK: the ReShade effects " << deQuien << " (written by the panel; like vkBasalt's)\n";
  o << "puestos = " << (a.puestos ? "si" : "no") << "\n";
  /* (v1.18) ShaderBeam (haz.h) */
  {
    char t[280];
    if (a.haz.enabledChoice) o << "shaderbeam = " << (a.haz.puesto ? "si" : "no") << '\n';
    if (a.haz.timingChoice) {
      const char *timing = a.haz.modo == haz::BfiSimple ? "bfi" : a.haz.automatico ? "output" : "manual";
      o << "shaderbeam.timing = " << timing << '\n';
    }
    std::snprintf(t, sizeof t, "shaderbeam.modo = %s\nshaderbeam.hz = %.1f\nshaderbeam.ganancia = %.2f\n"
                               "shaderbeam.gamma = %.2f\nshaderbeam.barrido = %d\nshaderbeam.auto = %s\nshaderbeam.monitor = %s\n",
                  a.haz.modo == haz::BfiSimple ? "bfi" : "crt", (double)a.haz.hz,
                  (double)a.haz.ganancia, (double)a.haz.gamma, a.haz.barrido, a.haz.automatico ? "si" : "no", a.haz.monitor ? "si" : "no");
    o << t;
    if (a.haz.depura) o << "shaderbeam.depura = si\n";   /* the debug view: only written when on */
  }
  std::string orden, apagados;
  for (const Efecto &e : a.lista) {
    orden += (orden.empty() ? "" : ":") + e.nombre;
    if (!e.activo) apagados += (apagados.empty() ? "" : ":") + e.nombre;
  }
  o << "effects = " << orden << "\n";
  o << "disabledEffects = " << apagados << "\n";
  for (const Efecto &e : a.lista) {
    o << "\n# " << e.nombre << "\n";
    if (e.route != EffectRoute::Inherit)
      o << kRoutePrefix << e.nombre << "] = " << (e.route == EffectRoute::Game ? "game" : "viewer") << '\n';
    for (const auto &kv : e.valores) o << e.nombre << "." << kv.first << " = " << kv.second << "\n";
    for (const auto &kv : e.defs) o << e.nombre << "@" << kv.first << " = " << kv.second << "\n";
  }
  return o.str();
}

/* efectos.h's partitionEffects */
inline EffectPartition plan(const std::vector<Efecto> &chain, EffectRoute inherited, const std::map<std::string, std::string> &gameFiles,
                            const std::set<std::string> &depthEffects) {
  EffectPartition plan;
  std::set<std::string_view> gameNames;
  for (const Efecto &effect : chain) {
    if (!effect.activo) continue;
    const EffectRoute requested = effect.route == EffectRoute::Inherit ? inherited : effect.route;
    if (requested == EffectRoute::Game) {
      const auto file = gameFiles.find(effect.nombre);
      EffectRouteIssue issue = EffectRouteIssue::None;
      if (depthEffects.count(effect.nombre)) issue = EffectRouteIssue::ViewerDepth;
      else if (effect.nombre == kReescalado || file == gameFiles.end() || file->second.empty()) issue = EffectRouteIssue::GameUnavailable;
      else if (!plan.viewer.empty()) issue = EffectRouteIssue::ChainOrder;
      if (issue == EffectRouteIssue::None) {
        plan.game.push_back(effect.nombre);
        gameNames.insert(effect.nombre);
        continue;
      }
      if (effect.route == EffectRoute::Game) return {{}, {}, issue, effect.nombre};
    }
    // Routes are keyed by effect name, including in older chains that list a name more than once.
    if (gameNames.count(effect.nombre)) return {{}, {}, EffectRouteIssue::ChainOrder, effect.nombre};
    plan.viewer.push_back(effect.nombre);
  }
  return plan;
}

/* a folder and all those under it, the folder first and the rest sorted; empty if it is not a folder */
inline std::vector<std::string> folderTree(const std::string &base) {
  namespace fs = std::filesystem;
  std::vector<std::string> v;
  std::error_code ec;
  if (!fs::is_directory(base, ec)) return v;
  v.push_back(base);
  for (fs::recursive_directory_iterator it(base, fs::directory_options::skip_permission_denied, ec), fin; it != fin;
       it.increment(ec)) {
    if (ec) break;
    if (it->is_directory(ec)) v.push_back(it->path().string());
  }
  std::sort(v.begin() + 1, v.end());
  return v;
}

/* the .fx in those folders: name (without .fx) → path; the first folder that has a name wins */
inline std::map<std::string, std::string> fxFiles(const std::vector<std::string> &shaderFolders) {
  namespace fs = std::filesystem;
  std::map<std::string, std::string> m;
  for (const std::string &d : shaderFolders) {
    std::error_code ec;
    for (const auto &e : fs::directory_iterator(d, ec)) {
      if (!e.is_regular_file(ec) || e.path().extension() != ".fx") continue;
      m.emplace(e.path().stem().string(), e.path().string());
    }
  }
  return m;
}

/* a texture of an .fx (its `source` annotation): an absolute path as it is, otherwise in the texture folders and then
   next to the shaders (some packs leave them there). `exists` says whether a path can be read */
inline std::string findTexture(const std::string &name, const std::vector<std::string> &textureFolders,
                               const std::function<std::vector<std::string>()> &shaderFolders,
                               const std::function<bool(const std::string &)> &exists) {
  if (!name.empty() && std::filesystem::path(name).is_absolute()) return exists(name) ? name : std::string();
  for (const std::string &d : textureFolders)
    if (exists(d + "/" + name)) return d + "/" + name;
  for (const std::string &d : shaderFolders())   /* walked only when the texture folders do not have it */
    if (exists(d + "/" + name)) return d + "/" + name;
  return {};
}

/* ---- the macros an .fx is compiled with ---- */
/* __RENDERER__ as ReShade numbers it */
inline constexpr unsigned kRendererD3D9 = 0x9000, kRendererD3D11 = 0xb000, kRendererD3D12 = 0xc000, kRendererVulkan = 0x20000;

struct MacroInput {
  unsigned renderer = kRendererVulkan;
  int width = 0, height = 0;   /* BUFFER_WIDTH, BUFFER_HEIGHT */
  /* The depth the DEPTH texture holds. The viewer's (Vulkan, by default here): its map, 255 = near, which with
     IS_REVERSED and the far plane at 1000 ReShade.fxh's linearisation leaves as it is (efectos_vk.cpp, efx_prof.frag). The
     game's own (the hook): as the game's depth buffer is, reversed or not as depth_pick.h found */
  bool depthReversed = true;
  bool depthUpsideDown = false;
  float farPlane = 1000.0f;
  /* BUFFER_COLOR_FORMAT (ReShade's format number, DXGI's) and BUFFER_COLOR_BIT_DEPTH: the viewer's rgba8, or the game's back
     buffer (a UE4 game's is 10-bit: r10g10b10a2, 24) */
  unsigned colorFormat = 28;
  int colorBits = 8;
};

/* the macros, in the order they are defined, as (name, value) */
inline std::vector<std::pair<std::string, std::string>> baseMacros(const MacroInput &in) {
  char renderer[16], farPlane[32];
  const std::string format = std::to_string(in.colorFormat), bits = std::to_string(in.colorBits);
  std::snprintf(renderer, sizeof renderer, "0x%x", in.renderer);
  std::snprintf(farPlane, sizeof farPlane, "%.1f", (double)in.farPlane);
  return {
      /* __RESHADE__ like vkDaedalus's (6.8.0): the ReShade level whose contract the compiler fulfils */
      {"__RESHADE__", "60800"},
      {"__RESHADE_PERFORMANCE_MODE__", "0"},
      {"__RESHADE_PERMUTATION__", "0"},
      {"__RENDERER__", renderer},
      {"__VENDOR__", "0x10de"},
      {"__DEVICE__", "0"},
      {"__APPLICATION__", "0"},
      {"BUFFER_WIDTH", std::to_string(in.width)},
      {"BUFFER_HEIGHT", std::to_string(in.height)},
      {"BUFFER_RCP_WIDTH", "(1.0 / BUFFER_WIDTH)"},
      {"BUFFER_RCP_HEIGHT", "(1.0 / BUFFER_HEIGHT)"},
      {"BUFFER_COLOR_FORMAT", format},
      {"BUFFER_COLOR_DEPTH", bits},
      {"BUFFER_COLOR_BIT_DEPTH", bits},
      {"BUFFER_COLOR_SPACE", "1"},     /* srgb */
      {"RESHADE_DEPTH_INPUT_IS_REVERSED", in.depthReversed ? "1" : "0"},
      {"RESHADE_DEPTH_INPUT_IS_UPSIDE_DOWN", in.depthUpsideDown ? "1" : "0"},
      {"RESHADE_DEPTH_INPUT_IS_MIRRORED", "0"},
      {"RESHADE_DEPTH_INPUT_IS_LOGARITHMIC", "0"},
      {"RESHADE_DEPTH_LINEARIZATION_FAR_PLANE", farPlane},   /* ReShade's default: see shaders/efx_prof.frag */
      {"RESHADE_DEPTH_MULTIPLIER", "1"},
  };
}

/* the definitions every .fx gets after the macros: the offset and gather forms some packs use */
inline constexpr const char *kMacroText =
    "#define tex2Doffset(s, coords, offset) tex2D(s, coords, offset)\n"
    "#define tex2Dlodoffset(s, coords, offset) tex2Dlod(s, coords, offset)\n"
    "#define tex2DgatherRoffset(s, coords, offset) tex2DgatherR(s, coords, offset)\n"
    "#define tex2DgatherGoffset(s, coords, offset) tex2DgatherG(s, coords, offset)\n"
    "#define tex2DgatherBoffset(s, coords, offset) tex2DgatherB(s, coords, offset)\n"
    "#define tex2DgatherAoffset(s, coords, offset) tex2DgatherA(s, coords, offset)\n"
    "#define tex2Dgather(s, t, c) tex2Dgather##c(s, t)\n"
    "#define tex2Dgatheroffset(s, t, o, c) tex2Dgather##c(s, t, o)\n"
    "#define tex2Dgather0 tex2DgatherR\n"
    "#define tex2Dgather1 tex2DgatherG\n"
    "#define tex2Dgather2 tex2DgatherB\n"
    "#define tex2Dgather3 tex2DgatherA\n"
    "#define ddx_fine(x) ddx(x)\n"
    "#define ddy_fine(x) ddy(x)\n"
    "#define ddx_coarse(x) ddx(x)\n"
    "#define ddy_coarse(x) ddy(x)\n";

}  // namespace core
}  // namespace efectos
