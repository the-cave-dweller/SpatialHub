/* anticheat.cpp — (v1.18) see anticheat.h */
#include "anticheat.h"

#include "anticheat_catalog.h"
#include "integraciones.h"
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

std::string sello(const std::string &ruta) {
  struct stat st{};
  if (::stat(ruta.c_str(), &st) != 0) return "-";
  return std::to_string((long long)st.st_mtime) + ":" + std::to_string((long long)st.st_size);
}
/* Steam's folder, the core's input for its libraries and games (capa/anticheat.h) */
std::filesystem::path steamRoot() { return integ::raizSteam(); }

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

std::string carpetaDeJuego(const std::string &appid) { return steamGameFolder(steamRoot(), appid).string(); }

std::string deJuego(const std::string &appid) {
  if (!isAppid(appid)) return {};
  /* to test the panel and the launch line without setting up a fake Steam: «730=VAC,1234=EasyAntiCheat» */
  if (const char *p = std::getenv("ODYSSEYVK_ANTICHEAT_PRUEBA")) {
    const std::string t = std::string(",") + p + ",";
    const size_t a = t.find("," + appid + "=");
    if (a == std::string::npos) return {};
    const size_t b = a + appid.size() + 2;
    return t.substr(b, t.find(',', b) - b);
  }
  std::filesystem::path manifest, steamapps;
  if (!steamManifest(steamRoot(), appid, manifest, steamapps)) return {};
  const std::string ruta = manifest.string();
  const std::string appinfo = integ::raizSteam() + "/appcache/appinfo.vdf";
  const std::string sAppinfo = sello(appinfo);
  const std::string s = sello(ruta) + "|" + sAppinfo;
  std::lock_guard<std::mutex> g(g_mx);
  if (const auto it = g_vistos.find(appid); it != g_vistos.end() && it->second.sello == s) return it->second.cual;
  std::string cual = enCarpeta(steamGameFolder(steamRoot(), appid));
  if (cual.empty() || cual == "anticheat") {
    if (g_vac.sello != sAppinfo) g_vac.sello = sAppinfo, g_vac.con = vacDeAppinfo(appinfo);
    if (g_vac.con.count((uint32_t)std::strtoul(appid.c_str(), nullptr, 10))) cual = "VAC";
  }
  g_vistos[appid] = {s, cual};
  return cual;
}

Verdict hookAllowed(const std::string &appid, const std::string &exe) {
  Verdict v;
  /* the panel's test switch speaks for deJuego only */
  if (std::getenv("ODYSSEYVK_ANTICHEAT_PRUEBA")) {
    v.anticheat = deJuego(appid);
    v.allowed = v.anticheat.empty();
    if (!v.allowed) v.source = v.anticheat == "VAC" ? "vac" : "files", v.reason = "the game carries " + v.anticheat;
    return v;
  }
  Query q;
  q.exe = std::filesystem::u8path(exe), q.appid = appid, q.steamRoot = steamRoot();
  q.catalogFile = rutaEstadoOdyssey("anticheat-catalog.ids");
  const char *force = std::getenv("SPATIALHUB_DX");
  q.forceCapture = force && std::string(force) == "0";
  return anticheat::hookAllowed(q);
}

bool listedByCatalog(const std::string &appid) {
  if (!isAppid(appid)) return false;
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
      if (isAppid(id)) entries.insert(id);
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
  std::set<std::string> ids;
  if (runCapture(command, response) != 0 || !catalogIds(response, ids)) {
    if (err) *err = "Could not read the Are We Anti-Cheat Yet catalog.";
    return false;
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
