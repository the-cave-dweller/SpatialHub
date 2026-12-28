/* stores.cpp — see stores.h */
#include "stores.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string_view>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "accounts.h"   /* (1.98) Epic, GOG and Amazon */
#include "guest_catalog.h"
#include "json_mini.h"
#include "sha256.h"
#include "util.h"

namespace stores {

namespace {

const Info kInfo[kCount] = {{"steam", "Steam"}, {"heroic", "Heroic"}, {"lutris", "Lutris"}, {"faugus", "Faugus"},
                            {"epic", "Epic Games"}, {"gog", "GOG"},       {"amazon", "Amazon Games"}, {"guesthouse", "Guesthouse"}};

std::string home() {
  const char *h = std::getenv("HOME");
  return h ? h : "";
}
bool exists(const std::string &p) {
  struct stat sb;
  return !p.empty() && ::stat(p.c_str(), &sb) == 0;
}
bool isDir(const std::string &p) {
  struct stat sb;
  return !p.empty() && ::stat(p.c_str(), &sb) == 0 && S_ISDIR(sb.st_mode);
}
bool isFile(const std::string &p) {
  struct stat sb;
  return ::stat(p.c_str(), &sb) == 0 && S_ISREG(sb.st_mode);
}
bool readAll(const std::string &p, std::string &out) {
  out.clear();
  FILE *f = std::fopen(p.c_str(), "rbe");
  if (!f) return false;
  char b[65536];
  size_t n;
  int error = 0;
  while ((n = std::fread(b, 1, sizeof b, f)) > 0) {
    if (out.size() + n > (64u << 20)) { error = EFBIG; break; }
    out.append(b, n);
  }
  if (std::ferror(f)) error = errno ? errno : EIO;
  std::fclose(f);
  if (error) { out.clear(); errno = error; return false; }
  return true;
}
bool readJson(const std::string &p, json::Value &v) {
  std::string t;
  return readAll(p, t) && json::parse(t, v);
}
std::string xdgHome(const char *key, const char *fallback) {
  const char *base = std::getenv(key);
  return base && *base == '/' ? std::string(base) : home() + fallback;
}
bool hasFlatpak(const char *app) {
  const char *user = std::getenv("FLATPAK_USER_DIR");
  const std::string dir = user && *user == '/' ? std::string(user) : xdgHome("XDG_DATA_HOME", "/.local/share") + "/flatpak";
  return isDir(dir + "/app/" + app) || isDir(std::string("/var/lib/flatpak/app/") + app);
}
const char *kFlatpakId[kCount] = {"com.valvesoftware.Steam", "com.heroicgameslauncher.hgl", "net.lutris.Lutris", "io.github.Faugus.faugus-launcher", "", "", ""};
const char *kProgram[kCount] = {"steam", "heroic", "lutris", "faugus-launcher", "", "", ""};

const char *const heroicManifests[] = {"/legendaryConfig/legendary/installed.json", "/gog_store/installed.json",
                                       "/nile_config/nile/installed.json", "/sideload_apps/library.json"};
struct LauncherProfile {
  std::string dir;
  bool flatpak = false;
};
// Keep the existing native priority when both libraries exist. A leftover empty
// directory is not a library. Never combine row IDs from two Lutris databases.
LauncherProfile profileFor(int store) {
  const bool config = store == kHeroic;
  const std::string name = kProgram[store];
  const std::string base = config ? xdgHome("XDG_CONFIG_HOME", "/.config") : xdgHome("XDG_DATA_HOME", "/.local/share");
  const LauncherProfile native{base + "/" + name, false};
  const LauncherProfile flat{home() + "/.var/app/" + kFlatpakId[store] + (config ? "/config/" : "/data/") + name, true};
  for (const LauncherProfile &p : {native, flat}) {
    if (store == kHeroic) {
      for (const char *manifest : heroicManifests)
        if (isFile(p.dir + manifest)) return p;
    } else if (isFile(p.dir + (store == kLutris ? "/pga.db" : "/games.json"))) {
      return p;
    }
  }
  // Heroic may already have a game's settings before its first library refresh.
  if (isDir(native.dir)) return native;
  if (isDir(flat.dir)) return flat;
  return {};
}
/* Lutris keeps the games' .yml in ~/.config/lutris/games if that folder exists, otherwise next to its data (its settings.py) */
std::string lutrisGamesDir(const LauncherProfile &p) {
  const std::string conf = p.flatpak ? home() + "/.var/app/net.lutris.Lutris/config/lutris" : xdgHome("XDG_CONFIG_HOME", "/.config") + "/lutris";
  return (isDir(conf) ? conf : p.dir) + "/games";
}

/* «2025-11-30T21:14:03.120Z» (UTC) or «2025-11-30T21:14:03.120944» (local, Faugus's) → seconds; 0 if not understood */
long long isoTime(const std::string &s) {
  int Y = 0, M = 0, D = 0, h = 0, mi = 0, se = 0;
  if (std::sscanf(s.c_str(), "%d-%d-%dT%d:%d:%d", &Y, &M, &D, &h, &mi, &se) < 3 || Y < 1990) return 0;
  struct tm t{};
  t.tm_year = Y - 1900, t.tm_mon = M - 1, t.tm_mday = D, t.tm_hour = h, t.tm_min = mi, t.tm_sec = se, t.tm_isdst = -1;
  const bool utc = s.find('Z') != std::string::npos || s.find("+00:00") != std::string::npos;
  return (long long)(utc ? ::timegm(&t) : ::mktime(&t));
}

std::string trimmed(const std::string &s) { return strTrim(s); }

/* ---- words, as a shell (and Python's shlex) splits them ---- */
std::vector<std::string> words(const std::string &s) {
  std::vector<std::string> out;
  size_t i = 0;
  while (i < s.size()) {
    while (i < s.size() && std::isspace((unsigned char)s[i])) i++;
    if (i >= s.size()) break;
    std::string w;
    while (i < s.size() && !std::isspace((unsigned char)s[i])) {
      const char c = s[i];
      if (c == '\'') {
        const size_t q = s.find('\'', i + 1);
        w += s.substr(i + 1, (q == std::string::npos ? s.size() : q) - i - 1);
        i = q == std::string::npos ? s.size() : q + 1;
      } else if (c == '"') {
        i++;
        while (i < s.size() && s[i] != '"') {
          if (s[i] == '\\' && i + 1 < s.size() && std::strchr("\"\\$`", s[i + 1])) i++;
          w += s[i++];
        }
        i++;
      } else if (c == '\\' && i + 1 < s.size()) {
        w += s[i + 1], i += 2;
      } else {
        w += c, i++;
      }
    }
    out.push_back(w);
  }
  return out;
}
std::string join(const std::vector<std::string> &v) {
  std::string s;
  for (const std::string &x : v)
    if (!trimmed(x).empty()) s += (s.empty() ? "" : " ") + trimmed(x);
  return s;
}
/* takes a piece out of a text field: at its end, at its beginning or wherever it is */
std::string removePiece(const std::string &campo, const std::string &pieza) {
  const std::string c = trimmed(campo), p = trimmed(pieza);
  if (p.empty()) return c;
  if (c == p) return "";
  if (c.size() > p.size() && c.compare(c.size() - p.size(), p.size(), p) == 0 && c[c.size() - p.size() - 1] == ' ')
    return trimmed(c.substr(0, c.size() - p.size()));
  if (c.size() > p.size() && c.compare(0, p.size(), p) == 0 && c[p.size()] == ' ') return trimmed(c.substr(p.size()));
  const size_t at = c.find(" " + p + " ");
  if (at != std::string::npos) return trimmed(c.substr(0, at) + " " + c.substr(at + p.size() + 2));
  return c;
}

/* «heroic:gog:1423049311» → {"heroic", "gog", "1423049311"} (the last part keeps its colons) */
std::vector<std::string> idParts(const std::string &id, int n) {
  std::vector<std::string> v;
  size_t p = 0;
  for (int k = 0; k < n - 1; k++) {
    const size_t q = id.find(':', p);
    if (q == std::string::npos) break;
    v.push_back(id.substr(p, q - p));
    p = q + 1;
  }
  v.push_back(id.substr(p));
  return v;
}
/* an id is kept in serve.conf's lists, separated by spaces */
bool validId(const std::string &s) {
  if (s.empty() || s.size() > 200) return false;
  for (unsigned char c : s)
    if (std::isspace(c) || c < 0x20 || c == '[' || c == ']' || c == '=' || c == '#') return false;
  return true;
}
bool fileName(const std::string &s) {
  return !s.empty() && s != "." && s != ".." && s.find_first_of("/\\") == std::string::npos && s.find('\0') == std::string::npos;
}
bool fileId(const std::string &s) { return validId(s) && fileName(s); }
bool heroicRunner(const std::string &s) { return s == "legendary" || s == "gog" || s == "nile" || s == "sideload"; }
bool decimalId(const std::string &s) { return !s.empty() && s.find_first_not_of("0123456789") == std::string::npos; }
std::string queryValue(const std::string &s) {
  std::string out;
  constexpr char hex[] = "0123456789ABCDEF";
  for (unsigned char c : s) {
    if (std::isalnum(c) || std::strchr("-._~", c)) out += (char)c;
    else { out += '%'; out += hex[c >> 4]; out += hex[c & 15]; }
  }
  return out;
}
std::string identityAssignment(const std::string &id) {
  const std::string key = "ODYSSEYVK_GAME_ID=";
  if (id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:_-.") == std::string::npos) return key + id;
  return key + shellQuoted(id);
}

/* ---- Heroic ---- */
const char *heroicDetail(const std::string &runner) {
  return runner == "legendary" ? "Epic" : runner == "gog" ? "GOG" : runner == "nile" ? "Amazon" : "Heroic";
}
/* its cover: the cached image of `art_square` (portrait), or of `art_cover`; a game added by hand may carry a file */
std::string heroicCover(const std::string &dir, const json::Value &g) {
  for (const char *k : {"art_square", "art_cover"}) {
    std::string u = g.text(k);
    if (u.empty()) continue;
    if (u.rfind("file://", 0) == 0) u = u.substr(7);
    if (u[0] == '/' && exists(u)) return u;
    const std::string f = dir + "/images-cache/" + sha256Hex(u);   /* Heroic names its cached images after the address's hash */
    if (exists(f)) return f;
  }
  return "";
}
void heroicGames(std::vector<Game> &out, bool available = false) {
  const std::string dir = profileFor(kHeroic).dir;
  if (dir.empty()) return;
  /* when each one was last played: store/timestamp.json, by appName */
  std::map<std::string, long long> playedAt;
  json::Value ts;
  if (readJson(dir + "/store/timestamp.json", ts) && ts.isObject())
    for (const auto &f : ts.fields) playedAt[f.first] = isoTime(f.second.text("lastPlayed"));
  struct Source {
    const char *runner, *libraryFile, *listKey;
  };
  /* what is installed, per runner: Epic (legendary), GOG, Amazon (nile) and the ones added by hand (sideload) */
  const Source sources[4] = {{"legendary", "/store_cache/legendary_library.json", "library"},
                             {"gog", "/store_cache/gog_library.json", "games"},
                             {"nile", "/store_cache/nile_library.json", "library"},
                             {"sideload", "/sideload_apps/library.json", "games"}};
  for (int s = 0; s < 4; s++) {
    std::map<std::string, std::string> installed;
    if (s != 3) {
      json::Value manifest;
      if (!readJson(dir + heroicManifests[s], manifest) && (!available || exists(dir + heroicManifests[s]))) continue;
      auto remember = [&](const std::string &app, const json::Value &entry) {
        if (entry.isObject() && fileId(app) && !entry.flag("is_dlc")) installed.emplace(app, entry.text("title"));
      };
      if (s == 0) {
        for (const auto &f : manifest.fields) remember(f.first, f.second);
      } else {
        const json::Value *list = s == 1 ? manifest.get("installed") : &manifest;
        if (list && list->isArray())
          for (const auto &entry : list->items) remember(entry.text(s == 1 ? "appName" : "id"), entry);
      }
      if (installed.empty() && !available) continue;
    }
    auto add = [&](const std::string &app, const std::string &title, const std::string &cover) {
      Game j;
      j.store = kHeroic;
      j.installed = !available;
      j.id = std::string("heroic:") + sources[s].runner + ":" + app;
      j.name = title.empty() ? app : title;
      if (const auto it = playedAt.find(app); it != playedAt.end()) j.lastPlayed = it->second;
      j.cover = cover;
      j.detail = heroicDetail(sources[s].runner);
      out.push_back(std::move(j));
    };
    json::Value lib;
    std::set<std::string> seen;
    if (readJson(dir + sources[s].libraryFile, lib))
      if (const json::Value *a = lib.get(sources[s].listKey); a && a->isArray())
        for (const json::Value &g : a->items) {
          const std::string app = g.text("app_name");
          const auto record = installed.find(app);
          const bool isInstalled = s == 3 ? g.flag("is_installed") : record != installed.end();
          if (isInstalled == available || !fileId(app) || seen.count(app) || g.flag("is_dlc") ||
              (available && (s == 3 || g.text("title").empty()))) continue;
          seen.insert(app);
          const json::Value *dlc = g.get("install");
          if (dlc && dlc->flag("is_dlc")) continue;
          std::string title = g.text("title");
          if (title.empty() && record != installed.end()) title = record->second;
          add(app, title, heroicCover(dir, g));
        }
    // The metadata cache can be missing, stale or mid-refresh. The install
    // manifest still identifies the same game and its per-game settings.
    if (!available)
      for (const auto &[app, title] : installed)
        if (!seen.count(app)) add(app, title, {});
  }
}

/* ---- Lutris: its pga.db (SQLite), with the library loaded only if it is there (Lutris itself needs it) ---- */
struct SqliteLib {
  void *lib = nullptr;
  int (*open_v2)(const char *, void **, int, const char *) = nullptr;
  int (*prepare_v2)(void *, const char *, int, void **, const char **) = nullptr;
  int (*bind_int64)(void *, int, long long) = nullptr;
  int (*step)(void *) = nullptr;
  const unsigned char *(*column_text)(void *, int) = nullptr;
  long long (*column_int64)(void *, int) = nullptr;
  int (*finalize)(void *) = nullptr;
  int (*close)(void *) = nullptr;
  int (*busy_timeout)(void *, int) = nullptr;
  bool ok() const { return lib && open_v2 && prepare_v2 && bind_int64 && step && column_text && column_int64 && finalize && close; }
};
const SqliteLib &sqliteLib() {
  static SqliteLib s = [] {
    SqliteLib q;
    q.lib = ::dlopen("libsqlite3.so.0", RTLD_NOW | RTLD_LOCAL);
    if (!q.lib) return q;
    q.open_v2 = (int (*)(const char *, void **, int, const char *))::dlsym(q.lib, "sqlite3_open_v2");
    q.prepare_v2 = (int (*)(void *, const char *, int, void **, const char **))::dlsym(q.lib, "sqlite3_prepare_v2");
    q.bind_int64 = (int (*)(void *, int, long long))::dlsym(q.lib, "sqlite3_bind_int64");
    q.step = (int (*)(void *))::dlsym(q.lib, "sqlite3_step");
    q.column_text = (const unsigned char *(*)(void *, int))::dlsym(q.lib, "sqlite3_column_text");
    q.column_int64 = (long long (*)(void *, int))::dlsym(q.lib, "sqlite3_column_int64");
    q.finalize = (int (*)(void *))::dlsym(q.lib, "sqlite3_finalize");
    q.close = (int (*)(void *))::dlsym(q.lib, "sqlite3_close");
    q.busy_timeout = (int (*)(void *, int))::dlsym(q.lib, "sqlite3_busy_timeout");
    return q;
  }();
  return s;
}
struct LutrisRow {
  std::string id, name, slug, runner, configpath;
  long long ultima = 0;
};
std::vector<LutrisRow> lutrisRows(const std::string &data, const std::string &id = {}, bool available = false) {
  std::vector<LutrisRow> out;
  if (data.empty()) return out;
  const std::string db = data + "/pga.db";
  const SqliteLib &q = sqliteLib();
  if (!exists(db) || !q.ok()) return out;
  void *h = nullptr;
  if (q.open_v2(db.c_str(), &h, 0x00000001 /* SQLITE_OPEN_READONLY */, nullptr) != 0) {
    if (h) q.close(h);
    return out;
  }
  if (q.busy_timeout) q.busy_timeout(h, 300);
  void *st = nullptr;
  std::string sql = "SELECT id, name, slug, runner, configpath, lastplayed FROM games WHERE installed = ";
  sql += available ? "0" : "1";
  if (!id.empty()) sql += " AND id = ?";
  if (q.prepare_v2(h, sql.c_str(), -1, &st, nullptr) == 0 && st) {
    if (!id.empty()) q.bind_int64(st, 1, std::strtoll(id.c_str(), nullptr, 10));
    auto col = [&](int c) {
      const unsigned char *t = q.column_text(st, c);
      return t ? std::string((const char *)t) : std::string();
    };
    while (q.step(st) == 100 /* SQLITE_ROW */) {
      LutrisRow f;
      f.id = col(0), f.name = col(1), f.slug = col(2), f.runner = col(3), f.configpath = col(4), f.ultima = q.column_int64(st, 5);
      out.push_back(f);
    }
    q.finalize(st);
  }
  q.close(h);
  return out;
}
void lutrisGames(std::vector<Game> &out, bool available = false) {
  const std::string data = profileFor(kLutris).dir;
  if (data.empty()) return;
  for (const LutrisRow &f : lutrisRows(data, {}, available)) {
    /* Steam's games in Lutris are already in Steam's list */
    if (f.runner == "steam" || f.id.empty() || !validId(f.id)) continue;
    Game j;
    j.store = kLutris, j.id = "lutris:" + f.id;
    j.installed = !available;
    j.name = f.name.empty() ? f.slug : f.name;
    j.lastPlayed = f.ultima;
    if (fileName(f.slug)) for (const char *ext : {".jpg", ".png", ".jpeg"})
      if (exists(data + "/coverart/" + f.slug + ext)) {
        j.cover = data + "/coverart/" + f.slug + ext;
        break;
      }
    j.detail = f.runner;
    out.push_back(j);
  }
}
std::string lutrisConfig(const LauncherProfile &profile, const std::string &dbId, std::string *binding = nullptr) {
  if (!decimalId(dbId)) return {};
  for (const LutrisRow &f : lutrisRows(profile.dir, dbId)) {
    if (f.id != dbId || f.runner == "steam" || !fileName(f.configpath)) continue;
    if (binding) *binding = (profile.flatpak ? "flatpak/" : "native/") + f.configpath;
    return lutrisGamesDir(profile) + "/" + f.configpath + ".yml";
  }
  return "";
}

/* ---- Faugus Launcher: games.json ---- */
std::string faugusJson() {
  const std::string d = profileFor(kFaugus).dir;
  return d.empty() ? "" : d + "/games.json";
}
void faugusGames(std::vector<Game> &out, bool available = false) {
  json::Value v;
  const std::string d = profileFor(kFaugus).dir;
  if (d.empty() || !readJson(d + "/games.json", v) || !v.isArray()) return;
  for (const json::Value &g : v.items) {
    const std::string gid = g.text("gameid");
    /* the Steam ones it launches are already in Steam's list; the hidden ones, hidden there too */
    if (!validId(gid) || g.text("runner") == "Steam" || g.flag("hidden")) continue;
    Game j;
    if (g.get("installed")) j.installed = g.flag("installed");
    else if (g.get("is_installed")) j.installed = g.flag("is_installed");
    if (j.installed == available || !fileId(gid)) continue;
    j.store = kFaugus, j.id = "faugus:" + gid;
    j.name = g.text("title").empty() ? gid : g.text("title");
    j.lastPlayed = isoTime(g.text("last_played"));
    if (exists(d + "/covers/" + gid + ".png")) j.cover = d + "/covers/" + gid + ".png";
    j.detail = g.text("runner");
    out.push_back(j);
  }
}

/* ---- a minimal YAML for Lutris's .yml: block mappings with plain or quoted values, as PyYAML writes them ---- */
struct Yaml {
  std::vector<std::string> l;
  enum class Identity { Existing, Added, Unsupported, Conflict };

  static int indentOf(const std::string &s) {
    int n = 0;
    while (n < (int)s.size() && s[n] == ' ') n++;
    return n;
  }
  static bool blank(const std::string &s) {
    const std::string t = trimmed(s);
    return t.empty() || t[0] == '#';
  }
  void load(const std::string &txt) {
    l.clear();
    size_t p = 0;
    while (p < txt.size()) {
      size_t q = txt.find('\n', p);
      if (q == std::string::npos) q = txt.size();
      l.push_back(txt.substr(p, q - p));
      p = q + 1;
    }
    while (!l.empty() && trimmed(l.back()).empty()) l.pop_back();
  }
  std::string text() const {
    std::string t;
    for (const std::string &x : l) t += x + "\n";
    return t;
  }
  /* the line «key:» at that indentation, between [b, e) */
  int key(int b, int e, int ind, const std::string &k) const {
    for (int i = b; i < e; i++) {
      if (blank(l[(size_t)i]) || indentOf(l[(size_t)i]) != ind) continue;
      const std::string t = l[(size_t)i].substr((size_t)ind);
      if (t.compare(0, k.size(), k) == 0 && t.size() > k.size() && t[k.size()] == ':') return i;
    }
    return -1;
  }
  /* where what hangs from line i ends (the lines more indented, or blank) */
  int endOf(int i) const {
    const int ind = indentOf(l[(size_t)i]);
    int j = i + 1;
    while (j < (int)l.size() && (blank(l[(size_t)j]) || indentOf(l[(size_t)j]) > ind)) j++;
    while (j > i + 1 && trimmed(l[(size_t)j - 1]).empty()) j--;
    return j;
  }
  /* a top-level section's lines [b, e); -1 if it is not there */
  int section(const std::string &s, int &e) const {
    const int i = key(0, (int)l.size(), 0, s);
    e = i < 0 ? -1 : endOf(i);
    return i;
  }
  /* the value of line i (with its continuation lines), unquoted */
  std::string value(int i) const {
    const std::string &x = l[(size_t)i];
    std::string v = trimmed(x.substr(x.find(':') + 1));
    for (int j = i + 1; j < endOf(i); j++) v += " " + trimmed(l[(size_t)j]);
    if (v.empty() || v == "~" || v == "null") return "";
    if (v[0] == '\'') {
      std::string o;
      for (size_t k = 1; k < v.size(); k++) {
        if (v[k] == '\'') {
          if (k + 1 < v.size() && v[k + 1] == '\'') {
            o += '\'', k++;
            continue;
          }
          break;
        }
        o += v[k];
      }
      return o;
    }
    if (v[0] == '"') {
      std::string o;
      for (size_t k = 1; k < v.size() && v[k] != '"'; k++) {
        if (v[k] == '\\' && k + 1 < v.size()) {
          k++;
          o += v[k] == 'n' ? '\n' : v[k] == 't' ? '\t' : v[k];
          continue;
        }
        o += v[k];
      }
      return o;
    }
    const size_t c = v.find(" #");
    return trimmed(c == std::string::npos ? v : v.substr(0, c));
  }
  static std::string quote(const std::string &v) {
    std::string o = "'";
    for (char c : v) o += c == '\'' ? std::string("''") : std::string(1, c);
    return o + "'";
  }
  /* section.key: its value, or "" (`present` says whether it is there) */
  std::string get(const std::string &sec, const std::string &k, bool *present = nullptr) const {
    int e = 0;
    const int s = section(sec, e);
    const int i = s < 0 ? -1 : key(s + 1, e, 2, k);
    if (present) *present = i >= 0;
    return i < 0 ? std::string() : value(i);
  }
  /* sets section.key (`raw`: as it is, for true/false); the section is made at the end if it is not there */
  void set(const std::string &sec, const std::string &k, const std::string &v, bool raw = false) {
    const std::string line = "  " + k + ": " + (raw ? v : quote(v));
    int e = 0;
    int s = section(sec, e);
    if (s < 0) {
      l.push_back(sec + ":");
      s = (int)l.size() - 1, e = (int)l.size();
    }
    /* «system: {}» (an empty mapping written inline, as PyYAML does) becomes a block that can hold keys */
    if (!trimmed(l[(size_t)s].substr(l[(size_t)s].find(':') + 1)).empty()) l[(size_t)s] = sec + ":";
    const int i = key(s + 1, e, 2, k);
    if (i >= 0 && !raw && value(i) == v) return;   /* the same value: the line is left as the user (or Lutris) wrote it */
    if (i >= 0 && raw && trimmed(l[(size_t)i].substr(l[(size_t)i].find(':') + 1)) == v && endOf(i) == i + 1) return;
    if (i >= 0) {
      const int f = endOf(i);
      l.erase(l.begin() + i, l.begin() + f);
      l.insert(l.begin() + i, line);
    } else {
      l.insert(l.begin() + e, line);
    }
  }
  void removePiece(const std::string &sec, const std::string &k) {
    int e = 0;
    const int s = section(sec, e);
    const int i = s < 0 ? -1 : key(s + 1, e, 2, k);
    if (i >= 0) l.erase(l.begin() + i, l.begin() + endOf(i));
  }
  /* section.key as a mapping (system.env), in its order */
  std::vector<std::pair<std::string, std::string>> mapping(const std::string &sec, const std::string &k) const {
    std::vector<std::pair<std::string, std::string>> m;
    int e = 0;
    const int s = section(sec, e);
    const int i = s < 0 ? -1 : key(s + 1, e, 2, k);
    if (i < 0) return m;
    const int f = endOf(i);
    for (int j = i + 1; j < f; j++) {
      if (blank(l[(size_t)j]) || indentOf(l[(size_t)j]) != 4) continue;
      const std::string t = trimmed(l[(size_t)j]);
      const size_t c = t.find(':');
      if (c == std::string::npos) continue;
      std::string key = trimmed(t.substr(0, c));
      if (key.size() >= 2 && (key[0] == '\'' || key[0] == '"')) key = key.substr(1, key.size() - 2);
      m.emplace_back(key, value(j));
    }
    return m;
  }
  void setMapping(const std::string &sec, const std::string &k, const std::vector<std::pair<std::string, std::string>> &m) {
    if (mapping(sec, k) == m) return;   /* the same: untouched */
    int e = 0;
    int s = section(sec, e);
    int i = s < 0 ? -1 : key(s + 1, e, 2, k);
    if (i < 0) {
      if (m.empty()) return;
      set(sec, k, "{}", true);
      s = section(sec, e);
      i = key(s + 1, e, 2, k);
    }
    /* in its place, with its entries written again */
    l.erase(l.begin() + i + 1, l.begin() + endOf(i));
    l[(size_t)i] = "  " + k + (m.empty() ? ": {}" : ":");
    int at = i + 1;
    for (const auto &p : m) l.insert(l.begin() + at++, "    " + p.first + ": " + quote(p.second));
  }
  // Read a literal from a flat flow mapping without ever rewriting it. Leave
  // nested mappings, aliases and other YAML representations to Lutris.
  static std::optional<std::string> flowGameId(const std::string &flow) {
    if (flow.empty() || flow.front() != '{') return {};
    size_t start = 1;
    char quote = 0;
    for (size_t i = start; i < flow.size(); ++i) {
      const char c = flow[i];
      if (quote) {
        if (c == '\\' && quote == '"') ++i;
        else if (c == quote) quote = 0;
        continue;
      }
      if (c == '\'' || c == '"') { quote = c; continue; }
      if (c == '{' || c == '[' || c == '#') return {};
      if (c != ',' && c != '}') continue;
      const std::string entry = flow.substr(start, i - start);
      const size_t colon = entry.find(':');
      if (colon == std::string::npos) return {};
      const std::string name = trimmed(entry.substr(0, colon));
      if (name == "ODYSSEYVK_GAME_ID" || name == "'ODYSSEYVK_GAME_ID'" || name == "\"ODYSSEYVK_GAME_ID\"") {
        std::string value = trimmed(entry.substr(colon + 1));
        if (value.size() >= 2 && (value.front() == '\'' || value.front() == '"') && value.front() == value.back())
          value = value.substr(1, value.size() - 2);
        if (value.empty() || (validId(value) && isOther(value))) return value;
        return {};
      }
      if (c == '}') break;
      start = i + 1;
    }
    return {};
  }
  std::optional<std::string> storedGameId() const {
    const std::string env = get("system", "env");
    if (!env.empty() && env.front() == '{') return flowGameId(env);
    for (const auto &entry : mapping("system", "env"))
      if (entry.first == "ODYSSEYVK_GAME_ID") return entry.second;
    return {};
  }
  // Add one game-scoped variable without rewriting the user's environment
  // values or their comments. Lutris writes these mappings in block style.
  Identity identifyLutrisGame(const std::string &id) {
    if (const auto existing = storedGameId()) {
      if (existing->empty()) return Identity::Unsupported;
      return *existing == id ? Identity::Existing : Identity::Conflict;
    }
    auto blockKeys = [&](int begin, int end, int indent) {
      for (int i = begin; i < end;) {
        if (blank(l[i])) { ++i; continue; }
        const size_t colon = l[i].find(':');
        if (indentOf(l[i]) != indent || colon == std::string::npos) return false;
        const std::string key = l[i].substr(indent, colon - indent);
        if (key.empty() || key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos)
          return false;
        i = endOf(i);
      }
      return true;
    };
    auto openMapping = [&](int i) {
      std::string &line = l[(size_t)i];
      const size_t colon = line.find(':');
      const std::string tail = trimmed(line.substr(colon + 1));
      if (tail.empty() || tail.front() == '#') return true;
      if (tail.compare(0, 2, "{}") != 0) return false;
      const std::string comment = trimmed(tail.substr(2));
      if (!comment.empty() && comment.front() != '#') return false;
      line.erase(line.find("{}", colon), 2);
      return true;
    };
    int end;
    int sys = section("system", end);
    if (sys < 0) {
      if (!blockKeys(0, (int)l.size(), 0)) return Identity::Unsupported;
      l.push_back("system:");
      sys = (int)l.size() - 1;
      end = (int)l.size();
    }
    if (!openMapping(sys)) return Identity::Unsupported;
    int env = key(sys + 1, end, 2, "env");
    if (env < 0) {
      if (!blockKeys(sys + 1, end, 2)) return Identity::Unsupported;
      env = end;
      l.insert(l.begin() + env, "  env:");
    }
    if (!openMapping(env)) return Identity::Unsupported;
    if (!blockKeys(env + 1, endOf(env), 4)) return Identity::Unsupported;
    l.insert(l.begin() + endOf(env), "    ODYSSEYVK_GAME_ID: " + quote(id));
    return Identity::Added;
  }
};

/* ---- what of ours goes in each store's fields ---- */
struct Pieces {
  std::vector<std::pair<std::string, std::string>> env;   /* to the store's variables (without gamescope) */
  std::vector<std::string> front;                       /* the commands in front; with gamescope, «env …» first */
  std::string args;
  bool none = true;   /* nothing of ours */
};
Pieces piecesFor(const std::string &id, const integ::Recipe &r, int store) {
  Pieces p;
  if (r.empty()) return p;
  p.none = false;
  std::vector<std::string> vars = r.vars;
  /* so that `spatialhub game` and the viewer know which game it is: Steam gives SteamAppId, the others nothing of the sort */
  vars.push_back(identityAssignment(id));
  /* Faugus puts its field in a shell line after its own: `env` keeps it valid behind whatever the user had there */
  if (r.gamescope || store == kFaugus) {
    p.front.push_back("env " + join(vars));
  } else {
    for (const std::string &v : vars)
      for (const std::string &w : words(v)) {
        const size_t ig = w.find('=');
        if (ig != std::string::npos && ig > 0) p.env.emplace_back(w.substr(0, ig), w.substr(ig + 1));
      }
  }
  for (const std::string &d : r.front) p.front.push_back(d);
  p.args = trimmed(r.options);
  return p;
}
std::string gamescopeLine(const integ::Recipe &r) {
  std::vector<std::string> v = {"gamescope"};
  v.insert(v.end(), r.gsArgs.begin(), r.gsArgs.end());
  v.push_back("--");
  return join(v);
}
/* the rest of gamescope's for the stores whose own one has no place for it */
std::string gsRest(const integ::Recipe &r, bool conEscala) {
  std::vector<std::string> v;
  if (conEscala && !r.scale.empty()) v.push_back("-S " + r.scale);
  if (r.hdr) v.push_back("--hdr-enabled");
  if (r.vrr) v.push_back("--adaptive-sync");
  if (!r.gsOther.empty()) v.push_back(r.gsOther);
  return join(v);
}

/* (1.98) what Integraciones puts in front of a game SpatialHub launches itself (Epic, GOG, Amazon): as in Steam's line, gamescope
   with its «--», then `env` with the variables and the commands */
std::string accountWrapper(const std::string &id, const integ::Recipe &r) {
  // Direct account tools apply this to the game, even with all effects off.
  if (r.empty()) return "env " + identityAssignment(id);
  const Pieces p = piecesFor(id, r, kFaugus);   /* the variables with `env`, as Faugus takes them */
  return r.gamescope ? join({gamescopeLine(r), join(p.front)}) : join(p.front);
}

/* what was put the last time, from integraciones.conf: {"env":[…],"wrap":[…],"pre":"…","args":"…","gs":true} */
struct Written {
  std::vector<std::string> env, wrap;
  std::string pre, args, lutrisGame;
  bool gs = false;
};
Written parseWritten(const std::string &s) {
  Written e;
  json::Value v;
  if (s.empty() || !json::parse(s, v) || !v.isObject()) return e;
  for (const char *k : {"env", "wrap"})
    if (const json::Value *a = v.get(k); a && a->isArray())
      for (const json::Value &x : a->items) (k[0] == 'e' ? e.env : e.wrap).push_back(x.s);
  e.pre = v.text("pre"), e.args = v.text("args"), e.gs = v.flag("gs");
  e.lutrisGame = v.text("lutrisGame");
  return e;
}
std::string serializeWritten(const Written &e) {
  if (e.env.empty() && e.wrap.empty() && e.pre.empty() && e.args.empty() && !e.gs) return "";
  json::Value v = json::Value::object();
  json::Value env = json::Value::array(), wrap = json::Value::array();
  for (const std::string &x : e.env) env.items.push_back(json::Value::str(x));
  for (const std::string &x : e.wrap) wrap.items.push_back(json::Value::str(x));
  if (!e.env.empty()) v.at("env") = env;
  if (!e.wrap.empty()) v.at("wrap") = wrap;
  if (!e.pre.empty()) v.at("pre") = json::Value::str(e.pre);
  if (!e.args.empty()) v.at("args") = json::Value::str(e.args);
  if (e.gs) v.at("gs") = json::Value::boolean(true);
  if (!e.lutrisGame.empty()) v.at("lutrisGame") = json::Value::str(e.lutrisGame);
  return json::write(v, 0);
}

/* ---- each store: takes away what was put (`before`) and puts `r`; `now` = what was put now ---- */
void applyHeroic(json::Value &doc, const std::string &app, const std::string &id, const integ::Recipe &r, const Written &before, Written &now) {
  json::Value &s = doc.at(app);
  if (!s.isObject()) s = json::Value::object();
  const Pieces p = piecesFor(id, r, kHeroic);
  /* environment variables: [{key, value}] (its name is spelt that way in Heroic) */
  json::Value &env = s.at("enviromentOptions");
  if (!env.isArray()) env = json::Value::array();
  env.items.erase(std::remove_if(env.items.begin(), env.items.end(),
                                 [&](const json::Value &x) {
                                   return std::find(before.env.begin(), before.env.end(), x.text("key")) != before.env.end() ||
                                          std::any_of(p.env.begin(), p.env.end(), [&](const auto &q) { return q.first == x.text("key"); });
                                 }),
                  env.items.end());
  for (const auto &q : p.env) {
    json::Value x = json::Value::object();
    x.at("key") = json::Value::str(q.first), x.at("value") = json::Value::str(q.second);
    env.items.push_back(x);
    now.env.push_back(q.first);
  }
  /* wrappers: [{exe, args}], ours first */
  json::Value &wr = s.at("wrapperOptions");
  if (!wr.isArray()) wr = json::Value::array();
  auto asLine = [](const json::Value &x) { return trimmed(x.text("exe") + " " + x.text("args")); };
  wr.items.erase(std::remove_if(wr.items.begin(), wr.items.end(),
                                [&](const json::Value &x) { return std::find(before.wrap.begin(), before.wrap.end(), asLine(x)) != before.wrap.end(); }),
                 wr.items.end());
  std::vector<json::Value> ours;
  for (const std::string &d : p.front) {
    const size_t sp = d.find(' ');
    json::Value x = json::Value::object();
    x.at("exe") = json::Value::str(sp == std::string::npos ? d : d.substr(0, sp));
    x.at("args") = json::Value::str(sp == std::string::npos ? std::string() : trimmed(d.substr(sp + 1)));
    ours.push_back(x);
    now.wrap.push_back(asLine(x));
  }
  wr.items.insert(wr.items.begin(), ours.begin(), ours.end());
  /* the game's arguments: ours at the end */
  std::string args = removePiece(s.text("launcherArgs"), before.args);
  if (!p.args.empty()) args = join({args, p.args}), now.args = p.args;
  if (args.empty() && !s.get("launcherArgs")) {
  } else {
    s.at("launcherArgs") = json::Value::str(args);
  }
  /* its own gamescope: upscaling on (with no sizes, at the monitor's resolution), the method, the window and the rest */
  if (r.gamescope) {
    json::Value &g = s.at("gamescope");
    if (!g.isObject()) g = json::Value::object();
    auto put = [&](const char *k, const std::string &v) { g.at(k) = json::Value::str(v); };
    g.at("enableUpscaling") = json::Value::boolean(true);
    const size_t xr = r.render.find('x'), xs = r.output.find('x');
    put("gameWidth", xr == std::string::npos ? "" : r.render.substr(0, xr));
    put("gameHeight", xr == std::string::npos ? "" : r.render.substr(xr + 1));
    put("upscaleWidth", xs == std::string::npos ? "" : r.output.substr(0, xs));
    put("upscaleHeight", xs == std::string::npos ? "" : r.output.substr(xs + 1));
    /* one method only: the filter if there is one, otherwise the scaling; the other one goes with the rest */
    const bool scaleAsMethod = r.filter.empty() && (r.scale == "stretch" || r.scale == "integer");
    put("upscaleMethod", !r.filter.empty() ? r.filter : scaleAsMethod ? r.scale : "");
    put("windowType", r.fullscreen ? "fullscreen" : "windowed");
    g.at("enableForceGrabCursor") = json::Value::boolean(r.cursor);
    put("additionalOptions", gsRest(r, !scaleAsMethod));
    now.gs = true;
  } else if (before.gs) {
    if (json::Value *g = s.get("gamescope"); g && g->isObject()) {
      g->at("enableUpscaling") = json::Value::boolean(false);
      g->at("enableForceGrabCursor") = json::Value::boolean(false);
      g->at("additionalOptions") = json::Value::str("");
    }
  }
}

void applyLutris(Yaml &y, const std::string &id, const integ::Recipe &r, const Written &before, Written &now) {
  const Pieces p = piecesFor(id, r, kLutris);
  /* system.env */
  auto env = y.mapping("system", "env");
  env.erase(std::remove_if(env.begin(), env.end(),
                           [&](const auto &x) {
                             return std::find(before.env.begin(), before.env.end(), x.first) != before.env.end() ||
                                    std::any_of(p.env.begin(), p.env.end(), [&](const auto &q) { return q.first == x.first; });
                           }),
            env.end());
  for (const auto &q : p.env) env.push_back(q), now.env.push_back(q.first);
  bool hadEnv = false;
  y.get("system", "env", &hadEnv);
  if (!env.empty() || hadEnv) y.setMapping("system", "env", env);
  /* system.prefix_command: ours in front of what there was */
  const std::string pre = join(p.front);
  std::string cmd = removePiece(y.get("system", "prefix_command"), before.pre);
  if (!pre.empty()) cmd = join({pre, cmd}), now.pre = pre;
  if (!cmd.empty()) y.set("system", "prefix_command", cmd);
  else y.removePiece("system", "prefix_command");
  /* game.args: ours at the end */
  std::string args = removePiece(y.get("game", "args"), before.args);
  if (!p.args.empty()) args = join({args, p.args}), now.args = p.args;
  bool hadArgs = false;
  y.get("game", "args", &hadArgs);
  if (!args.empty()) y.set("game", "args", args);
  else if (hadArgs) y.removePiece("game", "args");
  /* its own gamescope (system.gamescope_*: Lutris puts it in front, with the «--») */
  static const char *kGs[] = {"gamescope_game_res", "gamescope_output_res", "gamescope_window_mode", "gamescope_flags", "gamescope_hdr",
                              "gamescope_force_grab_cursor"};
  if (r.gamescope) {
    y.set("system", "gamescope", "true", true);
    if (!r.render.empty()) y.set("system", "gamescope_game_res", r.render);
    else y.removePiece("system", "gamescope_game_res");
    if (!r.output.empty()) y.set("system", "gamescope_output_res", r.output);
    else y.removePiece("system", "gamescope_output_res");
    y.set("system", "gamescope_window_mode", r.fullscreen ? "-f" : "");
    y.set("system", "gamescope_hdr", r.hdr ? "true" : "false", true);
    y.set("system", "gamescope_force_grab_cursor", r.cursor ? "true" : "false", true);
    std::vector<std::string> flags;
    if (!r.filter.empty()) flags.push_back("-F " + r.filter);
    if (!r.scale.empty()) flags.push_back("-S " + r.scale);
    if (r.vrr) flags.push_back("--adaptive-sync");
    if (!r.gsOther.empty()) flags.push_back(r.gsOther);
    y.set("system", "gamescope_flags", join(flags));
    now.gs = true;
  } else if (before.gs) {
    y.set("system", "gamescope", "false", true);
    for (const char *k : kGs) y.removePiece("system", k);
  }
}

void applyFaugus(json::Value &g, const std::string &id, const integ::Recipe &r, const Written &before, Written &now) {
  const Pieces p = piecesFor(id, r, kFaugus);
  /* launch_arguments: ours at the end, so that what the user had keeps going in front; with gamescope, all inside it */
  std::string pre = r.gamescope ? join({gamescopeLine(r), join(p.front)}) : join(p.front);
  std::string launchArgs = removePiece(g.text("launch_arguments"), before.pre);
  if (!pre.empty()) launchArgs = join({launchArgs, pre}), now.pre = pre;
  g.at("launch_arguments") = json::Value::str(launchArgs);
  std::string gameArgs = removePiece(g.text("game_arguments"), before.args);
  if (!p.args.empty()) gameArgs = join({gameArgs, p.args}), now.args = p.args;
  g.at("game_arguments") = json::Value::str(gameArgs);
}

/* the store's file for a game, read (Heroic's, made in memory if it is not there yet) */
struct StoreFile {
  int store = -1;
  std::string path, original, lutrisGame;
  json::Value doc;   /* Heroic, Faugus */
  Yaml yaml;         /* Lutris */
  json::Value *game = nullptr;   /* Faugus: the game's object inside the list */
  std::string app;                /* Heroic: the appName */
  bool ok = false;
  std::string err;
};
StoreFile openFile(const std::string &id, const LauncherProfile *profile = nullptr) {
  StoreFile a;
  a.store = storeOf(id);
  if (a.store == kHeroic) {
    const std::vector<std::string> v = idParts(id, 3);
    const std::string dir = profileFor(kHeroic).dir;
    if (v.size() != 3 || !heroicRunner(v[1]) || !fileId(v[2]) || dir.empty()) {
      a.err = "Heroic";
      return a;
    }
    a.app = v[2], a.path = dir + "/GamesConfig/" + v[2] + ".json";
    if (!readAll(a.path, a.original)) {
      if (errno != ENOENT) { a.err = a.path + ": " + std::strerror(errno); return a; }
      a.doc = json::Value::object();
      a.doc.at(a.app) = json::Value::object();
      a.doc.at("version") = json::Value::str("v0");
      a.doc.at("explicit") = json::Value::boolean(true);
      a.ok = true;
      return a;
    }
    std::string e;
    a.ok = json::parse(a.original, a.doc, &e) && a.doc.isObject();
    if (!a.ok) a.err = a.path + ": " + e;
  } else if (a.store == kLutris) {
    a.path = lutrisConfig(profile ? *profile : profileFor(kLutris), idParts(id, 2).back(), &a.lutrisGame);
    if (a.path.empty() || !readAll(a.path, a.original)) {
      a.err = a.path.empty() ? std::string("Lutris: pga.db") : a.path;
      return a;
    }
    a.yaml.load(a.original);
    a.ok = true;
  } else if (a.store == kFaugus) {
    a.path = faugusJson();
    std::string e;
    if (a.path.empty() || !readAll(a.path, a.original) || !json::parse(a.original, a.doc, &e) || !a.doc.isArray()) {
      a.err = a.path + (e.empty() ? "" : ": " + e);
      return a;
    }
    const std::string gid = idParts(id, 2).back();
    for (json::Value &g : a.doc.items)
      if (g.text("gameid") == gid) a.game = &g;
    a.ok = a.game != nullptr;
    if (!a.ok) a.err = gid;
  }
  return a;
}
// A Lutris database can reuse its numeric row. Older records have no profile
// or config key, but a previously managed YAML carries the exact game's ID.
bool ownsLutrisFile(const StoreFile &a, const std::string &id, const std::string &written) {
  if (a.store != kLutris) return true;
  const auto marker = a.yaml.storedGameId();
  if (marker && *marker != id) return false;
  if (written.empty()) return true;
  const Written old = parseWritten(written);
  if (!old.lutrisGame.empty()) return old.lutrisGame == a.lutrisGame;
  if (marker) return true;
  const auto prefix = words(a.yaml.get("system", "prefix_command"));
  return std::find(prefix.begin(), prefix.end(), "ODYSSEYVK_GAME_ID=" + id) != prefix.end();
}
/* what the file would say with `r` applied, and what was put */
std::string applied(StoreFile &a, const std::string &id, const integ::Recipe &r, const Written &before, Written &now) {
  if (a.store == kHeroic) {
    applyHeroic(a.doc, a.app, id, r, before, now);
    return json::write(a.doc, 2) + "\n";
  }
  if (a.store == kLutris) {
    applyLutris(a.yaml, id, r, before, now);
    now.lutrisGame = a.lutrisGame;
    return a.yaml.text();
  }
  applyFaugus(*a.game, id, r, before, now);
  return json::write(a.doc, 4);
}
/* the same file as it was, written the same way (to compare without its spacing) */
std::string normalized(const StoreFile &a) {
  if (a.store == kLutris) {
    Yaml y;
    y.load(a.original);
    return y.text();
  }
  json::Value v;
  if (!json::parse(a.original, v)) return a.original;
  return a.store == kHeroic ? json::write(v, 2) + "\n" : json::write(v, 4);
}

bool writeFile(const std::string &path, const std::string &txt, std::string *err, const std::string *expected = nullptr) {
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
  struct stat sb;
  const mode_t modo = ::stat(path.c_str(), &sb) == 0 ? (sb.st_mode & 0777) : (expected ? 0644 : 0600);
  std::string tmp = path + ".odysseyvk-XXXXXX";
  const int fd = ::mkostemp(tmp.data(), O_CLOEXEC);
  if (fd < 0) {
    if (err) *err = path + ": " + std::strerror(errno);
    return false;
  }
  int error = 0;
  size_t done = 0;
  while (done < txt.size()) {
    const ssize_t n = ::write(fd, txt.data() + done, txt.size() - done);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) { error = n < 0 ? errno : EIO; break; }
    done += (size_t)n;
  }
  if (!error && (::fchmod(fd, modo) != 0 || ::fsync(fd) != 0)) error = errno;
  if (::close(fd) != 0 && !error) error = errno;
  if (!error && expected) {
    std::string current;
    const bool found = readAll(path, current);
    if (found ? current != *expected : errno != ENOENT || !expected->empty()) error = EAGAIN;
  }
  if (!error && ::rename(tmp.c_str(), path.c_str()) != 0) error = errno;
  if (error) {
    if (err) *err = path + ": " + std::strerror(error);
    ::unlink(tmp.c_str());
    return false;
  }
  return true;
}

// Readers need no lock. Serialize SpatialHub's read-modify-write operations
// across the panel and service, including the single-game launch preparation.
struct StoreWriteLock {
  int fd = -1;
  bool acquire(std::string *err, bool wait = true) {
    const std::string dir = rutaEstadoOdyssey("stores");
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    fd = ::open(dir.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd >= 0 && ::flock(fd, wait ? LOCK_EX : LOCK_EX | LOCK_NB) == 0) return true;
    if (err) *err = dir + ": " + std::strerror(errno);
    return false;
  }
  ~StoreWriteLock() { if (fd >= 0) ::close(fd); }
};
bool saveStoreFile(const StoreFile &a, const std::string &txt, std::string *err) {
  if (!a.original.empty()) {
    const std::string name = std::string(info(a.store).key) + "-" + std::filesystem::path(a.path).filename().string() + ".original";
    const std::string copyPath = rutaEstadoOdyssey("stores") + "/" + name;
    if (!exists(copyPath) && !writeFile(copyPath, a.original, err)) return false;
  }
  return writeFile(a.path, txt, err, &a.original);
}

}  // namespace

const Info &info(int t) { return kInfo[t >= 0 && t < kCount ? t : 0]; }

int storeOf(const std::string &id) {
  if (!id.empty() && std::all_of(id.begin(), id.end(), [](unsigned char c) { return std::isdigit(c); })) return kSteam;
  for (int t = kHeroic; t < kCount; t++) {
    const std::string p = std::string(kInfo[t].key) + ":";
    if (id.size() > p.size() && id.compare(0, p.size(), p) == 0) return t;
  }
  return -1;
}

bool isOther(const std::string &id) { return storeOf(id) > kSteam; }

std::string gameIdOfProcess(long pid) {
  std::string environment;
  if (pid <= 0 || !readSmallFile("/proc/" + std::to_string(pid) + "/environ", environment)) return {};
  std::string id, app, runner;
  for (size_t pos = 0; pos < environment.size();) {
    size_t end = environment.find('\0', pos);
    if (end == std::string::npos) end = environment.size();
    std::string_view entry(environment.data() + pos, end - pos);
    const size_t equal = entry.find('=');
    if (equal != entry.npos) {
      const auto key = entry.substr(0, equal), value = entry.substr(equal + 1);
      if (key == "ODYSSEYVK_GAME_ID") id = value;
      else if (key == "HEROIC_APP_NAME") app = value;
      else if (key == "HEROIC_APP_RUNNER") runner = value;
    }
    pos = end + 1;
  }
  if (validId(id) && isOther(id)) return id;
  // Heroic supplies both values to this game, even on a warm URI launch.
  if (heroicRunner(runner) && fileId(app)) return "heroic:" + runner + ":" + app;
  return {};
}

bool steamFlatpakInstalled() { return hasFlatpak(kFlatpakId[kSteam]); }

bool installed(int t) {
  if (t == kGuesthouse) return guestcatalog::installed();
  if (t >= kEpic && t <= kAmazon) return accounts::available(t - kEpic);   /* (1.98) its tool is there */
  if (t <= kSteam || t >= kCount) return t == kSteam;
  if (!findInPath(kProgram[t]).empty() || hasFlatpak(kFlatpakId[t])) return true;
  return !profileFor(t).dir.empty();
}

bool isOpen(int t) {
  if (t == kGuesthouse) return false;
  /* one look at /proc for the three, kept for a second and a half (the panel asks every two seconds) */
  static bool openNow[kCount] = {};
  static double playedAt = -10.0;
  const double now = monotonicSeconds();
  if (t <= kSteam || t >= kCount) return false;
  if (now - playedAt < 1.5) return openNow[t];
  playedAt = now;
  for (bool &c : openNow) c = false;
  DIR *d = ::opendir("/proc");
  if (!d) return false;
  const uid_t me = ::getuid();
  while (dirent *e = ::readdir(d)) {
    if (!std::isdigit((unsigned char)e->d_name[0])) continue;
    const std::string base = std::string("/proc/") + e->d_name;
    struct stat sb;
    if (::stat(base.c_str(), &sb) != 0 || sb.st_uid != me) continue;
    std::string cmd, comm;
    readAll(base + "/cmdline", cmd);
    readAll(base + "/comm", comm);
    comm = trimmed(comm);
    for (char &c : cmd)
      if (c == '\0') c = ' ';
    if (comm == "heroic" || cmd.find("/heroic-games-launcher/") != std::string::npos || cmd.find("com.heroicgameslauncher.hgl") != std::string::npos)
      openNow[kHeroic] = true;
    /* Faugus's window is its own process: `python -m faugus.launcher` (the tray and the game's runner do not rewrite the list) */
    if (cmd.find("faugus.launcher") != std::string::npos) openNow[kFaugus] = true;
    if (comm == "lutris" || cmd.find("/bin/lutris") != std::string::npos) openNow[kLutris] = true;
  }
  ::closedir(d);
  return openNow[t];
}

std::string iconFile(int t) {
  static const char *kNames[kCount][2] = {{"steam", nullptr},
                                            {"com.heroicgameslauncher.hgl", "heroic"},
                                            {"net.lutris.Lutris", "lutris"},
                                            {"io.github.Faugus.faugus-launcher", "faugus-launcher"},
                                            {}, {}, {}, {"io.github.xnixy.Guesthouse", "guesthouse"}};
  if (t < 0 || t >= kCount) return "";
  const std::string h = home();
  const std::string themes[] = {h + "/.local/share/icons/hicolor", h + "/.local/share/flatpak/exports/share/icons/hicolor",
                               "/var/lib/flatpak/exports/share/icons/hicolor", "/usr/share/icons/hicolor"};
  for (const char *n : kNames[t]) {
    if (!n) continue;
    for (const std::string &tema : themes)
      for (const char *size : {"64x64", "48x48", "96x96", "128x128", "256x256", "32x32"}) {
        const std::string f = tema + "/" + size + "/apps/" + n + ".png";
        if (exists(f)) return f;
      }
    if (exists(std::string("/usr/share/pixmaps/") + n + ".png")) return std::string("/usr/share/pixmaps/") + n + ".png";
  }
  /* Faugus only brings its icon as SVG in the theme; its package also has it as an image */
  if (t == kFaugus && exists("/usr/share/faugus-launcher/faugus-launcher-raster.png")) return "/usr/share/faugus-launcher/faugus-launcher-raster.png";
  return "";
}

std::vector<Game> availableGames() {
  std::vector<Game> games;
  heroicGames(games, true);
  lutrisGames(games, true);
  faugusGames(games, true);
  return games;
}

// Monitor only catalogue files, never the contents of game directories.
std::string libraryRevision() {
  std::string result;
  auto add = [&](const std::string &path) {
    struct stat st{};
    if (!::stat(path.c_str(), &st))
      result += path + ":" + std::to_string(st.st_ino) + ":" + std::to_string(st.st_size) + ":" +
                std::to_string(st.st_mtim.tv_sec) + "." + std::to_string(st.st_mtim.tv_nsec);
    result += "|";
  };
  if (const auto p=profileFor(kHeroic); !p.dir.empty()) {
    for (const auto &suffix: heroicManifests) add(p.dir+suffix);
    for (const auto &name: {"legendary","gog","nile"}) add(p.dir+"/store_cache/"+name+"_library.json");
  }
  if (const auto p=profileFor(kLutris); !p.dir.empty()) {
    add(p.dir+"/pga.db");
    add(p.dir+"/pga.db-wal");
  }
  if (const auto p=profileFor(kFaugus); !p.dir.empty()) add(p.dir+"/games.json");
  return result;
}

std::vector<Game> games(bool includeGuesthouse) {
  std::vector<Game> v;
  heroicGames(v);
  lutrisGames(v);
  faugusGames(v);
  if (includeGuesthouse) {
    for (const auto &entry : guestcatalog::games()) {
      Game game;
      game.store = kGuesthouse;
      game.id = entry.id;
      game.name = entry.name;
      game.detail = "Guesthouse · " + entry.machine;
      game.cover = entry.icon;
      v.push_back(std::move(game));
    }
  }
  /* (1.98) the libraries of Epic, GOG and Amazon as the last refresh left them */
  for (int a = 0; a < accounts::kCount; a++)
    for (const accounts::Owned &o : accounts::library(a)) {
      Game g;
      g.store = kEpic + a, g.id = std::string(accounts::key(a)) + ":" + o.id, g.name = o.title, g.cover = o.cover, g.installed = o.installed;
      g.detail = o.platform;
      v.push_back(g);
    }
  std::sort(v.begin(), v.end(), [](const Game &a, const Game &b) {
    if (a.lastPlayed != b.lastPlayed) return a.lastPlayed > b.lastPlayed;
    return a.name < b.name;
  });
  return v;
}

bool writable(int store) { return store == kHeroic || store == kLutris || store == kFaugus; }

static std::vector<std::string> launcherCommand(const std::string &id, int t, const LauncherProfile &profile) {
  if (profile.dir.empty()) return {};
  std::vector<std::string> args;
  std::string url;
  if (t == kHeroic) {
    const std::vector<std::string> v = idParts(id, 3);
    if (v.size() != 3 || !heroicRunner(v[1]) || !fileId(v[2])) return {};
    /* as Heroic's own shortcuts do: its program, without its window, with the game's address */
    url = "heroic://launch?appName=" + queryValue(v[2]) + "&runner=" + v[1];
    args = {"--no-gui", "--no-sandbox", url};
  } else if (t == kLutris) {
    if (!decimalId(idParts(id, 2).back())) return {};
    url = "lutris:rungameid/" + idParts(id, 2).back();
    args = {url};
  } else {
    args = {"--game", idParts(id, 2).back()};
  }
  std::vector<std::string> cmd;
  if (profile.flatpak) {
    if (findInPath("flatpak").empty()) return {};
    cmd = {"flatpak", "run"};
    if (t == kFaugus) {
      cmd.push_back("--env=ODYSSEYVK_GAME_ID=" + id);
      cmd.push_back("--command=/app/bin/faugus-launcher");
    }
    cmd.push_back(kFlatpakId[t]);
  } else if (!findInPath(kProgram[t]).empty()) {
    if (t == kFaugus) cmd = {"env", "ODYSSEYVK_GAME_ID=" + id};
    cmd.push_back(kProgram[t]);
  } else {
    // A native AppImage may only register a URI handler. With a competing
    // Flatpak the handler could open a different library for the same user.
    if (!url.empty() && !hasFlatpak(kFlatpakId[t]) && !isDir(home() + "/.var/app/" + kFlatpakId[t]) && !findInPath("xdg-open").empty())
      return {"xdg-open", url};
    return {};
  }
  cmd.insert(cmd.end(), args.begin(), args.end());
  return cmd;
}
std::vector<std::string> commandFor(const std::string &id) {
  const int t = storeOf(id);
  if (t >= kEpic && t <= kAmazon) {
    const integ::Recipe r = integ::recipeOf(integ::cargar(), id);
    return accounts::launchCommand(id, accountWrapper(id, r), piecesFor(id, r, kFaugus).args);
  }
  if (t == kGuesthouse) {
    guestcatalog::Entry entry;
    if (guestcatalog::resolve(id, entry)) return entry.argv;
    return {};
  }
  return writable(t) ? launcherCommand(id, t, profileFor(t)) : std::vector<std::string>{};
}

bool prepareLaunch(const std::string &id, std::vector<std::string> &argv, std::string *err) {
  if (err) err->clear();
  const bool lutris = storeOf(id) == kLutris;
  const LauncherProfile profile = lutris ? profileFor(kLutris) : LauncherProfile{};
  argv = lutris ? launcherCommand(id, kLutris, profile) : commandFor(id);
  if (argv.empty()) {
    if (err) *err = id;
    return false;
  }
  if (!lutris) return true;
  auto withoutRouting = [&](const std::string &why) {
    if (err) *err = "Lutris: " + id + ": output routing could not be attached (" + why + ")";
    return true;
  };
  StoreWriteLock lock;
  std::string lockError;
  const bool locked = lock.acquire(&lockError, false);
  StoreFile a = openFile(id, &profile);
  const integ::Estado settings = integ::cargar();
  const auto game = settings.juegos.find(id);
  const std::string written = game == settings.juegos.end() ? "" : game->second.written;
  const std::string bound = parseWritten(written).lutrisGame;
  if (!bound.empty() && !a.lutrisGame.empty() && bound != a.lutrisGame) {
    if (err) *err = "Lutris: " + id + ": game profile changed (" + bound + " / " + a.lutrisGame + ")";
    argv.clear();
    return false;
  }
  if (!a.ok) return withoutRouting(a.err);
  const bool owned = ownsLutrisFile(a, id, written);
  const auto status = a.yaml.identifyLutrisGame(id);
  if (status == Yaml::Identity::Conflict) {
    if (err) *err = "Lutris: " + id + ": conflicting ODYSSEYVK_GAME_ID in " + a.path;
    argv.clear();
    return false;
  }
  if (status == Yaml::Identity::Existing) return true;
  if (!owned || status == Yaml::Identity::Unsupported) return withoutRouting(a.path);
  if (!locked) return withoutRouting(lockError);
  if (::access(a.path.c_str(), W_OK) != 0) return withoutRouting(a.path + ": " + std::strerror(errno));
  std::string failure;
  return saveStoreFile(a, a.yaml.text(), &failure) || withoutRouting(failure);
}

std::vector<std::string> clientCommand(int store) {
  if (!writable(store)) return {};
  const auto profile = profileFor(store);
  if (profile.flatpak || (profile.dir.empty() && hasFlatpak(kFlatpakId[store]))) {
    if (findInPath("flatpak").empty()) return {};
    return {"flatpak","run",kFlatpakId[store]};
  }
  if (findInPath(kProgram[store]).empty()) return {};
  return {kProgram[store]};
}

bool openClient(int store) {
  auto argv = clientCommand(store);
  if (argv.empty()) return false;
  if (std::getenv("ODYSSEYVK_PRUEBA_SIN_NAVEGADOR")) return true;
  std::vector<char *> args;
  for (auto &word:argv) args.push_back(word.data());
  args.push_back(nullptr);
  const pid_t pid = ::fork();
  if (pid < 0) return false;
  if (!pid) {
    if (::setsid() < 0) ::_exit(1);
    const pid_t child = ::fork();
    if (child != 0) ::_exit(child < 0 ? 1 : 0);
    ::execvp(args[0],args.data());
    ::_exit(127);
  }
  int status = 0;
  pid_t done;
  do done = ::waitpid(pid,&status,0); while (done < 0 && errno==EINTR);
  return done == pid && WIFEXITED(status) && WEXITSTATUS(status)==0;
}

bool launch(const std::string &id, std::string *err) {
  std::vector<std::string> argv;
  std::string message;
  if (!prepareLaunch(id, argv, &message)) {
    if (err) *err = message;
    return false;
  }
  if (err) *err = message;
  if (!message.empty()) std::fprintf(stderr, "[stores] %s\n", message.c_str());
  // Report an exec failure before closing Console. Guesthouse's window
  // viewer outlives its command, so its PID is never used as a game handle.
  if (storeOf(id) == kGuesthouse) {
    std::vector<char *> args;
    for (auto &word : argv) args.push_back(word.data());
    args.push_back(nullptr);
    int pipefd[2];
    if (::pipe2(pipefd, O_CLOEXEC)) {
      if (err) *err = std::strerror(errno);
      return false;
    }
    const pid_t first = ::fork();
    if (first == 0) {
      ::close(pipefd[0]);
      if (::setsid() == -1) ::_exit(1);
      const pid_t child = ::fork();
      if (child < 0) ::_exit(1);
      if (child > 0) ::_exit(0);
      const int nullfd = ::open("/dev/null", O_RDWR);
      if (nullfd >= 0) {
        for (int fd = 0; fd < 3; ++fd) ::dup2(nullfd, fd);
        if (nullfd > 2) ::close(nullfd);
      }
      ::execv(args[0], args.data());
      const int error = errno;
      (void)!::write(pipefd[1], &error, sizeof(error));
      ::_exit(127);
    }
    ::close(pipefd[1]);
    int error = 0, status = 0;
    ssize_t n;
    do n = ::read(pipefd[0], &error, sizeof(error)); while (n < 0 && errno == EINTR);
    ::close(pipefd[0]);
    pid_t done = -1;
    if (first > 0) do done = ::waitpid(first, &status, 0); while (done == -1 && errno == EINTR);
    if (n == 0 && done > 0 && WIFEXITED(status) && WEXITSTATUS(status) == 0) return true;
    if (err) *err = error ? std::strerror(error) : "Guesthouse";
    return false;
  }
  const pid_t pid = ::fork();
  if (pid < 0) {
    if (err) *err = std::strerror(errno);
    return false;
  }
  if (pid == 0) {
    /* fully loose, like Steam's (prefs::lanzarJuego): its own session and none of our descriptors */
    ::setsid();
    if (::fork() != 0) ::_exit(0);
    const int devNull = ::open("/dev/null", O_RDWR);
    if (devNull >= 0) ::dup2(devNull, 0), ::dup2(devNull, 1), ::dup2(devNull, 2);
    std::vector<char *> a;
    for (const std::string &s : argv) a.push_back(const_cast<char *>(s.c_str()));
    a.push_back(nullptr);
    ::execvp(a[0], a.data());
    ::_exit(127);
  }
  int st = 0;
  ::waitpid(pid, &st, 0);
  std::printf("[stores] %s: %s\n", id.c_str(), join(argv).c_str());
  std::fflush(stdout);
  return true;
}

std::string fileOf(const std::string &id) {
  const int t = storeOf(id);
  if (t == kHeroic) {
    const std::vector<std::string> v = idParts(id, 3);
    const std::string dir = profileFor(kHeroic).dir;
    return v.size() == 3 && heroicRunner(v[1]) && fileId(v[2]) && !dir.empty() ? dir + "/GamesConfig/" + v[2] + ".json" : "";
  }
  if (t == kLutris) return lutrisConfig(profileFor(kLutris), idParts(id, 2).back());
  if (t == kFaugus) return faugusJson();
  return "";
}

std::vector<Field> fields(const std::string &id, const integ::Recipe &r) {
  std::vector<Field> c;
  const int t = storeOf(id);
  if (t >= kEpic && t <= kAmazon) {   /* (1.98) launched from here: in its tool's command */
    const std::string tool = accounts::tool(t - kEpic), w = accounts::wrapperFor(id, r.empty() ? "" : accountWrapper(id, r));
    if (!w.empty()) c.push_back({tool + " launch --wrapper", w});
    const std::string args = piecesFor(id, r, kFaugus).args;
    if (!args.empty() && t == kEpic) c.push_back({tool + " launch … ", args});
    return c;
  }
  if (!writable(t)) return c;
  const Pieces p = piecesFor(id, r, t);
  if (p.none) return c;
  std::string env;
  for (const auto &q : p.env) env += (env.empty() ? "" : " ") + q.first + "=" + q.second;
  if (t == kHeroic) {
    if (!env.empty()) c.push_back({"Environment Variables", env});
    if (r.gamescope) c.push_back({"Gamescope", join(r.gsArgs)});
    if (!p.front.empty()) c.push_back({"Wrapper Command", join(p.front)});
    if (!p.args.empty()) c.push_back({"Game Arguments", p.args});
  } else if (t == kLutris) {
    if (!env.empty()) c.push_back({"Environment variables", env});
    if (r.gamescope) c.push_back({"Gamescope", join(r.gsArgs)});
    if (!p.front.empty()) c.push_back({"Command prefix", join(p.front)});
    if (!p.args.empty()) c.push_back({"Arguments", p.args});
  } else if (t == kFaugus) {
    c.push_back({"Launch Arguments", r.gamescope ? join({gamescopeLine(r), join(p.front)}) : join(p.front)});
    if (!p.args.empty()) c.push_back({"Game Arguments", p.args});
  }
  return c;
}

bool upToDate(const std::string &id, const integ::Recipe &r, const std::string &written) {
  if (!writable(storeOf(id))) return true;   /* nothing of ours goes in a file of Epic's, GOG's or Amazon's */
  if (r.empty() && written.empty()) return true;
  StoreFile a = openFile(id);
  if (!a.ok) return r.empty();
  if (!ownsLutrisFile(a, id, written)) return false;
  Written now;
  const Written before = parseWritten(written);
  const std::string after = applied(a, id, r, before, now);
  /* Heroic's file not made yet and nothing to put: up to date */
  if (a.original.empty()) return r.empty();
  return after == normalized(a) && serializeWritten(now) == written;
}

bool write(const std::string &id, const integ::Recipe &r, std::string &written, std::string *err) {
  if (r.empty() && written.empty() && writable(storeOf(id))) return true;
  StoreWriteLock lock;
  if (!lock.acquire(err)) return false;
  StoreFile a = openFile(id);
  if (!a.ok) {
    if (err) *err = a.err;
    return false;
  }
  if (!ownsLutrisFile(a, id, written)) {
    if (err) *err = "Lutris: " + id + " / " + a.path;
    return false;
  }
  Written now;
  const std::string txt = applied(a, id, r, parseWritten(written), now);
  if (a.original.empty() && r.empty()) {
    written.clear();
    return true;
  }
  if (!a.original.empty() && txt == normalized(a)) {
    written = serializeWritten(now);
    return true;
  }
  if (!saveStoreFile(a, txt, err)) return false;
  written = serializeWritten(now);
  std::printf("[stores] %s: written to %s\n", id.c_str(), a.path.c_str());
  std::fflush(stdout);
  return true;
}

}  // namespace stores
