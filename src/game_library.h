/* game_library.h — Steam's library read from its own files, the same code on Linux and Windows (M8 of docs/PORT-WINDOWS.md).

   What the hub's Juegos tab lists from Steam: the installed games of every library (steamapps/libraryfolders.vdf and the
   appmanifest_<appid>.acf in each one), their vertical covers in Steam's cache (appcache/librarycache), and on Windows the
   games the user added to Steam himself (userdata/<user>/config/shortcuts.vdf, a binary VDF) with their grid covers. Only the
   roots differ per system: on Linux the folders under HOME where Steam lives (native, ~/.steam and Flatpak), on Windows the
   folder the registry names (src/windows/anticheat_env.h: steamRoot). Nothing here opens Steam or asks it anything.

   A shortcut is called by the 64-bit id Steam gives it (`steam://rungameid/<id>`): all digits, like an appid, so the panel,
   the favourites, the hidden ones and per-game settings keep it as they keep a Steam game (stores::storeOf: digits = Steam;
   handover.h: «a shortcut's is the 64-bit one»).

   Pure apart from the file system: tools/test_game_library.cpp tests it on fixtures (tools/fixtures/steam_library), on Linux
   (tools/test_game_library.sh) and in the Windows CI. */
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

namespace gamelib {

/* ---- text VDF (libraryfolders.vdf, the appmanifests) ---- */

/* the value of `"key"   "value"`: the first time the key appears; a backslash takes the next character as it is (Windows'
   paths come doubled: "D:\\SteamLibrary") */
inline std::string vdfValue(const std::string &txt, const std::string &key) {
  const std::string needle = "\"" + key + "\"";
  size_t p = txt.find(needle);
  if (p == std::string::npos) return {};
  p = txt.find('"', p + needle.size());
  if (p == std::string::npos) return {};
  std::string v;
  for (size_t i = p + 1; i < txt.size() && txt[i] != '"'; i++) {
    if (txt[i] == '\\' && i + 1 < txt.size()) i++;
    v += txt[i];
  }
  return v;
}

/* every value of that key, in order */
inline std::vector<std::string> vdfValues(const std::string &txt, const std::string &key) {
  std::vector<std::string> out;
  const std::string needle = "\"" + key + "\"";
  size_t p = 0;
  while ((p = txt.find(needle, p)) != std::string::npos) {
    const size_t q = txt.find('"', p + needle.size());
    if (q == std::string::npos) break;
    std::string v;
    size_t i = q + 1;
    for (; i < txt.size() && txt[i] != '"'; i++) {
      if (txt[i] == '\\' && i + 1 < txt.size()) i++;
      v += txt[i];
    }
    out.push_back(v);
    p = i;
  }
  return out;
}

/* Steam's own tools, which are not games: Proton, the Steam Linux Runtimes, the redistributables, the controller's configs */
inline bool isTool(const std::string &name) {
  static const char *kPrefixes[] = {"Proton ", "Steam Linux Runtime", "Steamworks Common", "Steam Controller"};
  for (const char *p : kPrefixes)
    if (name.rfind(p, 0) == 0) return true;
  return name == "Proton" || name.empty();
}

inline bool readFile(const std::filesystem::path &file, std::string &out, size_t max = 8u << 20) {
  std::error_code ec;
  if (!std::filesystem::is_regular_file(file, ec) || std::filesystem::file_size(file, ec) > max) return false;
  std::ifstream f(file, std::ios::binary);
  if (!f) return false;
  out.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  return true;
}

inline std::filesystem::path pathOf(const std::string &utf8) { return std::filesystem::u8path(utf8); }
inline std::string textOf(const std::filesystem::path &p) { return p.u8string(); }

/* ---- the installed games ---- */

struct SteamApp {
  std::string appid, name, installdir;
  std::string library;      /* the library folder it is in */
  long long lastPlayed = 0; /* seconds since 1970; 0 = never */
  int stateFlags = 0;       /* 4 = fully installed */
};

/* an appmanifest_<appid>.acf; false when it names no appid */
inline bool parseAppManifest(const std::string &txt, SteamApp &out) {
  out.appid = vdfValue(txt, "appid");
  out.name = vdfValue(txt, "name");
  out.installdir = vdfValue(txt, "installdir");
  out.lastPlayed = std::atoll(vdfValue(txt, "LastPlayed").c_str());
  out.stateFlags = std::atoi(vdfValue(txt, "StateFlags").c_str());
  return !out.appid.empty();
}

/* a game, not a tool, and fully installed (half downloaded it is not offered) */
inline bool playable(const SteamApp &a) { return !a.appid.empty() && !isTool(a.name) && (a.stateFlags & 4); }

/* every library: each Steam root, then the paths its steamapps/libraryfolders.vdf lists, each once (by its real path) */
inline std::vector<std::string> steamLibraries(const std::vector<std::string> &roots) {
  std::vector<std::string> all, seen;
  for (const std::string &root : roots) {
    all.push_back(root);
    std::string vdf;
    if (readFile(pathOf(root) / "steamapps" / "libraryfolders.vdf", vdf))
      for (const std::string &p : vdfValues(vdf, "path")) all.push_back(p);
  }
  for (const std::string &r : all) {
    std::error_code ec;
    const std::filesystem::path real = std::filesystem::weakly_canonical(pathOf(r), ec);
    const std::string key = ec ? r : textOf(real);
    if (std::find(seen.begin(), seen.end(), key) == seen.end()) seen.push_back(key);
  }
  return seen;
}

/* the playable games of every library, each appid once, the most recently played first (then by name) */
inline std::vector<SteamApp> installedApps(const std::vector<std::string> &roots) {
  std::vector<SteamApp> out;
  std::vector<std::string> ids;
  for (const std::string &lib : steamLibraries(roots)) {
    std::error_code ec;
    for (std::filesystem::directory_iterator it(pathOf(lib) / "steamapps", ec), end; !ec && it != end; it.increment(ec)) {
      const std::string n = textOf(it->path().filename());
      if (n.rfind("appmanifest_", 0) != 0 || n.size() < 17 || n.compare(n.size() - 4, 4, ".acf") != 0) continue;
      std::string txt;
      SteamApp a;
      if (!readFile(it->path(), txt) || !parseAppManifest(txt, a) || !playable(a)) continue;
      if (std::find(ids.begin(), ids.end(), a.appid) != ids.end()) continue;
      ids.push_back(a.appid);
      a.library = lib;
      out.push_back(std::move(a));
    }
  }
  std::sort(out.begin(), out.end(), [](const SteamApp &a, const SteamApp &b) {
    if (a.lastPlayed != b.lastPlayed) return a.lastPlayed > b.lastPlayed;
    return a.name < b.name;
  });
  return out;
}

/* A game's vertical cover in Steam's cache: `library_600x900.jpg`, loose or inside a folder named after a hash
   (appcache/librarycache/<appid>/...), else `library_capsule.jpg`, which in the new cache is the same; the older flat cache
   (still on many Windows installs) keeps it as `<appid>_library_600x900.jpg`. Empty when there is none */
inline std::string libraryCover(const std::string &steamRoot, const std::string &appid) {
  if (steamRoot.empty() || appid.empty()) return {};
  const std::filesystem::path cache = pathOf(steamRoot) / "appcache" / "librarycache";
  std::error_code ec;
  std::string best, second;
  for (auto it = std::filesystem::recursive_directory_iterator(cache / appid, ec); !ec && it != std::filesystem::recursive_directory_iterator();
       it.increment(ec)) {
    const std::string n = textOf(it->path().filename());
    if (n == "library_600x900.jpg") best = textOf(it->path());
    else if (n == "library_capsule.jpg") second = textOf(it->path());
  }
  if (!best.empty()) return best;
  if (!second.empty()) return second;
  const std::filesystem::path flat = cache / (appid + "_library_600x900.jpg");
  if (std::filesystem::is_regular_file(flat, ec)) return textOf(flat);
  return {};
}

/* ---- the games added to Steam by hand (shortcuts.vdf) ---- */

struct Shortcut {
  uint32_t appid = 0;        /* Steam's own (newer clients write it; older ones are worked out: legacyShortcutAppid) */
  std::string name, exe, startDir, icon, launchOptions;
  long long lastPlayed = 0;  /* LastPlayTime */
  bool hidden = false;       /* IsHidden */
  std::string user;          /* the userdata folder it came from */
  std::string cover;         /* its portrait grid image (userdata/<user>/config/grid/<appid>p.*), or empty */
};

/* what `steam://rungameid/` takes for it: the appid in the top half and 0x02000000 (a shortcut) in the bottom one */
inline uint64_t shortcutGameId(uint32_t appid) { return ((uint64_t)appid << 32) | 0x02000000u; }
inline bool isShortcutGameId(const std::string &id) {
  if (id.empty() || id.size() > 20 || id.find_first_not_of("0123456789") != std::string::npos) return false;
  const unsigned long long v = std::strtoull(id.c_str(), nullptr, 10);
  return v > 0xffffffffull && (v & 0xffffffffull) == 0x02000000ull;
}
inline uint32_t shortcutAppidOf(const std::string &id) { return (uint32_t)(std::strtoull(id.c_str(), nullptr, 10) >> 32); }

/* the appid older clients did not write: CRC-32 (IEEE) of the executable as written plus the name, with the top bit set */
inline uint32_t legacyShortcutAppid(const std::string &exe, const std::string &name) {
  uint32_t crc = 0xffffffffu;
  for (const char ch : exe + name) {
    crc ^= (uint8_t)ch;
    for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
  }
  return ~crc | 0x80000000u;
}

namespace detail {
inline bool sameKey(const std::string &a, const char *b) {
  size_t i = 0;
  for (; i < a.size() && b[i]; i++)
    if ((a[i] | 0x20) != (b[i] | 0x20)) return false;
  return i == a.size() && !b[i];
}
/* the binary KeyValues reader: 0x00 an object, 0x01 a string, 0x02 a 32-bit number, 0x07 a 64-bit one, 0x08 the object's end */
struct BinaryReader {
  const std::string &b;
  size_t p = 0;
  bool ok = true;
  bool cstr(std::string &out) {
    const size_t e = b.find('\0', p);
    if (e == std::string::npos) return ok = false;
    out.assign(b, p, e - p);
    p = e + 1;
    return true;
  }
  bool u32(uint32_t &v) {
    if (p + 4 > b.size()) return ok = false;
    v = (uint32_t)(uint8_t)b[p] | (uint32_t)(uint8_t)b[p + 1] << 8 | (uint32_t)(uint8_t)b[p + 2] << 16 | (uint32_t)(uint8_t)b[p + 3] << 24;
    p += 4;
    return true;
  }
  bool skipObject(int depth = 0) {
    if (depth > 16) return ok = false;
    while (ok && p < b.size()) {
      const uint8_t t = (uint8_t)b[p++];
      if (t == 0x08) return true;
      std::string key, s;
      uint32_t v = 0;
      if (!cstr(key)) return false;
      if (t == 0x00) skipObject(depth + 1);
      else if (t == 0x01) cstr(s);
      else if (t == 0x02 || t == 0x03 || t == 0x04 || t == 0x06) u32(v);
      else if (t == 0x07) p += 8;
      else return ok = false;
    }
    return ok = false;
  }
};
}  // namespace detail

/* the entries of a shortcuts.vdf; false when it is not one (or is cut short), with what was read until then */
inline bool parseShortcuts(const std::string &bytes, std::vector<Shortcut> &out) {
  detail::BinaryReader r{bytes};
  std::string top;
  if (bytes.size() < 2 || (uint8_t)bytes[r.p++] != 0x00 || !r.cstr(top) || !detail::sameKey(top, "shortcuts")) return false;
  while (r.ok && r.p < bytes.size()) {
    const uint8_t t = (uint8_t)bytes[r.p++];
    if (t == 0x08) return true;   /* the list's end */
    std::string index;
    if (!r.cstr(index)) return false;
    if (t != 0x00) return false;   /* each entry is an object */
    Shortcut s;
    bool hasAppid = false;
    while (r.ok && r.p < bytes.size()) {
      const uint8_t ft = (uint8_t)bytes[r.p++];
      if (ft == 0x08) break;
      std::string key, text;
      uint32_t v = 0;
      if (!r.cstr(key)) return false;
      if (ft == 0x00) {
        r.skipObject();   /* tags */
      } else if (ft == 0x01) {
        if (!r.cstr(text)) return false;
        if (detail::sameKey(key, "AppName")) s.name = text;
        else if (detail::sameKey(key, "Exe")) s.exe = text;
        else if (detail::sameKey(key, "StartDir")) s.startDir = text;
        else if (detail::sameKey(key, "icon")) s.icon = text;
        else if (detail::sameKey(key, "LaunchOptions")) s.launchOptions = text;
      } else if (ft == 0x02) {
        if (!r.u32(v)) return false;
        if (detail::sameKey(key, "appid")) s.appid = v, hasAppid = true;
        else if (detail::sameKey(key, "LastPlayTime")) s.lastPlayed = (long long)v;
        else if (detail::sameKey(key, "IsHidden")) s.hidden = v != 0;
      } else if (ft == 0x07) {
        r.p += 8;
      } else {
        return false;
      }
    }
    if (!r.ok) return false;
    if (!hasAppid || s.appid == 0) s.appid = legacyShortcutAppid(s.exe, s.name);
    if (!s.name.empty()) out.push_back(std::move(s));
  }
  return false;
}

/* its portrait image in the grid folder (what Steam's library shows, set by the user or a tool), or empty */
inline std::string shortcutCover(const std::string &steamRoot, const std::string &user, uint32_t appid) {
  const std::filesystem::path grid = pathOf(steamRoot) / "userdata" / user / "config" / "grid";
  for (const char *ext : {"p.png", "p.jpg", "p.jpeg"}) {
    std::error_code ec;
    const std::filesystem::path f = grid / (std::to_string(appid) + ext);
    if (std::filesystem::is_regular_file(f, ec)) return textOf(f);
  }
  return {};
}

/* every user's shortcuts that are not hidden, each game id once, with their covers */
inline std::vector<Shortcut> steamShortcuts(const std::string &steamRoot) {
  std::vector<Shortcut> out;
  if (steamRoot.empty()) return out;
  std::vector<uint32_t> ids;
  std::error_code ec;
  for (std::filesystem::directory_iterator it(pathOf(steamRoot) / "userdata", ec), end; !ec && it != end; it.increment(ec)) {
    const std::string user = textOf(it->path().filename());
    if (user.empty() || user.find_first_not_of("0123456789") != std::string::npos || user == "0") continue;
    std::string bytes;
    std::vector<Shortcut> mine;
    if (!readFile(it->path() / "config" / "shortcuts.vdf", bytes)) continue;
    parseShortcuts(bytes, mine);
    for (Shortcut &s : mine) {
      if (s.hidden) continue;
      if (const auto seen = std::find(ids.begin(), ids.end(), s.appid); seen != ids.end()) {
        Shortcut &first = out[(size_t)(seen - ids.begin())];   /* another user's copy: its cover if the first had none */
        if (first.cover.empty()) first.cover = shortcutCover(steamRoot, user, s.appid);
        continue;
      }
      ids.push_back(s.appid);
      s.user = user;
      s.cover = shortcutCover(steamRoot, user, s.appid);
      out.push_back(std::move(s));
    }
  }
  return out;
}

/* ---- where Steam is ---- */

/* The Steam roots of this system, the first one first (its cache has the covers). Linux: the native folder, ~/.steam/steam and
   Flatpak's, each only when it has steamapps/libraryfolders.vdf. Windows: the registry's (src/windows/game_library.cpp). */
#ifdef _WIN32
std::vector<std::string> steamRoots();
#else
inline std::vector<std::string> steamRoots() {
  std::vector<std::string> out;
  const char *home = std::getenv("HOME");
  if (!home) return out;
  for (const char *rel : {"/.local/share/Steam", "/.steam/steam", "/.var/app/com.valvesoftware.Steam/.local/share/Steam"}) {
    const std::string base = std::string(home) + rel;
    std::string vdf;
    if (readFile(pathOf(base) / "steamapps" / "libraryfolders.vdf", vdf)) out.push_back(base);
  }
  return out;
}
#endif

}  // namespace gamelib
