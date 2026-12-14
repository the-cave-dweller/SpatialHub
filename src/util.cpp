#include "util.h"

#include "config_dir.h"
#include "gpus.h"
#include "pad_launcher.h"
#include "panel_window.h"
#include "pinned_tabs.h"
#include "shaderhub_choice.h"

#include <array>
#include <algorithm>
#include <cerrno>
#include <map>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <windows.h>
#include "plataforma.h"
#else
#include <unistd.h>
#include <sys/file.h>
#include <sys/wait.h>
#endif
#include <ctime>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

std::string strTrim(const std::string &s) {
  size_t a = 0, b = s.size();
  while (a < b && (unsigned char)s[a] <= ' ') a++;
  while (b > a && (unsigned char)s[b - 1] <= ' ') b--;
  return s.substr(a, b - a);
}

std::string strLower(std::string s) {
  for (char &c : s)
    if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
  return s;
}

static int hexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

std::vector<uint8_t> unhex(const std::string &s) {
  std::vector<uint8_t> out;
  int hi = -1;
  for (char c : s) {
    int v = hexVal(c);
    if (v < 0) continue; /* ignores separators */
    if (hi < 0) {
      hi = v;
    } else {
      out.push_back((uint8_t)((hi << 4) | v));
      hi = -1;
    }
  }
  return out;
}

std::string toHexUpper(const uint8_t *p, size_t n) {
  static const char *D = "0123456789ABCDEF";
  std::string s;
  s.reserve(2 * n);
  for (size_t i = 0; i < n; i++) {
    s.push_back(D[p[i] >> 4]);
    s.push_back(D[p[i] & 15]);
  }
  return s;
}

std::string toHexUpper(const std::vector<uint8_t> &v) {
  return toHexUpper(v.data(), v.size());
}

bool readSmallFile(const std::string &path, std::string &out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::ostringstream ss;
  ss << f.rdbuf();
  out = ss.str();
  return true;
}

std::string readFileText(const std::string &path) {
  std::string out;
  return readSmallFile(path, out) ? out : std::string();
}

std::string envText(const char *name) {
  const char *v = std::getenv(name);
  return v ? v : "";
}

std::string shellQuoted(const std::string &s) {
  std::string o = "'";
  for (char c : s) o += c == '\'' ? std::string("'\\''") : std::string(1, c);
  return o + "'";
}

std::string findInPath(const char *cmd) {
#ifdef _WIN32
  /* Windows: PATH is separated by ';', and a program is found with its .exe too */
  const char *winPath = std::getenv("PATH");
  std::istringstream dirs(winPath ? winPath : "");
  for (std::string dir; std::getline(dirs, dir, ';');) {
    if (dir.empty()) continue;
    for (const char *ext : {"", ".exe"}) {
      std::error_code ec;
      const std::string f = dir + "/" + cmd + ext;
      if (std::filesystem::is_regular_file(std::filesystem::u8path(f), ec)) return f;
    }
  }
  return "";
#endif
  const char *path = std::getenv("PATH");
  const std::string all = path && *path ? path : "/usr/local/bin:/usr/bin:/bin";
  size_t p = 0;
  while (p <= all.size()) {
    size_t q = all.find(':', p);
    if (q == std::string::npos) q = all.size();
    const std::string dir = all.substr(p, q - p);
    p = q + 1;
    if (dir.empty()) continue;
    const std::string f = dir + "/" + cmd;
    struct stat sb;
    if (::stat(f.c_str(), &sb) == 0 && S_ISREG(sb.st_mode) && ::access(f.c_str(), X_OK) == 0) return f;
  }
  return "";
}

double monotonicSeconds() {
  timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec;
}

/* ------ from the old name (odyssey3d) to the new one (odysseyvk) ------ */

/* Copies `de` into `a` without stepping on what is already there. Files only: directories are created. */
static int copiarArbol(const std::filesystem::path &de, const std::filesystem::path &a) {
  std::error_code ec;
  if (!std::filesystem::is_directory(de, ec)) return 0;
  int n = 0;
  for (std::filesystem::recursive_directory_iterator it(de, std::filesystem::directory_options::skip_permission_denied, ec), fin;
       it != fin; it.increment(ec)) {
    if (ec) break;
    const std::filesystem::path &orig = it->path();
    if (!it->is_regular_file(ec) || ec) continue;
    std::filesystem::path rel = std::filesystem::relative(orig, de, ec);
    if (ec) continue;
    /* (v1.16) the networks' folder is called models: the old name's goes there, not to a new modelos */
    if (!rel.empty() && *rel.begin() == "modelos") rel = std::filesystem::path("models") / std::filesystem::relative(rel, "modelos");
    std::filesystem::path destino = a / rel;
    if (std::filesystem::exists(destino, ec)) continue;   /* the new one rules: nothing is stepped on */
    std::filesystem::create_directories(destino.parent_path(), ec);
    std::filesystem::copy_file(orig, destino, std::filesystem::copy_options::skip_existing, ec);
    if (!ec) n++;
  }
  return n;
}

/* (v1.16) ~/.local/share/odysseyvk/modelos becomes models (Rodolfo: «en esta update actualiza el nombre de
   esa carpeta para todos los usuarios»): it is moved whole (or, if both were already there, what is missing in the new
   one), and the paths that name it in serve.conf, in the live setting and in those saved per network become the new one. It
   costs one look at a folder on each start; moving is instant (the same disk) */
static int migrarCarpetaDeRedes(const std::string &h) {
  namespace fs = std::filesystem;
  std::error_code ec;
  const fs::path base = fs::path(h) / ".local/share/odysseyvk", viejo = base / "modelos", nuevo = base / "models";
  if (fs::is_symlink(viejo, ec) || !fs::is_directory(viejo, ec)) return 0;
  int n = 0;
  if (!fs::exists(nuevo, ec)) {
    fs::rename(viejo, nuevo, ec);
    if (ec) {
      std::printf("[redes] no se pudo cambiar el nombre de %s a models: %s\n", viejo.c_str(), ec.message().c_str());
      return 0;
    }
    n = 1;
  } else {
    for (const fs::directory_entry &e : fs::directory_iterator(viejo, ec)) {
      std::error_code e2;
      const fs::path d = nuevo / e.path().filename();
      if (fs::exists(d, e2)) continue;   /* the new one's rules */
      fs::rename(e.path(), d, e2);
      if (!e2) n++;
    }
    fs::remove(viejo, ec);   /* only if it was left empty */
  }
  int rutas = 0;
  const std::string a = "/odysseyvk/modelos/", b = "/odysseyvk/models/";
  for (const std::string &f : {rutaConfigOdyssey("serve.conf"), rutaEstadoOdyssey("ajuste"), rutaAjusteOdyssey("perfiles")}) {
    std::string t;
    if (!readSmallFile(f, t) || t.find(a) == std::string::npos) continue;
    for (size_t p = t.find(a); p != std::string::npos; p = t.find(a, p + b.size())) t.replace(p, a.size(), b), rutas++;
    const std::string tmp = f + ".tmp";
    if (FILE *o = std::fopen(tmp.c_str(), "we")) {
      std::fputs(t.c_str(), o);
      std::fclose(o);
      std::error_code e3;
      fs::rename(tmp, f, e3);
    }
  }
  std::printf("[redes] la carpeta de las redes ahora es %s (%d movido%s, %d ruta%s al dia)\n", nuevo.c_str(), n, n == 1 ? "" : "s",
              rutas, rutas == 1 ? "" : "s");
  return n;
}

int migrarDatosDeViejoNombre() {
  static int hecho = -1;
  if (hecho >= 0) return hecho;
  const char *home = std::getenv("HOME");
  const std::string h = home ? home : "/home";
  /* (v1.87) the settings' folder, with its new name (config_dir.h). Before anything reads or writes there */
  {
    std::string err;
    const confdir::Moved m = confdir::move(h + "/.config", &err);
    if (m == confdir::Moved::Whole) std::printf("[config] the settings are now in %s/.config/%s (and %s leads there)\n", h.c_str(), confdir::kName, confdir::kOldName);
    else if (m == confdir::Moved::Missing) std::printf("[config] what was missing in %s/.config/%s went there from %s\n", h.c_str(), confdir::kName, confdir::kOldName);
    else if (m == confdir::Moved::Failed) std::fprintf(stderr, "[config] the settings stay in %s/.config/%s (%s)\n", h.c_str(), confdir::kOldName, err.c_str());
    if (m != confdir::Moved::Nothing) std::fflush(stdout);
  }
  const char *xdgState = std::getenv("XDG_STATE_HOME");
  struct Pareja { std::string viejo, nuevo; };
  const Pareja carpetas[] = {
      {h + "/.config/odyssey3d", confdir::in(h + "/.config")},
      {(xdgState && *xdgState ? std::string(xdgState) + "/odyssey3d" : h + "/.local/state/odyssey3d"),
       (xdgState && *xdgState ? std::string(xdgState) + "/odysseyvk" : h + "/.local/state/odysseyvk")},
      {h + "/.local/share/odyssey3d", h + "/.local/share/odysseyvk"},
  };
  int tot = 0;
  for (const Pareja &c : carpetas) {
    std::error_code ec;
    if (!std::filesystem::is_directory(c.viejo, ec)) continue;
    const int n = copiarArbol(c.viejo, c.nuevo);
    if (n > 0) {
      std::printf("[nombre] copiados %d archivos de %s a %s (lo del nombre viejo se deja intacto)\n", n,
                  c.viejo.c_str(), c.nuevo.c_str());
      tot += n;
    }
  }
  migrarCarpetaDeRedes(h);   /* afterwards: what was copied from the old name already goes to models */
  hecho = tot;
  return hecho;
}

const char *entornoOdyssey(const char *nombre) {
  if (!nombre || !*nombre) return nullptr;
  if (const char *v = std::getenv(nombre)) return v;
  /* the old name is the same with ODYSSEY3D_ instead of ODYSSEYVK_ */
  static const std::string pref = "ODYSSEYVK_", viejo = "ODYSSEY3D_";
  if (std::string(nombre).compare(0, pref.size(), pref) != 0) return nullptr;
  static std::string altern;   /* getenv needs the string to stay alive */
  altern = viejo + (nombre + pref.size());
  return std::getenv(altern.c_str());
}

std::string rutaConfigOdyssey(const char *nombre) {
#ifdef _WIN32
  return confdir::ofHome() + "/" + nombre;   /* %APPDATA%/spatialhub */
#else
  const char *home = std::getenv("HOME");
  return confdir::in(std::string(home ? home : "/home") + "/.config") + "/" + nombre;
#endif
}

std::string rutaAjusteOdyssey(const char *nombre) {
  namespace fs = std::filesystem;
  const std::string nueva = rutaConfigOdyssey(nombre);
  std::error_code ec;
  if (fs::exists(nueva, ec)) return nueva;
  fs::create_directories(fs::path(nueva).parent_path(), ec);   /* a new home: otherwise the first thing stored is lost */
  const std::string vieja = rutaEstadoOdyssey(nombre);
  if (!fs::exists(vieja, ec)) return nueva;
  fs::rename(vieja, nueva, ec);
  if (!ec) return nueva;
  /* another file system: it is copied beside its place and put there whole (a copy cut half way, with the disk full, would be
     taken for the setting the next time), and the old one is deleted */
  const std::string tmp = nueva + ".tmp" + std::to_string((long)::getpid());
  if (fs::copy_file(vieja, tmp, fs::copy_options::overwrite_existing, ec) && !fs::exists(nueva, ec)) {
    fs::rename(tmp, nueva, ec);
    if (!ec) fs::remove(vieja, ec);
  }
  fs::remove(tmp, ec);
  return nueva;
}

const std::vector<const char *> &settingsOnceInState() {
  static const std::vector<const char *> k = {"perfiles",       "seleccion",    "panel-fijado",       "panel-pestana",
                                              "panel-ventana",  "panel-raya",   "panel-secciones",    "integraciones-propias",
                                              "fg-auto.conf",   "oem-aceptado", "profundidad-juegos", "generacion-juegos",
                                              "proporcion-juegos"};
  return k;
}

std::vector<std::string> moveSettingsToConfig() {
  std::vector<std::string> left;
  for (const char *name : settingsOnceInState()) {
    std::error_code ec;
    const bool there = std::filesystem::exists(rutaAjusteOdyssey(name), ec);
    if (!there && std::filesystem::exists(rutaEstadoOdyssey(name), ec)) left.push_back(name);
  }
  return left;
}

std::string rutaEstadoOdyssey(const char *nombre) {
  const char *xdg = std::getenv("XDG_STATE_HOME");
  std::string dir;
#ifdef _WIN32
  /* Windows: %LOCALAPPDATA%/spatialhub/odysseyvk, as XDG_STATE_HOME says once plat::prepareEnvironment has set it (the
     user's settings are in %APPDATA%, rutaConfigOdyssey) */
  if (!(xdg && *xdg)) dir = confdir::windowsFolder("LOCALAPPDATA") + "/spatialhub/odysseyvk";
  else
#endif
  if (xdg && *xdg)
    dir = std::string(xdg) + "/odysseyvk";
  else {
    const char *home = std::getenv("HOME");
    dir = std::string(home ? home : "/home") + "/.local/state/odysseyvk";
  }
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::path(dir), ec);
  return dir + "/" + nombre;
}

/* the open network: since the experimental branch (26 Nov) the default is fp16 (the same network at half precision: the
   same map with 35 % less time and 260 MiB less, measured on the RTX 5080). If only the usual one (fp32) is there, that one
   is used until the light one is downloaded. */
std::string carpetaRedes() {
#ifdef _WIN32
  return confdir::windowsFolder("LOCALAPPDATA") + "/spatialhub/models/";   /* the same files as Linux's, from the same place */
#endif
  const char *home = std::getenv("HOME");
  return std::string(home ? home : "/home") + "/.local/share/odysseyvk/models/";   /* (v1.16) formerly modelos */
}
std::string rutaRedLigera() { return carpetaRedes() + "depth_anything_v2_small_fp16.onnx"; }
std::string rutaRedVieja() { return carpetaRedes() + "depth_anything_v2_small.onnx"; }

bool esRedDeVideo(const std::string &ruta) {
  const size_t p = ruta.find_last_of('/');
  return strLower(p == std::string::npos ? ruta : ruta.substr(p + 1)).find("video") != std::string::npos;
}
std::string rutaRedVideo() { return carpetaRedes() + "video_depth_anything_small_fp32.onnx"; }

/* (v1.16) see util.h. Only the cardN (not their connectors, cardN-DP-1) of vendor 0x1002 with amdgpu */
std::vector<TarjetaAmd> tarjetasAmd() {
  std::vector<TarjetaAmd> v;
  namespace fs = std::filesystem;
  std::error_code ec;
  std::vector<std::string> cards;
  for (const fs::directory_entry &e : fs::directory_iterator("/sys/class/drm", ec)) {
    const std::string n = e.path().filename().string();
    if (n.rfind("card", 0) == 0 && n.size() > 4 && n.find('-') == std::string::npos) cards.push_back(e.path().string());
  }
  std::sort(cards.begin(), cards.end());
  auto lee = [](const std::string &ruta) {
    std::string t;
    return readSmallFile(ruta, t) ? strTrim(t) : std::string();
  };
  for (const std::string &c : cards) {
    const std::string dev = c + "/device";
    if (strLower(lee(dev + "/vendor")) != "0x1002") continue;
    std::error_code e2;
    if (fs::path(fs::read_symlink(dev + "/driver", e2)).filename() != "amdgpu") continue;
    TarjetaAmd t;
    t.pci = strLower(fs::path(fs::canonical(dev, e2)).filename().string());
    const std::string total = lee(dev + "/mem_info_vram_total"), usada = lee(dev + "/mem_info_vram_used");
    if (!total.empty()) t.totalMiB = std::atol(total.c_str()) / (1024L * 1024L);
    if (!usada.empty()) t.usadaMiB = std::atol(usada.c_str()) / (1024L * 1024L);
    const std::string ocupada = lee(dev + "/gpu_busy_percent");
    if (!ocupada.empty()) t.ocupada = std::atoi(ocupada.c_str());
    for (const fs::directory_entry &h : fs::directory_iterator(dev + "/hwmon", e2)) {
      const std::string temp = lee(h.path().string() + "/temp1_input");
      if (!temp.empty()) {
        t.tempC = std::atof(temp.c_str()) / 1000.0;
        break;
      }
    }
    t.nombre = lee(dev + "/product_name");
    /* (v1.17) the name taken from pci.ids, kept: the box's monitor reads the cards every second */
    static std::map<std::string, std::string> nombres;
    if (t.nombre.empty())
      if (const auto it = nombres.find(t.pci); it != nombres.end()) t.nombre = it->second;
    if (t.nombre.empty()) {
      /* pci.ids: «\t13c0  Granite Ridge [Radeon 610M]» under «1002  Advanced Micro Devices...»: what is in the brackets */
      std::string id = strLower(lee(dev + "/device"));
      if (id.rfind("0x", 0) == 0) id = id.substr(2);
      std::ifstream ids("/usr/share/hwdata/pci.ids");
      std::string l;
      bool enAmd = false;
      while (std::getline(ids, l)) {
        if (!l.empty() && l[0] != '\t' && l[0] != '#') {
          if (enAmd) break;
          enAmd = l.rfind("1002 ", 0) == 0;
        } else if (enAmd && l.size() > 7 && l[0] == '\t' && l[1] != '\t' && strLower(l.substr(1, 4)) == id) {
          std::string nom = strTrim(l.substr(5));
          const size_t a = nom.find('['), b = nom.rfind(']');
          t.nombre = a != std::string::npos && b != std::string::npos && b > a + 1 ? nom.substr(a + 1, b - a - 1) : nom;
          break;
        }
      }
      if (t.nombre.empty()) t.nombre = "AMD " + lee(dev + "/device");
      nombres[t.pci] = t.nombre;
    }
    v.push_back(t);
  }
  return v;
}

std::string pciDeConector(const std::string &conector) {
  namespace fs = std::filesystem;
  if (conector.empty()) return {};
  std::error_code ec;
  for (const fs::directory_entry &c : fs::directory_iterator("/sys/class/drm", ec)) {
    const std::string n = c.path().filename().string();   /* «card2-DP-4» */
    const size_t g = n.find('-');
    if (n.rfind("card", 0) != 0 || g == std::string::npos || n.substr(g + 1) != conector) continue;
    std::error_code e2;
    const std::string pci = fs::canonical(fs::path("/sys/class/drm") / n.substr(0, g) / "device", e2).filename().string();
    if (!e2) return pci;
  }
  return {};
}

std::string gpus::bootCard() {
  namespace fs = std::filesystem;
  std::error_code ec;
  for (const fs::directory_entry &c : fs::directory_iterator("/sys/class/drm", ec)) {
    const std::string n = c.path().filename().string();   /* «card2» */
    if (n.rfind("card", 0) != 0 || n.find('-') != std::string::npos) continue;
    std::string v;
    if (!readSmallFile(c.path().string() + "/device/boot_vga", v) || strTrim(v) != "1") continue;
    std::error_code e2;
    const std::string pci = fs::canonical(c.path() / "device", e2).filename().string();
    if (!e2) return pci;
  }
  return {};
}

std::string conectorConEdid(const std::string &texto) {
  namespace fs = std::filesystem;
  std::error_code ec;
  for (const fs::directory_entry &c : fs::directory_iterator("/sys/class/drm", ec)) {
    const std::string n = c.path().filename().string();
    const size_t g = n.find('-');
    if (n.rfind("card", 0) != 0 || g == std::string::npos) continue;
    std::string st, edid;
    if (!readSmallFile(c.path().string() + "/status", st) || strTrim(st) != "connected") continue;
    if (readSmallFile(c.path().string() + "/edid", edid) && edid.find(texto) != std::string::npos) return n.substr(g + 1);
  }
  return {};
}

std::string nombrePciIds(const std::string &fabricante, const std::string &modelo) {
  auto limpio = [](std::string s) {
    s = strLower(strTrim(s));
    return s.rfind("0x", 0) == 0 ? s.substr(2) : s;
  };
  const std::string fab = limpio(fabricante), mod = limpio(modelo);
  if (fab.size() != 4 || mod.size() != 4) return {};
  std::ifstream ids("/usr/share/hwdata/pci.ids");
  std::string l;
  bool enFab = false;
  while (std::getline(ids, l)) {
    if (!l.empty() && l[0] != '\t' && l[0] != '#') {
      if (enFab) break;
      enFab = strLower(l.substr(0, 4)) == fab && l.size() > 4 && l[4] == ' ';
    } else if (enFab && l.size() > 7 && l[0] == '\t' && l[1] != '\t' && strLower(l.substr(1, 4)) == mod) {
      const std::string nom = strTrim(l.substr(5));
      const size_t a = nom.find('['), b = nom.rfind(']');
      return a != std::string::npos && b != std::string::npos && b > a + 1 ? nom.substr(a + 1, b - a - 1) : nom;
    }
  }
  return {};
}

namespace {
/* seconds since the system booted at which this process started (field 22 of /proc/self/stat, in clock ticks); -1 if it
   could not be read */
#ifdef _WIN32
/* Windows: the moments are on the wall clock in seconds (FILETIME), this process's start from GetProcessTimes */
double fileTimeSeconds(const FILETIME &t) { return (double)(((uint64_t)t.dwHighDateTime << 32) | t.dwLowDateTime) * 1e-7; }
double inicioProceso() {
  static const double inicio = [] {
    FILETIME made{}, ended{}, kernel{}, user{};
    return GetProcessTimes(GetCurrentProcess(), &made, &ended, &kernel, &user) ? fileTimeSeconds(made) : -1.0;
  }();
  return inicio;
}
#else
double inicioProceso() {
  static const double inicio = [] {
    std::ifstream f("/proc/self/stat");
    std::string todo((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    const size_t p = todo.rfind(')');
    if (p == std::string::npos) return -1.0;
    std::istringstream rest(todo.substr(p + 2));
    std::string campo;
    for (int i = 3; i <= 22 && (rest >> campo); i++) {
      if (i == 22) return std::atof(campo.c_str()) / (double)sysconf(_SC_CLK_TCK);
    }
    return -1.0;
  }();
  return inicio;
}
#endif
std::vector<std::pair<std::string, double>> &marcas() {
  static std::vector<std::pair<std::string, double>> m;
  return m;
}
}  // namespace

std::mutex &cerrojoMarcas() {
  static std::mutex m;
  return m;
}

void marcaArranque(const char *paso) {
#ifdef _WIN32
  FILETIME nowTime{};
  GetSystemTimePreciseAsFileTime(&nowTime);
  const double ahora = fileTimeSeconds(nowTime), ini = inicioProceso();
#else
  timespec ts{};
  clock_gettime(CLOCK_BOOTTIME, &ts);
  const double ahora = (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec, ini = inicioProceso();
#endif
  std::lock_guard<std::mutex> g(cerrojoMarcas());   /* the lens and the scaler mark from their own thread (v1.12) */
  marcas().push_back({paso, ini >= 0.0 ? (ahora - ini) * 1000.0 : -1.0});
}

/* (v1.12) with steps in parallel, the subtractions between consecutive marks no longer say how long each one took: the
   summary gives the MOMENT each step finished, in ms since the process started */
std::string resumenArranque() {
  std::lock_guard<std::mutex> g(cerrojoMarcas());
  std::string s;
  double ultimo = 0.0;
  char buf[96];
  for (const auto &m : marcas()) {
    std::snprintf(buf, sizeof buf, "%s%s %.0f", s.empty() ? "" : " · ", m.first.c_str(), m.second);
    s += buf;
    ultimo = std::max(ultimo, m.second);
  }
  return s + " (ms desde que arranca el proceso)";
}
/* (v1.18) FP32 before FP16. Rodolfo: «make fp32 the reccommended and default download unless you find a way for
   fp16 to work best». MEASURED on 29 Nov in the viewer, with a video (one map every three frames): with the network on the
   card that is already working (the viewer's, awake) FP16 takes 5.5 ms and FP32 10; but on a separate card that does only
   that (Rodolfo's RTX 5080, which stays idle: P5, 1117 MHz) FP16 takes 35 to 65 ms per map and FP32 8.7. In the log of that
   day, the same: 42 to 44 ms with FP16. Continuously and without waits FP16 wins on both (4.8 against 8.7): it is not the
   network, it is the sleeping card, and that cannot be fixed well from the program. FP32 keeps its pace on all of them */
std::string rutaRedNuestra() {
  if (fileExists(rutaRedVieja())) return rutaRedVieja();
  if (fileExists(rutaRedLigera())) return rutaRedLigera();
  return rutaRedVieja();
}

int slotRed(const std::string &ruta) {
  const std::string s = strLower(ruta);
  return (s.find("mde_") != std::string::npos || s.find("disp_") != std::string::npos) ? 1 : 2;
}

void grabarRedPreferida(int red) {
  if (red != 1 && red != 2) return;
  const std::string ruta = rutaConfigOdyssey("red-elegida");
  if (FILE *f = std::fopen(ruta.c_str(), "we")) {   /* 'e': without execute permission */
    std::fprintf(f, "%d\n", red);
    std::fclose(f);
  }
}

bool fileExists(const std::string &path) {
  return !path.empty() && access(path.c_str(), R_OK) == 0;
}

bool readBinaryFile(const std::string &path, std::vector<uint8_t> &out) {
  out.clear();
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  f.seekg(0, std::ios::end);
  const std::streamoff n = f.tellg();
  if (n <= 0 || n > (std::streamoff)64 * 1024 * 1024) return false;
  f.seekg(0, std::ios::beg);
  out.resize((size_t)n);
  f.read((char *)out.data(), n);
  if (!f) {
    out.clear();
    return false;
  }
  return true;
}

int runCapture(const std::string &cmd, std::string &out) {
  std::array<char, 4096> buf{};
#ifdef _WIN32
  FILE *p = _popen(cmd.c_str(), "r");   /* through cmd.exe; the exit code comes back as it is */
  if (!p) return -1;
  while (fgets(buf.data(), (int)buf.size(), p)) out += buf.data();
  return _pclose(p);
#else
  FILE *p = popen(cmd.c_str(), "r");
  if (!p) return -1;
  while (fgets(buf.data(), (int)buf.size(), p)) out += buf.data();
  int rc = pclose(p);
  return WIFEXITED(rc) ? WEXITSTATUS(rc) : -1;
#endif
}

namespace {
#ifdef _WIN32
/* Windows: a process's executable from its handle; "/proc/self" (as Linux's callers name it) is this one */
std::string executableOf(const std::string &proc, std::error_code &error) {
  if (proc == "/proc/self") return plat::rutaEjecutable();
  const long pid = std::atol(proc.c_str() + (proc.rfind('/') == std::string::npos ? 0 : proc.rfind('/') + 1));
  std::string executable;
  if (HANDLE h = pid > 0 ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)pid) : nullptr) {
    wchar_t w[32768];
    DWORD n = (DWORD)(sizeof w / sizeof w[0]);
    if (QueryFullProcessImageNameW(h, 0, w, &n) && n > 0) executable = std::filesystem::path(std::wstring(w, n)).u8string();
    CloseHandle(h);
  } else {
    error = std::error_code((int)GetLastError(), std::system_category());
  }
  return executable;
}
#else
std::string executableOf(const std::string &proc, std::error_code &error) {
  std::string executable = std::filesystem::read_symlink(proc + "/exe", error).string();
  constexpr std::string_view deleted = " (deleted)";
  if (executable.size() >= deleted.size() && executable.compare(executable.size() - deleted.size(), deleted.size(), deleted) == 0)
    executable.resize(executable.size() - deleted.size());
  return executable;
}
#endif

bool executableFile(const std::string &path) {
  std::error_code error;
  return std::filesystem::is_regular_file(path, error) && ::access(path.c_str(), X_OK) == 0;
}

std::string programIn(const std::string &directory, const char *name) {
  return (std::filesystem::path(directory) / name).string();
}
}  // namespace

bool hubidentity::ownsProcess(long pid) {
  if (pid <= 1) return false;
  const std::string proc = "/proc/" + std::to_string(pid);
  std::error_code error;
  const std::string executable = executableOf(proc, error);
#ifdef _WIN32
  /* Windows: the program's name without its folder (backslashes) and its .exe */
  const std::string name = std::filesystem::u8path(executable).stem().u8string();
  return !name.empty() && isProgramName(strLower(name));
#endif
  if (!executable.empty()) return isProgramName(basename(executable));
  // A restricted executable can still have a readable comm. An exited process has no executable to identify.
  if (error != std::errc::permission_denied && error != std::errc::operation_not_permitted) return false;
  std::string comm;
  return readSmallFile(proc + "/comm", comm) && isProcessName(strTrim(comm));
}

std::string hubidentity::mainProgramIn(const std::string &directory) {
#ifdef _WIN32
  return programIn(directory, (std::string(kAppId) + ".exe").c_str());
#else
  return programIn(directory, kAppId);
#endif
}

std::string rutaProgramaPrincipal() {
  std::error_code error;
  const auto directory = std::filesystem::path(executableOf("/proc/self", error)).parent_path();
  if (!directory.empty()) {
    const auto adjacent = hubidentity::mainProgramIn(directory.string());
    if (executableFile(adjacent)) return adjacent;
  }
  const char *path = std::getenv("PATH");
  std::istringstream directories(path ? std::string(path) + ':' : "/usr/bin:/bin");
  for (std::string dir; std::getline(directories, dir, ':');) {
    const auto candidate = (std::filesystem::path(dir.empty() ? "." : dir) / hubidentity::kAppId).string();
    if (executableFile(candidate)) return candidate;
  }
  return hubidentity::kAppId;
}

bool isNativePackage() {
#ifdef _WIN32
  return false;   /* Windows: the installer's own update (docs/PORT-WINDOWS.md, M7) */
#endif
  std::error_code error;
  const auto executable = std::filesystem::read_symlink("/proc/self/exe", error);
  if (error) return false;
  const auto prefix = executable.parent_path().parent_path();
  return std::filesystem::is_regular_file(prefix / "share/odysseyvk/native-package", error);
}

void execPanelDeAjustes(const std::vector<std::string> &args) {
  const std::string exe = rutaProgramaPrincipal();
  const std::string directory = std::filesystem::path(exe).parent_path().string();
  const auto launch = [&](std::vector<std::string> command) {
    command.insert(command.end(), args.begin(), args.end());
    std::vector<char *> argv;
    for (std::string &arg : command) argv.push_back(arg.data());
    argv.push_back(nullptr);
#ifdef _WIN32
    /* Windows has no exec: the panel is started on its own and this process ends */
    if (plat::lanzarSuelto(command)) std::exit(0);
#else
    if (command.front().find('/') == std::string::npos) ::execvp(argv[0], argv.data());
    else ::execv(argv[0], argv.data());
#endif
  };
  const char *heavy = std::getenv("ODYSSEYVK_PANEL_PESADO");
  if (!directory.empty() && !(heavy && heavy[0] == '1')) {
    const auto panel = programIn(directory, hubidentity::kPanel);
    if (executableFile(panel)) launch({panel});
  }
  launch({exe, "settings"});
}

std::string ensureWaylandEnv() {
#ifdef _WIN32
  return {};
#else
  const char *wd = getenv("WAYLAND_DISPLAY");
  if (wd && *wd) return wd;
  const char *xdg = getenv("XDG_RUNTIME_DIR");
  std::string dir = (xdg && *xdg) ? xdg : ("/run/user/" + std::to_string((long long)getuid()));
  std::error_code ec;
  if (!std::filesystem::is_directory(dir, ec)) return {};
  std::vector<std::string> found;
  for (const auto &e : std::filesystem::directory_iterator(dir, ec)) {
    std::string n = e.path().filename().string();
    if (n.rfind("wayland-", 0) == 0 && std::filesystem::is_socket(e.path(), ec)) found.push_back(n);
  }
  if (found.empty()) return {};
  std::sort(found.begin(), found.end());
  setenv("WAYLAND_DISPLAY", found[0].c_str(), 1);
  setenv("XDG_RUNTIME_DIR", dir.c_str(), 1);
  return found[0];
#endif
}

/* the panel pinned on top (experimental branch): noted by the panel's pin and looked at by the viewer, which with the panel
   pinned does not close it when the game is clicked */
bool panelFijado() {
  std::string t;
  return readSmallFile(rutaAjusteOdyssey("panel-fijado"), t) && strTrim(t) == "si";
}
/* (v1.18) Rodolfo: «que puedas poner un pequeño pin en la pestaña que quieres por defecto, que sea de entrada la de
   juegos por stock» */
int pestanaInicio() {
  std::string t;
  if (!readSmallFile(rutaAjusteOdyssey("panel-pestana"), t)) return 1;
  t = strTrim(t);
  if (t.empty() || t.size() > 2 || !std::isdigit((unsigned char)t[0])) return 1;
  return std::atoi(t.c_str());
}
void fijarPestanaInicio(int cual) {
  if (FILE *f = std::fopen(rutaAjusteOdyssey("panel-pestana").c_str(), "we")) {
    std::fprintf(f, "%d\n", cual);
    std::fclose(f);
  }
}
/* (v1.79) Rodolfo: «que se pueda hacer más ancha de forma dinámica», and of the options, «que se puedan arrastrar estaría muy bien» */
static FILE *writeConfig(const char *name) {   /* with its folder, in a new home */
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::path(rutaConfigOdyssey(name)).parent_path(), ec);
  return std::fopen(rutaConfigOdyssey(name).c_str(), "we");
}
/* (v1.80) and of the width, «debe ser por monitor, porque si no se guarda por monitor, puedes afectar monitores que no tengan nada que ver»:
   a line for each one, its key and its width */
static std::map<std::string, float> panelWidths() {
  std::map<std::string, float> out;
  std::string t, key;
  readSmallFile(rutaConfigOdyssey("panel-ancho"), t);
  std::stringstream ss(t);
  for (std::string line; std::getline(ss, line);) {
    std::stringstream l(line);
    double w = 0.0;
    if (l >> key >> w && w >= 100.0 && w <= 20000.0) out[key] = (float)w;
  }
  return out;
}
float panelWidth(const std::string &monitor) {
  const std::map<std::string, float> all = panelWidths();
  const auto it = all.find(monitor);
  return it == all.end() ? 0.0f : it->second;
}
void setPanelWidth(const std::string &monitor, float w) {
  if (monitor.empty() || monitor.find_first_of(" \t\n") != std::string::npos) return;
  std::map<std::string, float> all = panelWidths();
  if (w > 0.0f) all[monitor] = w;
  else all.erase(monitor);
  if (FILE *f = writeConfig("panel-ancho")) {
    for (const auto &one : all) std::fprintf(f, "%s %.0f\n", one.first.c_str(), (double)one.second);
    std::fclose(f);
  }
}
bool launcherPosition(const std::string &monitor, padlauncher::Position *position) {
  std::string text;
  readSmallFile(rutaConfigOdyssey("launcher-position"), text);
  const auto all = padlauncher::parsePositions(text);
  const auto it = all.find(monitor);
  if (it == all.end()) return false;
  *position = it->second;
  return true;
}
void setLauncherPosition(const std::string &monitor, const padlauncher::Position &position) {
  if (monitor.empty() || monitor.find_first_of(" \t\n") != std::string::npos) return;
  std::string text;
  readSmallFile(rutaConfigOdyssey("launcher-position"), text);
  auto all = padlauncher::parsePositions(text);
  all[monitor] = padlauncher::clampPosition(position);
  if (FILE *f = writeConfig("launcher-position")) {
    std::fputs(padlauncher::formatPositions(all).c_str(), f);
    std::fclose(f);
  }
}
bool launcherArea(padlauncher::Area *area) {
  std::string text;
  if (!readSmallFile(rutaEstadoOdyssey("launcher-area"), text) || !padlauncher::parseArea(text, area)) return false;
#ifdef _WIN32
  return plat::procesoVivo((long)area->pid);   // a launcher that died without clearing it covers nothing
#else
  return ::kill((pid_t)area->pid, 0) == 0;   // a launcher that died without clearing it covers nothing
#endif
}
void setLauncherArea(const padlauncher::Area *area) {
  const std::string path = rutaEstadoOdyssey("launcher-area");
  if (!area) {
    ::unlink(path.c_str());
    return;
  }
  // Written aside and renamed, so a reader never sees half a line.
  const std::string aside = path + ".new";
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
  if (FILE *f = std::fopen(aside.c_str(), "we")) {
    std::fputs(padlauncher::formatArea(*area).c_str(), f);
    std::fclose(f);
    if (::rename(aside.c_str(), path.c_str()) != 0) ::unlink(aside.c_str());
  }
}
static std::map<std::string, std::string> gamesHalves() {
  std::map<std::string, std::string> out;
  std::string t, key, which;
  readSmallFile(rutaConfigOdyssey("panel-juegos"), t);
  std::stringstream ss(t);
  for (std::string line; std::getline(ss, line);) {
    std::stringstream l(line);
    if (l >> key >> which) out[key] = which;
  }
  return out;
}
std::string gamesHalf(const std::string &monitor) {
  const std::map<std::string, std::string> all = gamesHalves();
  const auto it = all.find(monitor);
  return it == all.end() ? std::string() : it->second;
}
void setGamesHalf(const std::string &monitor, const std::string &which) {
  if (monitor.empty()) return;
  std::map<std::string, std::string> all = gamesHalves();
  all[monitor] = which;
  if (FILE *f = writeConfig("panel-juegos")) {
    for (const auto &one : all) std::fprintf(f, "%s %s\n", one.first.c_str(), one.second.c_str());
    std::fclose(f);
  }
}
static std::vector<std::string> wordsOf(const char *file) {
  std::string t, one;
  std::vector<std::string> out;
  readSmallFile(rutaConfigOdyssey(file), t);
  std::stringstream ss(t);
  while (ss >> one && out.size() < 32) out.push_back(one);
  return out;
}
static void setWordsOf(const char *file, const std::vector<std::string> &ids) {
  if (FILE *f = writeConfig(file)) {
    for (const std::string &i : ids) std::fprintf(f, "%s\n", i.c_str());
    std::fclose(f);
  }
}
std::vector<std::string> optionsOrder() { return wordsOf("panel-opciones"); }
void setOptionsOrder(const std::vector<std::string> &ids) { setWordsOf("panel-opciones", ids); }
std::vector<std::string> tabsOrder() { return wordsOf("panel-pestanas"); }
void setTabsOrder(const std::vector<std::string> &names) { setWordsOf("panel-pestanas", names); }
static constexpr char kPinnedTabsFile[] = "pestanas-fijadas";
pinnedtabs::Layout savedTabLayout() { return pinnedtabs::parseLayout(readFileText(rutaConfigOdyssey(kPinnedTabsFile))); }
std::vector<std::string> pinnedTabsSaved() { return savedTabLayout().pins; }

static bool replaceTabLayout(const std::string &path, const std::string &text) {
  if (text.empty()) return ::unlink(path.c_str()) == 0 || errno == ENOENT;
#ifdef _WIN32
  /* Windows: written beside it under this process's number and renamed over it */
  const std::string aside = path + ".tmp" + std::to_string((long)::getpid());
  bool wrote = false;
  if (FILE *f = std::fopen(aside.c_str(), "wb")) {
    wrote = std::fwrite(text.data(), 1, text.size(), f) == text.size();
    wrote = std::fclose(f) == 0 && wrote;
  }
  if (wrote && ::rename(aside.c_str(), path.c_str()) == 0) return true;
  const int failed = errno;
  ::unlink(aside.c_str());
  errno = failed;
  return false;
#else
  std::string tmp = path + ".XXXXXX";
  const int fd = ::mkostemp(tmp.data(), O_CLOEXEC);
  if (fd < 0) return false;
  int error = 0;
  if (FILE *f = ::fdopen(fd, "w")) {
    if (std::fwrite(text.data(), 1, text.size(), f) != text.size()) error = errno;
    if (std::fclose(f) != 0) error = errno;
  } else {
    error = errno;
    ::close(fd);
  }
  if (!error && ::rename(tmp.c_str(), path.c_str()) == 0) return true;
  if (!error) error = errno;
  ::unlink(tmp.c_str());
  errno = error;
  return false;
#endif
}

/* Lock the stable directory inode through the whole read/edit/rename. Panel windows on different screens can edit
   different tabs at the same time. Readers always see the pin membership and the band order from the same edit. */
bool updateTabLayout(const std::vector<std::string> &factoryPins, const std::function<bool(pinnedtabs::Layout &)> &edit, std::string *error) {
  const std::string path = rutaConfigOdyssey(kPinnedTabsFile);
  const auto dir = std::filesystem::path(path).parent_path();
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
#ifdef _WIN32
  /* Windows: the session's named mutex stands for the folder's lock */
  HANDLE lock = ec ? nullptr : CreateMutexW(nullptr, FALSE, L"Local\\spatialhub-pinned-tabs");
  /* blocks as Linux's flock does: a timeout would edit without the lock (and release a mutex this thread does not own);
     WAIT_ABANDONED is ownership too (a panel that died holding it) */
  const DWORD waited = lock ? WaitForSingleObject(lock, INFINITE) : WAIT_FAILED;
  const bool locked = waited == WAIT_OBJECT_0 || waited == WAIT_ABANDONED;
  const int fd = locked ? 0 : -1;
#else
  const int fd = ec ? -1 : ::open(dir.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
  const bool locked = fd >= 0 && ::flock(fd, LOCK_EX) == 0;
#endif
  bool saved = false;
  if (locked) {
    std::string previous;
    if (readSmallFile(path, previous) || errno == ENOENT) {
      pinnedtabs::Layout layout = pinnedtabs::parseLayout(previous);
      if (edit(layout)) {
        const auto next = pinnedtabs::formatLayout(layout, factoryPins);
        saved = next == previous || replaceTabLayout(path, next);
        if (!saved) ec.assign(errno, std::generic_category());
      }
    } else ec.assign(errno, std::generic_category());
  } else if (!ec) ec.assign(errno, std::generic_category());
#ifdef _WIN32
  if (locked) ReleaseMutex(lock);
  if (lock) CloseHandle(lock);
  (void)fd;
#else
  if (fd >= 0) ::close(fd);
#endif
  if (error && ec) *error = ec.message();
  return saved;
}
/* (3.1) per monitor (panel_window.h parseModes): the old single word stays as what a monitor with no line of its own gets */
bool panelInWindow(const std::string &monitor) {
  std::string text;
  readSmallFile(rutaConfigOdyssey("panel-modo"), text);
  return panelwindow::modeFor(panelwindow::parseModes(text), monitor);
}
void setPanelInWindow(const std::string &monitor, bool window) {
  if (monitor.empty() || monitor.find_first_of(" \t\n") != std::string::npos) return;
  std::string text;
  readSmallFile(rutaConfigOdyssey("panel-modo"), text);
  auto all = panelwindow::parseModes(text);
  all[monitor] = window;
  if (FILE *f = writeConfig("panel-modo")) {
    std::fputs(panelwindow::formatModes(all).c_str(), f);
    std::fclose(f);
  }
}
int shaderHubChoice(const std::string &monitor) {
  std::string text;
  readSmallFile(rutaConfigOdyssey(shaderhubchoice::fileName()), text);
  return (int)shaderhubchoice::of(shaderhubchoice::parse(text), monitor);
}
void setShaderHubChoice(const std::string &monitor, bool on) {
  if (!shaderhubchoice::validKey(monitor)) return;
  std::string text;
  readSmallFile(rutaConfigOdyssey(shaderhubchoice::fileName()), text);
  auto all = shaderhubchoice::parse(text);
  all[monitor] = on ? shaderhubchoice::On : shaderhubchoice::Off;
  if (FILE *f = writeConfig(shaderhubchoice::fileName())) {
    std::fputs(shaderhubchoice::format(all).c_str(), f);
    std::fclose(f);
  }
}
int tabsSide() {
  const std::vector<std::string> w = wordsOf("pestanas-sitio");
  return (int)pinnedtabs::sideNamed(w.empty() ? std::string() : w[0]);
}
void setTabsSide(int side) {
  const pinnedtabs::Side s = (pinnedtabs::Side)std::clamp(side, 0, 3);
  if (s == pinnedtabs::kFactorySide) ::unlink(rutaConfigOdyssey("pestanas-sitio").c_str());
  else setWordsOf("pestanas-sitio", {pinnedtabs::sideWord(s)});
}
bool panelWindowKept(const std::string &monitor, panelwindow::Kept *kept) {
  std::string text;
  readSmallFile(rutaConfigOdyssey("panel-ventana"), text);
  const auto all = panelwindow::parse(text);
  const auto it = all.find(monitor);
  if (it == all.end()) return false;
  *kept = it->second;
  return true;
}
void setPanelWindowKept(const std::string &monitor, const panelwindow::Kept &kept) {
  if (monitor.empty() || monitor.find_first_of(" \t\n") != std::string::npos || !panelwindow::sane(kept)) return;
  std::string text;
  readSmallFile(rutaConfigOdyssey("panel-ventana"), text);
  auto all = panelwindow::parse(text);
  all[monitor] = kept;
  if (FILE *f = writeConfig("panel-ventana")) {
    std::fputs(panelwindow::format(all).c_str(), f);
    std::fclose(f);
  }
}
void fijarPanel(bool si) {
  if (FILE *f = std::fopen(rutaAjusteOdyssey("panel-fijado").c_str(), "we")) {
    std::fputs(si ? "si\n" : "no\n", f);
    std::fclose(f);
  }
}

/* KDE's highlight colour (experimental branch), from ~/.config/kdeglobals: `[General] AccentColor` if it is there (Plasma 6
   with its own accent) or `[Colors:Selection] BackgroundNormal` (the colour scheme's; in Breeze, 61,174,233). Returns false
   if there is no KDE or it is not understood. */
bool colorResaltadoKde(float rgb[3]) {
  const char *xdg = std::getenv("XDG_CONFIG_HOME");
  const char *home = std::getenv("HOME");
  const std::string ruta = (xdg && *xdg) ? std::string(xdg) + "/kdeglobals" : std::string(home ? home : "") + "/.config/kdeglobals";
  std::string txt;
  if (!readSmallFile(ruta, txt)) return false;
  std::string seccion, acento, seleccion;
  size_t i = 0;
  while (i < txt.size()) {
    size_t f = txt.find('\n', i);
    if (f == std::string::npos) f = txt.size();
    const std::string l = strTrim(txt.substr(i, f - i));
    i = f + 1;
    if (!l.empty() && l[0] == '[') { seccion = l; continue; }
    if (seccion == "[General]" && l.rfind("AccentColor=", 0) == 0) acento = l.substr(12);
    if (seccion == "[Colors:Selection]" && l.rfind("BackgroundNormal=", 0) == 0) seleccion = l.substr(17);
  }
  const std::string &v = !acento.empty() ? acento : seleccion;
  int r = 0, g = 0, b = 0;
  if (v.empty() || std::sscanf(v.c_str(), "%d,%d,%d", &r, &g, &b) != 3) return false;
  rgb[0] = (float)r / 255.0f, rgb[1] = (float)g / 255.0f, rgb[2] = (float)b / 255.0f;
  return true;
}
