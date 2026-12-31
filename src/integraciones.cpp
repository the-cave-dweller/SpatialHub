/* integraciones.cpp — see integraciones.h */
#include "integraciones.h"
#include "steam_history.h"
#include "forge_presence.h"
#include "gpus.h"

#include "anticheat.h"
#include "game_command.h"
#include "paramspropios.h"
#include "mako.h"   /* (v1.18) MAKO_FG_HOST, the MAKO generator SpatialHub installs */
#include "neural_forge_ctl.h"   /* (2.6.25) what Neural Forge's installed layer can do with a second card */
#include "weft_profile.h"   /* (2.6.17) whether Weft is a game's generator */
#include "stores.h"   /* (1.98) the other stores' games */
#include "gamescope_device.h"   /* (3.5.2) a gamescope device chosen by hand */
#include "forge_sink_path.h"   /* (3.5.6) where the viewer takes Neural Forge's finished frames */
#include "lens_owner.h"   /* (3.6) whether Linux holds the lens board: without it no viewer takes Neural Forge's frames */
#include "cpu_placement.h"   /* (3.5.12) a chosen side of the CPU needs the wrapper */

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <fcntl.h>
#include <filesystem>
#include <iomanip>
#include <mutex>
#include <set>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include "ajuste.h"
#include "pantallas.h"
#include "util.h"

namespace integ {
namespace {

/* the variables with a switch of their own, in the order they go in the line */
struct Variable {
  const char *clave, *nombre;
};
const Variable kVariables[] = {{"odysseyvk", "ODYSSEYVK"},
                               {"mangohud", "MANGOHUD"},
                               {"vkdaedalus", "ENABLE_VKDAEDALUS"},
                               {"neural_forge", "NEURAL_FORGE_ENABLE"},
                               {"vkbasalt", "ENABLE_VKBASALT"},
                               {"mako", "ENABLE_MAKO"}};   /* (v1.18) MAKO's frame generation */

bool esAppid(const std::string &s) {
  return !s.empty() && s.size() < 12 && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c); });
}
bool esNumero(const std::string &s) { return esAppid(s) && s.size() < 6; }

std::string unir(const std::vector<std::string> &v) {
  std::string s;
  for (const std::string &x : v) {
    if (x.empty()) continue;
    if (!s.empty()) s += ' ';
    s += x;
  }
  return s;
}

/* «2048x1536» → 2048 and 1536 */
bool medida(const std::string &s, std::string &w, std::string &h) {
  const size_t x = s.find('x');
  if (x == std::string::npos) return false;
  w = s.substr(0, x), h = s.substr(x + 1);
  return esNumero(w) && esNumero(h);
}

/* a value the Steam line carries as it is or between double quotes */
bool sinComillas(const std::string &v) {
  if (v.empty()) return false;
  for (unsigned char c : v)
    if (!(std::isalnum(c) || std::strchr("._,+-/:@%=^~", c) || c >= 0x80)) return false;
  return true;
}
std::string citar(const std::string &v) {
  if (sinComillas(v)) return v;
  std::string s = "\"";
  for (char c : v) {
    if (c == '"' || c == '\\' || c == '$' || c == '`') s += '\\';
    s += c;
  }
  return s + "\"";
}

bool isGamescopeSyncVariable(const std::string &name, bool hdr) {
  if (hdr) return name == "__NV_DISABLE_EXPLICIT_SYNC";
  return name == "ENABLE_GAMESCOPE_WSI" || name == "DISABLE_GAMESCOPE_WSI";
}

/* (2.6.12) Inside gamescope the game goes through gamescope's WSI layer, with the NVIDIA driver's explicit sync off, when
   gamescope's HDR is on or Neural Forge is in the game. MEASURED on 4 Dec with NINJA GAIDEN 2 Black (gamescope 3.17.0,
   NVIDIA 620.85.02, Neural Forge with its model on the second card): presenting through gamescope's Xwayland
   (DISABLE_GAMESCOPE_WSI=1) the game drew 40-60 fps and the captured gamescope window got 2-3 new frames per second, with or
   without MAKO and with FIFO; without Neural Forge, 60 of 60; through the WSI layer with gamescope's HDR, 41 of 41 and 60 of 60.
   `hdr` is gamescope's HDR; the result says which sync variable applies (see isGamescopeSyncVariable).
   (2.6.17) And with Weft as the game's generator, which wants the capture whole; with MAKO's or Lossless Scaling's generation
   in the game, never: one rule for the line, the launcher and the menu (launch_decision.h) */
bool gamescopeWsiPath(bool hdr, bool neuralForge, launchdecision::Generator generator, bool lsfgVk) {
  launchdecision::Input in;
  in.generator = generator, in.hdrGamescope = hdr, in.neuralForge = neuralForge, in.insideGamescope = true, in.lsfgVk = lsfgVk;
  return launchdecision::wsiPath(in);
}
/* the generator a line was made for: `.generator`, which paraLinea leaves in what it gives (it is not a setting: it is not kept) */
launchdecision::Generator generatorIn(const Ajustes &a) {
  const auto it = a.find(kGeneratorKey);
  return it == a.end() ? launchdecision::Generator::None : launchdecision::generatorNamed(it->second);
}

bool outerSyncOverride(const std::string &outer, bool hdr) {
  std::vector<game_command::Word> words;
  if (outer.empty() || !game_command::split(outer, words)) return false;
  return std::any_of(words.begin(), words.end(), [&](const auto &word) {
    return game_command::isAssignment(word.value) && isGamescopeSyncVariable(word.value.substr(0, word.value.find('=')), hdr);
  });
}

/* ---- VDF (Steam's text files), with where each thing is so that it can be changed ---- */
struct NodoVdf {
  std::string clave;
  bool objeto = false;
  std::string valor;               /* without escapes */
  size_t keyStart = 0;
  size_t valIni = 0, valFin = 0;   /* the value between its quotes */
  size_t abre = 0, cierra = 0;     /* the braces */
  std::vector<NodoVdf> hijos;
  const NodoVdf *hijo(const std::string &k) const {
    for (const NodoVdf &h : hijos)
      if (strLower(h.clave) == strLower(k)) return &h;
    return nullptr;
  }
};

struct LectorVdf {
  const std::string &t;
  size_t i = 0;
  enum Tipo { Fin, Texto, Abre, Cierra };
  struct Ficha {
    Tipo tipo = Fin;
    std::string texto;
    size_t ini = 0, fin = 0;
  };
  explicit LectorVdf(const std::string &txt) : t(txt) {}
  Ficha siguiente() {
    for (;;) {
      while (i < t.size() && std::isspace((unsigned char)t[i])) i++;
      if (i + 1 < t.size() && t[i] == '/' && t[i + 1] == '/') {
        while (i < t.size() && t[i] != '\n') i++;
        continue;
      }
      break;
    }
    Ficha f;
    f.ini = i;
    if (i >= t.size()) return f;
    if (t[i] == '{' || t[i] == '}') {
      f.tipo = t[i] == '{' ? Abre : Cierra;
      f.fin = ++i;
      return f;
    }
    f.tipo = Texto;
    if (t[i] == '"') {
      i++;
      while (i < t.size() && t[i] != '"') {
        if (t[i] == '\\' && i + 1 < t.size()) {
          const char e = t[i + 1];
          f.texto += e == 'n' ? '\n' : (e == 't' ? '\t' : e);
          i += 2;
          continue;
        }
        f.texto += t[i++];
      }
      if (i < t.size()) i++;
    } else {
      while (i < t.size() && !std::isspace((unsigned char)t[i]) && t[i] != '{' && t[i] != '}' && t[i] != '"') f.texto += t[i++];
    }
    f.fin = i;
    return f;
  }
  /* an object's pairs, up to its closing brace (or the end) */
  bool objeto(NodoVdf &n, bool raiz, std::string *err) {
    for (;;) {
      Ficha k = siguiente();
      if (k.tipo == Fin) {
        if (raiz) return true;
        if (err) *err = "el fichero se corta a medio objeto";
        return false;
      }
      if (k.tipo == Cierra) {
        if (raiz) {
          if (err) *err = "una llave de cierre de mas";
          return false;
        }
        n.cierra = k.ini;
        return true;
      }
      if (k.tipo != Texto) {
        if (err) *err = "una llave donde iba una clave";
        return false;
      }
      NodoVdf h;
      h.clave = k.texto;
      h.keyStart = k.ini;
      Ficha v = siguiente();
      if (v.tipo == Abre) {
        h.objeto = true;
        h.abre = v.ini;
        if (!objeto(h, false, err)) return false;
      } else if (v.tipo == Texto) {
        h.valor = v.texto;
        h.valIni = v.ini, h.valFin = v.fin;
        /* a platform condition behind the value ([$WIN32]): skipped */
        const size_t guarda = i;
        Ficha c = siguiente();
        if (!(c.tipo == Texto && !c.texto.empty() && c.texto[0] == '[')) i = guarda;
      } else {
        if (err) *err = "una clave sin valor";
        return false;
      }
      n.hijos.push_back(std::move(h));
    }
  }
};

bool parsearVdf(const std::string &txt, NodoVdf &raiz, std::string *err) {
  raiz = NodoVdf{};
  raiz.objeto = true;
  LectorVdf l(txt);
  return l.objeto(raiz, true, err);
}

std::string escaparVdf(const std::string &s) {
  std::string o;
  for (char c : s) {
    if (c == '"' || c == '\\') o += '\\';
    o += c;
  }
  return o;
}

/* localconfig.vdf's apps object: UserLocalConfigStore → Software → Valve → Steam → apps */
const NodoVdf *appsDe(const NodoVdf &raiz) {
  const NodoVdf *n = raiz.hijo("UserLocalConfigStore");
  for (const char *k : {"Software", "Valve", "Steam", "apps"}) {
    if (!n) return nullptr;
    n = n->hijo(k);
  }
  return n && n->objeto ? n : nullptr;
}

/* (v1.34) what each game has besides its launch options: UserLocalConfigStore/apps */
const NodoVdf *ajustesDeApps(const NodoVdf &raiz) {
  const NodoVdf *n = raiz.hijo("UserLocalConfigStore");
  n = n ? n->hijo("apps") : nullptr;
  return n && n->objeto ? n : nullptr;
}
const NodoVdf *superposicionDe(const NodoVdf &raiz, const std::string &id) {
  const NodoVdf *as = ajustesDeApps(raiz);
  const NodoVdf *a = as ? as->hijo(id) : nullptr;
  const NodoVdf *o = a && a->objeto ? a->hijo("OverlayAppEnable") : nullptr;
  return o && !o->objeto ? o : nullptr;
}

/* the indentation of the line where `pos` is (the tabs at the beginning) */
std::string sangriaDe(const std::string &t, size_t pos) {
  size_t ini = t.rfind('\n', pos == 0 ? 0 : pos - 1);
  ini = ini == std::string::npos ? 0 : ini + 1;
  size_t k = ini;
  while (k < t.size() && (t[k] == '\t' || t[k] == ' ')) k++;
  return t.substr(ini, k - ini);
}
size_t inicioDeLinea(const std::string &t, size_t pos) {
  const size_t p = t.rfind('\n', pos == 0 ? 0 : pos - 1);
  return p == std::string::npos ? 0 : p + 1;
}

bool leerFichero(const std::string &ruta, std::string &txt, struct stat *sb = nullptr) {
  if (sb && ::stat(ruta.c_str(), sb) != 0) return false;
  return readSmallFile(ruta, txt);
}

/* writes apart and changes the file in one go, with the permissions it had */
bool escribirDeGolpe(const std::string &ruta, const std::string &txt, mode_t modo, std::string *err) {
  const std::string tmp = ruta + ".odysseyvk-nuevo";
  const int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, modo);
  if (fd < 0) {
    if (err) *err = tmp + ": " + std::strerror(errno);
    return false;
  }
  size_t hecho = 0;
  while (hecho < txt.size()) {
    const ssize_t n = ::write(fd, txt.data() + hecho, txt.size() - hecho);
    if (n <= 0) {
      if (err) *err = tmp + ": " + std::strerror(errno);
      ::close(fd);
      ::unlink(tmp.c_str());
      return false;
    }
    hecho += (size_t)n;
  }
  ::fchmod(fd, modo);
  ::fsync(fd);
  ::close(fd);
  if (::rename(tmp.c_str(), ruta.c_str()) != 0) {
    if (err) *err = ruta + ": " + std::strerror(errno);
    ::unlink(tmp.c_str());
    return false;
  }
  return true;
}

std::string rutaMarca() { return rutaEstadoOdyssey("integraciones-pendiente"); }

}  // namespace

/* ------------------------------------------------------------------------------------------------ */

const std::vector<std::string> &claves() {
  static const std::vector<std::string> k = {"odysseyvk", "mangohud",   "vkdaedalus", "neural_forge", "nf_offload", "nf_trial", "juego_tarjeta", "tarjeta_render", "vkbasalt", "mako",
                                             "otros",     "vkdaedalus_run", "comando", "gamescope",  "reescalado",
                                             "filtro",    "render",     "salida",     "escala",       "pantalla_completa",
                                             "cursor",    "gs_otros",   "opciones",   "hdr_gamescope", "hdr_juego",
                                             "fps",       "vrr",        "superposicion", "native",
                                             "efectos_juego",   /* (v1.27) gamescope's FPS limit and adaptive sync; (2.6.20) where the effects run */
                                             "cpu_cores"};      /* (3.5.12) the game's CPU cores on a CPU with two L3 sizes (cpu_placement.h) */
  return k;
}

const Ajustes &deFabrica() {
  /* (v1.16) ODYSSEYVK=1 was always on and then became an option again (Rodolfo: «stop putting the odyssey
     parameter by yourself, return it as an option»): by default, off */
  static const Ajustes a = {{"odysseyvk", "0"},       {"mangohud", "0"},        {"vkdaedalus", "0"},
                            /* (2.6.25) `nf_offload` comes as «auto» (Rodolfo: «que la automática sea la default»): the second
                               card named only where Neural Forge can compare the two (nfInput). A file that says 0 or 1 keeps
                               what it said */
                            {"neural_forge", "0"},    {"nf_offload", "auto"},   {"juego_tarjeta", ""},    {"tarjeta_render", ""},   {"vkbasalt", "0"},        {"mako", "0"},        {"otros", ""},
                            /* (2.6.25) with the second card named by hand (nf_offload = 1), Neural Forge's own trial of the
                               game's card: auto (its default) or off */
                            {"nf_trial", "auto"},
                            {"vkdaedalus_run", "0"},  {"comando", ""},          {"gamescope", "0"},
                            {"reescalado", "0"},      {"filtro", "fsr"},        {"render", "2048x1536"},
                            {"salida", "3840x2160"},  {"escala", "stretch"},    {"pantalla_completa", "1"},
                            {"cursor", "1"},          {"gs_otros", ""},         {"opciones", ""},
                            {"hdr_gamescope", "0"},   {"hdr_juego", "0"},   /* (v1.18) HDR: see linea() */
                            {"fps", "auto"},          {"vrr", "0"},
                            /* (v1.36) Steam's overlay, with gamescope: on by default (see superposicionApagada) */
                            {"superposicion", "1"},   {"native", "0"}, {".steam_outer", ""}, {".steam_env", ""},
                            /* (2.6.20) the ReShade effects: 0 in the viewer (the default), 1 inside the game (see effectsOf) */
                            {"efectos_juego", "0"},
                            /* (3.5.12) auto | cache | frequency | off: where `spatialhub game` pins the game (cpu_placement.h);
                               not part of the launch line */
                            {"cpu_cores", "auto"}};
  return a;
}

bool isNative(const Ajustes &a) {
  const auto is = [&](const char *k) {
    const auto it = a.find(k);
    return it != a.end() && it->second == "1";
  };
  const auto unset = [&](const char *k) {
    const auto it = a.find(k);
    return it != a.end() && strTrim(it->second).empty();
  };
  if (!is("gamescope") || is("reescalado")) return false;
  /* no size, scaler or upscaling among gamescope's own options either: at launch it would not be the monitor's (gsmode::lineOf) */
  const auto o = a.find("gs_otros");
  std::istringstream in(o == a.end() ? std::string() : o->second);
  std::string w, prev;
  while (in >> w) {
    const std::string k = w.substr(0, w.find('='));
    for (const char *s : {"-w", "-h", "-W", "-H", "-S", "-U", "-Y", "--nested-width", "--nested-height", "--output-width", "--output-height", "--scaler"})
      if (k == s) return false;
    if (prev == "-F" || prev == "--filter" || k == "--filter") {
      const std::string f = k == "--filter" ? w.substr(w.find('=') + 1) : w;
      if (f != "linear" && f != "nearest") return false;
    }
    prev = w;
  }
  if (is("native")) return true;
  /* what an earlier version left from a line without sizes: both empty */
  return unset("render") && unset("salida") && unset("escala");
}

bool esInterruptor(const std::string &c) {
  return c == "odysseyvk" || c == "mangohud" || c == "vkdaedalus" || c == "neural_forge" || c == "nf_offload" || c == "vkbasalt" || c == "mako" ||
         c == "vkdaedalus_run" || c == "gamescope" || c == "reescalado" || c == "pantalla_completa" || c == "cursor" ||
         c == "hdr_gamescope" || c == "hdr_juego" || c == "vrr" || c == "superposicion" || c == "native";
}

const std::vector<Resolucion> &resoluciones() {
  /* (v1.18) and 6K and 8K (Rodolfo: «para Gamescope tambien añade resolucion 6K y 8K, porque creo que llegamos hasta 4K»):
     as render they are supersampling (the game draws larger than the screen and gamescope brings it down); as output, for a
     screen that has them */
  static const std::vector<Resolucion> r = {{"HD", "1280x720"},   {"HD+", "1600x900"},  {"FHD", "1920x1080"},
                                            {"QXGA", "2048x1536"}, {"QHD", "2560x1440"}, {"4K", "3840x2160"},
                                            {"6K", "5760x3240"},   {"8K", "7680x4320"}};
  return r;
}

/* ---- integraciones.conf ---- */
std::string rutaConf() { return rutaConfigOdyssey("integraciones.conf"); }

Estado cargar() {
  Estado e;
  e.todos = deFabrica();
  std::string txt;
  if (!readSmallFile(rutaConf(), txt)) return e;
  std::string seccion;
  size_t p = 0;
  while (p < txt.size()) {
    size_t q = txt.find('\n', p);
    if (q == std::string::npos) q = txt.size();
    const std::string t = strTrim(txt.substr(p, q - p));
    p = q + 1;
    if (t.empty() || t[0] == '#') continue;
    if (t.front() == '[' && t.back() == ']') {
      seccion = strTrim(t.substr(1, t.size() - 2));
      continue;
    }
    const size_t ig = t.find('=');
    if (ig == std::string::npos) continue;
    const std::string k = strTrim(t.substr(0, ig)), v = strTrim(t.substr(ig + 1));
    if (seccion == "todos") {
      if (deFabrica().count(k)) e.todos[k] = v;
    } else if (esAppid(seccion) || stores::isOther(seccion)) {   /* (1.98) a game of another store: «[heroic:gog:1423049311]» */
      Juego &j = e.juegos[seccion];
      if (k == ".linea_steam") j.lineaSteam = v, j.visto = true;
      else if (k == ".written") j.written = v;
      else if (k == ".propia") j.propia = v == "1";
      else if (k == ".nf_exe") j.nfExe = v;
      else if (k == ".nf_gpu") j.nfGpu = v;
      else if (k == kEffectsViewerOnlyKey && (v == "0" || v == "1")) j.propios[k] = v;
      else if (k == ".nuevo") {   /* (v1.90) «1 gamemoderun» */
        const int kind = std::atoi(v.c_str());
        const size_t sp = v.find(' ');
        if (sp != std::string::npos && kind >= 0 && kind < ownlist::kKinds)
          j.offers.push_back({(ownlist::Kind)kind, strTrim(v.substr(sp + 1)), std::nullopt});
      } else if (k == ".steam_change") {
        std::istringstream in(v);
        int kind = -1;
        std::string piece, previous;
        if (in >> kind >> std::quoted(piece) >> std::quoted(previous) && kind >= 0 && kind < ownlist::kKinds) {
          const auto category = (ownlist::Kind)kind;
          if (ownlist::check(category, piece) == ownlist::kOk &&
              (previous.empty() || ownlist::check(category, previous) == ownlist::kOk))
            j.offers.push_back({category, std::move(piece), std::move(previous)});
        }
      }
      else if (deFabrica().count(k)) j.propios[k] = v;
    }
  }
  return e;
}

bool guardar(const Estado &e, std::string *err) {
  std::string t =
      "# SpatialHub · Integrations (the panel's tab): what goes in the Steam launch options.\n"
      "# [todos] holds for every game; each [appid] carries its own (what differs from [todos]) and, behind a dot, the\n"
      "# last thing seen in its Steam line. It can be edited by hand with the panel closed.\n\n[todos]\n";
  for (const std::string &k : claves()) {
    const auto it = e.todos.find(k);
    t += k + " = " + (it == e.todos.end() ? deFabrica().at(k) : it->second) + "\n";
  }
  for (const auto &[id, j] : e.juegos) {
    if (!j.visto && j.propios.empty() && j.written.empty()) continue;
    t += "\n[" + id + "]\n";
    for (const std::string &k : claves())
      if (const auto it = j.propios.find(k); it != j.propios.end()) t += k + " = " + it->second + "\n";
    if (const auto it = j.propios.find(kEffectsViewerOnlyKey); it != j.propios.end() && (it->second == "0" || it->second == "1"))
      t += it->first + " = " + it->second + "\n";
    for (const char *k : {".steam_outer", ".steam_env"})
      if (const auto it = j.propios.find(k); it != j.propios.end() && !it->second.empty()) t += std::string(k) + " = " + it->second + "\n";
    if (j.visto) t += ".linea_steam = " + j.lineaSteam + "\n";
    if (j.propia) t += ".propia = 1\n";
    if (!j.nfExe.empty()) t += ".nf_exe = " + j.nfExe + "\n";
    if (!j.nfGpu.empty()) t += ".nf_gpu = " + j.nfGpu + "\n";
    for (const SteamChange &o : j.offers) {
      if (o.previous && o.previous->find_first_of("\r\n") == std::string::npos && o.piece.find_first_of("\r\n") == std::string::npos) {
        std::ostringstream change;
        change << ".steam_change = " << o.kind << ' ' << std::quoted(o.piece) << ' ' << std::quoted(*o.previous) << '\n';
        t += change.str();
      } else {
        t += ".nuevo = " + std::to_string(o.kind) + " " + o.piece + "\n";
      }
    }
    if (!j.written.empty()) t += ".written = " + j.written + "\n";   /* (1.98) what was put in another store's file */
  }
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::path(rutaConf()).parent_path(), ec);
  return escribirDeGolpe(rutaConf(), t, 0644, err);
}

Ajustes efectivo(const Estado &e, const std::string &appid) {
  Ajustes a = deFabrica();
  for (const auto &[k, v] : e.todos) a[k] = v;
  if (!appid.empty())
    if (const auto it = e.juegos.find(appid); it != e.juegos.end()) {
      for (const auto &[k, v] : it->second.propios) a[k] = v;
      /* (v1.25) «Reescalar con: Nada» (or MAKO) in a game, with gamescope set in «todos» because of its upscaling: the game
         only said `reescalado = 0` and kept inheriting gamescope, so it opened inside gamescope at the render resolution
         and stretched without a filter (SEEN on 29 Nov in what was pending to be written: Cyberpunk, «lo suyo:
         reescalado=0», came out with `gamescope -w 2048 -h 1536 -W 3840 -H 2160 -S stretch`). The game that removes the
         upscaling and says nothing about gamescope goes without it; to have it without upscaling its switch is set in the
         game (fijar() notes it even if it matches everybody's) */
      const auto &pr = it->second.propios;
      const auto r = pr.find("reescalado");
      if (r != pr.end() && r->second == "0" && !pr.count("gamescope")) a["gamescope"] = "0";
      /* a size of the game's own rules over everybody's «at the monitor's» */
      if (!pr.count("native") && (pr.count("render") || pr.count("salida"))) a["native"] = "0";
    }
  /* (v1.18) Rodolfo: «los juegos con dlss que tienen anticheat deberían usar una alternativa para la profundidad y que no
     se detecte». In a game with anticheat our layer does not go in, however its switch is (everybody's or its own): its
     line comes out without ODYSSEYVK=1 (nor ODYSSEYVK_CONTAR_MAKO=1, which comes from it) and the depth is set by the
     network, from outside. What the user left on is kept as it is, in case the game loses the anticheat */
  // Apply the shield to the resolved copy only. Never overwrite the user's profile.
  if (effectsViewerOnly(e, appid)) {
    a[kEffectsViewerOnlyKey] = "1";
    for (const auto &v : kVariables) a[v.clave] = "0";
    a["efectos_juego"] = a["vkdaedalus_run"] = "0";
  } else if (a["odysseyvk"] == "1" && !sinCapa(appid).empty()) a["odysseyvk"] = "0";
  return a;
}

std::string sinCapa(const std::string &appid) { return appid.empty() ? std::string() : anticheat::deJuego(appid); }

bool gameLayerKey(const std::string &key) {
  for (const auto &v : kVariables) if (key == v.clave) return true;
  return key == "efectos_juego" || key == "vkdaedalus_run";
}

bool effectsViewerOnly(const Estado &e, const std::string &appid) {
  if (appid.empty()) return false;
  const auto game = e.juegos.find(appid);
  if (game != e.juegos.end()) {
    const auto choice = game->second.propios.find(kEffectsViewerOnlyKey);
    // Profiles may add protection. An old opt-out cannot undo a current detection.
    if (choice != game->second.propios.end() && choice->second == "1") return true;
  }
  return anticheat::listedByCatalog(appid) || !sinCapa(appid).empty();
}

bool managedEffectsConfig(const std::string &path) {
  if (!launchdecision::isEffectsLayerConfig(path)) return false;
  const auto owner = std::filesystem::path(path).parent_path().parent_path().parent_path().filename();
  return owner == "spatialhub" || owner == "odysseyvk";
}

launchdecision::Generator generatorOf(const Estado &e, const std::string &appid) {
  if (appid.empty()) return launchdecision::Generator::None;
  /* (2.7.5) a game with an executable and no Weft line of its own: Weft in x0; (3.0.12) whatever MAKO's profile says, or the games'
     default model (fg_defaults.h).
     One never seen running has no executable yet: its line is written as before, and the launcher, which finds the executable
     in the command, decides the game's environment at its first launch all the same */
  const std::string exe = mako::exeDeJuego(appid, exeDe(e, appid));
  if (exe.empty()) return launchdecision::Generator::None;
  const bool installed = mako::instalado();
  const mako::Perfil p = installed ? mako::leer(exe) : mako::Perfil{};
  const bool makoGenerates = installed && p.existe && p.puesta;
  return launchdecision::generatorOf(weftprofile::rules(weftprofile::of(exe)), installed, makoGenerates, p.modelo == "lossless-scaling");
}
launchdecision::Said wsiSaid(const Ajustes &a) {
  launchdecision::Said said = launchdecision::Said::Nothing;
  for (const char *key : {".steam_outer", "otros"}) {
    const auto it = a.find(key);
    std::vector<game_command::Word> words;
    if (it == a.end() || it->second.empty() || !game_command::split(it->second, words)) continue;
    for (const auto &w : words) {
      const size_t eq = w.value.find('=');
      if (game_command::isAssignment(w.value)) said = launchdecision::saidBy(said, w.value.substr(0, eq), w.value.substr(eq + 1));
    }
  }
  return said;
}
bool ownLsfgVk(const Ajustes &a) {
  for (const char *key : {".steam_outer", "otros"}) {
    const auto it = a.find(key);
    std::vector<game_command::Word> words;
    if (it == a.end() || it->second.empty() || !game_command::split(it->second, words)) continue;
    for (const auto &w : words) {
      const size_t eq = w.value.find('=');
      if (game_command::isAssignment(w.value) && launchdecision::enablesLsfgVk(w.value.substr(0, eq), w.value.substr(eq + 1))) return true;
    }
  }
  return false;
}
launchdecision::Input launchInput(const Ajustes &a, const std::string &appid, launchdecision::Generator generator) {
  const auto on = [&](const char *k) { const auto it = a.find(k); return it != a.end() && it->second == "1"; };
  launchdecision::Input in;
  const bool shield = on(kEffectsViewerOnlyKey);
  in.generator = shield && launchdecision::inGame(generator) ? launchdecision::Generator::None : generator;
  in.insideGamescope = on("gamescope");
  in.hdrGamescope = in.insideGamescope && on("hdr_gamescope");
  in.neuralForge = !shield && on("neural_forge") && forgepresence::available();
  in.anticheat = shield || !sinCapa(appid).empty();
  in.makoInstalled = !shield && mako::instalado();
  in.said = in.insideGamescope ? wsiSaid(a) : launchdecision::Said::Nothing;
  in.lsfgVk = !shield && ownLsfgVk(a);
  return in;
}
namespace {
/* (3.0.4) the decision a line's settings make about the game's own WSI words (launchdecision::wsiWordKept) */
struct WsiWords {
  launchdecision::Decision d;
  bool inside = false;
  bool kept(const std::string &name, const std::string &value) const {
    (void)value;
    return launchdecision::wsiWordKept(d, inside, name);
  }
};
WsiWords wsiWordsOf(const Ajustes &a) {
  const auto on = [&](const char *k) { const auto it = a.find(k); return it != a.end() && it->second == "1"; };
  launchdecision::Input in;
  in.generator = generatorIn(a), in.insideGamescope = on("gamescope"), in.hdrGamescope = in.insideGamescope && on("hdr_gamescope");
  in.neuralForge = on("neural_forge") && forgepresence::available(), in.makoInstalled = mako::instalado(), in.lsfgVk = ownLsfgVk(a);
  in.said = in.insideGamescope ? wsiSaid(a) : launchdecision::Said::Nothing;
  return WsiWords{launchdecision::decide(in), in.insideGamescope};
}
/* the assignment words of `text` that are left out of the launch (WsiWords::kept), as written */
std::vector<std::string> droppedWsiWords(const std::string &text, const WsiWords &rule) {
  std::vector<std::string> found;
  std::vector<game_command::Word> words;
  if (text.empty() || !game_command::split(text, words)) return found;
  for (const auto &w : words) {
    const size_t eq = w.value.find('=');
    if (game_command::isAssignment(w.value) && !rule.kept(w.value.substr(0, eq), w.value.substr(eq + 1)))
      found.push_back(text.substr(w.begin, w.end - w.begin));
  }
  return found;
}
/* `text` without them, the other words as they were written */
std::string withoutDroppedWsiWords(const std::string &text, const WsiWords &rule) {
  std::vector<game_command::Word> words;
  if (text.empty() || !game_command::split(text, words)) return text;
  std::vector<std::string> kept;
  bool dropped = false;
  for (const auto &w : words) {
    const size_t eq = w.value.find('=');
    if (game_command::isAssignment(w.value) && !rule.kept(w.value.substr(0, eq), w.value.substr(eq + 1))) dropped = true;
    else kept.push_back(text.substr(w.begin, w.end - w.begin));
  }
  return dropped ? unir(kept) : text;
}

// Only remove our environment assignments. A game's arguments and a user's layer config keep their original spelling.
bool stripManagedEffects(std::string &text, bool steamLine = false) {
  if (text.find("_CONFIG_FILE") == std::string::npos && text.find(launchdecision::kRenderEffectsPlan) == std::string::npos) return false;
  std::vector<game_command::Word> words;
  game_command::split(text, words);
  size_t end = words.size();
  if (steamLine) {
    const auto command = std::find_if(words.begin(), words.end(), [](const auto &w) { return w.value == "%command%"; });
    if (command == words.end()) return false;  // Without the placeholder Steam passes the line as game arguments.
    end = static_cast<size_t>(command - words.begin());
  }
  std::vector<size_t> drop;
  auto inspect = [&](size_t i) {
    const auto &word = words[i].value;
    const size_t eq = word.find('=');
    const auto key = word.substr(0, eq);
    if (key == launchdecision::kRenderEffectsPlan ||
        ((key == "VKDAEDALUS_CONFIG_FILE" || key == "VKBASALT_CONFIG_FILE") && managedEffectsConfig(word.substr(eq + 1))))
      drop.push_back(i);
  };
  auto prefix = [&](size_t i) {
    while (i < end && game_command::isAssignment(words[i].value)) inspect(i++);
    for (size_t at : game_command::readPrefix(words, i, end).assignments) inspect(at);
  };
  prefix(0);
  const size_t child = game_command::shellStart(text, words, end).child;
  if (child < end && game_command::programName(words[child]) == "gamescope") {
    size_t i = child + 1;
    while (i < end && words[i].value != "--") ++i;
    if (i < end) prefix(i + 1);
  }
  for (auto it = drop.rbegin(); it != drop.rend(); ++it) game_command::eraseWords(text, words, {*it, *it + 1});
  if (!drop.empty() && strTrim(text).empty()) text.clear();
  return !drop.empty();
}
}  // namespace
std::vector<std::string> ignoredWsiWords(const Ajustes &a) {
  const WsiWords rule = wsiWordsOf(a);
  std::vector<std::string> found;
  for (const char *key : {".steam_outer", "otros"})
    if (const auto it = a.find(key); it != a.end())
      for (std::string &w : droppedWsiWords(it->second, rule)) found.push_back(std::move(w));
  return found;
}
launchdecision::NfInput nfInput(const Ajustes &a, bool secondPresent, int placement) {
  const auto is = [&](const char *k, const char *v) { const auto it = a.find(k); return it != a.end() && it->second == v; };
  launchdecision::NfInput in;
  /* `nf_offload`: 0 and 1 are what they always were (the game's card; the second one named, whatever the layer). Anything
     else, «auto» and a file that says nothing among them, is Automatic */
  in.mode = !is("neural_forge", "1") || is("nf_offload", "0") || !forgepresence::available() ? launchdecision::NfMode::GameCard
            : !is("nf_offload", "1") ? launchdecision::NfMode::Auto
            : secondPresent ? launchdecision::NfMode::SecondShows : launchdecision::NfMode::RoundTrip;
  in.keepOnSecond = is("nf_trial", "off");
  in.placement = launchdecision::nfPlacement(placement);
  in.layer = neuralForgeLayer();
  in.insideGamescope = is("gamescope", "1");
  return in;
}
/* (2.6.17) ENABLE_MAKO as launch_decision.h says: without gamescope, set, unless Weft generates this game's frames; with
   gamescope, generating or asleep in x0 only where the game goes through Xwayland, and never with the WSI layer */
Ajustes paraLinea(const Estado &e, const std::string &appid) {
  Ajustes a = efectivo(e, appid);
  const auto input = launchInput(a, appid, generatorOf(e, appid));
  // Keep the user's saved layer and card choice. Only the launch copy is filtered.
  if (!input.neuralForge && a["neural_forge"] == "1") a["neural_forge"] = a["nf_offload"] = "0";
  a["mako"] = launchdecision::decide(input).makoLoaded ? "1" : "0";
  a[kGeneratorKey] = launchdecision::name(input.generator);
  if (effectsViewerOnly(e, appid)) {
    bool suppressed = a["efectos_juego"] == "1";
    a["efectos_juego"] = "0";
    for (const char *key : {"otros", ".steam_outer", "comando"})
      if (auto it = a.find(key); it != a.end() && stripManagedEffects(it->second)) suppressed = true;
    if (suppressed) {
      static std::mutex mutex;
      static std::set<std::string> told;
      std::lock_guard<std::mutex> lock(mutex);
      if (told.insert(appid).second)
        std::fprintf(stderr, "[launch] Game %s: the effects shield keeps SpatialHub ReShade effects in the viewer\n", appid.c_str());
    }
  }
  addEffectsKeys(a, appid);
  /* (2.6.32) what of the game's own is left out of its line (recipe), said once per game and process */
  if (const std::vector<std::string> ignored = ignoredWsiWords(a); !ignored.empty()) {
    static std::mutex m;
    static std::set<std::string> told;
    std::lock_guard<std::mutex> lock(m);
    if (told.insert(appid).second)
      std::fprintf(stderr, "[launch] Game %s: %s left out of its launch line: gamescope's WSI variables only go with MAKO or lsfg-vk generating in the game\n",
                   appid.empty() ? "(everybody's)" : appid.c_str(), unir(ignored).c_str());
  }
  return a;
}

std::string rutaCapaEfectos(const std::string &appid) {
  return rutaConfigOdyssey("effects") + "/layer/" + (appid.empty() ? std::string("all") : appid) + ".conf";
}
launchdecision::EffectsDecision effectsOf(const Ajustes &a) {
  const auto on = [&](const char *k) { const auto it = a.find(k); return it != a.end() && it->second == "1"; };
  launchdecision::EffectsInput in;
  in.inGame = on("efectos_juego");
  // A disabled effect or an already resolved recipe needs no filesystem probes.
  if (!in.inGame) return launchdecision::effectsLayer(in);
  in.daedalusOn = on("vkdaedalus");
  in.daedalusRun = on("vkdaedalus_run");
  in.basaltOn = on("vkbasalt");
  if (const auto it = a.find(kEffectsLayerKey); it != a.end()) {   /* decided already (paraLinea, or a test) */
    const launchdecision::EffectsLayer chosen = launchdecision::effectsLayerNamed(it->second);
    in.daedalusInstalled = chosen == launchdecision::EffectsLayer::VkDaedalus;
    in.basaltInstalled = chosen == launchdecision::EffectsLayer::VkBasalt;
    if (chosen == launchdecision::EffectsLayer::VkDaedalus) in.basaltOn = false;
  } else {
    in.daedalusInstalled = instalado("vkdaedalus");
    in.basaltInstalled = instalado("vkbasalt");
  }
  return launchdecision::effectsLayer(in);
}
void addEffectsKeys(Ajustes &a, const std::string &appid) {
  a.erase(kEffectsLayerKey);
  a[kEffectsLayerKey] = launchdecision::name(effectsOf(a).layer);
  a[kEffectsConfigKey] = rutaCapaEfectos(appid);
}

void fijar(Estado &e, const std::string &appid, const std::string &clave, const std::string &valor) {
  if (clave == kEffectsViewerOnlyKey) {
    if (appid.empty()) return;
    if (valor == "0" || valor == "1") e.juegos[appid].propios[clave] = valor;
    else if (valor.empty() || valor == "auto") {
      const auto game = e.juegos.find(appid);
      if (game != e.juegos.end()) game->second.propios.erase(clave);
    }
    return;
  }
  auto pon = [&](const std::string &k, const std::string &v) {
    if (appid.empty()) {
      e.todos[k] = v;
      return;
    }
    Juego &j = e.juegos[appid];
    const auto t = e.todos.find(k);
    if ((t != e.todos.end() ? t->second : deFabrica().at(k)) == v) j.propios.erase(k);
    else j.propios[k] = v;
  };
  pon(clave, valor);
  /* (v1.25) gamescope set by hand in a game that does not upscale: it is noted even if it matches everybody's (see
     efectivo()) */
  if (clave == "gamescope" && valor == "1" && !appid.empty()) {
    Juego &j = e.juegos[appid];
    if (const auto r = j.propios.find("reescalado"); r != j.propios.end() && r->second == "0") j.propios["gamescope"] = "1";
  }
  if (valor == "1")
    if (const char *otra = excluyente(clave); otra[0]) pon(otra, "0");   /* one or the other */
  if (clave == "reescalado" && valor == "1") pon("gamescope", "1"), pon("native", "0");
  if (clave == "native" && valor == "1") {
    pon("gamescope", "1"), pon("reescalado", "0"), pon("superposicion", "1");
    if (!appid.empty() && e.juegos[appid].propios.count("reescalado")) e.juegos[appid].propios["gamescope"] = "1";   /* see efectivo() */
    if (!appid.empty() && (e.juegos[appid].propios.count("render") || e.juegos[appid].propios.count("salida"))) e.juegos[appid].propios["native"] = "1";
  }
  /* a size, chosen: not the monitor's any more */
  if (clave == "render" || clave == "salida") pon("native", "0");
  /* (v1.36) Rodolfo: «en las opciones del hub, si se usa gamescope y se ocupa eso, siempre que se encienda junto» */
  if ((clave == "gamescope" || clave == "reescalado") && valor == "1") pon("superposicion", "1");
  if (clave == "gamescope" && valor == "0") pon("reescalado", "0"), pon("native", "0");
  if (clave == "nf_offload" && valor == "1") pon("neural_forge", "1");   /* (v1.18) the offloading is Neural Forge's */
  /* (2.6.25) a second card named by hand leaves with Neural Forge, as since 1.18. Automatic is nothing to undo: it stays */
  if (clave == "neural_forge" && valor == "0" && efectivo(e, appid)["nf_offload"] == "1") pon("nf_offload", "0");
}

void comoTodos(Estado &e, const std::string &appid) {
  Juego &j = e.juegos[appid];
  // The effects menu and the cover's shield own these choices across integration resets.
  Ajustes kept;
  for (const char *key : {"efectos_juego", kEffectsViewerOnlyKey})
    if (const auto it = j.propios.find(key); it != j.propios.end()) kept.insert(*it);
  j.propios = std::move(kept);
  j.propia = false;
}

/* ---- the line ---- */
/* (v1.27) the gamescope options written by hand, without `--framerate-limit N` (see linea()) */
static std::string sinLimiteDeGamescope(const std::string &otros) {
  if (otros.find("--framerate-limit") == std::string::npos) return otros;
  std::vector<game_command::Word> words;
  if (!game_command::split(otros, words)) return otros;
  std::vector<std::string> kept;
  for (size_t i = 0; i < words.size(); ++i) {
    const auto &word = words[i];
    if (word.value == "--framerate-limit") ++i;
    else if (word.value.rfind("--framerate-limit=", 0) != 0) kept.push_back(otros.substr(word.begin, word.end - word.begin));
  }
  return unir(kept);
}

// Keep the original quoting and spacing of custom commands around any managed wrappers.
static std::string customCommands(const std::string &line, const std::vector<game_command::Word> &words,
                                  size_t first, size_t end, const game_command::Prefix &prefix) {
  if (first == end) return {};
  const size_t offset = words[first].begin;
  std::string custom = line.substr(offset, words[end - 1].end - offset);
  for (auto it = prefix.wrappers.rbegin(); it != prefix.wrappers.rend(); ++it)
    if (it->first >= first) game_command::eraseWords(custom, words, *it, offset);
  return strTrim(custom);
}

namespace {
/* (2.6.25) the card a line with those settings names for Neural Forge's model (the one its line brought, else secundariaNf's),
   or empty: the model stays on the game's card (launch_decision.h, nfSecondCard) */
std::string secondCardFor(const Ajustes &a, const std::string &nfGpu) {
  const auto requested = a.find("nf_offload");
  if (requested == a.end() || requested->second != "1" || !launchdecision::nfSecondCard(nfInput(a)).offloadGpu) return {};
  if (!strTrim(nfGpu).empty()) return strTrim(nfGpu);
  Secundaria s;
  return secundariaNf(s, renderCard(a)) ? s.valor() : std::string();
}
}  // namespace

/* (3.5.12) a side of the CPU chosen by hand (cpu_cores cache or frequency) is applied by `spatialhub game`, and only on a CPU with
   two L3 sizes; the topology is read once. (3.6.2) And only while serve.conf turns CPU placement on: off, the wrapper would
   place nothing */
static bool cpuCoresNeedWrapper(const std::string &cores) {
  static const bool split = cpuplace::readTopology().split();
  return split && (cores == "cache" || cores == "frequency") && cpuplace::placementOn(ajuste::leerServeConf());
}

Recipe recipe(const Ajustes &a, const std::string &nfExe, const std::string &nfGpu, bool makoEscala) {
  // Some stores call recipe directly, without going through paraLinea.
  auto si = [&](const char *k) {
    const auto it = a.find(k);
    return it != a.end() && it->second == "1" && (std::strcmp(k, "neural_forge") != 0 || forgepresence::available());
  };
  auto val = [&](const char *k) -> std::string {
    const auto it = a.find(k);
    return it == a.end() ? std::string() : strTrim(it->second);
  };
  Recipe r;
  r.steamOuter = val(".steam_outer");
  r.steamEnv = val(".steam_env");
  std::vector<std::string> &partes = r.gsArgs;   /* (1.98) gamescope's arguments, without its name or the «--» */
  const bool gs = si("gamescope"), native = isNative(a);
  r.gamescope = gs;
  /* (v1.18) HDR (Rodolfo: «añade el poder activar y apagar hdr con un boton, detecta en automatico si activas el de
     gamescope o el del juego de acuerdo a lo que aplique, y que tambien se pueda desactivar o activar individualmente»).
     Two settings, `hdr_gamescope` and `hdr_juego`; the panel's button sets or removes both, and here what applies comes out:
       - gamescope's, only inside gamescope: `--hdr-enabled`. Its help says: «needs Gamescope WSI layer enabled
         for support from clients», so then the game does NOT carry DISABLE_GAMESCOPE_WSI=1 and, instead, carries
         __NV_DISABLE_EXPLICIT_SYNC=1 (see below, where they are set): it is valid with MAKO and with any filter;
       - the game's: PROTON_ENABLE_HDR=1 (GE-Proton11's `proton` sets DXVK_HDR=1 with it) and DXVK_HDR=1 for the Protons
         that do not know it. Outside gamescope, besides, PROTON_ENABLE_WAYLAND=1: over X11 (Xwayland) there is no HDR, the
         game has to go over Wayland.
     What «Otros parametros» already says about those variables rules */
  const bool hdrGs = gs && si("hdr_gamescope");
  /* (v1.25) GAMESCOPE AND MAKO. Rodolfo, with Raji and Harold Halibut blank inside gamescope: «si algo se abre con
     gamescope debes desactivar el enable mako en ese juego», «el parametro, de hecho escondelo», «el toggle debe depender
     del que incluye gamescope o sin escalar» (the «Reescalar con» selector: Nada, Gamescope, MAKO), «cualquier cosa que
     tenga conflictos entre si debe desactivar a la otra, y viceversa» and, in the end, «con gamescope solo sirve el framegen
     de mako creo, pero no el upscale».
     The log (22:03, Raji; the Steam line was the earlier one, without DISABLE_GAMESCOPE_WSI=1, with the «pending» mark
     since 17:55): inside gamescope 3.17.0, with its WSI layer, MAKO 5.0.0 and Neural Forge, the game created and destroyed
     its swapchain every 70 ms («[Gamescope WSI] Created swapchain», «MAKO Renderer: upstream presentation fence observed»,
     «Destroying swapchain») without presenting: gamescope's window gave 3 frames in 4 s and none more. And Raji had its
     frame generation off: MAKO was there without being needed.
     What is left:
       - ENABLE_MAKO is no longer decided by its switch (the panel does not show it): `paraLinea` decides it. Without
         gamescope it is set; with gamescope, only in the game that has its frame generation on (which does work there);
       - MAKO's upscaling never goes with gamescope: no more gamescope at the output resolution with MAKO upscaling inside
         (ODYSSEYVK_RENDER). Choosing one in the panel removes the other, both ways;
       - and `spatialhub game` applies it on launching too, as the lines are only written with Steam closed */
  const bool ataMako = false;
  (void)makoEscala;
  if (gs) {
    std::string w, h;
    /* (v1.18) with MAKO's upscaling the game opens at the output resolution: the one that upscales is MAKO
       (integraciones.h) */
    /* (1.98) each piece is also kept apart, for the stores with a gamescope of their own (tiendas.h) */
    if (native) {
      /* the monitor's, without a size in the line: see isNative */
    } else {
      if (ataMako && medida(val("salida"), w, h)) {
        partes.insert(partes.end(), {"-w", w, "-h", h});
        r.render = w + "x" + h;
      } else if (medida(val("render"), w, h)) {
        partes.insert(partes.end(), {"-w", w, "-h", h});
        r.render = w + "x" + h;
      }
      if (medida(val("salida"), w, h)) {
        partes.insert(partes.end(), {"-W", w, "-H", h});
        r.output = w + "x" + h;
      }
      if (!val("escala").empty()) {
        partes.insert(partes.end(), {"-S", val("escala")});
        r.scale = val("escala");
      }
    }
    if (si("reescalado")) {
      r.filter = val("filtro").empty() ? std::string("fsr") : val("filtro");
      partes.insert(partes.end(), {"-F", r.filter});
    }
    if (hdrGs) partes.push_back("--hdr-enabled"), r.hdr = true;
    if (si("pantalla_completa")) partes.push_back("-f"), r.fullscreen = true;
    if (si("cursor")) partes.push_back("--force-grab-cursor"), r.cursor = true;
    /* (v1.27) adaptive sync: gamescope follows it only if the outer compositor has it at that moment */
    if (si("vrr") && val("gs_otros").find("--adaptive-sync") == std::string::npos) partes.push_back("--adaptive-sync"), r.vrr = true;
    /* (v1.27) `--framerate-limit` never comes out in the line: MEASURED on 29 Nov, it does not limit the game (it goes
       without gamescope's WSI layer) and the limit that counts is the layer's (ODYSSEYVK_FPS, below). One written by hand
       is removed */
    if (const std::string go = sinLimiteDeGamescope(val("gs_otros")); !go.empty()) partes.push_back(go), r.gsOther = go;
    /* (3.0) a game drawn on a card that is not the monitor's («Tarjeta de render»): gamescope on that same card. The game's
       swapchain images are made on the game's card and gamescope composites from them; two NVIDIA cards cannot import each
       other's memory (MEASURED on 6 Dec 2026, the plugin's tests/offload_bench: the RTX 5080 refuses a dma-buf of the RTX
       4090's own memory), so gamescope on the monitor's card would add a copy through the computer's memory per frame of the
       GAME, on top of the one its own window makes to the monitor's card. On the game's card only that one is left, once */
    if (const std::string pj = renderCard(a); !pj.empty() && pj != pciJuego())
      for (const TarjetaJuego &tj : tarjetasParaJuego())
        if (tj.pci == pj && !tj.ids.empty() && val("gs_otros").find("--prefer-vk-device") == std::string::npos) {
          r.gamescopeRenderDevice = tj.ids;
          partes.insert(partes.end(), {"--prefer-vk-device", tj.ids});
          break;
        }
  }
  std::vector<std::string> &vars = r.vars;
  if (ataMako) vars.push_back("ODYSSEYVK_RENDER=" + val("render"));
  /* (2.6.20) the effects inside the game: their layer, turned on where its switch is (or here, if nothing else turns it on), with
     SpatialHub's config next to it (launch_decision.h, effectsLayer). Without either layer installed, nothing goes in */
  const launchdecision::EffectsDecision effects = effectsOf(a);
  const std::string effectsConfig = val(kEffectsConfigKey).empty() ? rutaCapaEfectos(std::string()) : val(kEffectsConfigKey);
  const char *effectsKey = effects.layer == launchdecision::EffectsLayer::VkDaedalus ? "vkdaedalus"
                         : effects.layer == launchdecision::EffectsLayer::VkBasalt ? "vkbasalt" : "";
  bool effectsPut = false;
  for (const Variable &v : kVariables) {
    const bool forEffects = effectsKey[0] && std::strcmp(v.clave, effectsKey) == 0;
    if (!si(v.clave) && !(forEffects && effects.addEnable)) continue;
    vars.push_back(std::string(v.nombre) + "=1");
    if (forEffects) vars.push_back(std::string(launchdecision::configVariable(effects.layer)) + "=" + citar(effectsConfig)), effectsPut = true;
    if (std::strcmp(v.clave, "neural_forge") == 0 && !strTrim(nfExe).empty())
      vars.push_back("NEURAL_FORGE_TARGET_EXE=" + citar(strTrim(nfExe)));
    /* (v1.18) the MAKO generator SpatialHub installed (MAKO only looks for its own next to its library: see mako.h), unless
       the game already brings one of its own in the other variables: that one rules */
    if (std::strcmp(v.clave, "mako") == 0 && val("otros").find("MAKO_FG_HOST=") == std::string::npos)
      if (const std::string h = mako::hostParaJuegos(); !h.empty()) vars.push_back("MAKO_FG_HOST=" + citar(h));
    /* (v1.18) with SpatialHub's layer and MAKO, the meta-layer that counts the generated frames (the layer on top of MAKO
       and its counter below: see the counter in capa/spatialhub_layer.cpp) */
    /* (v1.18) But not with Neural Forge (Rodolfo: «layering issues it seems, please help me fix»). MEASURED on 27 Nov
       inside Stray's Steam container: the loader puts the implicit layers in the order it finds them (00 SpatialHub's, 01
       the counter's meta-layer, 02 Neural Forge... 10 MAKO), and the first is the nearest to the game. Without the counter:
       game → SpatialHub → Neural Forge → MAKO, and Neural Forge only sees the real frames. With the counter, the meta-layer
       (01) brings MAKO above Neural Forge, which would then run its model on each generated frame, double or triple the
       work on the same card. Without the counter, the box splits the FPS with the multiplier */
    if (std::strcmp(v.clave, "mako") == 0 && si("odysseyvk") && !si("neural_forge")) vars.push_back("ODYSSEYVK_CONTAR_MAKO=1");
    /* (v1.18) where MAKO rules, lsfg-vk's layer (Linux's Lossless Scaling) off, as GOverlay does: see
       mako::lsfgVkInstalado. Only if it is installed, and unless the game already says so in the other variables */
    if (std::strcmp(v.clave, "mako") == 0 && val("otros").find("DISABLE_LSFGVK=") == std::string::npos && mako::lsfgVkInstalado())
      vars.push_back("DISABLE_LSFGVK=1");
    /* (v1.18) Neural Forge's model on the second card: the one its line brought or secundariaNf's */
    /* (2.6.25) and, with it, its trial of the game's card off when the model is to stay there (launch_decision.h,
       nfSecondCard). Whether that card also shows the frame is a setting of Neural Forge's own, not of the line */
    if (const std::string g = std::strcmp(v.clave, "neural_forge") == 0 ? secondCardFor(a, nfGpu) : std::string(); !g.empty()) {
      vars.push_back("NEURAL_FORGE_OFFLOAD_GPU=" + citar(g));
      if (launchdecision::nfSecondCard(nfInput(a)).trialOff) vars.push_back("NEURAL_FORGE_OFFLOAD_TRIAL=off");
    }
  }
  /* vkdaedalus-run turns vkDaedalus on by itself: only its config goes */
  if (effects.layer != launchdecision::EffectsLayer::None && !effectsPut)
    vars.push_back(std::string(launchdecision::configVariable(effects.layer)) + "=" + citar(effectsConfig));
  /* (v1.27) the game's FPS limit: SpatialHub's layer applies it inside the game, on top of MAKO and gamescope (limitarFps in
     capa/spatialhub_layer.cpp), so it only comes out with ODYSSEYVK=1 */
  /* «pantalla»: synchronised with the screen it runs on (ODYSSEYVK_FIFO=1: the layer forces FIFO presentation, which is one
     frame per refresh of THAT screen, without having to know its figure); a number: the same and, besides, that limit; «0»
     (no limit): ODYSSEYVK_FIFO=0, stated, so that it is not confused with «auto», which is the default and puts nothing in
     the line (`spatialhub game` decides it on launching, according to the screen the game goes to) */
  if (si("odysseyvk") && (val("fps") == "pantalla" || std::atoi(val("fps").c_str()) >= 10)) {
    vars.push_back("ODYSSEYVK_FIFO=1");
    if (std::atoi(val("fps").c_str()) >= 10) vars.push_back("ODYSSEYVK_FPS=" + std::to_string(std::atoi(val("fps").c_str())));
  } else if (si("odysseyvk") && val("fps") == "0") {
    vars.push_back("ODYSSEYVK_FIFO=0");
  }
  /* (v1.18) inside gamescope the game goes without gamescope's WSI layer. At first it was only with MAKO (Rodolfo: «se
     rompio stray», «prioriza que se mantenga corriendo gamescope a menos que no haya otra»). MEASURED on 27 and 28 Nov with
     Stray (gamescope 3.17.0, MAKO 5.0.0): with both, when MAKO opens its generator gamescope says «timeline:
     SyncobjFdToHandle failed» and «vkImportSemaphoreFdKHR failed» and crashes in its xwm thread (gamescope + 0x1462d5),
     four out of four, 14 s after launching the game. The same order with DISABLE_GAMESCOPE_WSI=1 (MAKO announces it:
     «gamescope_wsi=isolated»): 50 s inside gamescope at 160 fps, with MAKO open and the 3D on top. Again on 29 Nov: 75 s
     with it, a crash after 13 s without it. The game then presents through gamescope's Xwayland.
     And since 29 Nov, with gamescope always (Rodolfo: «Esa linea prevendria errores en varios juegos no?, mejor hazla
     default»). MEASURED that day: the same crash, without MAKO, with `vkcube` inside gamescope with -F fsr or -F nis (four
     out of four; with the variable, none of six). With Raji (Proton, DXVK) gamescope held without it with FSR, NIS and
     linear, and with it too: it is not known beforehand which game crashes, and with it none has.
     If the other variables already say something about that layer (ENABLE_GAMESCOPE_WSI=1, DISABLE_GAMESCOPE_WSI=0), that
     rules. With gamescope's HDR, which needs that layer, what is removed is the crash's cause (Rodolfo: «halla la forma de
     que el boton active y desactive sin importar el escalador en uso, o la falta de el»): the NVIDIA driver's explicit sync
     between the game and gamescope («wlserver: Using explicit sync when available», and the error is a `timeline` one).
     MEASURED on 29 Nov (NVIDIA 620.73, gamescope 3.17.0) with __NV_DISABLE_EXPLICIT_SYNC=1 in the game and the WSI layer
     on: `vkcube` with -F fsr and -F nis, three out of three hold (without it, an instant crash); Stray with MAKO, -F fsr
     and --hdr-enabled, 80 s without an error, with MAKO generating in HDR10 («gamescope_wsi=allowed; hdr_exposure=allowed»,
     «encoding=hdr10-pq-packed»), where without it it crashed after 13 s. The variable is the NVIDIA driver's: the others do
     not look at it */
  std::string otherVars = val("otros");
  const bool wsiGs = gs && gamescopeWsiPath(hdrGs, si("neural_forge"), generatorIn(a), ownLsfgVk(a));
  /* (2.6.32) with Weft or Neural Forge, the game's own way to Xwayland is left out of the line (launch_decision.h, decide):
     there gamescope stops handing frames over while the mouse moves. What is kept in «Otros parámetros» is not touched.
     (3.0.4) Every one of the game's own WSI variables that does not apply (launchdecision::wsiWordKept): they only go where
     MAKO or lsfg-vk generates in the game, and ENABLE_GAMESCOPE_WSI never outside gamescope */
  if (const WsiWords rule = wsiWordsOf(a); !ignoredWsiWords(a).empty()) {
    otherVars = withoutDroppedWsiWords(otherVars, rule);
    r.steamOuter = withoutDroppedWsiWords(r.steamOuter, rule);
  }
  bool syncOverride = gs && outerSyncOverride(r.steamOuter, wsiGs);
  std::vector<game_command::Word> extra;
  if (game_command::split(otherVars, extra)) {
    for (const auto &p : extra) {
      if (!game_command::isAssignment(p.value)) break;
      if (isGamescopeSyncVariable(p.value.substr(0, p.value.find('=')), wsiGs)) syncOverride = true;
      // Older imports already kept these words, including quotes around their names.
      if (r.steamEnv.empty() && !game_command::shellAssignment(otherVars, p)) r.steamEnv = "env";
    }
  }
  if (gs && !syncOverride) vars.push_back(wsiGs ? "__NV_DISABLE_EXPLICIT_SYNC=1" : "DISABLE_GAMESCOPE_WSI=1");
  if (si("hdr_juego")) {
    auto falta = [&](const char *n) { return (" " + val("otros")).find(std::string(" ") + n + "=") == std::string::npos; };
    if (!gs && falta("PROTON_ENABLE_WAYLAND")) vars.push_back("PROTON_ENABLE_WAYLAND=1");
    if (falta("PROTON_ENABLE_HDR")) vars.push_back("PROTON_ENABLE_HDR=1");
    if (falta("DXVK_HDR")) vars.push_back("DXVK_HDR=1");
  }
  /* (2.6.12) the game always on the card that shows the image, the current monitor's (pciJuego): only when that is not
     the default one does the line say so (Rodolfo: «si el actual si sale a la segunda gpu, entonces si ofrece la opcion»). A saved `juego_tarjeta` with another card is no longer applied */
  /* (2.6.20) unless a card to draw on was chosen (`tarjeta_render`, the Offload section's «Tarjeta de render» or the game's
     own): then that one, and the card that shows the game is left for the viewer (renderCard). The `juego_tarjeta` of
     before 2.6.12 stays unapplied: nothing kept from then moves a game by itself */
  if (const std::string pj = renderCard(a); !pj.empty())
    for (const TarjetaJuego &tj : tarjetasParaJuego())
      if (tj.pci == pj && !tj.predeterminada) {
        if (!tj.filtro.empty()) {
          vars.push_back("DXVK_FILTER_DEVICE_NAME=" + citar(tj.filtro));
          vars.push_back("VKD3D_FILTER_DEVICE_NAME=" + citar(tj.filtro));
        }
        vars.push_back("MESA_VK_DEVICE_SELECT=" + tj.ids);
      }
  if (!otherVars.empty()) vars.push_back(otherVars);
  std::vector<std::string> &delante = r.front;
  /* With Neural Forge, the wrapper can retry a game without it after a driver failure. */
  /* (v1.25) and with MAKO installed: ENABLE_MAKO is set or removed there on launching (frame generation is turned on and
     off in its menu, and this line is only written with Steam closed) */
  /* (2.6.17) and with Weft, whose game is launched without MAKO and through gamescope's layer whatever this line said when
     it was written */
  /* (2.6.20) and with the effects in the game: the wrapper writes their config at each launch and follows a choice made after the
     line was written */
  /* (3.5.12) and with a side of the CPU chosen for the game: only the wrapper pins it */
  r.gameWrapper = si("neural_forge") || mako::instalado() || native || generatorIn(a) == launchdecision::Generator::Weft ||
                  effects.layer != launchdecision::EffectsLayer::None || cpuCoresNeedWrapper(val("cpu_cores"));
  if (r.gameWrapper) delante.push_back(game_command::kSavedInvocation);
  if (si("vkdaedalus_run")) delante.push_back("vkdaedalus-run");
  std::string custom = val("comando");
  if (!custom.empty()) {
    // Older imports could store the managed wrapper in the custom command field.
    std::vector<game_command::Word> words;
    if (game_command::split(custom, words))
      custom = customCommands(custom, words, 0, words.size(), game_command::readPrefix(words, 0, words.size()));
    if (!custom.empty()) delante.push_back(custom);
  }
  r.options = val("opciones");
  return r;
}

static std::string steamLine(const Recipe &r) {
  if (r.empty()) return "";
  /* Rodolfo's format: «gamescope ... -- env (los parametros) (un comando) %command% (un flag)» */
  std::vector<std::string> partes;
  if (!r.steamOuter.empty()) partes.push_back(r.steamOuter);
  if (r.gamescope) {
    partes.push_back("gamescope");
    partes.insert(partes.end(), r.gsArgs.begin(), r.gsArgs.end());
    partes.push_back("--");
  }
  // Keep outer and child assignments distinct across a Gamescope off/on cycle.
  if ((!r.vars.empty() && (r.gamescope || !r.steamEnv.empty())) || (!r.gamescope && !r.steamOuter.empty()))
    partes.push_back(r.steamEnv.empty() ? "env" : r.steamEnv);
  partes.insert(partes.end(), r.vars.begin(), r.vars.end());
  partes.insert(partes.end(), r.front.begin(), r.front.end());
  partes.push_back("%command%");
  if (!r.options.empty()) partes.push_back(r.options);
  return unir(partes);
}

std::string linea(const Ajustes &a, const std::string &nfExe, const std::string &nfGpu, bool makoEscala) {
  return steamLine(recipe(a, nfExe, nfGpu, makoEscala));
}

static bool readSteamLine(const std::string &lin, Leida &l, bool splitOuter, launchdecision::Generator generator) {
  l = Leida{};
  std::vector<game_command::Word> t;
  if (!game_command::split(lin, t)) return false;
  Ajustes &a = l.ajustes;
  for (const Variable &v : kVariables) a[v.clave] = "0";
  a["nf_offload"] = "0", a["juego_tarjeta"] = "";
  a["otros"] = "", a["vkdaedalus_run"] = "0", a["comando"] = "", a["gamescope"] = "0", a["opciones"] = "";
  a[".steam_outer"] = "", a[".steam_env"] = "";
  a["hdr_juego"] = "0";   /* (v1.18) not gamescope's: outside gamescope the line says nothing about it */
  a["efectos_juego"] = "0";   /* (2.6.20) */
  if (t.empty()) return true;
  auto crudoDe = [&](const game_command::Word &p) { return lin.substr(p.begin, p.end - p.begin); };
  auto crudo = [&](size_t de, size_t a0) {
    return de >= a0 ? std::string() : strTrim(lin.substr(t[de].begin, t[a0 - 1].end - t[de].begin));
  };
  long cmd = -1;
  for (size_t i = 0; i < t.size(); i++) {
    if (t[i].value.find("%command%") == std::string::npos) continue;
    if (cmd >= 0 || t[i].value != "%command%" || crudoDe(t[i]) != "%command%") return false;
    cmd = (long)i;
  }
  if (cmd < 0) {
    /* without %command%, Steam puts the game in front: all of it is game options */
    a["opciones"] = strTrim(lin);
    return true;
  }
  const size_t c = (size_t)cmd;
  a["opciones"] = crudo(c + 1, t.size());
  size_t i = 0;
  a["fps"] = "auto";    /* (v1.27) with nothing in the line saying so, the default */
  bool gsHdr = false;   /* (v1.18) gamescope brings --hdr-enabled */
  const auto start = game_command::shellStart(lin, t, c);
  const auto child = start.child < c ? game_command::programName(t[start.child]) : std::string_view{};
  if (splitOuter) {
    if (child == "gamescope" || child == "env") i = start.child;
    else if (start.executable < c && game_command::programName(t[start.executable]) == "env") i = start.executable;
  }
  a[".steam_outer"] = crudo(0, i);
  if (i < c && game_command::programName(t[i]) == "gamescope") {
    a["gamescope"] = "1", a["reescalado"] = "0", a["pantalla_completa"] = "0", a["cursor"] = "0";
    std::string w, h, W, H, escala, filtro;
    std::vector<std::string> otros;
    bool fin = false;
    gsHdr = false;
    ++i;
    while (i < c) {
      const std::string &x = t[i].value;
      if (x == "--") {
        l.gamescopeSeparator = t[i].begin;
        fin = true;
        i++;
        break;
      }
      auto conValor = [&](const char *corta, const char *larga, std::string &dest) {
        if (x == corta || x == larga) {
          if (i + 1 < c && t[i + 1].value != "--") {
            dest = t[i + 1].value;
            i += 2;
            return true;
          }
          return false;
        }
        const std::string pre = std::string(larga) + "=";
        if (x.rfind(pre, 0) == 0) {
          dest = x.substr(pre.size());
          i++;
          return true;
        }
        return false;
      };
      if (conValor("-w", "--nested-width", w) || conValor("-h", "--nested-height", h) ||
          conValor("-W", "--output-width", W) || conValor("-H", "--output-height", H) ||
          conValor("-S", "--scaler", escala) || conValor("-F", "--filter", filtro))
        continue;
      if (x == "-f" || x == "--fullscreen") a["pantalla_completa"] = "1";
      else if (x == "--force-grab-cursor") a["cursor"] = "1";
      else if (x == "--hdr-enabled") gsHdr = true;   /* (v1.18) */
      else if (x == "--adaptive-sync") a["vrr"] = "1";   /* (v1.27) */
      else if (x == "--framerate-limit" && i + 1 < c && t[i + 1].value != "--") {   /* (v1.27) it becomes the layer's limit */
        if (std::atoi(t[i + 1].value.c_str()) >= 10) a["fps"] = std::to_string(std::atoi(t[i + 1].value.c_str()));
        i++;
      }
      else if (x == "--prefer-vk-device" && i + 1 < c && t[i + 1].value != "--") {
        l.gamescopeHasDevice = true;
        i++;
      } else if (x.rfind("--prefer-vk-device=", 0) == 0) l.gamescopeHasDevice = true;
      else if (x == "-U") filtro = "fsr";   /* those from before -F */
      else if (x == "-Y") filtro = "nis";
      else otros.push_back(crudoDe(t[i]));
      i++;
    }
    if (!fin) return false;   /* without `--` it is not known where the game starts */
    auto par = [&](const std::string &x, const std::string &y, const char *cx, const char *cy, const char *clave) {
      if (esNumero(x) && esNumero(y)) {
        a[clave] = x + "x" + y;
        return;
      }
      a[clave] = "";
      if (!x.empty()) otros.push_back(std::string(cx) + " " + citar(x));
      if (!y.empty()) otros.push_back(std::string(cy) + " " + citar(y));
    };
    /* no size and nothing to upscale with: the monitor's. What the sizes were is not decided by this line */
    const bool native = (w + h + W + H + escala).empty() && filtro != "fsr" && filtro != "nis" && filtro != "sgsr" && filtro != "pixel";
    a["native"] = native ? "1" : "0";
    if (!native) {
      par(w, h, "-w", "-h", "render");
      par(W, H, "-W", "-H", "salida");
      a["escala"] = escala;
    }
    if (filtro == "fsr" || filtro == "nis") a["reescalado"] = "1", a["filtro"] = filtro;
    else if (!filtro.empty()) otros.push_back("-F " + citar(filtro));
    a["gs_otros"] = unir(otros);
  }
  /* what is in front of the game: [env] VARIABLES... [command...] */
  size_t r = i;
  const bool explicitEnv = r < c && game_command::programName(t[r]) == "env";
  const size_t envWord = r;
  if (explicitEnv) {
    r++;
    if (r < c && t[r].value == "--") ++r;
    else if (r < c && !t[r].value.empty() && t[r].value[0] == '-') return false;   /* env -u ...: not modelled */
  }
  std::vector<std::string> otrosVars;
  std::string exe, gpu, host;
  std::string trialOff;   /* (2.6.25) NEURAL_FORGE_OFFLOAD_TRIAL=off as the line wrote it */
  bool contar = false, sinWsi = false, sinLsfgVk = false;
  launchdecision::EffectsLayer effectsIn = launchdecision::EffectsLayer::None;   /* (2.6.20) our config, for that layer */
  bool hdrVar = false, dxvkHdr = false, wayland = false;   /* (v1.18) those of the game's HDR: shared out at the end */
  bool sinSync = false;   /* (v1.18) __NV_DISABLE_EXPLICIT_SYNC=1: with gamescope's HDR or Neural Forge (2.6.12) */
  /* which sync variables the line names: which one rules is known at the end, with Neural Forge (gamescopeWsiPath) */
  bool namesWsiSync = false, namesNvSync = false;
  const size_t firstVar = r;
  for (; r < c && game_command::isAssignment(t[r].value); r++) {
    if (!game_command::shellAssignment(lin, t[r])) {
      if (!explicitEnv) return false;
      if (splitOuter) a[".steam_env"] = crudo(envWord, firstVar);
    }
    const std::string &x = t[r].value;
    const size_t ig = x.find('=');
    const std::string nombre = x.substr(0, ig), valor = x.substr(ig + 1);
    if (isGamescopeSyncVariable(nombre, false)) namesWsiSync = true;
    if (isGamescopeSyncVariable(nombre, true)) namesNvSync = true;
    bool nuestra = false;
    for (const Variable &v : kVariables)
      if (nombre == v.nombre && valor == "1" && a[v.clave] == "0") {
        a[v.clave] = "1";
        nuestra = true;
        break;
      }
    for (const launchdecision::EffectsLayer layer : {launchdecision::EffectsLayer::VkDaedalus, launchdecision::EffectsLayer::VkBasalt})
      if (!nuestra && effectsIn == launchdecision::EffectsLayer::None && nombre == launchdecision::configVariable(layer) &&
          managedEffectsConfig(valor))
        effectsIn = layer, nuestra = true;
    if (!nuestra && nombre == "NEURAL_FORGE_TARGET_EXE" && exe.empty()) {
      exe = valor;
      nuestra = true;
    }
    if (!nuestra && nombre == "NEURAL_FORGE_OFFLOAD_GPU" && gpu.empty() && !valor.empty()) {   /* (v1.18) */
      gpu = valor;
      nuestra = true;
    }
    /* (2.6.25) its trial, off: ours when it goes with the card (below). «on» is a test's, and stays with the others */
    if (!nuestra && nombre == "NEURAL_FORGE_OFFLOAD_TRIAL" && trialOff.empty() && launchdecision::nfTrialOff(valor)) {
      trialOff = crudoDe(t[r]);
      nuestra = true;
    }
    if (!nuestra && nombre == "ODYSSEYVK_FPS" && std::atoi(valor.c_str()) >= 10) {   /* (v1.27) */
      a["fps"] = std::to_string(std::atoi(valor.c_str()));
      nuestra = true;
    }
    if (!nuestra && nombre == "ODYSSEYVK_FIFO" && (valor == "1" || valor == "0")) {   /* (v1.27) alone: «pantalla», or no limit */
      if (std::atoi(a["fps"].c_str()) < 10) a["fps"] = valor == "1" ? "pantalla" : "0";
      nuestra = true;
    }
    if (!nuestra && nombre == "ODYSSEYVK_CONTAR_MAKO" && valor == "1" && !contar) {   /* (v1.18) */
      contar = true;
      nuestra = true;
    }
    if (!nuestra && nombre == "DISABLE_GAMESCOPE_WSI" && valor == "1" && !sinWsi) {   /* (v1.18) */
      sinWsi = true;
      nuestra = true;
    }
    if (!nuestra && nombre == "DISABLE_LSFGVK" && valor == "1" && !sinLsfgVk) {   /* (v1.18) */
      sinLsfgVk = true;
      nuestra = true;
    }
    if (!nuestra && valor == "1" && nombre == "PROTON_ENABLE_HDR" && !hdrVar) hdrVar = nuestra = true;   /* (v1.18) */
    if (!nuestra && valor == "1" && nombre == "DXVK_HDR" && !dxvkHdr) dxvkHdr = nuestra = true;
    if (!nuestra && valor == "1" && nombre == "PROTON_ENABLE_WAYLAND" && !wayland) wayland = nuestra = true;
    if (!nuestra && valor == "1" && nombre == "__NV_DISABLE_EXPLICIT_SYNC" && !sinSync) sinSync = nuestra = true;
    if (!nuestra && nombre == "MAKO_FG_HOST" && host.empty() && !valor.empty()) {   /* (v1.18) */
      host = valor;
      nuestra = true;
    }
    /* (v1.18) the game's card: only if it names one of ours (and the same one in all three) */
    if (!nuestra && (nombre == "DXVK_FILTER_DEVICE_NAME" || nombre == "VKD3D_FILTER_DEVICE_NAME" || nombre == "MESA_VK_DEVICE_SELECT"))
      for (const TarjetaJuego &tj : tarjetasParaJuego()) {
        const bool es = nombre == "MESA_VK_DEVICE_SELECT" ? strLower(valor) == tj.ids : (!tj.filtro.empty() && valor == tj.filtro);
        if (es && (a["juego_tarjeta"].empty() || a["juego_tarjeta"] == tj.pci)) {
          a["juego_tarjeta"] = tj.pci;
          nuestra = true;
        }
      }
    if (!nuestra) otrosVars.push_back(crudoDe(t[r]));
  }
  /* (v1.18) ODYSSEYVK_RENDER=AxB with gamescope: the render resolution (gamescope goes to the output one and MAKO upscales) */
  for (size_t k = 0; k < otrosVars.size(); k++) {
    std::string mw, mh;
    if (otrosVars[k].rfind("ODYSSEYVK_RENDER=", 0) != 0 || a["gamescope"] != "1" || !medida(otrosVars[k].substr(17), mw, mh)) continue;
    a["render"] = otrosVars[k].substr(17);
    l.makoRender = true;
    otrosVars.erase(otrosVars.begin() + (long)k);
    break;
  }
  /* (2.6.20) SpatialHub's effects config: the effects go in the game. Its layer's enable variable goes with it, so it is not
     taken for that layer's own switch (with the switch on as well, the line is the same) */
  if (effectsIn != launchdecision::EffectsLayer::None) {
    a["efectos_juego"] = "1";
    a[effectsIn == launchdecision::EffectsLayer::VkDaedalus ? "vkdaedalus" : "vkbasalt"] = "0";
  }
  /* NEURAL_FORGE_TARGET_EXE without NEURAL_FORGE_ENABLE=1 is not ours: it stays with the others */
  if (!exe.empty() && a["neural_forge"] != "1") otrosVars.push_back("NEURAL_FORGE_TARGET_EXE=" + citar(exe)), exe.clear();
  l.nfExe = exe;
  /* (v1.18) and the offloading: Neural Forge's only with NEURAL_FORGE_ENABLE=1. secundariaNf's card is not kept (empty =
     ours, which is looked at again); another one set by hand (a number, «same») is: it is not stepped on */
  if (!gpu.empty() && a["neural_forge"] != "1") otrosVars.push_back("NEURAL_FORGE_OFFLOAD_GPU=" + citar(gpu)), gpu.clear();
  if (!gpu.empty()) {
    a["nf_offload"] = "1";
    Secundaria s;
    if (!(secundariaNf(s, a["juego_tarjeta"]) && strLower(gpu) == strLower(s.valor()))) l.nfGpu = gpu;
    /* (2.6.25) with the card, the line also says whether Neural Forge may try the game's own; without it, nothing */
    a["nf_trial"] = trialOff.empty() ? "auto" : "off";
  } else if (!trialOff.empty()) {
    otrosVars.push_back(trialOff);
  }
  /* (v1.18) MAKO_FG_HOST is ours only if it leads to our generator and goes with ENABLE_MAKO=1 (it comes from there:
     linea() sets it while installed). Another one set by hand stays with the others and is not stepped on */
  if (!host.empty() && (a["mako"] != "1" || host != mako::carpetaGenerador() + "/mako-fg-host"))
    otrosVars.push_back("MAKO_FG_HOST=" + citar(host));
  /* ODYSSEYVK_CONTAR_MAKO=1 comes from ODYSSEYVK=1 with ENABLE_MAKO=1 (and without Neural Forge): without both, it stays
     with the others. With both and Neural Forge it is removed: SpatialHub put it before Neural Forge's rule */
  if (contar && (a["mako"] != "1" || a["odysseyvk"] != "1")) otrosVars.push_back("ODYSSEYVK_CONTAR_MAKO=1");
  /* (v1.18) DISABLE_LSFGVK=1 comes from ENABLE_MAKO=1 with lsfg-vk installed: without MAKO (or without lsfg-vk: the user
     put it), it stays with the others */
  if (sinLsfgVk && (a["mako"] != "1" || !mako::lsfgVkInstalado())) otrosVars.push_back("DISABLE_LSFGVK=1");
  /* (v1.18) DISABLE_GAMESCOPE_WSI=1 comes from gamescope (linea() sets it; before 29 Nov, only with ENABLE_MAKO=1): without
     gamescope, it stays with the others. And the line that carries gamescope without it is the one that may crash:
     `faltaWsi`, so that it is rewritten */
  const bool enGamescope = a["gamescope"] == "1";
  /* (v1.18) HDR. The game's is seen in any line: it is PROTON_ENABLE_HDR=1, and with it DXVK_HDR=1 and, outside gamescope,
     PROTON_ENABLE_WAYLAND=1 are ours (on their own, they stay with the others). Gamescope's is only seen inside gamescope:
     outside, nothing is said about it and it stays as it was. With it goes __NV_DISABLE_EXPLICIT_SYNC=1 instead of
     DISABLE_GAMESCOPE_WSI=1 (see linea()): the one that does not apply stays with the others, and the line with gamescope
     that does not carry its own is the one that may crash (`faltaWsi`) */
  a["hdr_juego"] = hdrVar ? "1" : "0";
  if (dxvkHdr && !hdrVar) otrosVars.push_back("DXVK_HDR=1");
  if (wayland && !(hdrVar && !enGamescope)) otrosVars.push_back("PROTON_ENABLE_WAYLAND=1");
  if (enGamescope) a["hdr_gamescope"] = gsHdr ? "1" : "0";
  /* as in linea(): with gamescope's HDR, Neural Forge or Weft it goes with the WSI layer; with MAKO generating, never */
  const bool wsiGs = enGamescope && gamescopeWsiPath(gsHdr, a["neural_forge"] == "1", generator, ownLsfgVk(Ajustes{{"otros", unir(otrosVars)}}));
  const bool syncOverride = wsiGs ? namesNvSync : namesWsiSync;
  if (sinWsi && (!enGamescope || wsiGs)) otrosVars.push_back("DISABLE_GAMESCOPE_WSI=1");
  if (sinSync && !wsiGs) otrosVars.push_back("__NV_DISABLE_EXPLICIT_SYNC=1");
  l.faltaWsi = enGamescope && !syncOverride && !outerSyncOverride(a[".steam_outer"], wsiGs);
  a["otros"] = unir(otrosVars);
  /* (2.6.32) a line that still carries the game's own way to Xwayland where Weft or Neural Forge overrule it: it is kept as the
     user's, and the line is written again without it. (3.0.4) Any WSI variable that does not apply (ignoredWsiWords), with or
     without gamescope: NINJA GAIDEN 2 Black's line outside gamescope still carried ENABLE_GAMESCOPE_WSI=1 */
  if (!l.faltaWsi) {
    Ajustes chk = a;
    chk[kGeneratorKey] = launchdecision::name(generator);
    if (!ignoredWsiWords(chk).empty()) l.faltaWsi = true;
  }
  if (!enGamescope || explicitEnv || r == i) l.commandOffset = t[r].begin;
  const auto prefix = game_command::readPrefix(t, r, c);
  l.wrapped = !prefix.wrappers.empty();
  if (l.wrapped) {
    const auto outer = prefix.wrappers.front();
    if (outer.first == r && outer.end == r + 3 && crudoDe(t[r + 2]) == "--")
      l.oldSeparatorCommand = crudo(r + 2, c);
    // Current means exactly the generated `spatialhub game`, without the separator an earlier importer kept.
    const bool compatible = game_command::isCurrentWrapper(t[outer.first].value, t[outer.first + 1].value) && outer.end == outer.first + 2;
    if (!compatible || prefix.wrappers.size() > 1) {
      l.migratedLine = lin;
      for (size_t n = prefix.wrappers.size(); n > 1; --n) game_command::eraseWords(l.migratedLine, t, prefix.wrappers[n - 1]);
      l.migratedLine.replace(t[outer.first].begin, t[outer.end - 1].end - t[outer.first].begin, game_command::kSavedInvocation);
    }
    for (const auto &wrapper : prefix.wrappers)
      if (wrapper.first == r) r = wrapper.end;
  }
  if (r < c && game_command::programName(t[r]) == "vkdaedalus-run") {
    a["vkdaedalus_run"] = "1";
    ++r;
  }
  a["comando"] = customCommands(lin, t, r, c, prefix);
  return true;
}

bool leerLinea(const std::string &lin, Leida &l, launchdecision::Generator generator) { return readSteamLine(lin, l, true, generator); }

/* ---- Steam ---- */
std::string raizSteam() {
  if (const char *r = std::getenv("ODYSSEYVK_STEAM_RAIZ")) return r;   /* for the tests */
  const char *home = std::getenv("HOME");
  if (!home) return {};
  for (const char *rel : {"/.local/share/Steam", "/.steam/steam", "/.var/app/com.valvesoftware.Steam/.local/share/Steam"}) {
    const std::string b = std::string(home) + rel;
    std::error_code ec;
    if (std::filesystem::is_directory(b + "/userdata", ec) || std::filesystem::is_directory(b + "/steamapps", ec)) return b;
  }
  return {};
}

namespace {
std::string buscarLocalconfig(const std::string &raiz);
/* a file's date and size, to see whether it changed ("" if it is not there) */
std::string sello(const std::string &ruta) {
  struct stat sb {};
  if (ruta.empty() || ::stat(ruta.c_str(), &sb) != 0) return "-";
  return std::to_string((long long)sb.st_mtim.tv_sec) + "." + std::to_string((long)sb.st_mtim.tv_nsec) + ":" +
         std::to_string((long long)sb.st_size);
}
}  // namespace

std::string rutaLocalconfig() {
  if (const char *r = std::getenv("ODYSSEYVK_STEAM_LOCALCONFIG")) return r;   /* for the tests */
  const std::string raiz = raizSteam();
  if (raiz.empty()) return {};
  /* last time's while loginusers.vdf stays the same (looked at every two seconds with the panel open) */
  static thread_local std::string clave, ruta;  // Independent UI, catalogue and artwork readers.
  const std::string c = raiz + "|" + sello(raiz + "/config/loginusers.vdf");
  if (c != clave || !fileExists(ruta)) clave = c, ruta = buscarLocalconfig(raiz);
  return ruta;
}

namespace {
std::string buscarLocalconfig(const std::string &raiz) {
  /* the last used account: MostRecent = 1, or the automatic login's, or the one with the newest timestamp */
  std::string txt;
  NodoVdf n;
  if (readSmallFile(raiz + "/config/loginusers.vdf", txt) && parsearVdf(txt, n, nullptr)) {
    if (const NodoVdf *us = n.hijo("users")) {
      std::string mejor;
      long long marcaMejor = -1;
      int puntos = -1;
      for (const NodoVdf &u : us->hijos) {
        if (!u.objeto || u.clave.size() < 16 ||
            !std::all_of(u.clave.begin(), u.clave.end(), [](unsigned char ch) { return std::isdigit(ch); }))
          continue;
        auto val = [&](const char *k) {
          const NodoVdf *h = u.hijo(k);
          return h ? h->valor : std::string();
        };
        const int p = val("MostRecent") == "1" ? 2 : (val("AutoLogin") == "1" || val("AllowAutoLogin") == "1" ? 1 : 0);
        const long long m = std::atoll((val("Timestamp").empty() ? val("timestamp") : val("Timestamp")).c_str());
        if (p > puntos || (p == puntos && m > marcaMejor)) mejor = u.clave, puntos = p, marcaMejor = m;
      }
      if (!mejor.empty()) {
        const unsigned long long id64 = std::strtoull(mejor.c_str(), nullptr, 10);
        if (id64 > 76561197960265728ULL) {
          const std::string r = raiz + "/userdata/" + std::to_string(id64 - 76561197960265728ULL) + "/config/localconfig.vdf";
          if (fileExists(r)) return r;
        }
      }
    }
  }
  std::string mejor;
  long long marca = -1;
  std::error_code ec;
  for (const auto &d : std::filesystem::directory_iterator(raiz + "/userdata", ec)) {
    const std::string r = d.path().string() + "/config/localconfig.vdf";
    struct stat sb {};
    if (::stat(r.c_str(), &sb) == 0 && (long long)sb.st_mtime > marca) mejor = r, marca = (long long)sb.st_mtime;
  }
  return mejor;
}

/* process `pid` is this user's Steam */
bool esSteam(long pid) {
  if (pid <= 0) return false;
  const std::string base = "/proc/" + std::to_string(pid);
  struct stat sb {};
  if (::stat(base.c_str(), &sb) != 0 || sb.st_uid != ::getuid()) return false;
  std::string comm;
  if (!readSmallFile(base + "/comm", comm)) return false;
  comm = strTrim(comm);
  return comm == "steam" || comm == "steamwebhelper";
}

/* a Steam of this user in the whole /proc (some 600 processes): for when there is no steam.pid and before writing */
bool recorrerProc(long *pid) {
  DIR *d = ::opendir("/proc");
  if (!d) return false;
  bool hay = false;
  while (dirent *e = ::readdir(d)) {
    if (!std::isdigit((unsigned char)e->d_name[0])) continue;
    const long p = std::atol(e->d_name);
    if (esSteam(p)) {
      if (pid) *pid = p;
      hay = true;
      break;
    }
  }
  ::closedir(d);
  return hay;
}

/* before writing, the whole look: steam.pid might lie */
bool steamAbiertoSeguro() {
  if (std::getenv("ODYSSEYVK_STEAM_ABIERTO")) return steamAbierto();
  return steamAbierto() || recorrerProc(nullptr);
}
}  // namespace

bool steamCerradoDeVerdad() { return !steamAbiertoSeguro(); }

int runningEffectsInGame(const std::string &appid) {
  if (!esAppid(appid)) return -1;
  DIR *d = ::opendir("/proc");
  if (!d) return -1;
  int found = -1;
  const std::string tag = "SteamAppId=" + appid;
  while (dirent *de = ::readdir(d)) {
    if (!std::isdigit((unsigned char)de->d_name[0])) continue;
    const std::string base = std::string("/proc/") + de->d_name;
    struct stat sb {};
    if (::stat(base.c_str(), &sb) != 0 || sb.st_uid != ::getuid()) continue;
    std::string comm, env;
    if (!readSmallFile(base + "/comm", comm)) continue;
    comm = strTrim(comm);
    if (comm == "odysseyvk" || comm == "spatialhub") continue;   /* the wrapper keeps the line's environment, not the game's */
    if (!readSmallFile(base + "/environ", env) || env.find(tag + '\0') == std::string::npos) continue;
    std::map<std::string, std::string> vars;
    for (size_t i = 0; i < env.size();) {
      const size_t f = std::min(env.find('\0', i), env.size());
      const size_t eq = env.find('=', i);
      if (eq < f) vars[env.substr(i, eq - i)] = env.substr(eq + 1, f - eq - 1);
      i = f + 1;
    }
    if (vars["SteamAppId"] != appid) continue;
    found = launchdecision::launched(vars).effectsInGame ? 1 : 0;
    if (found == 1) break;
  }
  ::closedir(d);
  return found;
}

namespace {
long g_steamSeen = 0;   /* the Steam process steamAbierto() saw last, while it is still there */
}

long steamPid() { return steamAbierto() ? g_steamSeen : 0; }

bool steamAbierto() {
  if (const char *f = std::getenv("ODYSSEYVK_STEAM_ABIERTO")) return f[0] == '1';   /* for the tests */
  /* the last one seen, if it is still there: one look */
  long &visto = g_steamSeen;
  if (esSteam(visto)) return true;
  visto = 0;
  /* the one in ~/.steam/steam.pid, which Steam writes on starting: if that one is gone, Steam is closed (it is what
     steam.sh looks at). In Flatpak the number is its sandbox's, so there it is no use and /proc is walked */
  const std::string raiz = raizSteam();
  const char *home = std::getenv("HOME");
  if (home && raiz.find("/.var/app/") == std::string::npos) {
    std::string t;
    if (readSmallFile(std::string(home) + "/.steam/steam.pid", t)) {
      const long pid = std::atol(strTrim(t).c_str());
      if (esSteam(pid)) visto = pid;
      return visto != 0;
    }
  }
  return recorrerProc(&visto);
}

std::map<std::string, std::string> steamPlayHistory() {
  const auto account = rutaLocalconfig();
  std::string text;
  NodoVdf root;
  if (account.empty() || !readSmallFile(account, text) || !parsearVdf(text, root, nullptr)) return {};
  const auto *apps = appsDe(root);
  if (!apps) return {};
  std::set<std::string> played;
  for (const auto &app : apps->hijos) {
    if (!app.objeto || app.clave.empty() || app.clave.size()>10 || app.clave.find_first_not_of("0123456789") != std::string::npos) continue;
    for (const auto key : {"LastPlayed", "Playtime"}) {
      const auto *v = app.hijo(key);
      if (v && v->valor.find_first_not_of("0123456789")==std::string::npos && v->valor.find_first_not_of("0")!=std::string::npos)
        played.insert(app.clave);
    }
  }
  if (played.empty()) return {};
  const auto dir = raizSteam()+"/appcache/appinfo/";
  steamhistory::Names result;
  for (unsigned i=0; i<256; ++i) {
    char file[32];
    std::snprintf(file,sizeof(file),"appinfo_%02x.vdf",i);
    std::error_code ec;
    if (std::filesystem::file_size(dir+file,ec) > 8*1024*1024 || ec) continue;
    if (readSmallFile(dir+file,text)) steamhistory::readShard(text,played,result);
  }
  return result;
}

bool leerSteam(std::map<std::string, std::string> &opciones, std::string *err) {
  opciones.clear();
  const std::string ruta = rutaLocalconfig();
  std::string txt;
  if (ruta.empty() || !readSmallFile(ruta, txt)) {
    if (err) *err = "no encontré el localconfig.vdf de Steam";
    return false;
  }
  NodoVdf raiz;
  std::string e;
  if (!parsearVdf(txt, raiz, &e)) {
    if (err) *err = ruta + ": " + e;
    return false;
  }
  const NodoVdf *apps = appsDe(raiz);
  if (!apps) return true;   /* no options for anybody yet */
  for (const NodoVdf &a : apps->hijos)
    if (a.objeto)
      if (const NodoVdf *lo = a.hijo("LaunchOptions"); lo && !lo->objeto) opciones[a.clave] = lo->valor;
  return true;
}

namespace {
// Serialize Hub writers across reads, backups, the final rename and Guide state updates.
class LocalconfigLock {
public:
  explicit LocalconfigLock(std::string *err) {
    const std::string dir = rutaEstadoOdyssey("steam");
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    fd = ::open(dir.c_str(), O_DIRECTORY | O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
      int result;
      do { result = ::flock(fd, LOCK_EX); } while (result < 0 && errno == EINTR);
      if (result == 0) return;
      ::close(fd);
      fd = -1;
    }
    if (err) *err = "Could not lock Steam settings backups in " + dir;
  }
  ~LocalconfigLock() { if (fd >= 0) ::close(fd); }
  LocalconfigLock(const LocalconfigLock &) = delete;
  LocalconfigLock &operator=(const LocalconfigLock &) = delete;
  explicit operator bool() const { return fd >= 0; }
private:
  int fd = -1;
};

bool guardarLocalconfig(const std::string &ruta, const std::string &txt, const std::string &nuevo, const struct stat &sb, std::string *respaldo,
                        std::string *err);
}  // namespace

bool escribirSteam(const std::map<std::string, std::string> &lineas, std::string *respaldo, std::string *err,
                   const std::vector<std::string> &superposicion) {
  if (lineas.empty() && superposicion.empty()) return true;
  if (steamAbiertoSeguro()) {
    if (err) *err = "Steam está abierto";
    return false;
  }
  LocalconfigLock lock(err);
  if (!lock) return false;
  const std::string ruta = rutaLocalconfig();
  std::string txt;
  struct stat sb {};
  if (ruta.empty() || !leerFichero(ruta, txt, &sb)) {
    if (err) *err = "no encontré el localconfig.vdf de Steam";
    return false;
  }
  NodoVdf raiz;
  std::string e;
  if (!parsearVdf(txt, raiz, &e)) {
    if (err) *err = ruta + ": " + e;
    return false;
  }
  const NodoVdf *apps = appsDe(raiz);
  if (!apps) {
    if (err) *err = "localconfig.vdf no tiene la lista de juegos (apps)";
    return false;
  }
  /* the changes, from back to front so that the positions stay valid */
  struct Cambio {
    size_t pos, largo;
    std::string texto;
  };
  std::vector<Cambio> cambios;
  std::string nuevosJuegos;
  const std::string sangriaApps = sangriaDe(txt, apps->cierra);
  for (const auto &[id, lin] : lineas) {
    const std::string valor = "\"" + escaparVdf(lin) + "\"";
    const NodoVdf *app = nullptr;
    for (const NodoVdf &h : apps->hijos)
      if (h.objeto && h.clave == id) app = &h;
    if (!app) {
      const std::string s = sangriaApps + "\t";
      nuevosJuegos += s + "\"" + id + "\"\n" + s + "{\n" + s + "\t\"LaunchOptions\"\t\t" + valor + "\n" + s + "}\n";
      continue;
    }
    if (const NodoVdf *lo = app->hijo("LaunchOptions"); lo && !lo->objeto) {
      cambios.push_back({lo->valIni, lo->valFin - lo->valIni, valor});
    } else {
      const size_t en = inicioDeLinea(txt, app->cierra);
      cambios.push_back({en, 0, sangriaDe(txt, app->cierra) + "\t\"LaunchOptions\"\t\t" + valor + "\n"});
    }
  }
  for (const std::string &id : superposicion)
    if (const NodoVdf *o = superposicionDe(raiz, id)) cambios.push_back({o->valIni, o->valFin - o->valIni, "\"1\""});
  if (!nuevosJuegos.empty()) cambios.push_back({inicioDeLinea(txt, apps->cierra), 0, nuevosJuegos});
  std::sort(cambios.begin(), cambios.end(), [](const Cambio &a, const Cambio &b) { return a.pos > b.pos; });
  std::string nuevo = txt;
  for (const Cambio &c : cambios) nuevo.replace(c.pos, c.largo, c.texto);
  /* before touching anything: that the new one can be read and says exactly what is wanted */
  {
    NodoVdf r2;
    std::map<std::string, std::string> leidas;
    const NodoVdf *a2 = parsearVdf(nuevo, r2, &e) ? appsDe(r2) : nullptr;
    if (a2)
      for (const NodoVdf &a : a2->hijos)
        if (a.objeto)
          if (const NodoVdf *lo = a.hijo("LaunchOptions"); lo && !lo->objeto) leidas[a.clave] = lo->valor;
    for (const auto &[id, lin] : lineas)
      if (!a2 || leidas[id] != lin) {
        if (err) *err = "lo escrito no se leía bien de vuelta (" + id + "): no se tocó nada";
        return false;
      }
  }
  for (const std::string &id : superposicion) {
    NodoVdf r3;
    const NodoVdf *o = parsearVdf(nuevo, r3, &e) ? superposicionDe(r3, id) : nullptr;
    if (!o || o->valor != "1") {
      if (err) *err = "la superposición no se leía bien de vuelta (" + id + "): no se tocó nada";
      return false;
    }
  }
  return guardarLocalconfig(ruta, txt, nuevo, sb, respaldo, err);
}

namespace {
/* (1.98, out of escribirSteam) localconfig.vdf written with `nuevo`: first its copies (the first of all stays for ever; of the others, the
   last eight), and only if nobody changed it meanwhile and Steam is still closed */
bool guardarLocalconfig(const std::string &ruta, const std::string &txt, const std::string &nuevo, const struct stat &sb, std::string *respaldo,
                        std::string *err) {
  const std::string dir = rutaEstadoOdyssey("steam");
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  const std::string original = dir + "/localconfig-antes-de-odysseyvk.vdf";
  if (!fileExists(original) && !escribirDeGolpe(original, txt, 0600, err)) return false;
  char cuando[32] = {0};
  const time_t ahora = ::time(nullptr);
  std::strftime(cuando, sizeof cuando, "%Y%m%d-%H%M%S", std::localtime(&ahora));
  const std::string copia = dir + "/localconfig-" + cuando + ".vdf";
  if (!escribirDeGolpe(copia, txt, 0600, err)) return false;
  if (respaldo) *respaldo = copia;
  {
    std::vector<std::string> copias;
    for (const auto &d : std::filesystem::directory_iterator(dir, ec)) {
      const std::string n = d.path().filename().string();
      if (n.rfind("localconfig-2", 0) == 0) copias.push_back(d.path().string());
    }
    std::sort(copias.begin(), copias.end());
    for (size_t k = 0; k + 8 < copias.size(); k++) std::filesystem::remove(copias[k], ec);
  }
  /* if Steam (or somebody else) changed it meanwhile, it is not stepped on */
  struct stat sb2 {};
  if (::stat(ruta.c_str(), &sb2) != 0 || sb2.st_size != sb.st_size || sb2.st_mtim.tv_sec != sb.st_mtim.tv_sec ||
      sb2.st_mtim.tv_nsec != sb.st_mtim.tv_nsec) {
    if (err) *err = "localconfig.vdf cambió mientras tanto: no se tocó";
    return false;
  }
  if (steamAbiertoSeguro()) {
    if (err) *err = "Steam está abierto";
    return false;
  }
  return escribirDeGolpe(ruta, nuevo, sb.st_mode & 07777, err);
}
}  // namespace

/* (1.98) Steam's «Guide Button Focuses Steam» (Settings → Controller). MEASURED on Rodolfo's Steam (Dec 2026): switching it off adds
   `"Controller_CheckGuideButton" "0"` at the root of UserLocalConfigStore in localconfig.vdf; without the line, it is on */
int guiaDeSteam() {
  std::string txt;
  NodoVdf raiz;
  const std::string ruta = rutaLocalconfig();
  if (ruta.empty() || !leerFichero(ruta, txt, nullptr) || !parsearVdf(txt, raiz, nullptr)) return -1;
  const NodoVdf *u = raiz.hijo("UserLocalConfigStore");
  if (!u || !u->objeto) return -1;
  const NodoVdf *g = u->hijo("Controller_CheckGuideButton");
  return g && !g->objeto && g->valor == "0" ? 0 : 1;
}

namespace {
constexpr char guideKey[] = "Controller_CheckGuideButton";
constexpr char chordKey[] = "SteamController_Enable_Chord";

using SteamValue = std::optional<std::string>;

bool editGuideValue(std::string &text, const std::string &key, const SteamValue &value) {
  NodoVdf root;
  const auto *store = parsearVdf(text, root, nullptr) ? root.hijo("UserLocalConfigStore") : nullptr;
  if (!store || !store->objeto) return false;
  const auto *node = store->hijo(key);
  if (node) {
    if (node->objeto) return false;
    if (value) {
      if (node->valor != *value) text.replace(node->valIni, node->valFin - node->valIni, "\"" + escaparVdf(*value) + "\"");
    } else {
      size_t start = node->keyStart, end = node->valFin;
      const size_t line = inicioDeLinea(text, start);
      const auto newline = text.find_first_not_of(" \t\r", end);
      if (text.find_first_not_of(" \t", line) == start && newline != std::string::npos && text[newline] == '\n') {
        start = line;
        end = newline + 1;
      }
      text.erase(start, end - start);
    }
  } else if (value) {
    size_t at = inicioDeLinea(text, store->cierra);
    const bool ownLine = text.find_first_not_of(" \t", at) == store->cierra;
    const std::string newline = text.find("\r\n") != std::string::npos ? "\r\n" : "\n";
    const std::string indent = sangriaDe(text, store->cierra);
    const std::string entry = indent + "\t\"" + key + "\"\t\t\"" + escaparVdf(*value) + "\"" + newline;
    if (ownLine) text.insert(at, entry);
    else text.insert(store->cierra, newline + entry + indent);
  }
  return true;
}

/* What one account's file has and what a preference asks of it. One place for the writer (setSteamGuide) and for the question
   asked with Steam open (steamGuideDiffers), so that they cannot disagree */
struct GuidePlan {
  SteamValue currentGuide, currentChord, wantedGuide, wantedChord;
  SteamValue original;   /* the chord value to give back on release: the saved one once reserved, else the file's */
  bool differs() const { return currentGuide != wantedGuide || currentChord != wantedChord; }
};

/* `saved`: the content of this account's recovery record ("-": the key was absent, "+value"), null when nothing is reserved */
bool planGuide(const NodoVdf *store, bool steamTakes, bool reserveChords, const std::string *saved, GuidePlan &plan, std::string *err) {
  auto fail = [&](const std::string &message) { if (err) *err = message; return false; };
  if (!store || !store->objeto) return fail("Invalid Steam UserLocalConfigStore");
  const auto *guide = store->hijo(guideKey);
  const auto *chord = store->hijo(chordKey);
  if ((guide && guide->objeto) || (chord && chord->objeto)) return fail("Unexpected Steam Guide setting type");
  plan.currentGuide = guide ? SteamValue(guide->valor) : std::nullopt;
  plan.currentChord = chord ? SteamValue(chord->valor) : std::nullopt;
  plan.original = plan.currentChord;
  if (saved) {
    if (*saved != "-" && (saved->empty() || saved->front() != '+')) return fail("Could not read the previous Steam chord setting");
    plan.original = *saved == "-" ? std::nullopt : SteamValue(saved->substr(1));
  }
  plan.wantedGuide = steamTakes && !guide ? std::nullopt : SteamValue(steamTakes ? "1" : "0");
  plan.wantedChord = reserveChords ? SteamValue("0") : plan.original;
  return true;
}

// Steam's path is userdata/<account>/config/localconfig.vdf. The original chord value is kept
// outside that file, including when the account relied on Steam's default.
std::string guideRecordPath(const std::string &path) {
  const auto account = std::filesystem::path(path).parent_path().parent_path().filename().string();
  return rutaEstadoOdyssey("steam") + "/guide-chord-" + account + ".state";
}

bool setSteamGuide(const std::string &path, bool steamTakes, bool reserveChords, std::string *backup, std::string *err) {
  if (backup) backup->clear();
  auto fail = [&](const std::string &message) { if (err) *err = message; return false; };
  if (steamAbiertoSeguro()) return fail("Steam está abierto");
  LocalconfigLock lock(err);
  if (!lock) return false;

  struct stat before {};
  std::string text;
  if (path.empty() || !leerFichero(path, text, &before)) return fail("Could not read Steam localconfig.vdf");
  NodoVdf root;
  const auto *store = parsearVdf(text, root, err) ? root.hijo("UserLocalConfigStore") : nullptr;
  if (!store || !store->objeto) return fail("Invalid Steam UserLocalConfigStore");

  const std::string record = guideRecordPath(path);
  std::error_code ec;
  const bool owned = std::filesystem::exists(record, ec);
  if (ec) return fail(record + ": " + ec.message());
  std::string saved;
  if (owned && !leerFichero(record, saved)) return fail("Could not read the previous Steam chord setting: " + record);
  GuidePlan plan;
  std::string planError;
  if (!planGuide(store, steamTakes, reserveChords, owned ? &saved : nullptr, plan, &planError))
    return fail(owned && planError.rfind("Could not read the previous", 0) == 0 ? planError + ": " + record : planError);
  const SteamValue &original = plan.original, &wantedGuide = plan.wantedGuide, &wantedChord = plan.wantedChord;

  std::string next = text;
  if ((plan.currentGuide != wantedGuide && !editGuideValue(next, guideKey, wantedGuide)) ||
      (plan.currentChord != wantedChord && !editGuideValue(next, chordKey, wantedChord)))
    return fail("Could not edit Steam Guide settings");
  if (next != text) {
    NodoVdf verified;
    const auto *user = parsearVdf(next, verified, nullptr) ? verified.hijo("UserLocalConfigStore") : nullptr;
    if (!user) return fail("Could not verify Steam Guide settings");
    auto matches = [&](const char *key, const SteamValue &want) {
      const auto *node = user->hijo(key);
      return want ? node && !node->objeto && node->valor == *want : !node;
    };
    if (!matches(guideKey, wantedGuide) || !matches(chordKey, wantedChord)) return fail("Steam Guide settings failed readback");
  }

  // Write the recovery record before the VDF. A restart can safely finish either operation.
  const bool firstClaim = reserveChords && !owned;
  if (firstClaim && !escribirDeGolpe(record, original ? "+" + *original : "-", 0600, err)) return false;
  if (next != text && !guardarLocalconfig(path, text, next, before, backup, err)) {
    if (firstClaim) ::unlink(record.c_str());
    return false;
  }
  if (owned && !reserveChords && ::unlink(record.c_str()) != 0) return fail(record + ": " + std::strerror(errno));
  return true;
}
}  // namespace

bool guiaASteam(bool steamTakes, std::string *backup, std::string *err) {
  return setSteamGuide(rutaLocalconfig(), steamTakes, !steamTakes, backup, err);
}

std::string guidePreference(bool hasGuide, const std::string &guide, bool hasPad, const std::string &pad) {
  if (hasGuide) return guide;
  const bool padOn = !hasPad || (pad != "no" && pad != "0" && pad != "off");
  return padOn ? "no" : "";
}

std::string guideWanted() {
  const auto conf = ajuste::leerServeConf();
  const auto guide = conf.find("guia_a_steam"), pad = conf.find("mando");
  return guidePreference(guide != conf.end(), guide == conf.end() ? "" : guide->second, pad != conf.end(), pad == conf.end() ? "" : pad->second);
}

bool steamGuideDiffers(const std::string &localconfig, const std::string &preference, const std::string &record, std::string *found) {
  if (found) found->clear();
  NodoVdf root;
  GuidePlan plan;
  const auto *store = parsearVdf(localconfig, root, nullptr) ? root.hijo("UserLocalConfigStore") : nullptr;
  if (!planGuide(store, preference == "si", preference == "no", record.empty() ? nullptr : &record, plan, nullptr) || !plan.differs())
    return false;
  if (found) {
    auto shown = [](const SteamValue &v) { return v ? "\"" + *v + "\"" : std::string("absent"); };
    *found = std::string(guideKey) + " " + shown(plan.currentGuide) + " (wanted " + shown(plan.wantedGuide) + "), " + chordKey + " " +
             shown(plan.currentChord) + " (wanted " + shown(plan.wantedChord) + ")";
  }
  return true;
}

std::string steamGuidePending(const std::string &preference) {
  const std::string path = rutaLocalconfig(), stamp = sello(path);
  if (stamp == "-") return {};
  const std::string record = guideRecordPath(path);
  /* asked every two seconds by the service and by the panel: the ~100 KB of localconfig.vdf are only parsed again when it,
     the record or the preference changed */
  const std::string key = path + "|" + stamp + "|" + sello(record) + "|" + preference;
  static std::string lastKey, lastFound;
  if (key == lastKey) return lastFound;
  std::string text, saved, found;
  if (!leerFichero(path, text)) return {};
  std::error_code ec;
  if (std::filesystem::exists(record, ec) && (!leerFichero(record, saved) || saved.empty())) return {};   /* the sync would refuse it too */
  steamGuideDiffers(text, preference, saved, &found);
  lastKey = key;
  lastFound = found;
  return found;
}

bool syncSteamGuide(const std::string &preference, std::string *backup, std::string *err) {
  if (backup) backup->clear();
  if (steamAbierto()) return true;
  const std::string path = rutaLocalconfig(), stamp = sello(path);
  if (stamp == "-") return true;
  static std::string lastPath, lastStamp, lastPreference;
  if (path == lastPath && stamp == lastStamp && preference == lastPreference) return true;
  if (!setSteamGuide(path, preference == "si", preference == "no", backup, err)) return false;
  lastPath = path;
  lastStamp = stamp;
  lastPreference = preference;
  return true;
}

const std::map<std::string, std::string> &exesNeuralForge() {
  static std::map<std::string, std::string> exes;
  static bool mirado = false;
  if (mirado) return exes;
  mirado = true;
  std::string cli;
  if (const char *c = std::getenv("ODYSSEYVK_NEURAL_FORGE_CLI")) cli = c;
  else if (const char *home = std::getenv("HOME"); home && fileExists(std::string(home) + "/.local/share/neural-forge/bin/neural-forge-cli"))
    cli = std::string(home) + "/.local/share/neural-forge/bin/neural-forge-cli";
  else if (const char *path = std::getenv("PATH")) {
    std::string p = path;
    size_t a = 0;
    while (a <= p.size() && cli.empty()) {
      size_t b = p.find(':', a);
      if (b == std::string::npos) b = p.size();
      const std::string r = p.substr(a, b - a) + "/neural-forge-cli";
      if (b > a && ::access(r.c_str(), X_OK) == 0) cli = r;
      a = b + 1;
    }
  }
  if (cli.empty() || cli == "-") return exes;
  const std::string orden = "timeout 15 " + shellQuoted(cli) + " games 2>/dev/null";
  std::string sal;
  if (runCapture(orden, sal) != 0) return exes;
  /* «   appid  on   name  (library)  target executable», e.g.
     « 1091500  no   Cyberpunk 2077  (/run/media/.../SteamLibrary)  Cyberpunk2077.exe (chosen by hand)  [tested: ...]» */
  size_t p = 0;
  while (p < sal.size()) {
    size_t q = sal.find('\n', p);
    if (q == std::string::npos) q = sal.size();
    const std::string l = strTrim(sal.substr(p, q - p));
    p = q + 1;
    size_t k = 0;
    while (k < l.size() && std::isdigit((unsigned char)l[k])) k++;
    if (k == 0 || k >= l.size() || !std::isspace((unsigned char)l[k])) continue;
    const std::string id = l.substr(0, k);
    const size_t lib = l.find("  (", k);
    if (lib == std::string::npos) continue;
    const size_t finLib = l.find(")  ", lib);
    if (finLib == std::string::npos) continue;
    std::string exe = l.substr(finLib + 3);
    if (const size_t cor = exe.find("  ["); cor != std::string::npos) exe = exe.substr(0, cor);
    exe = strTrim(exe);
    constexpr char manual[] = " (chosen by hand)";
    constexpr size_t suffixSize = sizeof(manual) - 1;
    if (exe.size() >= suffixSize && exe.compare(exe.size() - suffixSize, suffixSize, manual) == 0)
      exe.resize(exe.size() - suffixSize);
    if (exe.empty() || exe == "-" || exe == "?" || exe == "not found" ||
        exe.rfind("cannot be switched on: ", 0) == 0) continue;
    exes[id] = exe;
  }
  return exes;
}

std::string exeDe(const Estado &e, const std::string &appid) {
  const auto &nf = exesNeuralForge();
  if (const auto it = nf.find(appid); it != nf.end()) return it->second;
  if (const auto it = e.juegos.find(appid); it != e.juegos.end()) return it->second.nfExe;
  return {};
}

std::string gpuDe(const Estado &e, const std::string &appid) {
  if (const auto it = e.juegos.find(appid); it != e.juegos.end()) return it->second.nfGpu;
  return {};
}

namespace {
std::string leeSys(const std::string &ruta) {
  std::string s;
  return readSmallFile(ruta, s) ? strTrim(s) : std::string();
}
/* «16.0 GT/s PCIe» → 4 */
int genDe(const std::string &velocidad) {
  const double gts = std::atof(velocidad.c_str());
  return gts >= 60 ? 6 : gts >= 30 ? 5 : gts >= 15 ? 4 : gts >= 7 ? 3 : gts >= 4 ? 2 : gts > 0 ? 1 : 0;
}
/* the card that drives SpatialHub's display: gpus::displayCard3d (gpus.h) */
std::string displayCard3d() {
  namespace fs = std::filesystem;
  std::string salida;
  for (const auto &m : {ajuste::leerServeConf(), ajuste::leerEstadoHub()}) {
    if (const auto it = m.find("pantalla"); it != m.end() && salida.empty()) {
      salida = it->second;
      if (const size_t h = salida.find(" #"); h != std::string::npos) salida = salida.substr(0, h);
      salida = strTrim(salida);
      if (salida == "-") salida.clear();
    }
  }
  if (const std::string p = pciDeConector(salida); !p.empty()) return p;
  for (const supported::Monitor &m : supported::all())
    if (m.edidText)
      if (const std::string p = pciDeConector(conectorConEdid(m.edidText)); !p.empty()) return p;
  if (const std::string p = pciDeConector(pantallas::trialConnector()); !p.empty()) return p;
  std::error_code ec;
  for (const fs::directory_entry &d : fs::directory_iterator("/sys/bus/pci/devices", ec))
    if (leeSys(d.path().string() + "/boot_vga") == "1") return d.path().filename().string();
  return {};
}
}  // namespace

namespace {
/* (v1.18) the computer's graphics cards (NVIDIA and AMD), with their name, their real link and whether they drive the 3D
   monitor; looked at once per process */
struct Grafica {
  std::string pci, ids, nombre, filtro;
  bool nvidia = false, dedicada = true, delMonitor = false;
  int gen = 0, ancho = 0, anchoTarjeta = 0;
};
const std::vector<Grafica> &graficas() {
  static const std::vector<Grafica> v = [] {
    namespace fs = std::filesystem;
    std::vector<Grafica> todas;
    const std::string principal = displayCard3d();
    const std::vector<TarjetaAmd> amd = tarjetasAmd();
    long amdGrande = 0;
    for (const TarjetaAmd &a : amd) amdGrande = std::max(amdGrande, a.totalMiB);
    std::error_code ec;
    for (const fs::directory_entry &d : fs::directory_iterator("/sys/bus/pci/devices", ec)) {
      const std::string p = d.path().string(), pci = d.path().filename().string();
      const std::string fab = strLower(leeSys(p + "/vendor"));
      if ((fab != "0x10de" && fab != "0x1002") || leeSys(p + "/class").rfind("0x03", 0) != 0) continue;
      Grafica x;
      x.pci = pci, x.nvidia = fab == "0x10de", x.delMonitor = pci == principal;
      std::string modelo = strLower(leeSys(p + "/device"));
      if (modelo.rfind("0x", 0) == 0) modelo = modelo.substr(2);
      x.ids = fab.substr(2) + ":" + modelo;
      x.nombre = nombrePciIds(fab.substr(2), modelo);
      for (const char *q : {"GeForce ", "NVIDIA "})
        if (x.nombre.rfind(q, 0) == 0) x.nombre = x.nombre.substr(std::strlen(q));
      /* what DXVK and vkd3d-proton look for in the Vulkan name («NVIDIA GeForce RTX 4090»): only if it is the name of one
         card (pci.ids sometimes joins several with «/»: «Radeon RX 7900 XT/7900 XTX»), otherwise only Mesa's order */
      if (!x.nombre.empty() && x.nombre.find('/') == std::string::npos) x.filtro = x.nombre;
      if (x.nombre.empty()) x.nombre = (x.nvidia ? "NVIDIA " : "AMD ") + x.ids;
      if (!x.nvidia)
        for (const TarjetaAmd &a : amd)
          if (a.pci == pci && a.totalMiB >= 0 && (a.totalMiB < 4096 || (amdGrande > 0 && a.totalMiB * 4 < amdGrande)))
            x.dedicada = false;   /* the processor's: the same rule as the network */
      /* the real link: the lesser of the card and its slot (the port above); the width, the negotiated one */
      const fs::path puerto = fs::canonical(d.path(), ec).parent_path();
      int gen = genDe(leeSys(p + "/max_link_speed"));
      const int genPuerto = genDe(leeSys(puerto.string() + "/max_link_speed"));
      if (genPuerto > 0 && (gen == 0 || genPuerto < gen)) gen = genPuerto;
      int ancho = std::atoi(leeSys(p + "/current_link_width").c_str());
      const int anchoPuerto = std::atoi(leeSys(puerto.string() + "/max_link_width").c_str());
      if (anchoPuerto > 0 && (ancho == 0 || anchoPuerto < ancho)) ancho = anchoPuerto;
      x.gen = gen, x.ancho = ancho, x.anchoTarjeta = std::atoi(leeSys(p + "/max_link_width").c_str());
      todas.push_back(x);
    }
    /* a filter that also matches another card («RTX 4090» and «RTX 4090 D») is no use: two equal ones, the same */
    for (Grafica &x : todas)
      for (const Grafica &y : todas)
        if (&x != &y && !x.filtro.empty() && y.nombre.find(x.filtro) != std::string::npos) x.filtro.clear();
    std::sort(todas.begin(), todas.end(), [](const Grafica &a, const Grafica &b) { return a.pci < b.pci; });
    return todas;
  }();
  return v;
}
long enlace(int gen, int ancho) { return (long)ancho << std::max(0, gen); }
}  // namespace

std::string pciMonitor3d() {
  for (const Grafica &g : graficas())
    if (g.delMonitor) return g.pci;
  return displayCard3d();
}

bool secundariaNf(Secundaria &fuera, const std::string &pciJuego) {
  /* the game's: the one chosen for it or, without choosing, the default one (where Proton puts it) */
  std::string juego = pciJuego;
  if (juego.empty())
    for (const TarjetaJuego &tj : tarjetasParaJuego())
      if (tj.predeterminada) juego = tj.pci;
  if (juego.empty()) juego = pciMonitor3d();
  const Grafica *mejor = nullptr;
  for (const Grafica &g : graficas()) {
    if (!g.nvidia || g.pci == juego) continue;
    if (!mejor || enlace(g.gen, g.ancho) > enlace(mejor->gen, mejor->ancho)) mejor = &g;
  }
  if (!mejor) return false;
  fuera.pci = mejor->pci, fuera.ids = mejor->ids, fuera.nombre = mejor->nombre;
  fuera.gen = mejor->gen, fuera.ancho = mejor->ancho, fuera.anchoTarjeta = mejor->anchoTarjeta;
  fuera.delMonitor = mejor->delMonitor;
  return true;
}

std::string renderCard(const Ajustes &a) {
  const auto it = a.find("tarjeta_render");
  return offload::drawingCard(offloadCards(), it == a.end() ? std::string() : strTrim(it->second), pciJuego());
}

ForgeRoute forgeRoute(const Ajustes &settings, bool launchEnvironment, const std::string &outputConnector, const ForgeLaunchFacts *facts) {
  const auto &cards = tarjetasParaJuego();
  const std::string connector = outputConnector.empty() ? gameDisplayConnector() : outputConnector;
  const std::string output = pciDeConector(connector);
  const auto render = settings.find("tarjeta_render");
  std::string drawing = output;
  bool twoCards = false;   /* (3.5.6) the game draws on another card than the monitor's */
  for (const TarjetaJuego &card : cards)
    if (render != settings.end() && card.pci == render->second) drawing = card.pci;
  if (launchEnvironment) {
    // The game's own adapter selection takes precedence over an inherited Hub profile.
    for (const char *name : {"VKD3D_FILTER_DEVICE_NAME", "DXVK_FILTER_DEVICE_NAME", "MESA_VK_DEVICE_SELECT"}) {
      const std::string filter = strLower(envText(name));
      if (filter.empty()) continue;
      for (const TarjetaJuego &card : cards)
        if ((!card.filtro.empty() && strLower(card.nombre).find(filter) != std::string::npos) ||
            filter == card.ids || filter == card.ids + "!") {
          if (!output.empty() && card.pci != output) twoCards = true;
          drawing = card.pci;
        }
    }
  }
  /* (3.5.2) a gamescope device chosen by hand counts like the render card: the hub's own gamescope options, and at launch
     the gamescope this launch runs inside (a Steam line written without the hub) */
  const auto gsOther = settings.find("gs_otros");
  std::string handDevice = gamescopedevice::fromOptions(gsOther == settings.end() ? std::string() : gsOther->second);
  if (launchEnvironment)
    if (const std::string running = gamescopedevice::runningDevice((int)::getppid()); !running.empty()) handDevice = running;
  if (!handDevice.empty())
    for (const TarjetaJuego &card : cards)
      if (strLower(card.ids) == handDevice) {
        if (!output.empty() && card.pci != output) twoCards = true;
        drawing = card.pci;
      }
  if (!output.empty() && !drawing.empty() && output != drawing) twoCards = true;

  launchdecision::ForgeRouteInput in;
  in.twoCards = twoCards;
  const std::string target = launchEnvironment ? strLower(strTrim(envText("NEURAL_FORGE_OFFLOAD_GPU"))) : std::string();
  const offload::Choice placement = offload::of(pantallas::keyOf(connector));
  in.viewerStageOnOther = cards.size() >= 2 && (placement.any(offload::kOther) || placement.neural == "roundtrip");   /* rule e */
  const auto named = [&](const std::string &pci) {   /* the target names that card (unique ids, its PCI address, or both) */
    const auto here = std::find_if(cards.begin(), cards.end(), [&](const TarjetaJuego &c) { return c.pci == pci; });
    if (here == cards.end()) return false;
    const bool uniqueId = target == here->ids && std::count_if(cards.begin(), cards.end(), [&](const TarjetaJuego &c) { return c.ids == target; }) == 1;
    return uniqueId || target == here->pci || target == here->ids + "@" + here->pci;
  };
  if (!twoCards && cards.size() >= 2) {
    const auto nf = settings.find("nf_offload");
    // Forge's "off" and "same" both keep the work on the game's physical GPU.
    in.nfOffloadWithoutGpu = target.empty() && nf != settings.end() && nf->second == "1";   /* rule c */
    in.otherTargetOneCard = !target.empty() && target != "off" && target != "same" && !named(drawing);   /* rule d */
  }
  ForgeRoute r;
  r.socket = forgesink::socketPath();
  const auto outCard = std::find_if(cards.begin(), cards.end(), [&](const TarjetaJuego &c) { return c.pci == output; });
  if (outCard != cards.end()) r.offloadGpu = outCard->ids + "@" + outCard->pci, r.outputName = outCard->nombre;
  if (!twoCards) {   /* the rest only speaks for the two-GPU route */
    static_cast<launchdecision::ForgeRoute &>(r) = launchdecision::forgeRoute(in);
    return r;
  }
  in.layer = neuralForgeLayer();
  static std::string userSaid;
  userSaid = launchEnvironment ? envText("SPATIALHUB_FORGE_SINK") : std::string();
  in.userSaid = userSaid.empty() ? nullptr : userSaid.c_str();
  in.targetOkForSink = target.empty() || named(output);
  if (facts) {
    in.insideGamescope = facts->insideGamescope, in.hdrWanted = facts->hdrWanted, in.generatesInGame = facts->generatesInGame;
  } else {
    const auto on = [&](const char *k) { const auto it = settings.find(k); return it != settings.end() && it->second == "1"; };
    in.insideGamescope = on("gamescope");
    in.hdrWanted = in.insideGamescope && on("hdr_gamescope");
    in.generatesInGame = ownLsfgVk(settings);
  }
  in.outputIsNvidia = outCard != cards.end() && outCard->ids.rfind("10de:", 0) == 0;
  /* a viewer takes the frames: the 3D monitor's, or ShaderHub chosen for that display */
  const std::vector<pantallas::Pantalla> displays = pantallas::lista();
  for (const pantallas::Pantalla &p : displays)
    if (p.conector == connector) {
      /* (3.6) the lens gate (lens_owner.h): no 3D session starts on a 3D monitor whose lens board is not Linux's (passed to a
         virtual machine, unplugged, without its driver or permission), so no viewer would take Neural Forge's finished frames
         there, and its sink would leave the game's window still after its first frame */
      const bool lensHere = p.clase == pantallas::Con3D &&
                            (!lensowner::gateEnabled() ||
                             lensowner::weaveAllowed(lensowner::look(pantallas::monitorOf(connector, displays)->lens.text()).state));
      in.viewerShowsGame = lensHere || shaderHubChoice(pantallas::keyOf(connector, displays)) == 1;
    }
  static_cast<launchdecision::ForgeRoute &>(r) = launchdecision::forgeRoute(in);
  return r;
}

bool forgeUsesTwoCards(const Ajustes &settings, bool launchEnvironment) { return !forgeRoute(settings, launchEnvironment).allowed; }

std::vector<offload::Card> offloadCards() {
  std::vector<offload::Card> cards;
  for (const Grafica &g : graficas()) {
    offload::Card c;
    c.pci = g.pci, c.name = g.nombre, c.gen = g.gen, c.width = g.ancho, c.dedicated = g.dedicada;
    c.nowGts = offload::readLink(g.pci).gts;   /* graficas() is read once; the speed, each time: it drops at rest */
    cards.push_back(c);
  }
  return cards;
}

std::string pciJuego() {
  /* (2.6.12) Rodolfo: «solo permite que se asigne en ese campo la tarjeta que muestra el cuadro, y que abajo decida cual
     renderiza, si ambas son iguales actua normal». MEASURED on 4 Dec: with the game on the RTX 5080 and the 3D monitor on
     the RTX 4090, NINJA GAIDEN 2 Black closed 3 s after entering 3D and Raji (Unreal 4.26) stopped with «hr failed ...
     WindowsD3D12Viewport.cpp:224 with error E_INVALIDARG». The monitor is the one chosen for games (gameDisplayConnector),
     not serve.conf's `pantalla`, which is where the 3D card goes (on Rodolfo's computer, the CRT on the other card). Empty
     when no card is known */
  const std::string pci = pciDeConector(gameDisplayConnector());
  for (const TarjetaJuego &tj : tarjetasParaJuego())
    if (!pci.empty() && tj.pci == pci) return tj.pci;
  return std::string();
}

bool gamescopePlacementRule(const std::string &output, int x, int y, std::string *said) {
  /* (2.6.12) Rodolfo: «mi monitor seleccionado es el odyssey y me acaba de abrir el juego en el segundo». KWin places a new
     gamescope window on its active output, and a game launched from Steam's window right after Steam restarted went to the
     CRT three times on 4 Dec. KWin 6.8 has no output rule, only a position one: MEASURED in a virtual KWin 6.8.3 with two
     outputs, `position` with `positionrule=3` (apply initially) opened a fullscreen gamescope on the second output, and it
     can still be moved. Our rule is one group of kwinrulesrc; the user's other rules are left as they are */
  static const char *kGroup = "spatialhub-gamescope";
  std::string out;
  if (runCapture("command -v kwriteconfig6 >/dev/null 2>&1 && command -v kreadconfig6 >/dev/null 2>&1 && echo si", out) != 0 ||
      strTrim(out) != "si")
    return false;
  const auto read = [&](const std::string &group, const std::string &key) {
    std::string v;
    runCapture("kreadconfig6 --file kwinrulesrc --group '" + group + "' --key '" + key + "' 2>/dev/null", v);
    return strTrim(v);
  };
  const auto write = [&](const std::string &group, const std::string &key, const std::string &value) {
    std::string v;
    return runCapture("kwriteconfig6 --file kwinrulesrc --group '" + group + "' --key '" + key + "' '" + value + "' 2>/dev/null", v) == 0;
  };
  /* KWin 6 keeps the list in `Order` and turns the old `rules`/`count` into it when it loads them. MEASURED in the virtual
     KWin 6.8.3: writing `rules`/`count` next to its `Order` made it rewrite the file and drop the user's own rule */
  std::vector<std::string> rules;
  std::string orderKey = "Order", listed0 = read("General", "Order");
  if (listed0.empty() && !read("General", "rules").empty()) orderKey = "rules", listed0 = read("General", "rules");
  for (std::string r = listed0; !r.empty();) {
    const size_t c = r.find(',');
    if (const std::string one = strTrim(r.substr(0, c)); !one.empty()) rules.push_back(one);
    r = c == std::string::npos ? std::string() : r.substr(c + 1);
  }
  const bool listed = std::find(rules.begin(), rules.end(), kGroup) != rules.end();
  const std::string position = std::to_string(x) + "," + std::to_string(y);
  if (output.empty()) {
    if (!listed) return false;
    rules.erase(std::remove(rules.begin(), rules.end(), std::string(kGroup)), rules.end());
    for (const char *k : {"Description", "wmclass", "wmclassmatch", "position", "positionrule"}) {
      std::string v;
      runCapture(std::string("kwriteconfig6 --file kwinrulesrc --group '") + kGroup + "' --key '" + k + "' --delete 2>/dev/null", v);
    }
    if (said) *said = "removed";
  } else {
    if (listed && read(kGroup, "position") == position && read(kGroup, "positionrule") == "3") return false;
    if (!listed) rules.push_back(kGroup);
    if (!write(kGroup, "Description", "SpatialHub: games in gamescope open on " + output) || !write(kGroup, "wmclass", "gamescope") ||
        !write(kGroup, "wmclassmatch", "1") || !write(kGroup, "position", position) || !write(kGroup, "positionrule", "3"))
      return false;
    if (said) *said = output + " at " + position;
  }
  std::string list;
  for (const std::string &r : rules) list += (list.empty() ? "" : ",") + r;
  write("General", orderKey, list);
  if (orderKey == "rules") write("General", "count", std::to_string(rules.size()));
  std::string v;
  runCapture("(qdbus6 org.kde.KWin /KWin reconfigure || qdbus org.kde.KWin /KWin reconfigure) >/dev/null 2>&1", v);
  return true;
}

std::string gameDisplayConnector() {
  /* (2.6.12) the monitor chosen for games in the hub (`pantalla_hub`, matched by `game_display_identity` if the connectors
     moved); without it, the 3D monitor by its EDID; without it, nothing */
  const std::map<std::string, std::string> conf = ajuste::leerServeConf();
  const auto get = [&](const char *k) { const auto it = conf.find(k); return it == conf.end() ? std::string() : strTrim(it->second); };
  const std::vector<pantallas::Pantalla> displays = pantallas::lista();
  const auto connected = [&](const std::string &c) {
    return !c.empty() && std::any_of(displays.begin(), displays.end(), [&](const pantallas::Pantalla &d) { return d.conector == c; });
  };
  if (const std::string c = pantallas::resolveGameDisplay(get("pantalla_hub"), get("game_display_identity"), displays); connected(c))
    return c;
  for (const supported::Monitor &m : supported::all())
    if (m.edidText)
      if (const std::string c = conectorConEdid(m.edidText); connected(c)) return c;
  return std::string();
}

const std::vector<TarjetaJuego> &tarjetasParaJuego() {
  static const std::vector<TarjetaJuego> v = [] {
    std::vector<TarjetaJuego> r;
    for (const Grafica &g : graficas()) {   /* graficas() goes by PCI address: the first discrete one is the default */
      if (!g.dedicada) continue;
      TarjetaJuego t;
      t.pci = g.pci, t.ids = g.ids, t.nombre = g.nombre, t.filtro = g.filtro, t.delMonitor = g.delMonitor;
      t.predeterminada = r.empty();
      t.gen = g.gen, t.ancho = g.ancho;
      r.push_back(t);
    }
    std::stable_sort(r.begin(), r.end(), [](const TarjetaJuego &a, const TarjetaJuego &b) { return a.delMonitor && !b.delMonitor; });
    return r;
  }();
  return v;
}

bool makoEscalaDe(const Estado &e, const std::string &appid) {
  if (appid.empty() || !mako::instalado()) return false;
  const std::string exe = mako::exeDeJuego(appid, exeDe(e, appid));
  return !exe.empty() && mako::leer(exe).escala;
}

double factorMako(const Ajustes &a) {
  auto alto = [&](const char *clave) {
    const auto it = a.find(clave);
    std::string w, h;
    return it != a.end() && medida(strTrim(it->second), w, h) ? std::atof(h.c_str()) : 0.0;
  };
  const double s = alto("salida"), r = alto("render");
  if (s <= 0.0 || r <= 0.0) return 0.0;
  return std::max(1.0, std::min(2.0, s / r));
}

std::map<std::string, std::string> linesWithoutUs(bool mako) {
  std::map<std::string, std::string> steam, out;
  if (!leerSteam(steam, nullptr)) return out;
  /* the size a gamescope that says none needs without us: the biggest monitor's */
  std::string size;
  long most = 0;
  for (const pantallas::Pantalla &p : pantallas::lista())
    if ((long)p.ancho * p.alto > most) most = (long)p.ancho * p.alto, size = std::to_string(p.ancho) + "x" + std::to_string(p.alto);
  for (const auto &[id, line] : steam)
    if (const std::string clean = ownlist::withoutUs(line, mako, size); clean != line) out[id] = clean;
  return out;
}
/* (v1.90) see integraciones.h. Not those that are in the user's lists already */
std::vector<Offer> offers(const Estado &e) {
  std::vector<Offer> v;
  std::vector<std::string> lists[ownlist::kKinds];
  for (int k = 0; k < ownlist::kKinds; k++) {
    std::string t;
    readSmallFile(rutaConfigOdyssey(ownlist::about((ownlist::Kind)k).file), t);
    lists[k] = ownlist::fromText((ownlist::Kind)k, t);
  }
  for (const auto &[id, j] : e.juegos) {
    for (const SteamChange &o : j.offers) {
      const auto &list = lists[o.kind];
      if (std::find(list.begin(), list.end(), o.piece) != list.end()) continue;
      bool restorable = false;
      if (!j.propia && o.previous) {
        const char *key = ownlist::about(o.kind).key;
        const auto own = j.propios.find(key), shared = e.todos.find(key);
        const std::string *value = own != j.propios.end() ? &own->second : nullptr;
        if (!value && shared != e.todos.end()) value = &shared->second;
        restorable = value && ownlist::restoreSteamPiece(o.kind, *value, o.piece, *o.previous).has_value();
      }
      v.push_back({id, o.kind, o.piece, restorable ? o.previous : std::nullopt});
    }
  }
  return v;
}

bool restoreOffer(Estado &e, const std::string &appid, ownlist::Kind kind, const std::string &piece) {
  const auto game = e.juegos.find(appid);
  if (game == e.juegos.end() || game->second.propia) return false;
  auto &list = game->second.offers;
  const auto offer = std::find_if(list.begin(), list.end(), [&](const SteamChange &o) { return o.kind == kind && o.piece == piece; });
  if (offer == list.end() || !offer->previous) return false;
  const char *key = ownlist::about(kind).key;
  const auto restored = ownlist::restoreSteamPiece(kind, efectivo(e, appid).at(key), piece, *offer->previous);
  if (!restored) return false;
  fijar(e, appid, key, *restored);
  list.erase(offer);
  return true;
}

size_t offersNow(const std::vector<std::string> &appids) {
  static std::string seen;
  static size_t n = 0;
  std::string now = std::to_string(appids.size()) + sello(rutaLocalconfig()) + sello(rutaConf());
  for (int k = 0; k < ownlist::kKinds; k++) now += sello(rutaConfigOdyssey(ownlist::about((ownlist::Kind)k).file));
  if (now == seen) return n;
  seen = now;
  Estado e = cargar();
  std::map<std::string, std::string> steam;
  if (leerSteam(steam, nullptr)) sincronizar(e, appids, steam);
  return n = offers(e).size();
}

/* ---- bringing up to date and writing ---- */
// 0f5523b stored a prefixed Gamescope as the custom command. Reinterpret only fields
// whose saved values still agree with that import. An independently replaced command owns its line.
static bool repairSeenGamescope(const Ajustes &global, Juego &game, const std::string &custom) {
  if (custom.find("gamescope") == std::string::npos || game.propios.count(".steam_outer")) return false;
  Leida current, former;
  if (!leerLinea(game.lineaSteam, current) || current.ajustes.at("gamescope") != "1" || current.ajustes.at(".steam_outer").empty() ||
      !readSteamLine(game.lineaSteam, former, false, launchdecision::Generator::None) || former.ajustes.at("comando") != custom) return false;

  // In this old layout editing "otros" edited the environment of Gamescope itself.
  // Move that edit only when the entire former group can be identified word for word.
  auto inherited = [&](const std::string &key) -> const std::string & {
    const auto it = global.find(key);
    return it == global.end() ? deFabrica().at(key) : it->second;
  };
  const auto savedVars = game.propios.find("otros");
  const std::string &wantedVars = savedVars == game.propios.end() ? inherited("otros") : savedVars->second;
  auto &oldVars = former.ajustes.at("otros");
  if (wantedVars != oldVars) {
    auto &outer = current.ajustes.at(".steam_outer");
    if (ownlist::tidy(outer) != oldVars) return false;
    std::vector<game_command::Word> words;
    if (!game_command::split(wantedVars, words)) return false;
    bool needsEnv = false;
    for (const auto &word : words) {
      if (!game_command::isAssignment(word.value)) return false;
      if (!game_command::shellAssignment(wantedVars, word)) needsEnv = true;
    }
    outer = (needsEnv ? "env " : "") + wantedVars;
    oldVars = wantedVars;
  }

  const bool customSize = game.propios.count("render") || game.propios.count("salida") || game.propios.count("escala");
  for (const auto &[key, value] : current.ajustes) {
    if (key == "native" && customSize) continue;
    const auto &fallback = inherited(key);
    const auto stored = game.propios.find(key);
    const auto old = former.ajustes.find(key);
    if (old == former.ajustes.end()) {
      if (stored != game.propios.end()) continue;
    } else if (old->second == value || (stored == game.propios.end() ? fallback : stored->second) != old->second) continue;
    if (value == fallback) game.propios.erase(key);
    else game.propios[key] = value;
  }
  // efectivo() otherwise interprets a per-game "reescalado = 0" as turning Gamescope off.
  const auto scaled = game.propios.find("reescalado");
  if (!game.propios.count("gamescope") && scaled != game.propios.end() && scaled->second == "0") game.propios["gamescope"] = "1";
  if (game.nfExe == former.nfExe) game.nfExe = current.nfExe;
  if (game.nfGpu == former.nfGpu) game.nfGpu = current.nfGpu;
  return true;
}

bool sincronizar(Estado &e, const std::vector<std::string> &appids, const std::map<std::string, std::string> &steam) {
  bool cambio = false;
  for (const std::string &id : appids) {
    if (!esAppid(id)) continue;   /* (1.98) another store's game: not in Steam */
    const auto s = steam.find(id);
    const std::string cur = s == steam.end() ? std::string() : s->second;
    Juego &j = e.juegos[id];
    // Repair a separator already stored as a custom command only if the last observed line proves its origin.
    const auto custom = j.propios.find("comando");
    if (j.visto && !j.propia && custom != j.propios.end() && custom->second.rfind("--", 0) == 0) {
      Leida previous;
      if (leerLinea(j.lineaSteam, previous) && previous.oldSeparatorCommand == custom->second) {
        fijar(e, id, "comando", strTrim(custom->second.substr(2)));
        cambio = true;
      }
    }
    if (j.visto && strTrim(cur) == strTrim(j.lineaSteam)) {
      const auto saved = j.propios.find("comando");
      if (!j.propia && cur == j.lineaSteam && saved != j.propios.end() && repairSeenGamescope(e.todos, j, saved->second)) cambio = true;
      continue;
    }
    cambio = true;
    /* (2.6.17) both lines read for the generator the game has now: what differs between them is what was changed from outside */
    const launchdecision::Generator generator = generatorOf(e, id);
    Leida nueva;
    if (!leerLinea(cur, nueva, generator)) {
      /* it cannot be read: it is left as it is */
      j.propia = true, j.visto = true, j.lineaSteam = cur;
      continue;
    }
    Leida vieja;
    const bool hayVieja = j.visto && !j.propia && leerLinea(j.lineaSteam, vieja, generator);
    /* (2.6.25) Automatic is a choice a line cannot say: it only carries the card or not. With Automatic, what the line
       carries is taken as the game's own only when somebody changed it against what Automatic puts there: a card it would not
       name, or the card taken out of a line that had it. A line seen for the first time without the card chose nothing */
    const Ajustes asWas = efectivo(e, id);
    const bool automatic = asWas.at("nf_offload") != "0" && asWas.at("nf_offload") != "1";
    const bool carries = automatic && !secondCardFor(asWas, j.nfGpu).empty();
    for (const auto &[k, v] : nueva.ajustes) {
      /* only what changed from outside: the rest stays as it was (everybody's, or what is pending to be written) */
      if (hayVieja)
        if (const auto it = vieja.ajustes.find(k); it != vieja.ajustes.end() && it->second == v) continue;
      // A shielded line omits the config even when the saved effects route is the game.
      if (gameLayerKey(k) && v == "0" && effectsViewerOnly(e, id)) continue;
      if (k == "nf_offload" && automatic && ((v == "1") == carries || (v == "0" && !hayVieja))) continue;
      const auto t = e.todos.find(k);
      if ((t != e.todos.end() ? t->second : deFabrica().at(k)) == v) j.propios.erase(k);
      else j.propios[k] = v;
    }
    /* gamescope without upscaling, which here could be taken for «nothing» (see efectivo()), and at the monitor's with sizes of the game's own */
    const auto said = [](const Leida &x, const char *k) { const auto it = x.ajustes.find(k); return it == x.ajustes.end() ? std::string() : it->second; };
    const bool fresh = !hayVieja || said(vieja, "gamescope") != said(nueva, "gamescope") || said(vieja, "reescalado") != said(nueva, "reescalado");
    if (said(nueva, "gamescope") == "1" && said(nueva, "reescalado") == "0" && fresh && j.propios.count("reescalado") && j.propios.at("reescalado") == "0") j.propios["gamescope"] = "1";
    if (said(nueva, "native") == "1" && (!hayVieja || said(vieja, "native") != "1") && (j.propios.count("render") || j.propios.count("salida"))) j.propios["native"] = "1";
    /* (v1.90) what was added there is offered for the lists; what is no longer in the line, not any more */
    for (int k = 0; k < ownlist::kKinds; k++) {
      const auto kind = (ownlist::Kind)k;
      const char *key = ownlist::about(kind).key;
      const auto now = nueva.ajustes.find(key);
      const std::string text = now == nueva.ajustes.end() ? std::string() : now->second;
      j.offers.erase(std::remove_if(j.offers.begin(), j.offers.end(), [&](const SteamChange &o) {
        return o.kind == kind && !ownlist::isSet(kind, text, {}, o.piece);
      }), j.offers.end());
      if (!hayVieja) continue;
      const auto old = vieja.ajustes.find(key);
      const std::string before = old == vieja.ajustes.end() ? std::string() : old->second;
      for (const std::string &piece : ownlist::added(kind, before, text)) {
        if (std::none_of(j.offers.begin(), j.offers.end(), [&](const SteamChange &o) { return o.kind == kind && o.piece == piece; }))
          j.offers.push_back({kind, piece, ownlist::previousSteamPiece(kind, before, text, piece)});
      }
    }
    if (!nueva.nfExe.empty()) j.nfExe = nueva.nfExe;
    if (nueva.ajustes.count("nf_offload") && nueva.ajustes.at("nf_offload") == "1") j.nfGpu = nueva.nfGpu;   /* (v1.18) */
    j.propia = false, j.visto = true, j.lineaSteam = cur;
  }
  return cambio;
}

std::map<std::string, std::string> porEscribir(const Estado &e, const std::vector<std::string> &appids,
                                               const std::map<std::string, std::string> &steam) {
  std::map<std::string, std::string> sal;
  for (const std::string &id : appids) {
    if (!esAppid(id)) continue;   /* (1.98) another store's game: its file, not Steam's line */
    const auto s = steam.find(id);
    const std::string cur = s == steam.end() ? std::string() : s->second;
    std::string cleaned = cur;
    const bool staleEffects = stripManagedEffects(cleaned, true) && effectsViewerOnly(e, id);
    const auto keepCustomLine = [&] {
      std::string line = staleEffects ? cleaned : cur;
      game_command::modernizeWrappers(line);
      if (line != cur) sal[id] = std::move(line);
    };
    if (const auto it = e.juegos.find(id); it != e.juegos.end() && it->second.propia) {
      keepCustomLine();
      continue;
    }
    const Recipe wanted = recipeOf(e, id);
    const std::string quiero = steamLine(wanted);
    /* (2.6.17) read for the generator the wanted one was made for: a line left on the other way of presenting lacks its variable */
    const launchdecision::Generator generator = generatorOf(e, id);
    Leida l;
    if (!leerLinea(cur, l, generator)) {
      /* one that cannot be read is only stepped on if it was already seen and asked to be carried (`comoTodos`, «Usar la de
         SpatialHub») */
      const auto it = e.juegos.find(id);
      if (it != e.juegos.end() && it->second.visto && !it->second.propia && strTrim(cur) != quiero) sal[id] = quiero;
      else keepCustomLine();
      continue;
    }
    /* what the current one says, with what it does not decide taken from everybody's: if the same line comes out, it is not
       touched (even if Steam's is in another order or carries an extra `env`) */
    Ajustes comoEsta = efectivo(e, "");
    for (const auto &[k, v] : l.ajustes) comoEsta[k] = v;
    comoEsta[kGeneratorKey] = launchdecision::name(generator);
    addEffectsKeys(comoEsta, id);
    /* (v1.18) except the one that carries gamescope without DISABLE_GAMESCOPE_WSI=1: it says the same as the wanted one,
       but it is the one that brings gamescope down, and it has to be written with the variable */
    if (!l.faltaWsi && !staleEffects && linea(comoEsta, l.nfExe, l.nfGpu, l.makoRender) == quiero) {
      if (wanted.gameWrapper && !l.wrapped) {
        if (l.commandOffset == std::string::npos) sal[id] = quiero;
        else sal[id] = std::string(cur).insert(l.commandOffset, std::string(game_command::kSavedInvocation) + " ");
      } else if (!l.migratedLine.empty()) sal[id] = l.migratedLine;
      // Normalizing both recipes synthesizes the very option that the saved line lacks.
      if (!wanted.gamescopeRenderDevice.empty() && !l.gamescopeHasDevice && l.gamescopeSeparator != std::string::npos) {
        auto [it, inserted] = sal.try_emplace(id, cur);
        if (inserted)
          it->second.insert(l.gamescopeSeparator, "--prefer-vk-device " + wanted.gamescopeRenderDevice + " ");
        else
          it->second = quiero;  // Apply both pending migrations together.
      }
      continue;
    }
    if (strTrim(cur) == quiero) continue;
    sal[id] = quiero;
  }
  return sal;
}

Resultado aplicar(const std::vector<std::string> &ids, bool escribir) {
  Resultado r;
  /* (1.98) the other stores' games go to their own files (applyStores); only Steam's appids reach its line */
  std::vector<std::string> appids, others;
  for (const std::string &id : ids) (esAppid(id) ? appids : others).push_back(id);
  if (!others.empty()) {
    const StoresResult s = applyStores(others, escribir);
    r.storesWritten = s.written, r.storesPending = s.pending, r.storesWrittenIn = s.writtenIn, r.storesWaiting = s.waiting;
    if (!s.ok) r.storesError = s.error;
  }
  std::map<std::string, std::string> steam;
  if (!leerSteam(steam, &r.error)) {
    r.ok = appids.empty();   /* without Steam there is nothing of it to write */
    if (r.ok) r.error.clear();
    return r;
  }
  Estado e = cargar();
  if (sincronizar(e, appids, steam)) guardar(e, nullptr);
  const std::map<std::string, std::string> pend = porEscribir(e, appids, steam);
  for (const auto &par : pend) r.cuales.push_back(par.first);
  r.pendientes = (int)pend.size();
  r.steamAbierto = escribir ? steamAbiertoSeguro() : steamAbierto();
  /* (v1.35) Rodolfo: «siempre que se añada gamescope recuerda encenderla». With Steam closed, right here (the service only
     looks at it once per closing); with Steam open, when it closes */
  if (escribir && !r.steamAbierto) {
    std::string resp, errS;
    for (const std::string &id : encenderSuperposicion(appids, &resp, &errS)) r.superposicion.push_back(id);
    if (!errS.empty()) std::fprintf(stderr, "[integraciones] no se pudo encender la superposicion: %s\n", errS.c_str());
  }
  if (pend.empty()) {
    quitarMarca();
    return r;
  }
  if (!escribir) return r;
  if (r.steamAbierto) {
    ponerMarca();
    return r;
  }
  if (!escribirSteam(pend, &r.respaldo, &r.error)) {
    r.ok = false;
    ponerMarca();   /* let the service try again */
    return r;
  }
  for (const auto &[id, lin] : pend) {
    Juego &j = e.juegos[id];
    j.lineaSteam = lin, j.visto = true, j.propia = false;
  }
  guardar(e, nullptr);
  r.escritos = r.pendientes;
  r.pendientes = 0;
  quitarMarca();
  return r;
}

/* ---- (1.98) the other stores ---- */
namespace {
std::string storesMarkPath() { return rutaEstadoOdyssey("stores-pending"); }
void setStoresMark(bool on) {
  if (!on) {
    ::unlink(storesMarkPath().c_str());
    return;
  }
  if (FILE *f = std::fopen(storesMarkPath().c_str(), "we")) {
    std::fprintf(f, "%ld\n", (long)::time(nullptr));
    std::fclose(f);
  }
}
/* the service, every two seconds with the mark set: what waits for a store that has closed */
void watchStores() {
  static int turns = 0, failures = 0;
  if (!storesMarkSet()) {
    turns = failures = 0;
    return;
  }
  /* every 6 s is enough (reading the stores' lists is not free), and a store that has just closed is given a moment */
  if (++turns % 3 != 0) return;
  std::vector<std::string> ids;
  for (const stores::Game &j : stores::games(false)) ids.push_back(j.id);
  const StoresResult r = applyStores(ids, true);
  if (r.written > 0) std::printf("[integraciones] otras tiendas: written %d juegos al cerrarse su tienda\n", r.written);
  if (!r.ok) {
    std::fprintf(stderr, "[integraciones] other stores: %s\n", r.error.c_str());
    if (++failures >= 5) setStoresMark(false), failures = 0;
  }
  std::fflush(stdout);
}
}  // namespace

bool storesMarkSet() { return fileExists(storesMarkPath()); }

Recipe recipeOf(const Estado &e, const std::string &id) {
  return recipe(paraLinea(e, id), exeDe(e, id), gpuDe(e, id), makoEscalaDe(e, id));
}

std::vector<std::string> storesPending(const Estado &e, const std::vector<std::string> &ids) {
  std::vector<std::string> out;
  for (const std::string &id : ids) {
    if (!stores::isOther(id) || !stores::writable(stores::storeOf(id))) continue;   /* Epic, GOG and Amazon: no file of theirs to write */
    const auto it = e.juegos.find(id);
    if (!stores::upToDate(id, recipeOf(e, id), it == e.juegos.end() ? std::string() : it->second.written)) out.push_back(id);
  }
  return out;
}

StoresResult applyStores(const std::vector<std::string> &ids, bool escribir) {
  StoresResult r;
  Estado e = cargar();
  r.which = storesPending(e, ids);
  r.pending = (int)r.which.size();
  if (r.which.empty()) {
    setStoresMark(false);
    return r;
  }
  bool open[stores::kCount] = {};
  for (int t = stores::kHeroic; t < stores::kCount; t++) open[t] = t != stores::kLutris && stores::isOpen(t);
  std::vector<std::string> left;
  bool changed = false;
  for (const std::string &id : r.which) {
    const int t = stores::storeOf(id);
    if (!escribir || open[t]) {
      if (open[t] && std::find(r.waiting.begin(), r.waiting.end(), t) == r.waiting.end()) r.waiting.push_back(t);
      left.push_back(id);
      continue;
    }
    std::string err;
    Juego &j = e.juegos[id];
    if (stores::write(id, recipeOf(e, id), j.written, &err)) {
      r.written++, changed = true;
      if (std::find(r.writtenIn.begin(), r.writtenIn.end(), t) == r.writtenIn.end()) r.writtenIn.push_back(t);
    } else {
      r.ok = false, r.error = err;
      left.push_back(id);
    }
  }
  if (changed) guardar(e, nullptr);
  r.which = left;
  r.pending = (int)left.size();
  if (escribir) setStoresMark(!left.empty());
  return r;
}

bool vigilar(Vigia &v, const std::vector<std::string> &(*appids)(), Resultado &r) {
  r = Resultado{};
  watchStores();   /* (1.98) */
  if (!hayMarca()) {
    v = Vigia{};
    return false;
  }
  if (steamAbierto()) {
    v.sinSteam = 0;
    return false;
  }
  if (++v.sinSteam < 2) return false;
  v.sinSteam = 0;
  r = aplicar(appids(), true);
  if (r.ok) {
    v.fallos = 0;
  } else if (++v.fallos >= 5) {
    quitarMarca();
    v.fallos = 0;
  }
  return true;
}

std::vector<std::string> superposicionApagada(const std::vector<std::string> &appids) {
  std::vector<std::string> sal;
  std::string txt, e;
  NodoVdf raiz;
  if (!readSmallFile(rutaLocalconfig(), txt) || !parsearVdf(txt, raiz, &e)) return sal;
  const Estado est = cargar();
  for (const std::string &id : appids) {
    const NodoVdf *o = superposicionDe(raiz, id);
    if (!o || o->valor != "0") continue;
    if (const auto it = est.juegos.find(id); it != est.juegos.end() && it->second.propia) continue;
    const Ajustes a = efectivo(est, id);
    const auto s = a.find("superposicion");
    if (s != a.end() && s->second != "1") continue;   /* (v1.36) it was turned off in the hub: not touched */
    if (const auto g = a.find("gamescope"); g != a.end() && g->second == "1") sal.push_back(id);
  }
  return sal;
}

std::vector<std::string> encenderSuperposicion(const std::vector<std::string> &appids, std::string *respaldo, std::string *err) {
  const auto conf = ajuste::leerServeConf();
  if (const auto it = conf.find("superposicion_gamescope"); it != conf.end() && strLower(strTrim(it->second)) == "no") return {};
  const std::vector<std::string> cuales = superposicionApagada(appids);
  if (cuales.empty() || !escribirSteam({}, respaldo, err, cuales)) return {};
  return cuales;
}

bool hayMarca() { return fileExists(rutaMarca()); }
void ponerMarca() {
  if (FILE *f = std::fopen(rutaMarca().c_str(), "we")) {
    std::fprintf(f, "%ld\n", (long)::time(nullptr));
    std::fclose(f);
  }
}
void quitarMarca() { ::unlink(rutaMarca().c_str()); }

bool legacyWrappersLeft() {
  std::map<std::string, std::string> steam;
  if (leerSteam(steam, nullptr))
    for (const auto &[id, line] : steam)
      if (std::string modern = line; game_command::modernizeWrappers(modern)) return true;
  // Store files are rewritten from their recipe; what was last written to them is kept here.
  std::string conf;
  if (!readSmallFile(rutaConf(), conf)) return false;
  for (const char *old : {"odysseyvk juego", "odysseyvk game", "spatialhub juego"})
    if (conf.find(old) != std::string::npos) return true;
  return false;
}

std::vector<std::string> staleGamescopeLines() {
  std::vector<std::string> ids;
  std::map<std::string, std::string> steam;
  if (!leerSteam(steam, nullptr)) return ids;
  const Estado e = cargar();
  for (const auto &[id, line] : steam) {
    const auto game = e.juegos.find(id);
    if (game != e.juegos.end() && game->second.propia) continue;
    const bool checkWsi = line.find("GAMESCOPE_WSI") != std::string::npos || line.find("__NV_DISABLE_EXPLICIT_SYNC") != std::string::npos;
    const bool checkDevice = game != e.juegos.end() && game->second.visto && game->second.lineaSteam == line &&
                             line.find("gamescope") != std::string::npos;
    if (!checkWsi && !checkDevice) continue;
    Leida l;
    if (!leerLinea(line, l, generatorOf(e, id))) continue;
    if (checkDevice && l.gamescopeSeparator != std::string::npos && !l.gamescopeHasDevice && !recipeOf(e, id).gamescopeRenderDevice.empty()) {
      ids.push_back(id);
      continue;
    }
    if (!checkWsi) continue;
    Ajustes chk = efectivo(e, "");
    for (const auto &[k, v] : l.ajustes) chk[k] = v;
    chk[kGeneratorKey] = launchdecision::name(generatorOf(e, id));
    if (!ignoredWsiWords(chk).empty()) ids.push_back(id);
  }
  return ids;
}

/* ---- what is installed ---- */
namespace {
/* where the Vulkan loader looks for the implicit layers (those turned on with a variable), and the PATH's folders: if any
   changes, it is looked at again */
std::vector<std::string> carpetasCapas() {
  std::vector<std::string> v;
  auto lista = [&](const char *var, const char *defecto, const char *sufijo) {
    const char *e = std::getenv(var);
    std::string t = e && *e ? e : defecto;
    size_t i = 0;
    while (i <= t.size()) {
      const size_t j = std::min(t.find(':', i), t.size());
      if (j > i) v.push_back(t.substr(i, j - i) + sufijo);
      i = j + 1;
    }
  };
  const char *home = std::getenv("HOME");
  const std::string h = home ? home : "";
  const char *xc = std::getenv("XDG_CONFIG_HOME");
  v.push_back((xc && *xc ? std::string(xc) : h + "/.config") + "/vulkan/implicit_layer.d");
  lista("XDG_CONFIG_DIRS", "/etc/xdg", "/vulkan/implicit_layer.d");
  v.push_back("/etc/vulkan/implicit_layer.d");
  const char *xd = std::getenv("XDG_DATA_HOME");
  v.push_back((xd && *xd ? std::string(xd) : h + "/.local/share") + "/vulkan/implicit_layer.d");
  lista("XDG_DATA_DIRS", "/usr/local/share:/usr/share", "/vulkan/implicit_layer.d");
  for (const char *d : {"/usr/local/share/vulkan/implicit_layer.d", "/usr/share/vulkan/implicit_layer.d"})
    if (std::find(v.begin(), v.end(), d) == v.end()) v.push_back(d);
  return v;
}
std::vector<std::string> carpetasPath() {
  std::vector<std::string> v;
  const char *p = std::getenv("PATH");
  const std::string t = p ? p : "";
  size_t i = 0;
  while (i <= t.size()) {
    const size_t j = std::min(t.find(':', i), t.size());
    if (j > i) v.push_back(t.substr(i, j - i));
    i = j + 1;
  }
  /* the service may start with a short PATH */
  const char *home = std::getenv("HOME");
  for (const std::string &d : {std::string(home ? home : "") + "/.local/bin", std::string("/usr/local/bin"), std::string("/usr/bin")})
    if (std::find(v.begin(), v.end(), d) == v.end()) v.push_back(d);
  return v;
}

std::string sellosCarpetas() {
  std::string s;
  for (const std::string &d : carpetasCapas()) s += sello(d) + "|";
  for (const std::string &d : carpetasPath()) s += sello(d) + "|";
  return s;
}

/* the variables that turn some implicit layer on: the inside of each "enable_environment" */
std::vector<std::string> variablesDeCapas() {
  std::vector<std::string> vars;
  for (const std::string &d : carpetasCapas()) {
    std::error_code ec;
    for (const auto &f : std::filesystem::directory_iterator(d, ec)) {
      if (f.path().extension() != ".json") continue;
      std::string t;
      if (!readSmallFile(f.path().string(), t)) continue;
      for (size_t i = t.find("\"enable_environment\""); i != std::string::npos; i = t.find("\"enable_environment\"", i + 1)) {
        const size_t a = t.find('{', i), b = a == std::string::npos ? a : t.find('}', a);
        if (b == std::string::npos) break;
        /* the keys: what is between quotes right before each ':' */
        size_t k = a;
        while ((k = t.find('"', k + 1)) != std::string::npos && k < b) {
          const size_t fin = t.find('"', k + 1);
          if (fin == std::string::npos || fin > b) break;
          size_t m = fin + 1;
          while (m < b && std::isspace((unsigned char)t[m])) m++;
          if (m < b && t[m] == ':') vars.push_back(t.substr(k + 1, fin - k - 1));
          k = fin;
        }
      }
    }
  }
  return vars;
}

bool hayComando(const std::string &nombre) {
  for (const std::string &d : carpetasPath()) {
    const std::string r = d + "/" + nombre;
    struct stat sb {};
    if (::stat(r.c_str(), &sb) == 0 && S_ISREG(sb.st_mode) && ::access(r.c_str(), X_OK) == 0) return true;
  }
  return false;
}
}  // namespace

bool instalado(const std::string &clave) {
  static std::string sellos;
  static std::map<std::string, bool> hay;
  const std::string ahora = sellosCarpetas();
  if (ahora != sellos || hay.empty()) {
    sellos = ahora;
    hay.clear();
    const std::vector<std::string> vars = variablesDeCapas();
    for (const Variable &v : kVariables) hay[v.clave] = std::find(vars.begin(), vars.end(), v.nombre) != vars.end();
    hay["vkdaedalus_run"] = hayComando("vkdaedalus-run");
    hay["gamescope"] = hay["reescalado"] = hay["hdr_gamescope"] = hayComando("gamescope");
    Secundaria s;
    hay["nf_offload"] = hay["neural_forge"] && secundariaNf(s);   /* (v1.18) Neural Forge's layer and a second NVIDIA */
  }
  const auto it = hay.find(clave);
  return it == hay.end() || it->second;
}

namespace {
std::string findNeuralForgeLayer();
}
std::string neuralForgeLayerPath() {
  if (const char *c = std::getenv("ODYSSEYVK_NEURAL_FORGE_LAYER")) return std::string(c) == "-" ? std::string() : std::string(c);
  /* asked for each line that is made: the manifests are only read again when their folders change */
  static std::string stamp = "\x01", kept;
  if (const std::string now = sellosCarpetas(); now != stamp) stamp = now, kept = findNeuralForgeLayer();
  return kept;
}
namespace {
std::string findNeuralForgeLayer() {
  /* the manifest the Vulkan loader turns on with NEURAL_FORGE_ENABLE says where its library is */
  for (const std::string &d : carpetasCapas()) {
    std::error_code ec;
    for (const auto &f : std::filesystem::directory_iterator(d, ec)) {
      if (f.path().extension() != ".json") continue;
      std::string t;
      if (!readSmallFile(f.path().string(), t) || t.find("\"NEURAL_FORGE_ENABLE\"") == std::string::npos) continue;
      const size_t key = t.find("\"library_path\"");
      const size_t open = key == std::string::npos ? key : t.find('"', t.find(':', key));
      const size_t close = open == std::string::npos ? open : t.find('"', open + 1);
      if (close == std::string::npos) continue;
      const std::filesystem::path lib = t.substr(open + 1, close - open - 1);
      /* a bare name is looked up by the loader in the system's library folders: not followed here */
      if (lib.is_absolute()) return lib.string();
      if (lib.has_parent_path()) return (f.path().parent_path() / lib).lexically_normal().string();
    }
  }
  if (const char *home = std::getenv("HOME")) {
    const std::string own = std::string(home) + "/.local/share/neural-forge/lib/neural-forge/libneural_forge_layer.so";
    if (fileExists(own)) return own;
  }
  return {};
}
}  // namespace

launchdecision::NfLayer neuralForgeLayer() {
  /* about 10 MB, read whole: only again when the file is another one (its path, size or date) */
  static std::string stamp = "\x01";
  static launchdecision::NfLayer kept;
  const std::string path = neuralForgeLayerPath();
  const std::string now = path + "|" + (path.empty() ? std::string() : sello(path));
  if (now == stamp) return kept;
  stamp = now, kept = launchdecision::NfLayer{};
  std::ifstream f(path, std::ios::binary);
  if (path.empty() || !f) return kept;
  std::stringstream bytes;
  bytes << f.rdbuf();
  kept = nfctl::layerIn(bytes.str());
  return kept;
}

const char *excluyente(const std::string &clave) {
  if (clave == "vkdaedalus") return "vkdaedalus_run";
  if (clave == "vkdaedalus_run") return "vkdaedalus";
  return "";
}

std::string firma() {
  /* (1.98) and the other stores' mark and which of them are open */
  std::string storesOpen;
  for (int t = stores::kHeroic; t < stores::kCount; t++) storesOpen += stores::isOpen(t) ? "A" : "C";
  return sello(rutaLocalconfig()) + "|" + sello(rutaConf()) + "|" + sello(rutaMarca()) + "|" + (steamAbierto() ? "A" : "C") +
         "|" + sellosCarpetas() + "|" + sello(storesMarkPath()) + storesOpen;
}

/* (v1.18) see integraciones.h */
std::vector<Detectado> detectarParametros(const Estado &e) {
  std::vector<Detectado> v;
  /* those that already have their switch or are set by something else by itself */
  auto conocida = [](const std::string &var) {
    for (const char *k : {"ODYSSEYVK", "MANGOHUD", "ENABLE_VKDAEDALUS", "NEURAL_FORGE_", "ENABLE_VKBASALT", "ENABLE_MAKO", "MAKO_FG_HOST",
                          "ENABLE_VK_LAYER_VALVE_", "ENABLE_GAMESCOPE_WSI", "DISABLE_GAMESCOPE_WSI", "SteamAppId", "STEAM_"})
      if (var.rfind(k, 0) == 0) return true;
    return false;
  };
  auto pon = [&](const std::string &pieza, const std::string &origen) {
    if (!paramspropios::valida(pieza) || conocida(paramspropios::variableDe(pieza))) return;
    for (const Detectado &d : v)
      if (d.pieza == pieza) return;
    v.push_back({pieza, origen});
  };
  /* the layers: each "enable_environment": { "VAR": "value" }, with the manifest's "name" */
  for (const std::string &d : carpetasCapas()) {
    std::error_code ec;
    for (const auto &f : std::filesystem::directory_iterator(d, ec)) {
      if (f.path().extension() != ".json") continue;
      std::string t;
      if (!readSmallFile(f.path().string(), t)) continue;
      for (size_t i = t.find("\"enable_environment\""); i != std::string::npos; i = t.find("\"enable_environment\"", i + 1)) {
        const size_t a = t.find('{', i), b = a == std::string::npos ? a : t.find('}', a);
        if (b == std::string::npos) break;
        /* its layer's name: the nearest "name" in front (a manifest may bring several) */
        std::string nombre = f.path().stem().string();
        if (const size_t n = t.rfind("\"name\"", i); n != std::string::npos) {
          const size_t dp = t.find(':', n);
          const size_t c1 = dp == std::string::npos ? dp : t.find('"', dp);
          const size_t c2 = c1 == std::string::npos ? c1 : t.find('"', c1 + 1);
          if (c2 != std::string::npos && c2 < i) nombre = t.substr(c1 + 1, c2 - c1 - 1);
        }
        size_t k = a;
        while ((k = t.find('"', k + 1)) != std::string::npos && k < b) {
          const size_t fin = t.find('"', k + 1);
          if (fin == std::string::npos || fin > b) break;
          size_t m = fin + 1;
          while (m < b && std::isspace((unsigned char)t[m])) m++;
          if (m >= b || t[m] != ':') {
            k = fin;
            continue;
          }
          const size_t v1 = t.find('"', m), v2 = v1 == std::string::npos ? v1 : t.find('"', v1 + 1);
          if (v2 == std::string::npos || v2 > b) break;
          pon(t.substr(k + 1, fin - k - 1) + "=" + t.substr(v1 + 1, v2 - v1 - 1), nombre);
          k = v2;
        }
      }
    }
  }
  /* and what there is written in «Otros parametros» */
  auto deOtros = [&](const Ajustes &a) {
    const auto it = a.find("otros");
    if (it == a.end()) return;
    for (const std::string &p : paramspropios::piezas(it->second)) pon(p, "Steam");
  };
  deOtros(e.todos);
  for (const auto &j : e.juegos) deOtros(j.second.propios);
  return v;
}

/* (v1.86) see integraciones.h */
std::vector<Detectado> detect(ownlist::Kind k, const Estado &e) {
  if (k == ownlist::kVariables) return detectarParametros(e);
  std::vector<Detectado> v;
  auto add = [&](const std::string &piece, const std::string &origin) {
    if (ownlist::check(k, piece) != ownlist::kOk) return;
    for (const Detectado &d : v)
      if (d.pieza == piece) return;
    v.push_back({piece, origin});
  };
  if (k == ownlist::kCommands) {
    /* those that work alone, without having to be told anything */
    static const struct { const char *command, *what; } kAlone[] = {{"gamemoderun", "GameMode"}, {"game-performance", "CachyOS"}, {"prime-run", "NVIDIA PRIME"},
                                                                    {"obs-gamecapture", "OBS"}, {"dlss-swapper", "CachyOS"}, {"zink-run", "Zink"}};
    for (const auto &a : kAlone)
      if (hayComando(a.command)) add(a.command, a.what);
  }
  auto written = [&](const Ajustes &a) {
    const auto it = a.find(ownlist::about(k).key);
    if (it == a.end()) return;
    for (const ownlist::Piece &p : ownlist::pieces(k, it->second, {})) add(p.text, "Steam");
  };
  written(e.todos);
  for (const auto &j : e.juegos) written(j.second.propios);
  return v;
}

}  // namespace integ

std::string gpus::displayCard3d() { return integ::displayCard3d(); }
