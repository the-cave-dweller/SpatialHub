/* anticheat.cpp — (v1.18) see anticheat.h */
#include "anticheat.h"

#include "../capa/anticheat.h"
#include "integraciones.h"
#include "json_mini.h"
#include "util.h"

#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <mutex>
#include <set>

namespace anticheat {
namespace {

/* the value of the first key "k" in a text .acf or .vdf: "k"  "value" */
std::string valor(const std::string &t, const char *k, size_t desde = 0, size_t *sigue = nullptr) {
  const std::string c = std::string("\"") + k + "\"";
  const size_t p = t.find(c, desde);
  if (p == std::string::npos) return {};
  const size_t a = t.find('"', p + c.size()), b = a == std::string::npos ? a : t.find('"', a + 1);
  if (a == std::string::npos || b == std::string::npos) return {};
  if (sigue) *sigue = b + 1;
  return t.substr(a + 1, b - a - 1);
}
std::string sello(const std::string &ruta) {
  struct stat st{};
  if (::stat(ruta.c_str(), &st) != 0) return "-";
  return std::to_string((long long)st.st_mtime) + ":" + std::to_string((long long)st.st_size);
}
/* Steam's libraries: its own and those in libraryfolders.vdf */
std::vector<std::string> bibliotecas() {
  std::vector<std::string> v;
  const std::string raiz = integ::raizSteam();
  if (raiz.empty()) return v;
  v.push_back(raiz);
  std::string vdf;
  if (readSmallFile(raiz + "/steamapps/libraryfolders.vdf", vdf)) {
    size_t p = 0;
    for (;;) {
      size_t sig = 0;
      const std::string r = valor(vdf, "path", p, &sig);
      if (r.empty()) break;
      v.push_back(r), p = sig;
    }
  }
  return v;
}
/* a game's appmanifest and the steamapps folder it is in */
bool manifiesto(const std::string &appid, std::string &ruta, std::string &steamapps) {
  for (const std::string &b : bibliotecas()) {
    const std::string r = b + "/steamapps/appmanifest_" + appid + ".acf";
    if (fileExists(r)) {
      ruta = r, steamapps = b + "/steamapps";
      return true;
    }
  }
  return false;
}
bool esAppid(const std::string &s) {
  if (s.empty() || s.size() > 10) return false;
  for (char c : s)
    if (c < '0' || c > '9') return false;
  return true;
}

std::mutex g_mx;
struct Visto {
  std::string sello, cual;
};
std::map<std::string, Visto> g_vistos;
struct Vac {
  std::string sello;
  std::set<uint32_t> con;
} g_vac;

}  // namespace

std::string carpetaDeJuego(const std::string &appid) {
  std::string ruta, steamapps, txt;
  if (!esAppid(appid) || !manifiesto(appid, ruta, steamapps) || !readSmallFile(ruta, txt)) return {};
  const std::string dir = valor(txt, "installdir");
  if (dir.empty() || dir.find('/') != std::string::npos || dir == "..") return {};
  return steamapps + "/common/" + dir;
}

std::string deJuego(const std::string &appid) {
  if (!esAppid(appid)) return {};
  /* to test the panel and the launch line without setting up a fake Steam: «730=VAC,1234=EasyAntiCheat» */
  if (const char *p = std::getenv("ODYSSEYVK_ANTICHEAT_PRUEBA")) {
    const std::string t = std::string(",") + p + ",";
    const size_t a = t.find("," + appid + "=");
    if (a == std::string::npos) return {};
    const size_t b = a + appid.size() + 2;
    return t.substr(b, t.find(',', b) - b);
  }
  std::string ruta, steamapps;
  if (!manifiesto(appid, ruta, steamapps)) return {};
  const std::string appinfo = integ::raizSteam() + "/appcache/appinfo.vdf";
  const std::string sAppinfo = sello(appinfo);
  const std::string s = sello(ruta) + "|" + sAppinfo;
  {
    std::lock_guard<std::mutex> g(g_mx);
    if (const auto it = g_vistos.find(appid); it != g_vistos.end() && it->second.sello == s) return it->second.cual;
  }
  // A background scan on a slow drive must not lock every other game's lookup.
  std::string cual = enCarpeta(carpetaDeJuego(appid));
  std::lock_guard<std::mutex> g(g_mx);
  if (cual.empty() || cual == "anticheat") {
    if (g_vac.sello != sAppinfo) g_vac.sello = sAppinfo, g_vac.con = vacDeAppinfo(appinfo);
    if (g_vac.con.count((uint32_t)std::strtoul(appid.c_str(), nullptr, 10))) cual = "VAC";
  }
  g_vistos[appid] = {s, cual};
  return cual;
}

bool listedByCatalog(const std::string &appid) {
  if (!esAppid(appid)) return false;
  const std::string path = rutaEstadoOdyssey("anticheat-catalog.ids");
  struct stat st{};
  if (::stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || st.st_size > 65536) return false;
  const std::string version = path + ":" + std::to_string(st.st_ino) + ":" + sello(path);
  static std::mutex mutex;
  static std::string seen;
  static std::set<std::string> ids;
  std::lock_guard<std::mutex> lock(mutex);
  if (version != seen) {
    std::ifstream file(path);
    if (!file) return false;
    std::set<std::string> entries;
    for (std::string id; file >> id;)
      if (esAppid(id)) entries.insert(id);
    if (!file.eof()) return false;
    ids.swap(entries);
    seen = version;
  }
  return ids.count(appid) != 0;
}

bool refreshCatalog(std::string *err) {
  constexpr const char *command = "curl -q -fsSL --proto =https --proto-redir =https --max-time 20 --max-filesize 2097152 "
                                  "https://raw.githubusercontent.com/AreWeAntiCheatYet/AreWeAntiCheatYet/master/games.json";
  std::string response;
  json::Value entries;
  if (runCapture(command, response) != 0 || !json::parse(response, entries) || !entries.isArray()) {
    if (err) *err = "Could not read the Are We Anti-Cheat Yet catalog.";
    return false;
  }
  std::set<std::string> ids;
  for (const auto &entry : entries.items) {
    const auto *stores = entry.get("storeIds");
    const auto *protections = entry.get("anticheats");
    if (!stores || !protections || !protections->isArray() || protections->items.empty()) continue;
    const std::string id = stores->text("steam");
    if (esAppid(id)) ids.insert(id);
  }
  if (ids.empty()) {
    if (err) *err = "The anticheat catalog contained no Steam games.";
    return false;
  }
  const std::string path = rutaEstadoOdyssey("anticheat-catalog.ids");
  std::string temporary = path + ".XXXXXX";
  const int fd = ::mkstemp(temporary.data());
  if (fd < 0) {
    if (err) *err = "Could not open a temporary anticheat catalog.";
    return false;
  }
  FILE *file = ::fdopen(fd, "w");
  bool saved = file != nullptr;
  if (file) {
    for (const auto &id : ids)
      if (std::fprintf(file, "%s\n", id.c_str()) < 0) saved = false;
    saved = std::fclose(file) == 0 && saved;
  } else {
    ::close(fd);
  }
  if (saved && std::rename(temporary.c_str(), path.c_str()) == 0) return true;
  ::unlink(temporary.c_str());
  if (err) *err = "Could not save the anticheat catalog.";
  return false;
}

}  // namespace anticheat
