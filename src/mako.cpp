/* (v1.18) MAKO's frame generation: its conf.toml (see mako.h) */
#include "mako.h"

#include "game_exe.h"

#include "idioma.h"
#include "util.h"

#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#ifndef _WIN32
#include <sys/wait.h>
#endif
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace mako {
namespace {

/* a line without its comment (a # outside quotes) and without spaces at the sides */
std::string sinComentario(const std::string &l) {
  char comilla = 0;
  for (size_t i = 0; i < l.size(); i++) {
    const char c = l[i];
    if (comilla) {
      if (c == comilla) comilla = 0;
    } else if (c == '\'' || c == '"') {
      comilla = c;
    } else if (c == '#') {
      return strTrim(l.substr(0, i));
    }
  }
  return strTrim(l);
}

/* the key of a «clave = valor» line (empty if it is not one) and its value */
bool parClave(const std::string &linea, std::string &clave, std::string &valor) {
  const std::string l = sinComentario(linea);
  const size_t ig = l.find('=');
  if (l.empty() || l[0] == '[' || ig == std::string::npos) return false;
  clave = strTrim(l.substr(0, ig));
  valor = strTrim(l.substr(ig + 1));
  return !clave.empty();
}

/* the quoted strings of a value («'a'», «['a', "b"]») */
std::vector<std::string> cadenas(const std::string &v) {
  std::vector<std::string> r;
  for (size_t i = 0; i < v.size(); i++) {
    const char c = v[i];
    if (c != '\'' && c != '"') continue;
    const size_t f = v.find(c, i + 1);
    if (f == std::string::npos) break;
    r.push_back(v.substr(i + 1, f - i - 1));
    i = f;
  }
  return r;
}

std::string sinComillas(const std::string &v) {
  const std::vector<std::string> c = cadenas(v);
  return c.empty() ? v : c.front();
}

/* a [[profile]]: from line `ini` (the header) to `fin` (not included) */
struct Bloque {
  size_t ini = 0, fin = 0;
  std::vector<std::string> juegos;   /* its active_in */
};

std::vector<Bloque> bloques(const std::vector<std::string> &lineas) {
  std::vector<Bloque> r;
  for (size_t i = 0; i < lineas.size(); i++) {
    if (sinComentario(lineas[i]) != "[[profile]]") continue;
    Bloque b;
    b.ini = i;
    size_t j = i + 1;
    while (j < lineas.size()) {
      const std::string l = sinComentario(lineas[j]);
      if (!l.empty() && l[0] == '[' && (l.rfind("[[", 0) == 0 || l.find('=') == std::string::npos)) break;   /* another table */
      std::string k, v;
      if (parClave(lineas[j], k, v) && k == "active_in") {
        std::string todo = v;
        /* a list that goes on in the lines below, up to its «]» */
        if (!v.empty() && v[0] == '[' && v.find(']') == std::string::npos)
          while (j + 1 < lineas.size()) {
            j++;
            const std::string m = sinComentario(lineas[j]);
            todo += " " + m;
            if (m.find(']') != std::string::npos) break;
          }
        b.juegos = cadenas(todo);
      }
      j++;
    }
    b.fin = j;
    r.push_back(b);
    i = j - 1;
  }
  return r;
}

bool nombra(const Bloque &b, const std::string &exe) {
  for (const std::string &j : b.juegos)
    if (j == exe || strLower(j) == strLower(exe)) return true;
  return false;
}

bool leerLineas(std::vector<std::string> &lineas) {
  std::ifstream f(rutaConf());
  if (!f) return false;
  std::string l;
  while (std::getline(f, l)) lineas.push_back(l);
  return true;
}

std::string citar(const std::string &s) {
  if (s.find('\'') == std::string::npos) return "'" + s + "'";
  std::string r = "\"";
  for (char c : s) r += (c == '"' || c == '\\') ? std::string("\\") + c : std::string(1, c);
  return r + "\"";
}

/* `mako-cli validate -c`: true if it validates or if mako-cli is not there (then it cannot be checked) */
bool valida(const std::string &ruta, std::string *err) {
  const std::string orden = "timeout 15 mako-cli validate -c " + shellQuoted(ruta) + " 2>&1";
  std::string sal;
  const int rc = runCapture(orden, sal);
  if (rc == 127 || sal.find("not found") != std::string::npos) return true;   /* without mako-cli */
  if (rc == 0 && sal.find("success") != std::string::npos) return true;
  if (err) *err = strTrim(sal.empty() ? std::string("mako-cli no la dio por buena") : sal);
  return false;
}

/* the copy of before, once per process (and the first one of all stays) */
void respaldar(const std::string &ruta) {
  static bool hecho = false;
  if (hecho || !fileExists(ruta)) return;
  hecho = true;
  const std::string dir = rutaEstadoOdyssey("mako");
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  char fecha[32];
  const std::time_t t = std::time(nullptr);
  std::strftime(fecha, sizeof fecha, "%Y%m%d-%H%M%S", std::localtime(&t));
  std::filesystem::copy_file(ruta, dir + "/conf-" + fecha + ".toml", std::filesystem::copy_options::overwrite_existing, ec);
  if (!fileExists(dir + "/conf-antes-de-odysseyvk.toml"))
    std::filesystem::copy_file(ruta, dir + "/conf-antes-de-odysseyvk.toml", ec);
}

}  // namespace

bool instalado(bool refresh) {
  // The settings panel can stay open while an external package transaction runs.
  static thread_local auto checked = std::chrono::steady_clock::time_point::min();
  static thread_local bool present = false;
  const auto now = std::chrono::steady_clock::now();
  if (!refresh && checked != std::chrono::steady_clock::time_point::min() && now - checked < std::chrono::seconds(2)) return present;
  checked = now;
  std::vector<std::string> dirs = {"/usr/share/vulkan/implicit_layer.d", "/usr/local/share/vulkan/implicit_layer.d",
                                   "/etc/vulkan/implicit_layer.d"};
  if (const char *home = std::getenv("HOME")) dirs.push_back(std::string(home) + "/.local/share/vulkan/implicit_layer.d");
  present = std::any_of(dirs.begin(), dirs.end(), [](const std::string &dir) { return fileExists(dir + "/VkLayer_MAKO_render.json"); });
  return present;
}

/* (3.2.18) see mako.h */
bool capa32() {
  if (const char *e = std::getenv("ODYSSEYVK_MAKO_32"); e && (e[0] == '0' || e[0] == '1')) return e[0] == '1';
  std::vector<std::string> dirs = {"/usr/share/vulkan/implicit_layer.d", "/usr/local/share/vulkan/implicit_layer.d",
                                   "/etc/vulkan/implicit_layer.d"};
  if (const char *home = std::getenv("HOME")) dirs.push_back(std::string(home) + "/.local/share/vulkan/implicit_layer.d");
  for (const std::string &dir : dirs) {
    std::error_code ec;
    for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
      const std::string name = it->path().filename().string();
      std::string txt;
      if (name.rfind("VkLayer_MAKO_render", 0) != 0 || !readSmallFile(it->path().string(), txt)) continue;
      const size_t k = txt.find("\"library_arch\"");
      if (k == std::string::npos) continue;
      const size_t a = txt.find('"', txt.find(':', k) + 1);
      if (a != std::string::npos && txt.compare(a + 1, 2, "32") == 0) return true;
    }
  }
  for (const char *lib : {"/usr/lib32/libmako-render.so", "/usr/lib/i386-linux-gnu/libmako-render.so", "/usr/lib/i686-linux-gnu/libmako-render.so"})
    if (fileExists(lib)) return true;
  return false;
}

/* ---- MAKO FG (see mako.h) ---- */
const char *const kVersionGenerador = "1.24";

namespace {
/* the Hugging Face revision measured on 27 Nov (that of its tag V1.24). The SHA-256 are those of its MANIFEST.json
   (and those of MANIFEST.json and version.json, which do not name themselves, measured when downloaded that day) */
const char *const kOrigen = "https://huggingface.co/eugeniosegala/MAKO-FG/resolve/18d7d690515a658c993f84029b245cb710cb83f2";

bool programa(const std::string &ruta) {
  std::error_code ec;
  return !ruta.empty() && std::filesystem::is_regular_file(ruta, ec) && ::access(ruta.c_str(), X_OK) == 0;
}

/* the library of MAKO's layer, from its manifest's `library_path`: absolute, next to the manifest or, with the name
   alone, where the loader would look for it */
std::string bibliotecaMako() {
  std::vector<std::string> dirs = {"/usr/share/vulkan/implicit_layer.d", "/usr/local/share/vulkan/implicit_layer.d",
                                   "/etc/vulkan/implicit_layer.d"};
  if (const char *h = std::getenv("HOME")) dirs.push_back(std::string(h) + "/.local/share/vulkan/implicit_layer.d");
  for (const std::string &d : dirs) {
    std::string txt;
    if (!readSmallFile(d + "/VkLayer_MAKO_render.json", txt)) continue;
    const size_t k = txt.find("\"library_path\"");
    const size_t a = k == std::string::npos ? k : txt.find('"', txt.find(':', k) + 1);
    const size_t b = a == std::string::npos ? a : txt.find('"', a + 1);
    if (b == std::string::npos) continue;
    const std::string lib = txt.substr(a + 1, b - a - 1);
    std::vector<std::string> donde;
    if (!lib.empty() && lib[0] == '/') donde.push_back(lib);
    else if (lib.find('/') != std::string::npos) donde.push_back(d + "/" + lib);
    else
      for (const char *l : {"/usr/lib/", "/usr/lib64/", "/lib/", "/lib64/", "/usr/local/lib/"}) donde.push_back(l + lib);
    for (const std::string &r : donde)
      if (fileExists(r)) return r;
  }
  return "";
}
}  // namespace

const std::vector<ArchivoGenerador> &archivosGenerador() {
  static const std::vector<ArchivoGenerador> v = {
      {"runtime/x64/bin/mako-fg-host", "mako-fg-host", "ceba4c468280bdc458c33432dd7c420a85edc7f895ba3a3a8549a25aea173b4a",
       19102344, true},
      {"model/weights.bin", "model/weights.bin", "08ed3acfefa71a6d29a208e9a64c73d6593bfc2e83eb0230fe4f8d62ff7ea781", 914, false},
      {"model/ops.spv", "model/ops.spv", "431ec6d0224111435a62e9e1235d844cc9180083e9e5c79461b47d46a2b950ea", 53432, false},
      {"model/transport.spv", "model/transport.spv", "d2285a08b046fcb40ef63254589df3e1defa43e11e8f1026dd9a10c922db992d", 24412,
       false},
      {"model/mixture.spv", "model/mixture.spv", "f5395a370e03783273c68295c1b11215e8c0c7c978e07299b68d7e843d6c0e8e", 22392, false},
      {"LICENSE", "LICENSE", "e990112837dcd5af880065d292f22f394f87c69912f957eabc54dc0285c6a7fc", 2071, false},
      {"MODEL_CARD.md", "MODEL_CARD.md", "e35681cd07e8a18f204f5be744a81b1870309bf77e017d0f182bd6327da7de36", 24315, false},
      {"runtime/THIRD_PARTY_NOTICES", "THIRD_PARTY_NOTICES", "8595328bc0da204886179891b277fcf305b7cb7194f7e7672c929a1e2cd2ce10",
       61528, false},
      {"runtime/RUNTIME.json", "RUNTIME.json", "0f4e53d4f24efab90496461e078ded7cf853ddbf3d236035c5825abb147961c2", 1348, false},
      {"MANIFEST.json", "MANIFEST.json", "88cc7852d832d26c9e5fda1367fab2a3137e3d40805dd62080e607c1e02aaef3", 3841, false},
      {"version.json", "version.json", "a381de9c62e37a2e3b75c9c6afd0917e632ea901dd6b2d2d7f3115b75d4d08de", 679, false}};
  return v;
}

long bytesGenerador() {
  long t = 0;
  for (const ArchivoGenerador &a : archivosGenerador()) t += a.bytes;
  return t;
}

std::string origenGenerador() {
  if (const char *o = entornoOdyssey("ODYSSEYVK_MAKO_FG_ORIGEN"); o && *o) return o;   /* the tests: a file:// */
  return kOrigen;
}

std::string carpetaGenerador() {
  /* like the networks (carpetaRedes): under HOME, not XDG_DATA_HOME (the tests point it at the real one for the layers) */
  const char *home = std::getenv("HOME");
  return std::string(home ? home : "/home") + "/.local/share/odysseyvk/mako-fg";
}

std::string hostSistema() {
  /* the same as MAKO's hostProgram(), without its $MAKO_FG_HOST: its library's folder D and D/../lib/mako-fg,
     D/../../lib64/mako-fg and D/mako-fg */
  const std::string lib = bibliotecaMako();
  if (lib.empty()) return "";
  std::error_code ec;
  const std::filesystem::path d = std::filesystem::canonical(lib, ec).parent_path();
  if (ec) return "";
  for (const std::filesystem::path &c : {d.parent_path() / "lib/mako-fg/mako-fg-host",
                                         d.parent_path().parent_path() / "lib64/mako-fg/mako-fg-host", d / "mako-fg/mako-fg-host"})
    if (programa(c.string())) return c.string();
  return "";
}

std::string hostPropio() {
  /* whole: the program with its size and the version mark the installation put on finishing (the last thing it writes) */
  const std::string d = carpetaGenerador();
  const std::string h = d + "/mako-fg-host";
  struct stat sb {};
  if (!programa(h) || ::stat(h.c_str(), &sb) != 0 || (long)sb.st_size != archivosGenerador()[0].bytes) return "";
  std::string marca;
  if (!readSmallFile(d + "/instalado", marca) || marca.find(std::string("version = ") + kVersionGenerador) == std::string::npos)
    return "";
  return h;
}

std::string hostParaJuegos() {
  /* asked by the Integraciones lines, one per game: it is looked at again at most every 2 s */
  static std::string ultimo;
  static std::chrono::steady_clock::time_point cuando{};
  static bool mirado = false;
  const auto t = std::chrono::steady_clock::now();
  if (!mirado || t - cuando > std::chrono::seconds(2)) {
    ultimo = hostSistema().empty() ? hostPropio() : std::string();
    cuando = t, mirado = true;
  }
  return ultimo;
}

bool generadorInstalado() {
  if (const char *h = std::getenv("MAKO_FG_HOST"); h && *h && programa(h)) return true;
  return !hostSistema().empty() || !hostPropio().empty();
}

bool generadorEnJuego(const std::string &hostDelJuego) {
  /* MAKO takes $MAKO_FG_HOST as it is, without checking that it exists: with one that leads nowhere, it does not generate */
  if (!hostDelJuego.empty()) return programa(hostDelJuego);
  return !hostSistema().empty();
}

Instalacion leerInstalacion() {
  Instalacion r;
  std::string txt;
  if (!readSmallFile(rutaEstadoOdyssey("mako-fg"), txt)) return r;
  std::map<std::string, std::string> v;
  std::istringstream in(txt);
  std::string l, c, x;
  while (std::getline(in, l))
    if (parClave(l, c, x)) v[c] = x;
  const long pid = std::atol(v["pid"].c_str());
  r.pid = pid;
  r.hecho = std::atol(v["hecho"].c_str());
  r.total = std::atol(v["total"].c_str());
  r.hora = std::atol(v["hora"].c_str());
  if (v["estado"] == "bajando") {
    /* the one that says it is downloading has to be alive still: otherwise, it was cut (killed, the computer turned off) */
    std::string cmd;
    r.enMarcha = pid > 0 && ::kill((pid_t)pid, 0) == 0 && readSmallFile("/proc/" + std::to_string(pid) + "/cmdline", cmd) &&
                 cmd.find("mako") != std::string::npos;
    if (!r.enMarcha) r.error = idioma::tr("se cortó a medias: vuelve a intentarlo");
  } else if (v["estado"] == "lista") {
    r.lista = true;
  } else if (v["estado"] == "fallo") {
    /* the reason already comes in the interface's language; the file and the detail (a code, a path), as they are */
    r.error = (v["archivo"].empty() ? std::string() : v["archivo"] + ": ") +
              (v["error"].empty() ? std::string(idioma::tr("la descarga falló")) : v["error"]) +
              (v["detalle"].empty() ? std::string() : " (" + v["detalle"] + ")");
  }
  return r;
}

std::string biblioteca() { return bibliotecaMako(); }

namespace {
std::map<std::string, std::string> leerExes() {
  std::map<std::string, std::string> m;
  std::string txt;
  if (!readSmallFile(rutaEstadoOdyssey("juegos-exe"), txt)) return m;
  std::istringstream in(txt);
  std::string l, c, v;
  while (std::getline(in, l)) {
    const size_t ig = l.find(" = ");
    if (ig != std::string::npos) m[strTrim(l.substr(0, ig))] = strTrim(l.substr(ig + 3));
  }
  return m;
}
}  // namespace

void apuntarExe(const std::string &appid, const std::string &exe) {
  if (appid.empty() || exe.empty() || exe.find('\n') != std::string::npos) return;
  if (gameexe::isWrapper(exe)) return;   /* (3.2.18) Steam's container or a launch wrapper is never the game (game_exe.h) */
  std::map<std::string, std::string> m = leerExes();
  if (m[appid] == exe) return;
  m[appid] = exe;
  const std::string ruta = rutaEstadoOdyssey("juegos-exe"), tmp = ruta + ".tmp";
  if (FILE *f = std::fopen(tmp.c_str(), "we")) {
    std::fprintf(f, "# each Steam game's executable (appid = exe), the one its MAKO profile names: noted by the viewer\n");
    for (const auto &[k, x] : m) std::fprintf(f, "%s = %s\n", k.c_str(), x.c_str());
    std::fclose(f);
    ::rename(tmp.c_str(), ruta.c_str());
  }
}

std::string appidDeExe(const std::string &exe) {
  if (exe.empty()) return {};
  for (const auto &[appid, noted] : leerExes())
    if (noted == exe) return appid;
  return {};
}

std::string exeDeJuego(const std::string &appid, const std::string &alternativa) {
  const std::map<std::string, std::string> m = leerExes();
  /* (3.2.18) a wrapper's name noted before 3.2.18 (`19680 = pv-adverb`) is not the game's: it is passed over, and the next run of
     the game notes the real one over it */
  if (const auto it = m.find(appid); it != m.end() && !it->second.empty() && !gameexe::isWrapper(it->second)) return it->second;
  /* Neural Forge's list: «Stray.exe,Stray-Win64-Shipping.exe» (without quotes) */
  std::vector<std::string> v;
  for (size_t i = 0; i < alternativa.size();) {
    const size_t j = std::min(alternativa.find(',', i), alternativa.size());
    std::string p = strTrim(alternativa.substr(i, j - i));
    p.erase(std::remove(p.begin(), p.end(), '"'), p.end());
    p.erase(std::remove(p.begin(), p.end(), '\''), p.end());
    if (!p.empty()) v.push_back(p);
    i = j + 1;
  }
  for (const std::string &x : v)
    if (x.find("Shipping") != std::string::npos) return x;
  return v.empty() ? std::string() : v.back();
}

bool lanzarInstalacion(std::string *err) {
  if (leerInstalacion().enMarcha) return true;
  return lanzarOrden("install", err);
}

bool lanzarOrden(const char *sub, std::string *err) {
#ifdef _WIN32
  /* MAKO FG is Linux's (lsfg-vk): on Windows Weft generates the frames (docs/PORT-WINDOWS.md) */
  (void)sub;
  if (err) *err = "MAKO FG is not available on Windows";
  return false;
#else
  const std::string bin = rutaProgramaPrincipal();
  const std::string registro = rutaEstadoOdyssey("mako-fg.log");
  const pid_t p = ::fork();
  if (p < 0) {
    if (err) *err = std::string("could not start SpatialHub: ") + std::strerror(errno);
    return false;
  }
  if (p == 0) {
    ::setsid();
    if (::fork() != 0) ::_exit(0);
    const int nulo = ::open("/dev/null", O_RDONLY);
    /* appending: a second click right after starts another one that stops at the lock, and it must not erase the first
       one's */
    const int log = ::open(registro.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (nulo >= 0) ::dup2(nulo, 0);
    if (log >= 0) ::dup2(log, 1), ::dup2(log, 2);
    for (int fd = 3; fd < 1024; fd++) ::close(fd);
    ::execlp(bin.c_str(), bin.c_str(), "mako", sub, (char *)nullptr);
    ::_exit(127);
  }
  int st = 0;
  while (::waitpid(p, &st, 0) < 0 && errno == EINTR) {
  }
  return true;
#endif
}

std::string dllLossless() {
  /* the one [global] dll says */
  std::vector<std::string> lineas;
  if (leerLineas(lineas)) {
    bool enGlobal = false;
    for (const std::string &l : lineas) {
      const std::string s = sinComentario(l);
      if (!s.empty() && s[0] == '[') enGlobal = s == "[global]";
      std::string k, v;
      if (enGlobal && parClave(l, k, v) && k == "dll") {
        const std::string r = sinComillas(v);
        if (!r.empty() && fileExists(r)) return r;
      }
    }
  }
  /* the Lossless Scaling folder of each Steam library */
  const char *h = std::getenv("HOME");
  const std::string home = h ? h : "";
  std::vector<std::string> bibliotecas;
  for (const char *raiz : {"/.local/share/Steam", "/.steam/steam", "/.steam/debian-installation",
                           "/.var/app/com.valvesoftware.Steam/.local/share/Steam"}) {
    const std::string r = home + raiz;
    bibliotecas.push_back(r);
    std::string vdf;
    if (!readSmallFile(r + "/steamapps/libraryfolders.vdf", vdf)) continue;
    for (size_t p = vdf.find("\"path\""); p != std::string::npos; p = vdf.find("\"path\"", p + 6)) {
      const size_t a = vdf.find('"', p + 6), b = a == std::string::npos ? a : vdf.find('"', a + 1);
      if (a != std::string::npos && b != std::string::npos) bibliotecas.push_back(vdf.substr(a + 1, b - a - 1));
    }
  }
  for (const std::string &b : bibliotecas) {
    const std::string r = b + "/steamapps/common/Lossless Scaling/Lossless.dll";
    if (fileExists(r)) return r;
  }
  return {};
}

std::string dllLsfgVk() {
  const char *h = std::getenv("HOME");
  const std::string home = h ? h : "";
  std::vector<std::string> bibliotecas;
  for (const char *raiz : {"/.local/share/Steam", "/.steam/steam", "/.steam/debian-installation",
                           "/.var/app/com.valvesoftware.Steam/.local/share/Steam"}) {
    const std::string r = home + raiz;
    bibliotecas.push_back(r);
    std::string vdf;
    if (!readSmallFile(r + "/steamapps/libraryfolders.vdf", vdf)) continue;
    for (size_t p = vdf.find("\"path\""); p != std::string::npos; p = vdf.find("\"path\"", p + 6)) {
      const size_t a = vdf.find('"', p + 6), b = a == std::string::npos ? a : vdf.find('"', a + 1);
      if (a != std::string::npos && b != std::string::npos) bibliotecas.push_back(vdf.substr(a + 1, b - a - 1));
    }
  }
  for (const std::string &b : bibliotecas) {
    const std::string r = b + "/steamapps/common/Lossless Scaling/lsfg-vk.dll";
    if (fileExists(r)) return r;
  }
  return {};
}

bool lsfgVkInstalado() {
  if (const char *e = std::getenv("ODYSSEYVK_LSFGVK"); e && *e) return e[0] == '1';
  const char *h = std::getenv("HOME");
  const char *xd = std::getenv("XDG_DATA_HOME");
  const std::string datos = xd && *xd ? std::string(xd) : std::string(h ? h : "") + "/.local/share";
  for (const std::string &dir : {datos + "/vulkan/implicit_layer.d/", std::string("/usr/share/vulkan/implicit_layer.d/"),
                                 std::string("/usr/local/share/vulkan/implicit_layer.d/"), std::string("/etc/vulkan/implicit_layer.d/")})
    for (const char *m : {"VkLayer_LSFGVK_frame_generation.json", "VkLayer_LS_frame_generation.json", "VkLayer_LSFGVK.json"})
      if (fileExists(dir + m)) return true;
  return false;
}

std::string asegurarDll(bool *escrita, std::string *err) {
  if (escrita) *escrita = false;
  const std::string dll = dllLossless();
  if (dll.empty()) return {};
  const std::string ruta = rutaConf();
  std::vector<std::string> lineas;
  const bool habia = leerLineas(lineas);
  if (!habia) lineas = {"version = 2", ""};
  /* [global]: its header and, if it has one, its `dll` (the one not commented out) */
  long cab = -1, linDll = -1, primera = -1;
  bool enGlobal = false;
  for (size_t i = 0; i < lineas.size(); i++) {
    const std::string s = sinComentario(lineas[i]);
    if (!s.empty() && s[0] == '[') {
      if (primera < 0) primera = (long)i;
      enGlobal = s == "[global]";
      if (enGlobal && cab < 0) cab = (long)i;
    }
    std::string k, v;
    if (enGlobal && linDll < 0 && parClave(lineas[i], k, v) && k == "dll") {
      if (sinComillas(v) == dll) return dll;   /* already noted */
      linDll = (long)i;
    }
  }
  const std::string nueva = "dll = " + citar(dll);
  if (linDll >= 0) lineas[(size_t)linDll] = nueva;
  else if (cab >= 0) lineas.insert(lineas.begin() + cab + 1, nueva);
  else {
    const long en = primera >= 0 ? primera : (long)lineas.size();
    lineas.insert(lineas.begin() + en, {"[global]", nueva, ""});
  }
  std::string texto;
  for (const std::string &l : lineas) texto += l + "\n";
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::path(ruta).parent_path(), ec);
  const std::string tmp = ruta + ".odysseyvk-nuevo";
  {
    std::ofstream o(tmp, std::ios::trunc);
    if (!o) {
      if (err) *err = "no se puede escribir " + tmp + ": " + std::strerror(errno);
      return dll;
    }
    o << texto;
  }
  if (!valida(tmp, err)) {
    std::remove(tmp.c_str());
    return dll;
  }
  struct stat sb {};
  if (habia && ::stat(ruta.c_str(), &sb) == 0) ::chmod(tmp.c_str(), sb.st_mode & 07777);
  else ::chmod(tmp.c_str(), 0600);
  respaldar(ruta);
  if (std::rename(tmp.c_str(), ruta.c_str()) != 0) {
    if (err) *err = std::string("no se pudo cambiar el fichero: ") + std::strerror(errno);
    std::remove(tmp.c_str());
    return dll;
  }
  if (escrita) *escrita = true;
  return dll;
}

std::string rutaConf() {
  if (const char *c = std::getenv("MAKO_CONFIG"); c && *c) return c;
  const char *xc = std::getenv("XDG_CONFIG_HOME");
  const char *h = std::getenv("HOME");
  return (xc && *xc ? std::string(xc) : std::string(h ? h : "") + "/.config") + "/mako-render/conf.toml";
}

Perfil leer(const std::string &exe) {
  Perfil p;
  std::vector<std::string> lineas;
  if (exe.empty() || !leerLineas(lineas)) return p;
  for (const Bloque &b : bloques(lineas)) {
    if (!nombra(b, exe)) continue;
    p.existe = true;
    for (size_t i = b.ini + 1; i < b.fin; i++) {
      std::string k, v;
      if (!parClave(lineas[i], k, v)) continue;
      if (k == "name") p.nombre = sinComillas(v);
      else if (k == "frame_generation_enabled") p.puesta = v == "true";
      else if (k == "multiplier") p.multiplicador = std::atoi(v.c_str());
      else if (k == "adaptive") p.adaptativa = v == "true", p.adaptativaDicha = true;
      else if (k == "target_fps") p.objetivo = std::atoi(v.c_str());
      else if (k == "flow_scale") p.flujo = std::atof(v.c_str());
      else if (k == "performance_mode") p.rendimiento = v == "true";
      else if (k == "frame_generation_provisioned") p.provista = v == "true";
      else if (k == "mailbox_presentation_compatibility") p.mailbox = v == "true";
      else if (k == "gpu") p.tarjeta = sinComillas(v);
      else if (k == "frame_generation_model") p.modelo = sinComillas(v);
      else if (k == "scaling_enabled") p.escala = v == "true";
      else if (k == "scaling_method") p.escalaMetodo = sinComillas(v);
      else if (k == "scaling_factor") p.escalaFactor = std::atof(v.c_str());
      else if (k == "scaling_sharpness") p.escalaNitidez = std::atof(v.c_str());
    }
    break;
  }
  if (p.modelo.empty()) p.modelo = "mako-fg";   /* MAKO's defaults */
  if (p.escalaMetodo.empty()) p.escalaMetodo = "mako";
  return p;
}

std::vector<std::string> juegosConPerfil() {
  std::vector<std::string> out, lineas;
  if (!leerLineas(lineas)) return out;
  for (const Bloque &b : bloques(lineas))
    for (const std::string &j : b.juegos)
      if (!j.empty() && std::find(out.begin(), out.end(), j) == out.end()) out.push_back(j);
  return out;
}

bool fijar(const std::string &exe, const std::map<std::string, std::string> &claves, std::string *err) {
  if (exe.empty()) {
    if (err) *err = "no se sabe el ejecutable del juego";
    return false;
  }
  const std::string ruta = rutaConf();
  std::vector<std::string> lineas;
  const bool habia = leerLineas(lineas);
  if (!habia) lineas = {"version = 2", ""};
  const std::vector<Bloque> bs = bloques(lineas);
  const Bloque *b = nullptr;
  for (const Bloque &x : bs)
    if (nombra(x, exe)) {
      b = &x;
      break;
    }
  if (b) {
    /* the profile that already names the game: each key in its line, or behind `name` (or the header) */
    size_t fin = b->fin, tras = b->ini + 1;
    for (size_t i = b->ini + 1; i < fin; i++) {
      std::string k, v;
      if (parClave(lineas[i], k, v) && k == "name") tras = i + 1;
    }
    for (const auto &[clave, valor] : claves) {
      bool puesta = false;
      for (size_t i = b->ini + 1; i < fin; i++) {
        std::string k, v;
        if (parClave(lineas[i], k, v) && k == clave) {
          if (valor.empty()) {
            lineas.erase(lineas.begin() + (long)i);   /* remove it */
            fin--;
            if (tras > i) tras--;
          } else {
            lineas[i] = clave + " = " + valor;
          }
          puesta = true;
          break;
        }
      }
      if (!puesta && !valor.empty()) {
        lineas.insert(lineas.begin() + (long)tras, clave + " = " + valor);
        fin++, tras++;
      }
    }
  } else {
    /* a new one, at the end */
    if (!lineas.empty() && !strTrim(lineas.back()).empty()) lineas.push_back("");
    lineas.push_back("[[profile]]");
    lineas.push_back("name = " + citar("OdysseyVK · " + exe));
    lineas.push_back("active_in = " + citar(exe));
    if (!claves.count("frame_generation_provisioned")) lineas.push_back("frame_generation_provisioned = true");
    for (const auto &[clave, valor] : claves)
      if (!valor.empty()) lineas.push_back(clave + " = " + valor);
  }
  std::string texto;
  for (const std::string &l : lineas) texto += l + "\n";
  /* apart, checked, and then in one go */
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::path(ruta).parent_path(), ec);
  const std::string tmp = ruta + ".odysseyvk-nuevo";
  {
    std::ofstream o(tmp, std::ios::trunc);
    if (!o) {
      if (err) *err = "no se puede escribir " + tmp + ": " + std::strerror(errno);
      return false;
    }
    o << texto;
  }
  if (!valida(tmp, err)) {
    std::remove(tmp.c_str());
    return false;
  }
  struct stat sb {};
  if (habia && ::stat(ruta.c_str(), &sb) == 0) ::chmod(tmp.c_str(), sb.st_mode & 07777);
  else ::chmod(tmp.c_str(), 0600);
  respaldar(ruta);
  if (std::rename(tmp.c_str(), ruta.c_str()) != 0) {
    if (err) *err = std::string("no se pudo cambiar el fichero: ") + std::strerror(errno);
    std::remove(tmp.c_str());
    return false;
  }
  return true;
}

}  // namespace mako
