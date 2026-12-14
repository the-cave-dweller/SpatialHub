/* depth_memory.h — (v1.48) the depth mode each game was left in. Rodolfo: «que cada juego recuerde su ultima profundidad».
   One line per game in ~/.config/spatialhub/profundidad-juegos (before, in ~/.local/state): «730390 = neural», with the Steam
   appid (or, without Steam, the executable) and nativa, dlss, neural, oem or rendimiento. The viewer writes it when the mode is changed over the
   game (the capsule, its keys) and reads it when the game appears; the settings window does the same with its tile. Without a
   line the game goes with the one of `*` (what the tile says with no game open) and, without that one, with the native depth */
#pragma once

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <fcntl.h>
#include <signal.h>
#ifndef _WIN32
#include <sys/mman.h>
#endif
#include <unistd.h>

#include "../capa/protocolo.h"
#include "util.h"

#ifdef _WIN32
/* (Windows) profjuego.cpp: the game of the DirectX hook's numbered depth section, and a process's executable name */
long gameLayerPid();
std::string processName(long pid);
#endif

namespace depthmem {

/* the process of the game that is writing its depth in the shared memory (the layer's), 0 = none or it is gone */
#ifdef _WIN32
inline long layerPid() { return gameLayerPid(); }
#else
inline long layerPid() {
  const char *e = std::getenv("ODYSSEYVK_PROFUNDIDAD_SHM");
  const std::string name = e ? std::string(e) : "/odysseyvk-profundidad-" + std::to_string((long)getuid());
  const int fd = shm_open(name.c_str(), O_RDONLY, 0);
  if (fd < 0) return 0;
  OdvkProfCabecera h{};
  const bool ok = ::pread(fd, &h, sizeof h, 0) == (ssize_t)sizeof h;
  ::close(fd);
  if (!ok || h.magia != ODVK_PROF_MAGIA || h.version != ODVK_PROF_VERSION || h.pid <= 0) return 0;
  return ::kill((pid_t)h.pid, 0) == 0 ? (long)h.pid : 0;
}
#endif

/* how a game is called in the file: the SteamAppId of its process («730390») or, without one, its executable's name */
inline std::string keyOf(long pid) {
  if (pid <= 0) return {};
#ifdef _WIN32
  /* (Windows) a process's environment is not read: its executable's name without .exe (the Steam appid comes later, from
     the game's Steam launch, docs/PORT-WINDOWS.md) */
  std::string exe = processName(pid);
  for (char &c : exe)
    if (c == '=' || c == '\n') c = '_';
  return exe;
#endif
  std::string env;
  /* (v1.49) a process that is leaving has no environment any more: it says nothing (its executable's name, cut to 15 letters,
     was taken for another game) */
  if (!readSmallFile("/proc/" + std::to_string(pid) + "/environ", env) || env.empty()) return {};
  {
    size_t a = 0;
    while (a < env.size()) {
      const size_t b = env.find('\0', a);
      const std::string one = env.substr(a, (b == std::string::npos ? env.size() : b) - a);
      if (one.rfind("SteamAppId=", 0) == 0 && one.size() > 11 && one.find_first_not_of("0123456789", 11) == std::string::npos &&
          one != "SteamAppId=0")
        return one.substr(11);
      if (b == std::string::npos) break;
      a = b + 1;
    }
  }
  std::string comm;
  if (!readSmallFile("/proc/" + std::to_string(pid) + "/comm", comm)) return {};
  while (!comm.empty() && (comm.back() == '\n' || comm.back() == '\r')) comm.pop_back();
  for (char &c : comm)
    if (c == '=' || c == '\n') c = '_';
  return comm;
}

/* the modes as the viewer numbers them (Hud::State::depthSource), and the order the capsule and the settings go through them.
   Rodolfo: «que sea en orden nativa, dlss y neural». The OEM one (oem.h) is not in that round: it has its own pill */
enum Source { kNone = 0, kDlss = 1, kNeural = 2, kNative = 3, kOem = 4 };
inline int nextSource(int s) { return s == kNative ? kDlss : s == kDlss ? kNeural : kNative; }
inline const char *nameOf(int s) { return s == kDlss ? "dlss" : s == kNeural ? "neural" : s == kOem ? "oem" : "nativa"; }
/* kNone if it is not one of the four (the performance mode is not one: it is the other end of the capsule) */
inline int sourceOf(const std::string &m) {
  return m == "dlss" ? kDlss : m == "neural" ? kNeural : m == "nativa" ? kNative : m == "oem" ? kOem : kNone;
}
inline bool validMode(const std::string &m) { return m == "rendimiento" || sourceOf(m) != kNone; }

inline std::string path() { return rutaAjusteOdyssey("profundidad-juegos"); }

inline std::map<std::string, std::string> load() {
  std::map<std::string, std::string> out;
  std::ifstream f(path());
  std::string line;
  while (std::getline(f, line)) {
    const size_t eq = line.find('=');
    if (eq == std::string::npos || line[0] == '#') continue;
    auto trim = [](std::string s) {
      const size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
      return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
    };
    const std::string k = trim(line.substr(0, eq)), v = trim(line.substr(eq + 1));
    if (!k.empty() && validMode(v)) out[k] = v;
  }
  return out;
}

/* the mode a game was left in; empty = it has none yet */
inline std::string modeOf(const std::string &key) {
  if (key.empty()) return {};
  const auto all = load();
  const auto it = all.find(key);
  return it == all.end() ? std::string() : it->second;
}

/* true if it was written (or was already so) */
inline bool store(const std::string &key, const std::string &mode) {
  if (key.empty() || !validMode(mode)) return false;
  auto all = load();
  const auto it = all.find(key);
  if (it != all.end() && it->second == mode) return true;
  all[key] = mode;
  const std::string to = path(), tmp = to + ".tmp";
  std::ofstream f(tmp, std::ios::trunc);
  if (!f) return false;
  f << "# which depth mode each game was left in (nativa | dlss | neural | oem | rendimiento): written by the viewer and the settings\n";
  for (const auto &kv : all) f << kv.first << " = " << kv.second << "\n";
  f.close();
  return f.good() && std::rename(tmp.c_str(), to.c_str()) == 0;
}

/* (v1.51) the OEM mode's notice, once. Rodolfo: «solo la advertencia de samsung una vez, las demas ya no». Accepted, it does not
   come up again in any game (deleting the file brings it back); a game left in the OEM mode accepted it before 1.51 */
inline std::string oemNoticePath() { return rutaAjusteOdyssey("oem-aceptado"); }
inline bool acceptOem() {
  std::ofstream f(oemNoticePath(), std::ios::trunc);
  f << "# the OEM mode's notice was accepted: it does not come up again (deleting this file brings it back)\n";
  f.close();
  return f.good();
}
inline bool oemAccepted() {
  if (::access(oemNoticePath().c_str(), F_OK) == 0) return true;
  for (const auto &kv : load())
    if (kv.second == "oem") return acceptOem(), true;
  return false;
}

}  // namespace depthmem
