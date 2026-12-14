/* anticheat.h — (v1.18) knowing whether a game carries anticheat, so as not to put anything of ours inside it.
   Rodolfo: «los juegos con dlss que tienen anticheat deberían usar una alternativa para la profundidad y que no se
   detecte».

   The Vulkan layer (spatialhub_layer.cpp) reads the depth buffer INSIDE the game's process, which is exactly what a
   see-through-walls cheat does: an anticheat does not care what it is used for. So in a game with anticheat the layer does
   not go in: its Steam line comes out without ODYSSEYVK=1 (integraciones.cpp: `efectivo`), and if it is loaded anyway (a
   line written by hand, the variable set for the whole desktop) it stays inert: it hooks nothing, requests no extensions
   and opens no shared memory. The depth of the 3D and of the effects then comes from the network, on the image the viewer
   captures from the screen: all outside the game. Nothing is hidden from anybody here; nothing of ours is left inside the
   game to be found.

   How it is known, without internet:
     - by its files: EasyAntiCheat, BattlEye and the others leave their folder or their launcher in the game's;
     - VAC leaves no files: Steam's cache says it (appcache/appinfo.vdf), which keeps each game's store categories; number 8
       is «Valve Anti-Cheat». MEASURED on 28 Nov in Rodolfo's (11 MB, format 0x07564429): 3820 applications, 112 with
       category 8 (Counter-Strike 2, Team Fortress 2, Dota 2...); of the 12 games installed there, none with anticheat files.
   Only headers and the C++ library: it is used by the layer (inside the game) and the program (src/anticheat.cpp).

   Windows (docs/PORT-WINDOWS.md, milestone M-A): the same core decides there too, in the launcher that injects the DirectX hook
   (src/windows/dx/inject.cpp), in the hook itself (common.cpp) and in the viewer (src/windows/anticheat.cpp). `hookAllowed`
   at the end is the one question all of them ask. Paths go in as std::filesystem::path, never as narrow strings: on Windows a
   narrow string is read in the ANSI code page and a user folder with an accent would no longer be found. */
#pragma once

#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

namespace anticheat {

/* the anticheat the name of a game's file or folder gives away, or nullptr. Plain «anticheat» is that of a name that says
   so without being one of the known ones */
inline const char *deNombre(const std::string &nombre) {
  std::string n = nombre;
  for (char &c : n) c = (char)std::tolower((unsigned char)c);
  auto empieza = [&](const char *p) { return n.rfind(p, 0) == 0; };
  auto acaba = [&](const char *p) { return n.size() >= std::strlen(p) && n.compare(n.size() - std::strlen(p), std::string::npos, p) == 0; };
  if (empieza("easyanticheat") || n == "start_protected_game.exe") return "EasyAntiCheat";
  if (n == "battleye" || empieza("beservice") || empieza("beclient") || empieza("bedaisy")) return "BattlEye";
  if (empieza("eaanticheat")) return "EA AntiCheat";
  if (empieza("gameguard") || n == "nprotect" || empieza("npggnt")) return "nProtect GameGuard";
  if (empieza("xigncode") || empieza("xhunter") || acaba(".xem")) return "XIGNCODE3";
  if (empieza("pnkbstr") || n == "punkbuster") return "PunkBuster";
  if (empieza("anticheatexpert") || empieza("ace-base")) return "Anti-Cheat Expert";
  if (empieza("denuvo-anti-cheat") || empieza("denuvo anti-cheat")) return "Denuvo Anti-Cheat";
  if (empieza("mhyprot") || empieza("hoyokprotect")) return "mhyprot";
  if (empieza("blackcipher")) return "Nexon Game Security";
  if (n == "equ8") return "EQU8";
  if (n.find("anticheat") != std::string::npos || n.find("anti-cheat") != std::string::npos || n.find("anti_cheat") != std::string::npos)
    return "anticheat";
  return nullptr;
}

/* a file or folder's name as plain ASCII (anything else becomes '?'): the names we look for are ASCII, and on Windows
   path::string() goes through the ANSI code page and may throw for a name it cannot hold */
inline std::string nombreAscii(const std::filesystem::path &p) {
  const std::filesystem::path leaf = p.filename();
  const auto &n = leaf.native();
  std::string s;
  s.reserve(n.size());
  for (const auto c : n) {
    const long v = (long)c;
    s.push_back(v >= 0 && v < 128 ? (char)v : '?');
  }
  return s;
}

/* looks at a game's folder (up to `niveles` folders deep and `tope` names: anticheats are at the top, next to the
   executable): the name of the first known one; if there is only a name that says so, «anticheat»; empty if nothing. It
   follows no links and opens no files: it only reads names. `niveles` 1 looks only at what is directly inside it */
inline std::string enCarpeta(const std::filesystem::path &dir, int niveles = 4, long tope = 30000) {
  std::error_code ec;
  if (dir.empty() || !std::filesystem::is_directory(dir, ec)) return {};
  std::string generico;
  long vistos = 0;
  for (std::filesystem::recursive_directory_iterator it(dir, std::filesystem::directory_options::skip_permission_denied, ec), fin;
       !ec && it != fin; it.increment(ec)) {
    if (++vistos > tope) break;
    if (it.depth() + 1 >= niveles && it->is_directory(ec)) it.disable_recursion_pending();
    const char *a = deNombre(nombreAscii(it->path()));
    if (!a) continue;
    if (std::strcmp(a, "anticheat") != 0) return a;
    generico = a;
  }
  return generico;
}

/* ---- VAC: the store's category 8, in Steam's cache (appinfo.vdf, binary) ----
   The header: a number that says the format (0x07564427, 28 or 29) and the universe; since 29, where the string table starts
   (the keys go as their index in it; before, as text). Then, one entry per application: appid, size and, after 40 bytes of
   its dates and hashes (60 since 28), its tree of keys and values:
     0 = an object (up to an 8) · 1 = text · 2 = 32-bit integer · 3 = real · 4 and 6 = 4 bytes · 5 = wide text · 7 and 10 =
     64-bit integer · 8 or 11 = end of the object
   What is looked for is a «category_8» key inside a «category» object (appinfo → common → category). */
namespace interno {
struct Lector {
  const std::vector<unsigned char> &b;
  size_t i, fin;
  const std::vector<std::string> *tabla;   /* nullptr: the keys go as text */
  bool mal = false;
  uint32_t u32() {
    if (i + 4 > fin) { mal = true; return 0; }
    uint32_t v;
    std::memcpy(&v, b.data() + i, 4);
    i += 4;
    return v;
  }
  std::string texto() {
    size_t f = i;
    while (f < fin && b[f]) f++;
    if (f >= fin) { mal = true; return {}; }
    std::string s((const char *)b.data() + i, f - i);
    i = f + 1;
    return s;
  }
  std::string clave() {
    if (!tabla) return texto();
    const uint32_t k = u32();
    if (k >= tabla->size()) { mal = true; return {}; }
    return (*tabla)[k];
  }
  /* a whole object; true if inside (at any depth) there is category → category_8 */
  bool objeto(const std::string &padre, int hondura) {
    bool hay = false;
    while (!mal && i < fin) {
      const unsigned char t = b[i++];
      if (t == 8 || t == 11) return hay;
      const std::string k = clave();
      if (mal) break;
      if (padre == "category" && k == "category_8") hay = true;
      switch (t) {
        case 0:
          if (hondura > 32) { mal = true; break; }
          if (objeto(k, hondura + 1)) hay = true;
          break;
        case 1: texto(); break;
        case 5:   /* wide text: two by two up to two zeros */
          while (i + 2 <= fin && (b[i] || b[i + 1])) i += 2;
          if (i + 2 > fin) mal = true;
          else i += 2;
          break;
        case 2: case 3: case 4: case 6: u32(); break;
        case 7: case 10: u32(), u32(); break;
        default: mal = true;
      }
    }
    mal = true;   /* it ran out without its end */
    return hay;
  }
};
}  // namespace interno

/* the appids that carry VAC according to that appinfo.vdf; with *leida, whether it could be read (another format, cut:
   false and empty) */
inline std::set<uint32_t> vacDeAppinfo(const std::filesystem::path &ruta, bool *leida = nullptr) {
  std::set<uint32_t> con;
  if (leida) *leida = false;
  std::ifstream f(ruta, std::ios::binary);
  if (!f) return con;
  const std::vector<unsigned char> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  if (b.size() < 16) return con;
  uint32_t formato;
  std::memcpy(&formato, b.data(), 4);
  if (formato != 0x07564427u && formato != 0x07564428u && formato != 0x07564429u) return con;
  size_t pos = 8, finEntradas = b.size();
  std::vector<std::string> tabla;
  if (formato == 0x07564429u) {
    uint64_t donde;
    std::memcpy(&donde, b.data() + 8, 8);
    if (donde < 16 || donde + 4 > b.size()) return con;
    pos = 16, finEntradas = (size_t)donde;
    uint32_t n;
    std::memcpy(&n, b.data() + donde, 4);
    size_t p = (size_t)donde + 4;
    if (n > 4u * 1000 * 1000) return con;
    tabla.reserve(n);
    for (uint32_t k = 0; k < n; k++) {
      size_t q = p;
      while (q < b.size() && b[q]) q++;
      if (q >= b.size()) return con;
      tabla.emplace_back((const char *)b.data() + p, q - p);
      p = q + 1;
    }
  }
  const size_t cabecera = formato == 0x07564427u ? 40 : 60;
  while (pos + 8 <= finEntradas) {
    uint32_t appid, tam;
    std::memcpy(&appid, b.data() + pos, 4);
    if (appid == 0) break;
    std::memcpy(&tam, b.data() + pos + 4, 4);
    pos += 8;
    if (tam < cabecera || pos + tam > finEntradas) return {};
    interno::Lector l{b, pos + cabecera, pos + tam, formato == 0x07564429u ? &tabla : nullptr};
    /* the root is an object without its header: keys and values up to its end */
    const bool hay = l.objeto(std::string(), 0);
    if (l.mal) return {};
    if (hay) con.insert(appid);
    pos += tam;
  }
  if (leida) *leida = true;
  return con;
}


/* ---- where a game's files are, from its executable ----
   enCarpeta looks only at the folder it is given and below. A game's executable is often not at its root: Unreal Engine games
   keep it in <root>\<Project>\Binaries\Win64 and put EasyAntiCheat\ or BattlEye\ (and start_protected_game.exe) at <root>, and
   others use <root>\bin\x64. So the folders to look through are worked out from the path:
     - under steamapps\common\<installdir>: that folder, which is the game's root whatever the layout;
     - otherwise: climb over the folders that only hold executables (bin, x64, Win64, Binaries...), look through what is
       above them, and also through the executable's own folder; with an Unreal layout (Binaries), also at the names directly
       inside the folder above the project (the root), but not deeper: that one may be a folder of games. */
struct Scan {
  std::filesystem::path dir;
  int levels;
};

namespace interno {
inline std::string lowerAscii(std::string s) {
  for (char &c : s) c = (char)std::tolower((unsigned char)c);
  return s;
}
inline bool innerFolder(const std::string &lower) {
  return lower == "bin" || lower == "bin32" || lower == "bin64" || lower == "x64" || lower == "x86" || lower == "win64" ||
         lower == "win32" || lower == "binaries";
}
}  // namespace interno

/* the <steamapps>\common\<installdir> a path is inside of, or empty */
inline std::filesystem::path steamInstallFolderOf(const std::filesystem::path &path) {
  for (std::filesystem::path cur = path; !cur.empty() && cur != cur.parent_path(); cur = cur.parent_path()) {
    const std::filesystem::path common = cur.parent_path();
    if (common.empty() || common == common.parent_path()) break;
    if (interno::lowerAscii(nombreAscii(common)) == "common" && interno::lowerAscii(nombreAscii(common.parent_path())) == "steamapps")
      return cur;
  }
  return {};
}

inline std::vector<Scan> foldersToScan(const std::filesystem::path &exe) {
  std::vector<Scan> out;
  if (exe.empty()) return out;
  const std::filesystem::path folder = exe.parent_path();
  if (const std::filesystem::path install = steamInstallFolderOf(folder); !install.empty()) {
    out.push_back({install, 4});
    return out;
  }
  std::filesystem::path dir = folder;
  bool unreal = false;
  while (dir.has_parent_path() && dir != dir.parent_path() && interno::innerFolder(interno::lowerAscii(nombreAscii(dir)))) {
    if (interno::lowerAscii(nombreAscii(dir)) == "binaries") unreal = true;
    dir = dir.parent_path();
  }
  out.push_back({dir, 4});
  if (folder != dir) out.push_back({folder, 4});
  if (unreal && dir.has_parent_path() && dir != dir.parent_path()) out.push_back({dir.parent_path(), 1});
  return out;
}

/* ---- Steam's libraries and installed games (what Steam writes in steamapps, in plain text) ---- */

/* the value of the first key "k" in a text .acf or .vdf: "k"  "value". `*next` is where to go on from */
inline std::string vdfValue(const std::string &t, const char *k, size_t from = 0, size_t *next = nullptr) {
  const std::string c = std::string("\"") + k + "\"";
  const size_t p = t.find(c, from);
  if (p == std::string::npos) return {};
  const size_t a = t.find('"', p + c.size()), b = a == std::string::npos ? a : t.find('"', a + 1);
  if (a == std::string::npos || b == std::string::npos) return {};
  if (next) *next = b + 1;
  return t.substr(a + 1, b - a - 1);
}

/* a path as Steam writes it in libraryfolders.vdf: a backslash is doubled on Windows ("D:\\SteamLibrary") */
inline std::string vdfUnescapePath(const std::string &v) {
  std::string out;
  for (size_t i = 0; i < v.size(); i++) {
    out.push_back(v[i]);
    if (v[i] == '\\' && i + 1 < v.size() && v[i + 1] == '\\') i++;
  }
  return out;
}

inline bool readText(const std::filesystem::path &file, std::string &out, size_t max = 4u << 20) {
  std::error_code ec;
  if (!std::filesystem::is_regular_file(file, ec) || std::filesystem::file_size(file, ec) > max) return false;
  std::ifstream f(file, std::ios::binary);
  if (!f) return false;
  out.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  return true;
}

inline bool isAppid(const std::string &s) {
  if (s.empty() || s.size() > 10) return false;
  for (char c : s)
    if (c < '0' || c > '9') return false;
  return true;
}

/* Steam's libraries: its own folder and those in steamapps\libraryfolders.vdf */
inline std::vector<std::filesystem::path> steamLibraries(const std::filesystem::path &steamRoot) {
  std::vector<std::filesystem::path> v;
  if (steamRoot.empty()) return v;
  v.push_back(steamRoot);
  std::string vdf;
  if (readText(steamRoot / "steamapps" / "libraryfolders.vdf", vdf)) {
    size_t p = 0;
    for (;;) {
      size_t next = 0;
      const std::string r = vdfValue(vdf, "path", p, &next);
      if (r.empty()) break;
      v.push_back(std::filesystem::u8path(vdfUnescapePath(r))), p = next;
    }
  }
  return v;
}

/* a game's appmanifest and the steamapps folder it is in */
inline bool steamManifest(const std::filesystem::path &steamRoot, const std::string &appid, std::filesystem::path &manifest,
                          std::filesystem::path &steamapps) {
  if (!isAppid(appid)) return false;
  for (const std::filesystem::path &b : steamLibraries(steamRoot)) {
    std::error_code ec;
    const std::filesystem::path m = b / "steamapps" / ("appmanifest_" + appid + ".acf");
    if (std::filesystem::is_regular_file(m, ec)) {
      manifest = m, steamapps = b / "steamapps";
      return true;
    }
  }
  return false;
}

/* an installdir is one folder's name: no separators, no «..» (and on Windows no drive letter: «C:x» is a path there) */
inline bool plainInstallDir(const std::string &dir) {
#ifdef _WIN32
  const char *forbidden = "/\\:";
#else
  const char *forbidden = "/";
#endif
  return !dir.empty() && dir != ".." && dir != "." && dir.find_first_of(forbidden) == std::string::npos;
}

/* an installed game's folder (steamapps\common\<installdir> of its library), or empty */
inline std::filesystem::path steamGameFolder(const std::filesystem::path &steamRoot, const std::string &appid) {
  std::filesystem::path manifest, steamapps;
  std::string txt;
  if (!steamManifest(steamRoot, appid, manifest, steamapps) || !readText(manifest, txt)) return {};
  const std::string dir = vdfValue(txt, "installdir");
  if (!plainInstallDir(dir)) return {};
  return steamapps / "common" / std::filesystem::u8path(dir);
}

/* the appid of the game installed in steamapps\common\<installdir>, by the appmanifests of that library, or empty. For a
   game started by hand, where Steam did not set SteamAppId */
inline std::string steamAppidOfInstallDir(const std::filesystem::path &steamapps, const std::string &installDir) {
  std::error_code ec;
  if (!plainInstallDir(installDir)) return {};
  const std::string want = interno::lowerAscii(installDir);
  long seen = 0;
  for (std::filesystem::directory_iterator it(steamapps, std::filesystem::directory_options::skip_permission_denied, ec), end;
       !ec && it != end && seen < 5000; it.increment(ec), seen++) {
    const std::string name = nombreAscii(it->path());
    if (name.rfind("appmanifest_", 0) != 0 || name.size() < 17 || name.compare(name.size() - 4, 4, ".acf") != 0) continue;
    const std::string id = name.substr(12, name.size() - 16);
    std::string txt;
    if (isAppid(id) && readText(it->path(), txt) && interno::lowerAscii(vdfValue(txt, "installdir")) == want) return id;
  }
  return {};
}

/* does Steam's cache give that game Valve Anti-Cheat? (see vacDeAppinfo) */
inline bool steamHasVac(const std::filesystem::path &steamRoot, const std::string &appid) {
  if (steamRoot.empty() || !isAppid(appid)) return false;
  bool leida = false;
  const std::set<uint32_t> con = vacDeAppinfo(steamRoot / "appcache" / "appinfo.vdf", &leida);
  return leida && con.count((uint32_t)std::strtoul(appid.c_str(), nullptr, 10)) != 0;
}

/* ---- the Are We Anti-Cheat Yet catalog: the Steam ids of its games with an anticheat, one per line (the program downloads
   it, src/anticheat_catalog.cpp; here only reading it, which is all the launcher and the hook need) ---- */
inline bool catalogListed(const std::filesystem::path &file, const std::string &appid) {
  if (file.empty() || !isAppid(appid)) return false;
  std::string txt;
  if (!readText(file, txt, 65536)) return false;
  size_t i = 0;
  while (i < txt.size()) {
    while (i < txt.size() && std::isspace((unsigned char)txt[i])) i++;
    const size_t a = i;
    while (i < txt.size() && !std::isspace((unsigned char)txt[i])) i++;
    if (i > a && txt.compare(a, i - a, appid) == 0) return true;
  }
  return false;
}

/* ---- the one question: may anything of ours go into this game? ----
   The DirectX hook, the Vulkan layer and a DXVK copy all run inside the game's process, which is what an anticheat watches. So
   the launcher asks before it injects, the hook asks again before it installs (a proxy dxgi.dll copied by hand), and the
   viewer asks to choose between the hook's frames and Windows Graphics Capture (frame_source.h: choose()). The answer is the
   same everywhere because it is worked out here, from the same inputs. */
struct Query {
  std::filesystem::path exe;           /* the game's executable; empty when only the appid is known (the viewer) */
  std::string appid;                   /* Steam's appid (SteamAppId); empty: found from the install folder if it can be */
  std::filesystem::path steamRoot;     /* Steam's folder (the registry on Windows); empty: no VAC check, no library lookup */
  std::filesystem::path catalogFile;   /* the Are We Anti-Cheat Yet ids file; empty: not used */
  bool forceCapture = false;           /* SPATIALHUB_DX=0: the user asks for capture whatever the game */
};
struct Verdict {
  bool allowed = true;
  std::string anticheat;   /* «EasyAntiCheat», «BattlEye», «VAC»...: what stands in the way */
  std::string source;      /* «files» (its folder), «vac» (Steam's store), «catalog» or «forced» */
  std::string reason;      /* for the log and the panel, empty when allowed */
};

inline Verdict hookAllowed(const Query &q) {
  Verdict v;
  if (q.forceCapture) {
    v.allowed = false, v.source = "forced", v.reason = "SPATIALHUB_DX=0 asks for capture";
    return v;
  }
  std::vector<Scan> scans;
  std::string appid = q.appid;
  if (!q.exe.empty()) {
    scans = foldersToScan(q.exe);
    if (appid.empty()) {
      /* started by hand: its library's appmanifests say which game this folder is */
      const std::filesystem::path install = steamInstallFolderOf(q.exe.parent_path());
      if (!install.empty()) appid = steamAppidOfInstallDir(install.parent_path().parent_path(), nombreAscii(install));
    }
  }
  if (isAppid(appid)) {
    /* the folder Steam installed it in covers the layouts the executable's path does not tell */
    const std::filesystem::path home = steamGameFolder(q.steamRoot, appid);
    if (!home.empty()) {
      bool covered = false;
      for (const Scan &s : scans)
        if (s.levels >= 4 && s.dir.lexically_normal() == home.lexically_normal()) covered = true;
      if (!covered) scans.insert(scans.begin(), {home, 4});
    }
  }
  std::string cual;
  for (const Scan &s : scans) {
    const std::string a = enCarpeta(s.dir, s.levels);
    if (a.empty()) continue;
    if (cual.empty() || cual == "anticheat") cual = a;
    if (cual != "anticheat") break;
  }
  if (!cual.empty()) v.source = "files";
  if ((cual.empty() || cual == "anticheat") && steamHasVac(q.steamRoot, appid)) cual = "VAC", v.source = "vac";
  if (cual.empty() && catalogListed(q.catalogFile, appid)) cual = "Are We Anti-Cheat Yet catalog", v.source = "catalog";
  if (cual.empty()) return v;
  v.allowed = false, v.anticheat = cual;
  v.reason = v.source == "files" ? "the game's folder carries " + cual
             : v.source == "vac" ? "Steam lists the game with Valve Anti-Cheat"
                                 : "the Are We Anti-Cheat Yet catalog lists the game";
  return v;
}

}  // namespace anticheat
