/* efectos.cpp — (v1.18) the ReShade effects: settings, Rodolfo's folder, describing and compiling. See efectos.h */
#include "efectos.h"
#include "fx_modules.h"
#include "game_effects.h"

#include "ajuste.h"
#include "reescala_fx.h"   /* (v1.18) the .fx of the video upscaling */
#include "util.h"

#include "effect_codegen.hpp"
#include "effect_module.hpp"
#include "effect_parser.hpp"
#include "effect_preprocessor.hpp"

#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <set>
#include <sstream>
#include <string_view>

namespace fs = std::filesystem;

namespace efectos {

/* ---- the folder ---- */
/* (v1.18) ours (Rodolfo: «los shaders deben ir en una carpeta tuya [...] si no tienes muevelos y ajustate», copied, not
   moved: vkDaedalus keeps reading them from its own, and «todo lo tuyo que tenga un setting debe estar en tu
   carpeta»): ~/.config/spatialhub/reshade, next to the effects' settings */
std::string carpetaPropia() { return rutaConfigOdyssey("reshade"); }
/* the first time it is not there: it is copied from vkDaedalus's or vkBasalt's (whatever there is), once and whole, to a
   separate folder that is then renamed (another process never sees a half-done one). After that theirs is not looked at */
static void importarSiFalta(const std::string &propia) {
  std::error_code ec;
  if (fs::exists(propia, ec)) return;
  std::string conf;
  if (const char *x = std::getenv("XDG_CONFIG_HOME"); x && *x) conf = x;
  else if (const char *h = std::getenv("HOME")) conf = std::string(h) + "/.config";
  std::string origen;
  for (const char *rel : {"/vkdaedalus/reshade", "/vkBasalt-overlay/reshade", "/vkBasalt/reshade"})
    if (fs::is_directory(conf + rel + "/Shaders", ec)) {
      origen = conf + rel;
      break;
    }
  fs::create_directories(fs::path(propia).parent_path(), ec);
  const std::string tmp = propia + ".copiando-" + std::to_string((long)::getpid());
  fs::remove_all(tmp, ec);
  fs::create_directories(tmp, ec);
  if (!origen.empty()) {
    for (const char *sub : {"Shaders", "Textures"})
      if (fs::is_directory(origen + "/" + sub, ec))
        fs::copy(origen + "/" + sub, tmp + "/" + sub, fs::copy_options::recursive | fs::copy_options::skip_symlinks, ec);
  }
  fs::create_directories(tmp + "/Shaders", ec);
  fs::create_directories(tmp + "/Textures", ec);
  fs::rename(tmp, propia, ec);
  if (ec) fs::remove_all(tmp, ec);   /* another process created it at the same time: its own is valid */
  else std::fprintf(stderr, "[efectos] carpeta de los efectos: %s%s\n", propia.c_str(),
                    origen.empty() ? " (vacia)" : (" (copiada de " + origen + ")").c_str());
}
std::string carpeta() {
  const auto sc = ajuste::leerServeConf();
  if (auto it = sc.find("efectos_carpeta"); it != sc.end() && !it->second.empty() && fs::is_directory(it->second))
    return it->second;
  const std::string propia = carpetaPropia();
  importarSiFalta(propia);
  static thread_local std::string checked;
  if (checked != propia) {
    gamefx::seed(propia);
    checked = propia;
  }
  std::error_code ec;
  return fs::is_directory(propia, ec) ? propia : std::string();
}

static std::vector<std::string> subcarpetas(const std::string &base) {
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
std::vector<std::string> carpetasSombreadores() {
  const std::string c = carpeta();
  return c.empty() ? std::vector<std::string>{} : subcarpetas(c + "/Shaders");
}
std::vector<std::string> carpetasTexturas() {
  const std::string c = carpeta();
  return c.empty() ? std::vector<std::string>{} : subcarpetas(c + "/Textures");
}

std::map<std::string, std::string> disponibles() {
  std::map<std::string, std::string> m;
  for (const std::string &d : carpetasSombreadores()) {   /* Shaders/ first: the nearest one wins */
    std::error_code ec;
    for (const auto &e : fs::directory_iterator(d, ec)) {
      if (!e.is_regular_file(ec) || e.path().extension() != ".fx") continue;
      m.emplace(e.path().stem().string(), e.path().string());
    }
  }
  return m;
}

bool aLaPapelera(const std::string &ruta, std::string *destino, std::string *err) {
  const std::string c = carpeta();
  std::error_code ec;
  const fs::path origen(ruta);
  /* only what is inside Shaders/ of the effects folder, and only files */
  const std::string dentro = c + "/Shaders/";
  if (c.empty() || ruta.compare(0, dentro.size(), dentro) != 0 || ruta.find("/../") != std::string::npos || !fs::is_regular_file(origen, ec)) {
    if (err) *err = "no es un efecto de la carpeta";
    return false;
  }
  const fs::path pap = fs::path(c) / "Papelera";
  fs::create_directories(pap, ec);
  fs::path dst = pap / origen.filename();
  for (int k = 2; fs::exists(dst, ec) && k < 1000; k++)
    dst = pap / (origen.stem().string() + "-" + std::to_string(k) + origen.extension().string());
  fs::rename(origen, dst, ec);
  if (ec) {
    if (err) *err = ec.message();
    return false;
  }
  if (destino) *destino = dst.string();
  /* where it came from, so that it can go back there (a tab: neither name has one) */
  if (FILE *f = std::fopen((pap / ".origins").c_str(), "ae")) {
    std::fprintf(f, "%s\t%s\n", dst.filename().c_str(), origen.c_str());
    std::fclose(f);
  }
  return true;
}

std::vector<std::string> enPapelera() {
  std::vector<std::pair<fs::file_time_type, std::string>> found;
  const std::string c = carpeta();
  std::error_code ec;
  if (c.empty()) return {};
  for (const fs::directory_entry &e : fs::directory_iterator(fs::path(c) / "Papelera", ec)) {
    const std::string n = e.path().filename().string();
    if (n.empty() || n[0] == '.' || !e.is_regular_file(ec)) continue;
    found.push_back({e.last_write_time(ec), n});
  }
  std::sort(found.begin(), found.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
  std::vector<std::string> out;
  for (auto &f : found) out.push_back(std::move(f.second));
  return out;
}

bool sacarDePapelera(const std::string &nombre, std::string *destino, std::string *err) {
  const std::string c = carpeta();
  std::error_code ec;
  if (c.empty() || nombre.empty() || nombre.find('/') != std::string::npos || nombre[0] == '.') {
    if (err) *err = "no es un archivo de la papelera";
    return false;
  }
  const fs::path pap = fs::path(c) / "Papelera", src = pap / nombre;
  if (!fs::is_regular_file(src, ec)) {
    if (err) *err = "ya no está en la papelera";
    return false;
  }
  /* the last place it was taken from; otherwise Shaders/ with its name */
  fs::path dst = fs::path(c) / "Shaders" / nombre;
  if (std::ifstream f(pap / ".origins"); f) {
    std::string line;
    while (std::getline(f, line)) {
      const size_t tab = line.find('\t');
      if (tab != std::string::npos && line.substr(0, tab) == nombre) dst = line.substr(tab + 1);
    }
  }
  const std::string dentro = c + "/Shaders/";
  if (dst.string().compare(0, dentro.size(), dentro) != 0 || dst.string().find("/../") != std::string::npos) dst = fs::path(c) / "Shaders" / nombre;
  if (fs::exists(dst, ec)) {
    if (err) *err = "ya hay un efecto con ese nombre en la carpeta";
    return false;
  }
  fs::create_directories(dst.parent_path(), ec);
  fs::rename(src, dst, ec);
  if (ec) {
    if (err) *err = ec.message();
    return false;
  }
  if (destino) *destino = dst.string();
  return true;
}

std::string rutaTextura(const std::string &nombre) {
  if (!nombre.empty() && nombre[0] == '/') return fileExists(nombre) ? nombre : std::string();
  for (const std::string &d : carpetasTexturas())
    if (fileExists(d + "/" + nombre)) return d + "/" + nombre;
  /* some packs leave them next to the shaders */
  for (const std::string &d : carpetasSombreadores())
    if (fileExists(d + "/" + nombre)) return d + "/" + nombre;
  return {};
}

/* ---- the settings ---- */
const std::string *Efecto::valor(const std::string &clave) const {
  for (const auto &kv : valores)
    if (kv.first == clave) return &kv.second;
  return nullptr;
}
void Efecto::fijar(const std::string &clave, const std::string &v) {
  for (auto &kv : valores)
    if (kv.first == clave) {
      kv.second = v;
      return;
    }
  valores.push_back({clave, v});
}
Efecto *Ajustes::buscar(const std::string &nombre) {
  for (Efecto &e : lista)
    if (e.nombre == nombre) return &e;
  return nullptr;
}
bool Ajustes::algoQueAplicar() const {
  if (!puestos) return false;
  for (const Efecto &e : lista)
    if (e.activo) return true;
  return false;
}

EffectPartition partitionEffects(const std::vector<Efecto> &chain, EffectRoute inherited,
                                 const std::map<std::string, std::string> &gameFiles, const std::set<std::string> &depthEffects) {
  EffectPartition plan;
  std::set<std::string_view> gameNames;
  for (const Efecto &effect : chain) {
    if (!effect.activo) continue;
    const EffectRoute requested = effect.route == EffectRoute::Inherit ? inherited : effect.route;
    if (requested == EffectRoute::Game) {
      const auto file = gameFiles.find(effect.nombre);
      EffectRouteIssue issue = EffectRouteIssue::None;
      if (fxmodules::viewerModule(effect.nombre)) issue = EffectRouteIssue::GameUnavailable;
      else if (depthEffects.count(effect.nombre)) issue = EffectRouteIssue::ViewerDepth;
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

Ajustes deFabrica() {
  /* Rodolfo's favourites, exactly as in Rodolfo's vkdaedalus.conf (Rodolfo: «Take this values as reference for this effects
     as they are my favorites and I want the same default slider positions»). Its `@RESHADE_DEPTH_INPUT_IS_MIRRORED` and
     `@PI` were for vkDaedalus: here the viewer sets the depth, and CRT.fx already defines PI */
  Ajustes a;
  a.puestos = false;
  Efecto crt{"CRT", false, {{"Resolution", "8"}, {"Gamma", "2.493"}, {"MonitorGamma", "2.465"}, {"Brightness", "2.192"},
                            {"ScanlineGaussian", "false"}, {"CurvatureRadius", "0"}, {"CornerSize", "0.001"},
                            {"ViewerDistance", "4"}, {"Angle[0]", "0.005"}, {"Angle[1]", "0.029"}, {"Overscan", "1"}}, {}};
  Efecto dpx{"DPX", false, {{"Saturation", "2.252"}, {"Colorfulness", "0.274"}, {"Strength", "0.079"}}, {}};
  Efecto hdr{"FakeHDR", true, {{"HDRPower", "0.958"}, {"radius1", "0.883"}}, {}};
  Efecto lut{"LUT-RA", true, {}, {}};
  Efecto sharp{"RGBSharpening", true, {}, {}};
  a.lista = {crt, dpx, hdr, lut, sharp};
  return a;
}

Ajustes gameDefaults() {
  Ajustes a;
  a.puestos = true;
  a.lista = {{"Clarity", true, {}, {}},
             {"RGB Sharpening", true, {{"MAX_SHARPEN_STRENGTH", "0.2"}, {"rgb_sharpening_strength", "5.1"},
                {"luma_sharpening_strength", "20.6"}, {"SHARPEN_RADIUS", "0.1"}}, {}}};
  return a;
}

GamePack gamePack() {
  const auto root = carpeta();
  if (root.empty() || root != carpetaPropia()) return GamePack::Unavailable;
  if (gamefx::owned(gamefx::destination(root))) return GamePack::Installed;
  if (gamefx::owned(gamefx::disabled(root)) || gamefx::complete(gamefx::source())) return GamePack::Available;
  return GamePack::Unavailable;
}

std::string rutaAjustes(const std::string &appid) {
  /* Rodolfo: «name it effects, for the config folder» */
  return rutaConfigOdyssey("effects") + "/" + (appid.empty() ? std::string("all") : appid) + ".conf";
}

static std::vector<std::string> partir(const std::string &s, char sep) {
  std::vector<std::string> v;
  std::string t;
  std::stringstream ss(s);
  while (std::getline(ss, t, sep))
    if (!strTrim(t).empty()) v.push_back(strTrim(t));
  return v;
}

/* (v1.18) a number from the file, with a point or a comma; `si_no` if it is not one */
static float numeroDe(const std::string &v, float si_no) {
  std::string t = v;
  for (char &c : t)
    if (c == ',') c = '.';
  char *fin = nullptr;
  const float x = std::strtof(t.c_str(), &fin);
  return (fin && fin != t.c_str()) ? x : si_no;
}

static constexpr std::string_view effectRoutePrefix = "effectRoute[";

static bool leerArchivo(const std::string &ruta, Ajustes &a) {
  std::ifstream f(ruta);
  if (!f) return false;
  a = Ajustes{};
  std::vector<std::string> orden, apagados;
  std::map<std::string, Efecto> porNombre;
  std::string l, beamTiming;
  while (std::getline(f, l)) {
    l = strTrim(l);
    if (l.empty() || l[0] == '#') continue;
    const size_t ig = l.find('=');
    if (ig == std::string::npos) continue;
    const std::string k = strTrim(l.substr(0, ig)), v = strTrim(l.substr(ig + 1));
    if (k == "puestos") a.puestos = v == "si" || v == "1" || v == "true";
    /* (v1.18) ShaderBeam (haz.h), before the «Effect.Value» part */
    else if (k == "shaderbeam") {
      a.haz.enabledChoice = true;
      a.haz.puesto = v == "si" || v == "1" || v == "true";
    }
    else if (k == "shaderbeam.modo") a.haz.modo = v == "bfi" ? haz::BfiSimple : haz::Crt;
    else if (k == "shaderbeam.hz") a.haz.hz = haz::topar(numeroDe(v, a.haz.hz), haz::kHzMin, haz::kHzMax);
    else if (k == "shaderbeam.ganancia") a.haz.ganancia = haz::topar(numeroDe(v, a.haz.ganancia), haz::kGananciaMin, haz::kGananciaMax);
    else if (k == "shaderbeam.gamma") a.haz.gamma = haz::topar(numeroDe(v, a.haz.gamma), haz::kGammaMin, haz::kGammaMax);
    else if (k == "shaderbeam.barrido") a.haz.barrido = (int)haz::topar(numeroDe(v, (float)a.haz.barrido), 0.0f, 4.0f);
    else if (k == "shaderbeam.auto") a.haz.automatico = !(v == "no" || v == "0" || v == "false");   /* (v1.70) */
    else if (k == "shaderbeam.bfi_auto") a.haz.bfiAuto = !(v == "no" || v == "0" || v == "false");
    else if (k == "shaderbeam.timing") beamTiming = v;
    else if (k == "shaderbeam.monitor") a.haz.monitor = !(v == "no" || v == "0" || v == "false");   /* (v1.71) */
    else if (k == "shaderbeam.depura") a.haz.depura = v == "si" || v == "1" || v == "true";
    else if (k == "effects") orden = partir(v, ':');
    else if (k == "disabledEffects") apagados = partir(v, ':');
    else if (k.compare(0, effectRoutePrefix.size(), effectRoutePrefix) == 0 && k.back() == ']') {
      const std::string name = k.substr(effectRoutePrefix.size(), k.size() - effectRoutePrefix.size() - 1);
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
  return true;
}

Ajustes cargar(const std::string &appid) {
  Ajustes a;
  if (!appid.empty() && leerArchivo(rutaAjustes(appid), a)) {
    a.propio = true;
    return a;
  }
  if (appid == kVideos || appid == kDesktop) {
    a = deFabrica();
    a.puestos = false, a.propio = true;
    return a;
  }
  if (leerArchivo(rutaAjustes(""), a)) return a;
  // Only games inherit this chain. Never select a same-name user file
  // automatically in place of an effect removed from the managed pack.
  if (gamePack() != GamePack::Installed) return deFabrica();
  a = gameDefaults();
  const auto files = disponibles();
  const auto dir = gamefx::destination(carpetaPropia());
  a.lista.erase(std::remove_if(a.lista.begin(), a.lista.end(), [&](const Efecto &e) {
    const auto it = files.find(e.nombre);
    return it == files.end() || fs::path(it->second) != dir/(e.nombre + ".fx");
  }), a.lista.end());
  a.puestos = !a.lista.empty();
  return a;
}

static bool guardarEn(const std::string &ruta, const std::string &deQuien, const Ajustes &a, std::string *err);
static void refreshLayers(const std::string &appid);
bool setGamePack(bool install, std::string *why) {
  const auto folder = carpeta();
  if (folder.empty() || folder != carpetaPropia()) return false;
  if (!gamefx::change(folder,install,why)) return false;
  refreshLayers("");
  return true;
}
bool guardar(const std::string &appid, const Ajustes &a, std::string *err) {
  const bool ok = guardarEn(rutaAjustes(appid), appid.empty() ? "of all the games" : appid == kVideos ? "of the videos" :
                            appid == kDesktop ? "of the desktop" : "of game " + appid, a, err);
  if (ok) refreshLayers(appid);
  return ok;
}
/* (2.6.20) the layer configs already written (games launched with their effects inside them) follow what was saved, so that a
   reload in the layer (vkDaedalus: F10) or the next launch reads it: the game's own, or those of every game that takes all.conf */
static void refreshLayers(const std::string &appid) {
  if (appid == kVideos || appid == kDesktop) return;
  const fs::path dir = fs::path(rutaConfigOdyssey("effects")) / "layer";
  std::error_code ec;
  if (!fs::is_directory(dir, ec)) return;
  for (const auto &f : fs::directory_iterator(dir, ec)) {
    if (f.path().extension() != ".conf") continue;
    const std::string id = f.path().stem().string();
    if (id == "all" || (!appid.empty() && id != appid) || (appid.empty() && fs::exists(rutaAjustes(id), ec))) continue;
    std::string head;
    {
      std::ifstream in(f.path());
      std::getline(in, head);
    }
    std::string err;
    if (!escribirCapa(id, f.path().string(), head.find("vkDaedalus") != std::string::npos, &err))
      std::fprintf(stderr, "[efectos] %s\n", err.c_str());
  }
}
static bool guardarEn(const std::string &ruta, const std::string &deQuien, const Ajustes &a, std::string *err) {
  std::error_code ec;
  fs::create_directories(fs::path(ruta).parent_path(), ec);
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
    o << "shaderbeam.bfi_auto = " << (a.haz.bfiAuto ? "si" : "no") << '\n';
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
      o << effectRoutePrefix << e.nombre << "] = " << (e.route == EffectRoute::Game ? "game" : "viewer") << '\n';
    for (const auto &kv : e.valores) o << e.nombre << "." << kv.first << " = " << kv.second << "\n";
    for (const auto &kv : e.defs) o << e.nombre << "@" << kv.first << " = " << kv.second << "\n";
  }
  // Two editors may save different snapshots. Only a complete snapshot may replace the profile.
  std::string tmp = ruta + ".nuevo.XXXXXX";
  const int fd = ::mkstemp(tmp.data());
  if (fd < 0) {
    if (err) *err = "Could not create a temporary profile for " + ruta;
    return false;
  }
  FILE *file = ::fdopen(fd, "w");
  if (!file) {
    ::close(fd);
    ::unlink(tmp.c_str());
    if (err) *err = "Could not open a temporary profile for " + ruta;
    return false;
  }
  const std::string contents = o.str();
  const bool written = std::fwrite(contents.data(), 1, contents.size(), file) == contents.size();
  const bool closed = std::fclose(file) == 0;
  if (!written || !closed) {
    ::unlink(tmp.c_str());
    if (err) *err = "Could not finish writing the profile for " + ruta;
    return false;
  }
  if (std::rename(tmp.c_str(), ruta.c_str()) != 0) {
    ::unlink(tmp.c_str());
    if (err) *err = "Could not replace the effects settings at " + ruta;
    return false;
  }
  return true;
}

/* ---- (v1.18) the profiles ---- */
static std::string carpetaPerfiles(const std::string &owner) {
  const std::string root = rutaConfigOdyssey("effects") + "/perfiles/";
  if (owner.empty()) return root + "juegos";
  if (owner == kVideos) return root + "videos";
  // Keep desktop presets saved by earlier versions in their original library.
  if (owner == kDesktop) return root + "por-juego/game-desktop";
  // Encode reserved bytes without conflating distinct IDs or interpreting them as paths.
  std::string key = "game-";
  constexpr char hex[] = "0123456789abcdef";
  for (unsigned char c : owner) {
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.') {
      key += (char)c;
    } else {
      key += '%';
      key += hex[c >> 4];
      key += hex[c & 15];
    }
  }
  return root + "por-juego/" + key;
}
std::string nombrePerfil(const std::string &escrito) {
  std::string n = strTrim(escrito);
  if (n.empty() || n.size() > 40 || n[0] == '.') return {};
  for (unsigned char c : n)
    if (c < 0x20 || c == '/' || c == '\\' || c == ':' || c == '.' || c == '"' || c == 0x7f) return {};
  return n;
}
std::vector<std::string> perfiles(const std::string &owner) {
  std::vector<std::string> v;
  std::error_code ec;
  for (const auto &en : fs::directory_iterator(carpetaPerfiles(owner), ec)) {
    const std::string f = en.path().filename().string();
    if (en.is_regular_file(ec) && f.size() > 5 && f.compare(f.size() - 5, 5, ".conf") == 0 && !nombrePerfil(f.substr(0, f.size() - 5)).empty())
      v.push_back(f.substr(0, f.size() - 5));
  }
  std::sort(v.begin(), v.end());
  return v;
}
bool guardarPerfil(const std::string &owner, const std::string &nombre, const Ajustes &a, std::string *err) {
  const std::string n = nombrePerfil(nombre);
  if (n.empty()) {
    if (err) *err = "ese nombre no vale";
    return false;
  }
  return guardarEn(carpetaPerfiles(owner) + "/" + n + ".conf", "of the profile «" + n + "»", a, err);
}
bool cargarPerfil(const std::string &owner, const std::string &nombre, Ajustes &a) {
  const std::string n = nombrePerfil(nombre);
  return !n.empty() && leerArchivo(carpetaPerfiles(owner) + "/" + n + ".conf", a);
}
bool perfilDelPanel(const std::string &owner, const std::string &nombre) {
  const std::string n = nombrePerfil(nombre);
  if (n.empty()) return false;
  std::ifstream in(carpetaPerfiles(owner) + "/" + n + ".conf");
  std::string first;
  std::getline(in, first);
  return first.rfind("# ", 0) == 0 && first.find("(written by the panel") != std::string::npos;
}
bool borrarPerfil(const std::string &owner, const std::string &nombre) {
  const std::string n = nombrePerfil(nombre);
  return !n.empty() && ::unlink((carpetaPerfiles(owner) + "/" + n + ".conf").c_str()) == 0;
}

std::string textoCapa(const Ajustes &a, const std::map<std::string, std::string> &disp, const std::string &folder, bool vkDaedalus,
                      const std::string &appid) {
  std::vector<const Efecto *> listed;
  bool anyOn = false;
  for (const Efecto &e : a.lista) {
    if (e.nombre == kReescalado || !disp.count(e.nombre)) continue;   /* only what is in the folder */
    if (!e.activo && !vkDaedalus) continue;
    listed.push_back(&e);
    anyOn = anyOn || e.activo;
  }
  std::ostringstream o;
  o << "# SpatialHub: the ReShade effects " << (appid.empty() ? std::string("of all the games") : "of game " + appid)
    << " for " << (vkDaedalus ? "vkDaedalus" : "vkBasalt") << ".\n"
    << "# Written from " << rutaAjustes(a.propio ? appid : std::string()) << " at every launch: change them in SpatialHub's Efectos menu.\n";
  o << "enableOnLaunch = " << (a.puestos && anyOn ? "true" : "false") << "\n";
  o << "depthCapture = off\n";
  if (!folder.empty()) o << "reshadeIncludePath = " << folder << "/Shaders\n" << "reshadeTexturePath = " << folder << "/Textures\n";
  std::string order, off;
  for (const Efecto *e : listed) {
    order += (order.empty() ? "" : ":") + e->nombre;
    if (!e->activo) off += (off.empty() ? "" : ":") + e->nombre;
  }
  o << "effects = " << order << "\n";
  if (vkDaedalus) o << "disabledEffects = " << off << "\n";
  for (const Efecto *e : listed) {
    o << "\n" << e->nombre << " = " << disp.at(e->nombre) << "\n";
    for (const auto &kv : e->valores) o << e->nombre << "." << kv.first << " = " << kv.second << "\n";
    if (vkDaedalus)
      for (const auto &kv : e->defs) o << e->nombre << "@" << kv.first << " = " << kv.second << "\n";
  }
  return o.str();
}

bool escribirCapa(const std::string &appid, const std::string &ruta, bool vkDaedalus, std::string *err) {
  return escribirCapa(cargar(appid), appid, ruta, vkDaedalus, err);
}

bool escribirCapa(const Ajustes &a, const std::string &appid, const std::string &ruta, bool vkDaedalus, std::string *err) {
  const std::string text = textoCapa(a, disponibles(), carpeta(), vkDaedalus, appid);
  std::error_code ec;
  fs::create_directories(fs::path(ruta).parent_path(), ec);
  const std::string tmp = ruta + ".nuevo";
  {
    std::ofstream f(tmp, std::ios::trunc);
    f << text;
    f.close();
    if (!f) {
      if (err) *err = "Could not write " + tmp;
      return false;
    }
  }
  if (::rename(tmp.c_str(), ruta.c_str()) != 0) {
    if (err) *err = "Could not replace " + ruta + ": " + std::strerror(errno);
    ::unlink(tmp.c_str());
    return false;
  }
  return true;
}

bool quitarPropios(const std::string &appid) {
  if (appid.empty()) return false;
  const bool removed = ::unlink(rutaAjustes(appid).c_str()) == 0;
  if (removed) refreshLayers(appid);   /* (2.6.20) its layer config goes back to all.conf's */
  return removed;
}

long long firma(const std::string &appid) {
  long long f = 0;
  for (const std::string &r : {rutaAjustes(appid), rutaAjustes("")}) {
    struct stat st{};
    if (::stat(r.c_str(), &st) == 0) f = f * 1000003LL + (long long)st.st_mtim.tv_sec * 1000000000LL + st.st_mtim.tv_nsec + 1;
  }
  return f;
}

/* ---- compiling ---- */
/* __RESHADE__ like vkDaedalus's (6.8.0): the ReShade level whose contract the compiler fulfils */
static void macrosBase(reshadefx::preprocessor &pp, int ancho, int alto) {
  pp.add_macro_definition("__RESHADE__", "60800");
  pp.add_macro_definition("__RESHADE_PERFORMANCE_MODE__", "0");
  pp.add_macro_definition("__RESHADE_PERMUTATION__", "0");
  pp.add_macro_definition("__RENDERER__", "0x20000");   /* Vulkan */
  pp.add_macro_definition("__VENDOR__", "0x10de");
  pp.add_macro_definition("__DEVICE__", "0");
  pp.add_macro_definition("__APPLICATION__", "0");
  pp.add_macro_definition("BUFFER_WIDTH", std::to_string(ancho));
  pp.add_macro_definition("BUFFER_HEIGHT", std::to_string(alto));
  pp.add_macro_definition("BUFFER_RCP_WIDTH", "(1.0 / BUFFER_WIDTH)");
  pp.add_macro_definition("BUFFER_RCP_HEIGHT", "(1.0 / BUFFER_HEIGHT)");
  pp.add_macro_definition("BUFFER_COLOR_FORMAT", "28");   /* rgba8 */
  pp.add_macro_definition("BUFFER_COLOR_DEPTH", "8");
  pp.add_macro_definition("BUFFER_COLOR_BIT_DEPTH", "8");
  pp.add_macro_definition("BUFFER_COLOR_SPACE", "1");     /* srgb */
  /* The depth: the viewer's, 255 = near. With IS_REVERSED, 1 - d, and with the far plane at 1 ReShade.fxh's linearisation
     (d / (F - d (F - 1))) leaves it as it is: 0 near, 1 far, as each effect expects */
  pp.add_macro_definition("RESHADE_DEPTH_INPUT_IS_REVERSED", "1");
  pp.add_macro_definition("RESHADE_DEPTH_INPUT_IS_UPSIDE_DOWN", "0");
  pp.add_macro_definition("RESHADE_DEPTH_INPUT_IS_MIRRORED", "0");
  pp.add_macro_definition("RESHADE_DEPTH_INPUT_IS_LOGARITHMIC", "0");
  pp.add_macro_definition("RESHADE_DEPTH_LINEARIZATION_FAR_PLANE", "1000.0");   /* ReShade's default: see shaders/efx_prof.frag */
  pp.add_macro_definition("RESHADE_DEPTH_MULTIPLIER", "1");
  pp.append_string("#define tex2Doffset(s, coords, offset) tex2D(s, coords, offset)\n"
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
                   "#define ddy_coarse(x) ddy(x)\n");
}

/* preprocess and parse: the module (with or without SPIR-V) */
static std::shared_ptr<Compilado> compilarCon(const std::string &ruta, int ancho, int alto,
                                              const std::vector<std::pair<std::string, std::string>> &defs, bool conSpirv) {
  auto c = std::make_shared<Compilado>();
  try {
    reshadefx::preprocessor pp;
    macrosBase(pp, ancho, alto);
    for (const auto &[n, v] : defs) pp.add_macro_definition(n, v);
    for (const std::string &d : carpetasSombreadores()) pp.add_include_path(d);
    pp.add_include_path(fs::path(ruta).parent_path());
    if (!pp.append_file(ruta)) {
      c->error = "no se pudo leer: " + pp.errors();
      return c;
    }
    if (const std::string e = pp.errors(); e.find("error") != std::string::npos && e.find("preprocessor error:") != std::string::npos) {
      c->error = e;
      return c;
    }
    reshadefx::parser parser;
    /* Vulkan SPIR-V, with debug information, uniforms in their buffer (to change them live), without 16 bits, the vertex's Y
       flipped (Vulkan's convention) */
    std::unique_ptr<reshadefx::codegen> cg(reshadefx::create_codegen_spirv(true, true, false, false, true, false));
    if (!parser.parse(pp.output(), cg.get())) {
      c->error = parser.errors();
      return c;
    }
    c->avisos = parser.errors();
    c->modulo = std::make_shared<reshadefx::effect_module>(cg->module());
    if (conSpirv)
      for (const auto &ep : c->modulo->entry_points) {
        std::string bin, asmb, errs;
        if (!cg->assemble_code_for_entry_point(ep.first, bin, asmb, errs)) {
          c->error = "no se pudo armar " + ep.first + ": " + errs;
          return c;
        }
        std::vector<uint32_t> &w = c->spirv[ep.first];
        w.resize(bin.size() / 4);
        std::memcpy(w.data(), bin.data(), w.size() * 4);
      }
    c->ok = true;
  } catch (const std::exception &e) {
    c->error = e.what();
  }
  return c;
}

std::shared_ptr<Compilado> compilar(const std::string &ruta, int ancho, int alto,
                                    const std::vector<std::pair<std::string, std::string>> &defs) {
  return compilarCon(ruta, ancho, alto, defs, true);
}

/* ---- describing ---- */
static const reshadefx::annotation *anot(const std::vector<reshadefx::annotation> &v, const char *n) {
  for (const auto &a : v)
    if (a.name == n) return &a;
  return nullptr;
}
static float anotReal(const reshadefx::annotation &a, int i = 0) {
  if (a.type.is_floating_point()) return a.value.as_float[i];
  if (a.type.is_signed()) return (float)a.value.as_int[i];
  return (float)a.value.as_uint[i];
}

std::string claveDe(const Control &c, int componente) {
  return c.componentes > 1 ? c.nombre + "[" + std::to_string(componente) + "]" : c.nombre;
}

float valorDe(const Efecto &e, const Control &c, int componente) {
  if (const std::string *v = e.valor(claveDe(c, componente))) {
    if (*v == "true") return 1.0f;
    if (*v == "false") return 0.0f;
    return std::strtof(v->c_str(), nullptr);
  }
  return c.defecto[std::clamp(componente, 0, 3)];
}

/* the description as text, to save it (the panel does not compile every time it opens) */
static std::string aTexto(const Descripcion &d) {
  std::ostringstream o;
  o << "ok " << d.ok << " prof " << d.usaProfundidad << " comp " << d.computo << "\n";
  o << "error " << d.error << "\n";
  for (const Control &c : d.controles) {
    o << "control\n" << (int)c.tipo << " " << c.componentes << " " << c.minimo << " " << c.maximo << " " << c.paso << " "
      << c.color << " " << c.defecto[0] << " " << c.defecto[1] << " " << c.defecto[2] << " " << c.defecto[3] << "\n";
    o << c.nombre << "\n" << c.rotulo << "\n" << c.categoria << "\n";
    std::string ay = c.ayuda;
    std::replace(ay.begin(), ay.end(), '\n', ' ');
    o << ay << "\n" << c.opciones.size() << "\n";
    for (const std::string &op : c.opciones) o << op << "\n";
  }
  return o.str();
}
static bool deTexto(const std::string &s, Descripcion &d) {
  std::istringstream i(s);
  std::string w;
  if (!(i >> w >> d.ok >> w >> d.usaProfundidad >> w >> d.computo)) return false;
  std::getline(i, w);
  std::getline(i, w);
  d.error = w.size() > 6 ? w.substr(6) : std::string();
  while (std::getline(i, w)) {
    if (w != "control") continue;
    Control c;
    int tipo = 0;
    i >> tipo >> c.componentes >> c.minimo >> c.maximo >> c.paso >> c.color >> c.defecto[0] >> c.defecto[1] >> c.defecto[2] >>
        c.defecto[3];
    c.tipo = (Control::Tipo)tipo;
    std::getline(i, w);
    std::getline(i, c.nombre);
    std::getline(i, c.rotulo);
    std::getline(i, c.categoria);
    std::getline(i, c.ayuda);
    size_t n = 0;
    i >> n;
    std::getline(i, w);
    for (size_t k = 0; k < n && k < 256; k++) {
      std::getline(i, w);
      c.opciones.push_back(w);
    }
    d.controles.push_back(std::move(c));
  }
  return true;
}

int apagarLosDeProfundidad(Ajustes &a, std::string *cuales) {
  const std::map<std::string, std::string> hay = disponibles();
  int n = 0;
  for (Efecto &e : a.lista) {
    if (!e.activo) continue;
    const auto it = hay.find(e.nombre);
    if (it == hay.end() || !usaProfundidad(it->second)) continue;
    e.activo = false;
    n++;
    if (cuales) *cuales += (cuales->empty() ? "" : ", ") + e.nombre;
  }
  return n;
}

bool usaProfundidad(const std::string &ruta) {
  static std::mutex m;
  static std::map<std::string, std::pair<long long, bool>> memoria;
  struct stat st{};
  if (::stat(ruta.c_str(), &st) != 0) return false;
  const long long marca = (long long)st.st_mtim.tv_sec * 1000003LL + st.st_size;
  {
    std::lock_guard<std::mutex> l(m);
    if (auto it = memoria.find(ruta); it != memoria.end() && it->second.first == marca) return it->second.second;
  }
  std::string t;
  {
    std::ifstream f(ruta, std::ios::binary);
    t.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
  }
  bool usa = false;
  for (const char *k : {"GetLinearizedDepth", "DepthBuffer", "linear_depth", "get_depth", "LinearizeDepth", "GetDepth(", "BUFFER_DEPTH"})
    usa = usa || t.find(k) != std::string::npos;
  /* the `: DEPTH` semantic (with or without spaces) */
  for (size_t p = t.find("DEPTH"); !usa && p != std::string::npos; p = t.find("DEPTH", p + 5)) {
    size_t q = p;
    while (q > 0 && (t[q - 1] == ' ' || t[q - 1] == '\t')) q--;
    usa = q > 0 && t[q - 1] == ':';
  }
  std::lock_guard<std::mutex> l(m);
  memoria[ruta] = {marca, usa};
  return usa;
}

Descripcion describir(const std::string &ruta) {
  static std::mutex m;
  static std::map<std::string, std::pair<long long, Descripcion>> memoria;
  struct stat st{};
  if (::stat(ruta.c_str(), &st) != 0) {
    Descripcion d;
    d.error = "no existe " + ruta;
    return d;
  }
  /* the signature: the file and this format's version */
  const long long marca = (long long)st.st_mtim.tv_sec * 1000003LL + st.st_size * 7 + 4;
  {
    std::lock_guard<std::mutex> l(m);
    if (auto it = memoria.find(ruta); it != memoria.end() && it->second.first == marca) return it->second.second;
  }
  std::string cache;
  {
    std::string base;
    if (const char *x = std::getenv("XDG_CACHE_HOME"); x && *x) base = x;
    else if (const char *h = std::getenv("HOME")) base = std::string(h) + "/.cache";
    std::string nombre = ruta;
    std::replace(nombre.begin(), nombre.end(), '/', '_');
    cache = base + "/odysseyvk/effects/" + nombre + ".txt";
  }
  Descripcion d;
  std::string txt;
  bool hecho = false;
  if (readSmallFile(cache, txt)) {
    const size_t nl = txt.find('\n');
    if (nl != std::string::npos && txt.substr(0, nl) == std::to_string(marca)) hecho = deTexto(txt.substr(nl + 1), d);
  }
  if (!hecho) {
    d = Descripcion{};
    auto c = compilarCon(ruta, 1920, 1080, {}, false);
    if (!c->ok) {
      d.error = c->error;
    } else {
      const reshadefx::effect_module &mod = *c->modulo;
      d.ok = true;
      d.usaProfundidad = usaProfundidad(ruta);   /* what its text says (see efectos.h) */
      for (const auto &tq : mod.techniques)
        for (const auto &p : tq.passes)
          if (!p.cs_entry_point.empty()) d.computo = true;
      for (const auto &u : mod.uniforms) {
        if (anot(u.annotations, "source")) continue;   /* the ones the program fills in (time, frames...) */
        if (!u.type.is_numeric() || u.type.is_matrix() || u.type.is_array()) continue;
        Control ct;
        ct.nombre = u.name;
        ct.componentes = (int)u.type.rows;
        if (u.type.is_boolean()) ct.tipo = Control::Bool;
        else if (u.type.is_integral()) ct.tipo = Control::Entero;
        if (const auto *a = anot(u.annotations, "ui_label")) ct.rotulo = a->value.string_data;
        if (ct.rotulo.empty()) ct.rotulo = u.name;
        if (const auto *a = anot(u.annotations, "ui_tooltip")) ct.ayuda = a->value.string_data;
        if (const auto *a = anot(u.annotations, "ui_category")) ct.categoria = a->value.string_data;
        std::string tipoUi;
        if (const auto *a = anot(u.annotations, "ui_type")) tipoUi = a->value.string_data;
        if (const auto *a = anot(u.annotations, "ui_min")) ct.minimo = anotReal(*a);
        if (const auto *a = anot(u.annotations, "ui_max")) ct.maximo = anotReal(*a);
        else if (ct.tipo == Control::Entero) ct.maximo = 16;
        if (const auto *a = anot(u.annotations, "ui_step")) ct.paso = anotReal(*a);
        if (tipoUi == "color") ct.color = true, ct.minimo = 0.0f, ct.maximo = std::max(ct.maximo, 1.0f);
        if ((tipoUi == "combo" || tipoUi == "radio" || tipoUi == "list") && ct.tipo != Control::Bool) {
          if (const auto *a = anot(u.annotations, "ui_items")) {
            const std::string &s = a->value.string_data;
            size_t i0 = 0;
            for (size_t i = 0; i <= s.size(); i++)
              if (i == s.size() || s[i] == '\0') {
                if (i > i0) ct.opciones.push_back(s.substr(i0, i - i0));
                i0 = i + 1;
              }
          }
          if (!ct.opciones.empty()) ct.tipo = Control::Lista;
        }
        if (u.has_initializer_value)
          for (int k = 0; k < ct.componentes && k < 4; k++)
            ct.defecto[k] = u.type.is_floating_point() ? u.initializer_value.as_float[k]
                            : u.type.is_signed()        ? (float)u.initializer_value.as_int[k]
                                                        : (float)u.initializer_value.as_uint[k];
        if (ct.maximo <= ct.minimo) ct.maximo = ct.minimo + 1.0f;
        d.controles.push_back(std::move(ct));
      }
    }
    std::error_code ec;
    fs::create_directories(fs::path(cache).parent_path(), ec);
    if (std::ofstream f(cache, std::ios::trunc); f) f << marca << "\n" << aTexto(d);
  }
  std::lock_guard<std::mutex> l(m);
  memoria[ruta] = {marca, d};
  return d;
}

/* ---- (v1.18) the effects view (see efectos.h) ---- */
namespace {
std::string rutaRun(const char *nombre) {
  const char *r = std::getenv("XDG_RUNTIME_DIR");
  return std::string(r && *r ? r : "/tmp") + "/" + nombre;
}
}  // namespace

/* (v1.18) the upscaling's .fx, written where the chain can compile it like the others (only if it is not equal already) */
std::string rutaReescalado() {
  const std::string ruta = rutaRun("odysseyvk-reescalado.fx"), texto = reescala::kTextoFx;
  std::string hay;
  {
    std::ifstream f(ruta, std::ios::binary);
    if (f) hay.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
  }
  if (hay == texto) return ruta;
  const std::string tmp = ruta + "." + std::to_string((long)::getpid());
  {
    std::ofstream o(tmp, std::ios::binary | std::ios::trunc);
    if (!o) return {};
    o << texto;
    if (!o) return {};
  }
  if (std::rename(tmp.c_str(), ruta.c_str()) != 0) {
    std::remove(tmp.c_str());
    return {};
  }
  return ruta;
}

namespace {
long long horaNs(const std::string &ruta) {
  struct stat st{};
  if (::stat(ruta.c_str(), &st) != 0) return 0;
  return (long long)st.st_mtim.tv_sec * 1000000000LL + st.st_mtim.tv_nsec;
}
}  // namespace

void pedirVista(float x, float y, float w, float h, float corte, int modo) {
  const std::string r = rutaRun("odysseyvk-efectos-vista-pide");
  if (FILE *f = std::fopen((r + ".nuevo").c_str(), "we")) {
    std::fprintf(f, "%.5f %.5f %.5f %.5f %.5f %d\n", x, y, w, h, corte, modo);
    std::fclose(f);
    std::rename((r + ".nuevo").c_str(), r.c_str());
  }
}
void soltarVista() { ::unlink(rutaRun("odysseyvk-efectos-vista-pide").c_str()); }
bool vistaPedida(float *x, float *y, float *w, float *h, float *corte, bool *soloIzquierda, int *modo) {
  const std::string r = rutaRun("odysseyvk-efectos-vista-pide");
  const long long hora = horaNs(r);
  struct timespec ahora{};
  clock_gettime(CLOCK_REALTIME, &ahora);
  if (hora <= 0 || (long long)ahora.tv_sec * 1000000000LL + ahora.tv_nsec - hora >= 2500000000LL) return false;
  float v[6] = {0, 0, 0, 0, 0, 0};
  FILE *f = std::fopen(r.c_str(), "re");
  if (!f) return false;
  const int n = std::fscanf(f, "%f %f %f %f %f %f", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]);
  std::fclose(f);
  if (n < 4 || v[2] <= 0.0f || v[3] <= 0.0f) return false;
  *x = v[0], *y = v[1], *w = v[2], *h = v[3];
  *corte = n >= 5 ? v[4] : v[0] + v[2] * 0.5f;   /* without a dash: in the middle */
  const int m = n >= 6 ? (int)(v[5] + 0.5f) : 0;
  if (soloIzquierda) *soloIzquierda = m == 1;
  if (modo) *modo = m;
  return true;
}

/* ---- (v1.18) the public sources (see efectos.h) ---- */
const std::vector<Fuente> &fuentesPublicas() {
  /* those of the ReShade installer's list and the most used; if GitHub does not find it (a rename), it says so */
  static const std::vector<Fuente> f = {
      {"reshade-shaders", "ReShade (los de siempre)", "crosire/reshade-shaders", "Los efectos de la instalación de ReShade"},
      {"sweetfx", "SweetFX", "CeeJayDK/SweetFX", "LumaSharpen, Vibrance, Curves, DPX, Tonemap..."},
      {"quint", "qUINT", "martymcmodding/qUINT", "MXAO, Lightroom, SSR, Bloom..."},
      {"immerse", "iMMERSE", "martymcmodding/iMMERSE", "Lo gratuito de iMMERSE: MXAO, Sharpen, SMAA..."},
      {"prod80", "prod80", "prod80/prod80-ReShade-Repository", "Color, LUT, curvas, grano"},
      {"astrayfx", "AstrayFX", "BlueSkyDefender/AstrayFX", "Clarity, Smart Sharp, nitidez y AA"},
      {"depth3d", "Depth3D", "BlueSkyDefender/Depth3D", "3D estereoscópico y su vista de profundidad"},
      {"fxshaders", "FXShaders", "luluco250/FXShaders", "Bloom, desenfoque, grano, NeoBloom..."},
      {"fubax", "fubax", "Fubaxiusz/fubax-shaders", "Perfect Perspective, Chromakey, Filmic"},
      {"otisfx", "OtisFX", "FransBouma/OtisFX", "CinematicDOF, AdaptiveFog, Emphasize"},
      {"lumenite", "LumeniteFX", "lumenitefx/LumeniteFX", "Kernel, PocketMV, LSAO, LSGI, SSSR, TRAA, PocketAO, Anamorphic Bloom"},
      {"cshade", "CShade", "papadanku/CShade", "Bloom, AA, flujo óptico y más"},
      {"insane", "Insane-Shaders", "LordOfLunacy/Insane-Shaders", "Oilify, ReVeil, Halftone..."},
      {"dh", "DH", "AlucardDH/dh-reshade-shaders", "RTGI, UBR, color..."},
      /* (v1.18) MAKO's (see efectos_fuentes.cpp): optional, and in the panel they go apart and folded */
      {"mako", "MAKO", "eugeniosegala/MAKO", "Los efectos de su vkBasalt"},
  };
  return f;
}

namespace {
std::map<std::string, std::string> pares(const std::string &ruta) {
  std::map<std::string, std::string> v;
  std::string txt;
  if (!readSmallFile(ruta, txt)) return v;
  std::istringstream in(txt);
  std::string l;
  while (std::getline(in, l)) {
    const size_t ig = l.find('=');
    if (ig != std::string::npos) v[strTrim(l.substr(0, ig))] = strTrim(l.substr(ig + 1));
  }
  return v;
}
bool vivo(long pid, const char *palabra) {
  std::string cmd;
  return pid > 0 && ::kill((pid_t)pid, 0) == 0 && readSmallFile("/proc/" + std::to_string(pid) + "/cmdline", cmd) &&
         cmd.find(palabra) != std::string::npos;
}
}  // namespace

std::map<std::string, EstadoFuente> leerFuentes() {
  /* one line per source: id, new, changed, conflicts, total, bytes, time, error (separated by tabs) */
  std::map<std::string, EstadoFuente> m;
  std::ifstream f(rutaEstadoOdyssey("efectos-fuentes"));
  std::string l;
  while (std::getline(f, l)) {
    if (l.empty() || l[0] == '#') continue;
    std::vector<std::string> c;
    std::stringstream ss(l);
    std::string x;
    while (std::getline(ss, x, '\t')) c.push_back(x);
    if (c.size() < 7) continue;
    EstadoFuente e;
    e.comprobada = true;
    e.nuevos = std::atoi(c[1].c_str()), e.cambian = std::atoi(c[2].c_str()), e.conflictos = std::atoi(c[3].c_str());
    e.total = std::atoi(c[4].c_str()), e.bytes = std::atoll(c[5].c_str()), e.hora = std::atol(c[6].c_str());
    if (c.size() > 7) e.error = c[7];
    m[c[0]] = e;
  }
  return m;
}

long horaComprobacion() { return std::atol(pares(rutaEstadoOdyssey("efectos-comprobando"))["hora"].c_str()); }

bool comprobando() {
  const auto v = pares(rutaEstadoOdyssey("efectos-comprobando"));
  return v.count("estado") && v.at("estado") == "comprobando" && vivo(std::atol(v.count("pid") ? v.at("pid").c_str() : "0"), "efectos");
}

Bajada leerBajada() {
  Bajada b;
  auto v = pares(rutaEstadoOdyssey("efectos-bajada"));
  b.id = v["id"], b.hecho = std::atol(v["hecho"].c_str()), b.total = std::atol(v["total"].c_str()), b.hora = std::atol(v["hora"].c_str());
  if (v["estado"] == "bajando") {
    b.enMarcha = vivo(std::atol(v["pid"].c_str()), "efectos");
    if (!b.enMarcha) b.error = "cortada";
  } else if (v["estado"] == "lista") {
    b.lista = true;
  } else if (v["estado"] == "fallo") {
    b.error = v["error"].empty() ? std::string("fallo") : v["error"];
  }
  return b;
}

bool lanzarOrden(const std::vector<std::string> &args, std::string *err) {
  const std::string bin = rutaProgramaPrincipal();
  const std::string registro = rutaEstadoOdyssey("efectos-fuentes.log");
  const pid_t p = ::fork();
  if (p < 0) {
    if (err) *err = std::string("could not start SpatialHub: ") + std::strerror(errno);
    return false;
  }
  if (p == 0) {
    ::setsid();
    if (::fork() != 0) ::_exit(0);
    const int nulo = ::open("/dev/null", O_RDONLY);
    const int log = ::open(registro.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (nulo >= 0) ::dup2(nulo, 0);
    if (log >= 0) ::dup2(log, 1), ::dup2(log, 2);
    for (int fd = 3; fd < 1024; fd++) ::close(fd);
    std::vector<char *> av;
    av.push_back((char *)bin.c_str());
    av.push_back((char *)"effects");
    for (const std::string &a : args) av.push_back((char *)a.c_str());
    av.push_back(nullptr);
    ::execvp(bin.c_str(), av.data());
    ::_exit(127);
  }
  int st = 0;
  while (::waitpid(p, &st, 0) < 0 && errno == EINTR) {
  }
  return true;
}

}  // namespace efectos
