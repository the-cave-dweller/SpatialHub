/* capasajenas.cpp — see capasajenas.h */
#include "capasajenas.h"

#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <signal.h>

#include "game_exe.h"
#include "util.h"

namespace ajenas {
namespace {

double ahora() { return monotonicSeconds(); }

/* a process's start time (field 22 of /proc/<pid>/stat), as vkDaedalus counts it (prefix_holder.hpp) */
bool arranque(long pid, uint64_t &ticks) {
  std::string st;
  if (!readSmallFile("/proc/" + std::to_string(pid) + "/stat", st)) return false;
  const size_t p = st.rfind(')');
  if (p == std::string::npos) return false;
  const char *s = st.c_str() + p + 1;
  for (int campo = 3; campo <= 22; campo++) {
    while (*s == ' ') s++;
    if (!*s) return false;
    if (campo == 22) {
      char *fin = nullptr;
      ticks = std::strtoull(s, &fin, 10);
      return fin != s;
    }
    while (*s && *s != ' ') s++;
  }
  return false;
}

/* vkDaedalus's menu open in some game (see capasajenas.h) */
bool menuAbierto() {
#ifdef _WIN32
  return false;   /* vkDaedalus is a Linux layer */
#else
  const char *rt = std::getenv("ODYSSEYVK_AJENAS_DIR");   /* for the tests: a folder other than $XDG_RUNTIME_DIR */
  if (!rt || !*rt) rt = std::getenv("XDG_RUNTIME_DIR");
  if (!rt || !*rt) return false;
  DIR *d = ::opendir(rt);
  if (!d) return false;
  bool abierto = false;
  while (dirent *e = ::readdir(d)) {
    if (std::strncmp(e->d_name, "vkdaedalus-input-", 17) != 0) continue;
    const std::string r = std::string(rt) + "/" + e->d_name;
    const int fd = ::open(r.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) continue;
    uint64_t quien = 0;
    const bool leido = ::pread(fd, &quien, sizeof quien, 0) == (ssize_t)sizeof quien;
    ::close(fd);
    if (!leido || quien == 0) continue;
    const long pid = (long)(int32_t)(quien & 0xFFFFFFFFu);
    uint64_t t = 0;
    if (pid > 0 && arranque(pid, t) && ((t << 32) | (quien & 0xFFFFFFFFu)) == quien) {
      abierto = true;
      break;
    }
  }
  ::closedir(d);
  return abierto;
#endif
}

/* `key = value` of a settings file (the last one there is) */
std::string valorConf(const std::string &txt, const std::string &clave) {
  std::string v;
  size_t i = 0;
  while (i < txt.size()) {
    const size_t f = std::min(txt.find('\n', i), txt.size());
    std::string l = strTrim(txt.substr(i, f - i));
    i = f + 1;
    const size_t ig = l.find('=');
    if (l.empty() || l[0] == '#' || ig == std::string::npos) continue;
    if (strTrim(l.substr(0, ig)) == clave) v = strTrim(l.substr(ig + 1));
  }
  return v;
}

/* what MANGOHUD_CONFIG says («fps,position=top-right,no_display»): the key and its value ("" if it goes alone) */
std::map<std::string, std::string> opcionesMango(const std::string &s) {
  std::map<std::string, std::string> o;
  size_t i = 0;
  while (i <= s.size()) {
    const size_t f = std::min(s.find(',', i), s.size());
    const std::string t = strTrim(s.substr(i, f - i));
    i = f + 1;
    if (t.empty()) continue;
    const size_t ig = t.find('=');
    o[strTrim(t.substr(0, ig))] = ig == std::string::npos ? "" : strTrim(t.substr(ig + 1));
  }
  return o;
}

/* the corner of a HUD of width `w` and height `h` (0 to 1) according to its MangoHud `position` */
Zona esquina(const std::string &pos, float w, float h) {
  const bool der = pos.find("right") != std::string::npos, centroX = pos.find("center") != std::string::npos;
  const bool abajo = pos.find("bottom") != std::string::npos, medio = pos.find("middle") != std::string::npos;
  const float x0 = der ? 1.0f - w : (centroX ? 0.5f - w * 0.5f : 0.0f);
  const float y0 = abajo ? 1.0f - h : (medio ? 0.5f - h * 0.5f : 0.0f);
  return {x0, y0, x0 + w, y0 + h};
}

struct Lento {
  pid_t pid = -1;
  double cuando = -1e9;
  bool mango = false, vkd = false, hudVkd = false, fpsVkd = false, mako = false;
  std::string exe, fgHost;
  std::string posMango = "top-left";
  launchdecision::Launched launched;   /* (2.6.17) */
  int bits = 0;                        /* (3.2.18) */
  bool gamescopeHdr = false;           /* (3.2.18) */
  pid_t game = 0;                      /* (3.2.18) */
  long long gameStart = 0;
};

/* (v1.26) THE GAME INSIDE GAMESCOPE. Rodolfo: «activar el framegen en raji no mostro los frames generados, cualquier
   modo debe mostrarlos si se activa framegen, solo debe mostrarse el del juego si se desactiva». Raji runs inside
   gamescope: the 3D's window is gamescope's, and everything here was looked up in THAT process. Its log said so:
   «[fg] gamescope · MAKO no cargado en el juego · su perfil: generacion apagada» (the MAKO profile of an executable
   called «gamescope», which does not exist), so the box's menu changed that profile and the box did not know that the
   game was generating. With gamescope's window the game is looked for among its descendants: the one with the most
   memory that is not one of its own (its Xwayland), nor Steam's launcher's, nor Wine's. It is looked for again while the
   game starts (its launcher comes first) and then left alone while it stays alive */
bool esGamescope(pid_t pid) {
  std::string comm;
  return pid > 0 && readSmallFile("/proc/" + std::to_string((long)pid) + "/comm", comm) && strTrim(comm).rfind("gamescope", 0) == 0;
}
pid_t juegoDentroDe(pid_t gs) {
  struct Proc {
    pid_t padre = 0;
    long rss = 0;
    std::string comm;
  };
  std::map<pid_t, Proc> ps;
  DIR *d = ::opendir("/proc");
  if (!d) return 0;
  while (dirent *e = ::readdir(d)) {
    if (e->d_name[0] < '1' || e->d_name[0] > '9') continue;
    std::string st;
    if (!readSmallFile(std::string("/proc/") + e->d_name + "/stat", st)) continue;
    const size_t a = st.find('('), b = st.rfind(')');
    if (a == std::string::npos || b == std::string::npos || b < a) continue;
    Proc p;
    p.comm = st.substr(a + 1, b - a - 1);
    /* after the name: state, parent and, twenty fields later, the pages in memory (the 24th of /proc/PID/stat) */
    char estado = 0;
    long padre = 0, salto = 0, rss = 0;
    const char *resto = st.c_str() + b + 1;
    if (std::sscanf(resto, " %c %ld", &estado, &padre) != 2) continue;
    int campo = 2;
    for (const char *q = resto; *q; q++) {
      if (*q != ' ') continue;
      campo++;
      if (campo == 24) {
        rss = std::atol(q + 1);
        break;
      }
    }
    (void)salto;
    p.padre = (pid_t)padre, p.rss = rss;
    ps[(pid_t)std::atol(e->d_name)] = p;
  }
  ::closedir(d);
  pid_t mejor = 0;
  long mas = 0;
  for (const auto &[pid, p] : ps) {
    if (pid == gs || hubidentity::isProcessName(p.comm)) continue;
    bool dentro = false;
    pid_t q = p.padre;
    for (int k = 0; k < 40 && q > 1; k++) {
      if (q == gs) {
        dentro = true;
        break;
      }
      const auto it = ps.find(q);
      if (it == ps.end()) break;
      q = it->second.padre;
    }
    if (!dentro) continue;
    /* (3.2.18) gameexe::isWrapper: the list lived here and compared «pv-» and «srt-» whole (names of four letters or fewer were),
       so Steam's container, the biggest process left as a game closes, was taken for the game and noted as its executable */
    if (gameexe::isWrapper(p.comm) || p.rss <= mas) continue;
    mas = p.rss, mejor = pid;
  }
  return mejor;
}
pid_t juegoDe(pid_t ventana) {
  static pid_t deQuien = 0, juego = 0;
  static double hallado = -1e9, mirado = -1e9;
  if (!esGamescope(ventana)) return ventana;
  const double t = ahora();
  const bool vivo = juego > 0 && ::kill(juego, 0) == 0;
  /* for the first minute and a half it is looked for again every 6 s (the launcher gives way to the game); later, only if
     it has gone */
  if (ventana != deQuien || !vivo || (t - hallado < 90.0 && t - mirado >= 6.0)) {
    const pid_t nuevo = juegoDentroDe(ventana);
    if (ventana != deQuien || !vivo) hallado = t;
    deQuien = ventana, mirado = t;
    if (nuevo > 0) juego = nuevo;
    else if (!vivo) juego = 0;
  }
  return juego > 0 ? juego : ventana;
}

void mirarJuego(pid_t ventana, Lento &l) {
  l = Lento{};
  l.pid = ventana;
  if (ventana <= 0) return;
  const pid_t pid = juegoDe(ventana);   /* (v1.26) the one inside gamescope, if the window is gamescope's */
  const std::string base = "/proc/" + std::to_string((long)pid);
  /* its libraries: MangoHud's and vkDaedalus's (libvkdaedalus.so; its input hook is another one) */
  bool basalt = false;
  std::ifstream maps(base + "/maps");
  std::string linea;
  while (std::getline(maps, linea)) {
    if (!l.mango && linea.find("libMangoHud") != std::string::npos) l.mango = true;
    if (!l.vkd && linea.find("/libvkdaedalus.so") != std::string::npos) l.vkd = true;
    if (!basalt && linea.find("/libvkbasalt.so") != std::string::npos) basalt = true;
    if (!l.mako && linea.find("/libmako-render.so") != std::string::npos) l.mako = true;   /* (v1.18) */
  }
  /* (v1.18) its executable, the one its MAKO profile names: the first of its command line, without the folder (in Wine it
     is a Windows path: «S:\steamapps\...\Raji-Win64-Shipping.exe») */
  {
    std::string cmd;
    if (readSmallFile(base + "/cmdline", cmd) && !cmd.empty()) {
      std::string a0 = cmd.substr(0, cmd.find('\0'));
      const size_t s = a0.find_last_of("/\\");
      l.exe = s == std::string::npos ? a0 : a0.substr(s + 1);
    }
    /* (v1.26) the window is gamescope's and its game has not come out yet: there is no executable (not «gamescope») */
    if (pid == ventana && esGamescope(ventana)) l.exe.clear();
    if (gameexe::isWrapper(l.exe)) l.exe.clear();   /* (3.2.18) nor Steam's container, whatever its process is called */
  }
  /* (3.2.18) what a frame generation inside the game needs to know of it (fg_next_launch.h): the process itself (its pid and when
     it started, so that what waits for its next launch is told from a later run), how many bits it is (a 64-bit layer does not
     load into a 32-bit game) and whether its gamescope was started with HDR (`--hdr-enabled`, which only reaches the game through
     gamescope's WSI layer, where MAKO never goes) */
  if (!l.exe.empty()) {
    l.game = pid;
    std::string st;
    if (readSmallFile(base + "/stat", st))
      if (const size_t b = st.rfind(')'); b != std::string::npos) {
        int field = 2;
        for (const char *q = st.c_str() + b + 1; *q; q++)
          if (*q == ' ' && ++field == 22) {
            l.gameStart = std::atoll(q + 1);
            break;
          }
      }
    char head[8] = {};
    if (const int fd = ::open((base + "/exe").c_str(), O_RDONLY | O_CLOEXEC); fd >= 0) {
      const ssize_t n = ::read(fd, head, sizeof head);
      ::close(fd);
      if (n > 0) l.bits = gameexe::elfBits(std::string(head, (size_t)n));
    }
  }
  if (pid != ventana && esGamescope(ventana)) {
    std::string cmd;
    if (readSmallFile("/proc/" + std::to_string((long)ventana) + "/cmdline", cmd))
      for (size_t i = 0; i < cmd.size();) {
        const size_t f = std::min(cmd.find('\0', i), cmd.size());
        const std::string a = cmd.substr(i, f - i);
        if (a == "--") break;
        if (a == "--hdr-enabled") l.gamescopeHdr = true;
        i = f + 1;
      }
  }
  /* its environment: MANGOHUD_CONFIG and the MangoHud file it uses */
  std::string env;
  {
    std::ifstream f(base + "/environ", std::ios::binary);
    env.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
  }
  std::map<std::string, std::string> vars;
  for (size_t i = 0; i < env.size();) {
    const size_t f = std::min(env.find('\0', i), env.size());
    const std::string kv = env.substr(i, f - i);
    i = f + 1;
    const size_t ig = kv.find('=');
    if (ig != std::string::npos) vars[kv.substr(0, ig)] = kv.substr(ig + 1);
  }
  if (vars.count("MAKO_FG_HOST")) l.fgHost = vars["MAKO_FG_HOST"];   /* (v1.18) */
  l.launched = launchdecision::launched(vars);   /* (2.6.17) which way it presents, and whether MAKO was left out of it */
  const auto split = l.launched.splitEffectsLayer;
  if ((split == launchdecision::EffectsLayer::VkDaedalus && !l.vkd) ||
      (split == launchdecision::EffectsLayer::VkBasalt && !basalt))
    l.launched.effectsInGame = false;
  if (l.mango) {
    std::map<std::string, std::string> op;
    if (vars.count("MANGOHUD_CONFIG")) op = opcionesMango(vars["MANGOHUD_CONFIG"]);
    std::string fichero = vars.count("MANGOHUD_CONFIGFILE") ? vars["MANGOHUD_CONFIGFILE"] : std::string();
    if (fichero.empty()) {
      const char *xc = std::getenv("XDG_CONFIG_HOME");
      const char *home = std::getenv("HOME");
      fichero = (xc && *xc ? std::string(xc) : std::string(home ? home : "") + "/.config") + "/MangoHud/MangoHud.conf";
    }
    std::string txt;
    if (readSmallFile(fichero, txt)) {
      if (!op.count("position") && !valorConf(txt, "position").empty()) op["position"] = valorConf(txt, "position");
      if (!op.count("no_display") && txt.find("\nno_display") != std::string::npos) op["no_display"] = "";
    }
    if (op.count("no_display")) l.mango = false;   /* loaded but hidden */
    if (op.count("position") && !op["position"].empty()) l.posMango = op["position"];
  }
  if (l.vkd) {
    const char *xc = std::getenv("XDG_CONFIG_HOME");
    const char *home = std::getenv("HOME");
    const std::string conf = (xc && *xc ? std::string(xc) : std::string(home ? home : "") + "/.config") + "/vkdaedalus/settings.conf";
    std::string txt;
    if (readSmallFile(conf, txt)) {
      l.hudVkd = strLower(valorConf(txt, "hud")) == "true";
      const std::string items = "," + valorConf(txt, "hudItems") + ",";
      l.fpsVkd = l.hudVkd && items.find(",fps,") != std::string::npos;
    }
  }
}

}  // namespace

pid_t juegoDeLaVentana(pid_t ventana) { return ventana > 0 ? juegoDe(ventana) : ventana; }

Estado mirar(pid_t pid) {
  static Lento l;
  const double t = ahora();
  if (pid != l.pid || t - l.cuando > 3.0) {
    mirarJuego(pid, l);
    l.cuando = t;
  }
  Estado e;
  e.menuVkd = menuAbierto();
  e.mangohud = l.mango;
  e.hudVkd = l.hudVkd;
  e.fpsVkd = l.fpsVkd;
  e.mako = l.mako, e.exe = l.exe, e.fgHost = l.fgHost, e.launched = l.launched;
  e.bits = l.bits, e.gamescopeHdr = l.gamescopeHdr, e.game = l.game, e.gameStart = l.gameStart;
  if (e.menuVkd) {
    e.planas.push_back({0.0f, 0.0f, 1.0f, 1.0f});
    return e;
  }
  /* MEASURED by eye, with slack: MangoHud's default (FPS, times, CPU, GPU) measures about 400 x 300 in 1080p; vkDaedalus's
    HUD, one to three lines at the top left */
  if (e.mangohud) e.planas.push_back(esquina(l.posMango, 0.22f, 0.30f));
  if (e.hudVkd) e.planas.push_back({0.0f, 0.0f, 0.20f, 0.12f});
  return e;
}

}  // namespace ajenas
