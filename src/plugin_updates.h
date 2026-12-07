/* plugin_updates.h — (3.0.2) updates of SpatialHub's plugins. Rodolfo: «que detecte actualizaciones de complementos y las
   ofrezca también, o las aplique solo».

   WHAT IS LOOKED AT
     - a plugin in the user's folder whose manifest names a GitHub repository (`repository = owner/repo`, `update = github:owner/repo`
       or a github.com `homepage`), or whose catalogue entry has one (Entry::releaseRepo: the neural plugin). Its latest release
       (releases/latest, as the plugin's own install.sh takes it) is compared with the installed version with the program
       updater's rules (version_compare.h). Only these are ever installed by SpatialHub;
     - a third-party tool the catalogue only detects (gamescope, lsfg-vk, vkBasalt, MAKO…), when its installed version can be read
       (the distribution package that owns its file, or its `--version`) and its project publishes versions: «hay versión nueva»
       with its developer's link, and the package manager when the distribution installed it. Never installed by SpatialHub.
   At most once a day (the service, `spatialhub plugin updates --auto`), and when the panel opens (at most once an hour, so
   GitHub's limit of 60 looks an hour is never reached). Never without a default route or with SPATIALHUB_OFFLINE=1, and never
   for a plugin set to «No buscar». The look is a separate process: never in a game's or the viewer's path.

   BEFORE ANYTHING IS OFFERED the release is fetched into ~/.cache/spatialhub/plugins/<id>/update (the neural plugin's is 2 MB),
   checked against its SHA-256 (the asset's `digest`, or its `.sha256` asset; none or a mismatch: never offered), unpacked and
   its manifest read: an id that is not the plugin's, another plugin ABI, or a `min_spatialhub` (or the package install.sh's
   `min_host=`) newer than this SpatialHub is never offered: «necesita SpatialHub X» instead.

   HOW ONE IS INSTALLED (never over a loaded .so: a previous `cp` over viewer.so closed the Full 3D viewer)
     - only when nothing uses it: no process maps a file of its folder (a game with its layer, the viewer with viewer.so);
       otherwise it waits («deferred») and the service tries again every quarter of an hour;
     - the new folder is built next to the old one (<root>/.<id>.new) with the same layout as the plugin's install.sh (the
       package's plugin/, its install.sh and tools/), the user's data the plugin keeps in its folder (`keep =`, by default
       models model import) is moved in, and the two folders are swapped with one rename (RENAME_EXCHANGE). The next viewer or
       game start opens the new modules;
     - the old folder is kept in ~/.local/share/spatialhub/plugin-previous/<id> for «Volver a la anterior», which swaps back
       the same way (and keeps the newer one there, so it can be undone too). A version gone back from is not applied alone
       again; a newer one is.

   SETTINGS: ~/.config/spatialhub/plugins.conf, `[updates]` `mode = auto|ask|off` for all («Aplicar solas», the default,
   «Preguntar», «No buscar») and `updates = auto|ask|off` in a plugin's own section to override it.
   STATE: ~/.local/state/spatialhub/plugins/<id>/update.conf (what the panel shows; written only by the look).

   Header-only (with json_mini for GitHub's answers) so the CLI, the panel and tools/test_plugin_updates.cpp share it. */
#pragma once

#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <dirent.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <ctime>
#include <set>

#include "json_mini.h"
#include "plugin_catalog.h"
#include "version_compare.h"

namespace pluginupdates {

/* ---------------------------------------------------------------- the setting */
enum class Mode { Auto, Ask, Off };
inline const char *modeName(Mode m) { return m == Mode::Auto ? "auto" : m == Mode::Ask ? "ask" : "off"; }
inline bool parseMode(const std::string &s, Mode *m) {
  if (s == "auto") *m = Mode::Auto;
  else if (s == "ask") *m = Mode::Ask;
  else if (s == "off") *m = Mode::Off;
  else return false;
  return true;
}
/* everyone's («Aplicar solas» unless chosen otherwise) */
inline Mode globalMode(const std::map<std::string, plugins::Choice> &chosen) {
  Mode m = Mode::Auto;
  const auto c = chosen.find("updates");
  if (c != chosen.end()) parseMode(c->second.updates, &m);
  return m;
}
/* a plugin's own override, or false */
inline bool overrideOf(const std::map<std::string, plugins::Choice> &chosen, const std::string &id, Mode *m) {
  const auto c = chosen.find(id);
  return id != "updates" && c != chosen.end() && parseMode(c->second.updates, m);
}
inline Mode modeFor(const std::map<std::string, plugins::Choice> &chosen, const std::string &id) {
  Mode m = globalMode(chosen);
  overrideOf(chosen, id, &m);
  return m;
}
/* `id` "updates" is everyone's; `mode` "" takes a plugin's override away */
inline bool setMode(const std::string &id, const std::string &mode) {
  plugins::Choice c = plugins::choices()[id];
  c.updates = mode;
  return plugins::setChoice(id, c);
}

/* ---------------------------------------------------------------- small helpers */
inline std::string quote(const std::string &s) {
  std::string q = "'";
  for (char ch : s) q += ch == '\'' ? std::string("'\\''") : std::string(1, ch);
  return q + "'";
}
/* a command's standard output (up to `limit` bytes) and its exit status */
inline int capture(const std::string &command, std::string *out, size_t limit = 4u << 20) {
  out->clear();
  FILE *f = ::popen((command + " 2>/dev/null").c_str(), "r");
  if (!f) return -1;
  char buf[8192];
  for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;)
    if (out->size() < limit) out->append(buf, n);
  const int st = ::pclose(f);
  return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}
inline bool isHex(const std::string &s, size_t n) { return s.size() == n && s.find_first_not_of("0123456789abcdef") == std::string::npos; }
inline std::string cacheDir(const std::string &id) {
  return plugins::envOr("XDG_CACHE_HOME", plugins::home() + "/.cache") + "/spatialhub/plugins/" + id + "/update";
}
inline std::string previousDir(const std::string &id) {
  return plugins::envOr("XDG_DATA_HOME", plugins::home() + "/.local/share") + "/spatialhub/plugin-previous/" + id;
}
inline std::string versionIn(const std::string &dir) {
  std::string t;
  return plugins::readText(dir + "/" SHP_MANIFEST_NAME, &t) ? plugins::parseManifest(t).version : std::string();
}
inline std::string previousVersion(const std::string &id) { return versionIn(previousDir(id)); }

/* ---------------------------------------------------------------- what the look found: update.conf */
struct State {
  long checked = 0;           /* when GitHub was last asked */
  std::string installed;      /* the version installed then */
  std::string latest;         /* the release's */
  /* current · available · deferred (available, something uses it) · applied · needs-host · abi · bad-checksum · failed ·
     newer (a detect-only tool: there is a newer version, installed elsewhere) */
  std::string status;
  std::string needs;          /* needs-host: the SpatialHub it asks for */
  std::string detail;         /* English, for the log and the terminal */
  std::string staged;         /* the unpacked release (its package folder) */
  std::string inUse;          /* deferred: «comm (pid)» of what uses it */
  std::string applied, appliedFrom;
  long appliedAt = 0;
  std::string skip;           /* gone back from it: not applied alone again */
  bool pending = false;       /* `plugin update` asked while in use: applied when free, whatever the mode */
  std::string via;            /* newer: «package:<name>» or «program» */
  std::string homepage;
};
inline std::string statePath(const std::string &id) { return plugins::stateDir(id) + "/update.conf"; }
inline State readState(const std::string &id) {
  State s;
  std::string t;
  if (!plugins::readText(statePath(id), &t)) return s;
  std::istringstream in(t);
  for (std::string line; std::getline(in, line);) {
    const size_t eq = line.find('=');
    if (eq == std::string::npos || line[0] == '#') continue;
    const std::string k = plugins::trim(line.substr(0, eq)), v = plugins::trim(line.substr(eq + 1));
    if (k == "checked") s.checked = std::atol(v.c_str());
    else if (k == "installed") s.installed = v;
    else if (k == "latest") s.latest = v;
    else if (k == "status") s.status = v;
    else if (k == "needs") s.needs = v;
    else if (k == "detail") s.detail = v;
    else if (k == "staged") s.staged = v;
    else if (k == "in_use") s.inUse = v;
    else if (k == "applied") s.applied = v;
    else if (k == "applied_from") s.appliedFrom = v;
    else if (k == "applied_at") s.appliedAt = std::atol(v.c_str());
    else if (k == "skip") s.skip = v;
    else if (k == "pending") s.pending = v == "1";
    else if (k == "via") s.via = v;
    else if (k == "homepage") s.homepage = v;
  }
  return s;
}
inline bool writeState(const std::string &id, const State &s) {
  std::error_code ec;
  std::filesystem::create_directories(plugins::stateDir(id), ec);
  const std::string path = statePath(id), tmp = path + ".tmp";
  {
    std::ofstream f(tmp, std::ios::trunc);
    f << "# SpatialHub: the last look for an update of this plugin (plugin_updates.h). Written by `spatialhub plugin updates`.\n";
    auto kv = [&](const char *k, const std::string &v) {
      if (!v.empty()) f << k << " = " << v << "\n";
    };
    if (s.checked) f << "checked = " << s.checked << "\n";
    kv("installed", s.installed), kv("latest", s.latest), kv("status", s.status), kv("needs", s.needs), kv("detail", s.detail);
    kv("staged", s.staged), kv("in_use", s.inUse), kv("applied", s.applied), kv("applied_from", s.appliedFrom);
    if (s.appliedAt) f << "applied_at = " << s.appliedAt << "\n";
    kv("skip", s.skip), kv("via", s.via), kv("homepage", s.homepage);
    if (s.pending) f << "pending = 1\n";
    if (!f) return false;
  }
  return ::rename(tmp.c_str(), path.c_str()) == 0;
}
/* an update fetched, checked and ready to install (or waiting for the plugin to be free) */
inline bool offered(const State &s) { return s.status == "available" || s.status == "deferred"; }
/* what the panel offers with «Actualizar»: those, and the version gone back from */
inline bool canUpdate(const State &s) { return offered(s) || s.status == "rolled-back"; }

/* ---------------------------------------------------------------- where a plugin's releases are */
struct Source {
  std::string repo;            /* owner/repo on GitHub; "" none */
  std::string tagPrefix = "v";
  bool installable = false;    /* in the user's folder: SpatialHub can install its release */
  bool ours = false;           /* releases/latest (as its install.sh); a third party's newest of its release list */
};
/* «owner/repo» out of «owner/repo», «github:owner/repo» or a github.com address */
inline std::string githubRepo(std::string s) {
  s = plugins::trim(s);
  if (s.rfind("github:", 0) == 0) s = s.substr(7);
  for (const char *p : {"https://github.com/", "http://github.com/", "github.com/"})
    if (s.rfind(p, 0) == 0) s = s.substr(std::strlen(p));
  if (s.size() > 4 && s.compare(s.size() - 4, 4, ".git") == 0) s.resize(s.size() - 4);
  const size_t slash = s.find('/');
  if (slash == std::string::npos || slash == 0) return {};
  const size_t end = s.find('/', slash + 1);
  s = s.substr(0, end);
  if (s.size() == slash + 1 || s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_./") != std::string::npos) return {};
  return s;
}
inline Source sourceOf(const plugins::Item &it) {
  Source s;
  if (it.state == plugins::State::InstalledUser && it.installed) {
    const plugins::Manifest &m = it.installed->manifest;
    for (const char *k : {"update", "repository"}) {
      const auto f = m.other.find(k);
      if (s.repo.empty() && f != m.other.end()) s.repo = githubRepo(f->second);
    }
    if (s.repo.empty() && m.homepage.find("github.com/") != std::string::npos) s.repo = githubRepo(m.homepage);
    if (const auto p = m.other.find("tag_prefix"); p != m.other.end()) s.tagPrefix = p->second;
    if (s.repo.empty()) s.repo = it.entry.releaseRepo, s.tagPrefix = it.entry.tagPrefix;
    s.installable = !s.repo.empty(), s.ours = true;   /* a plugin in our format: its latest release, as install.sh does */
    return s;
  }
  if ((it.state == plugins::State::Detected || it.state == plugins::State::InstalledSystem) && !it.entry.releaseRepo.empty())
    s.repo = it.entry.releaseRepo, s.tagPrefix = it.entry.tagPrefix;
  return s;
}

/* ---------------------------------------------------------------- the version of a tool SpatialHub does not install */
struct Found {
  std::string version;   /* upstream, «3.17.0» */
  std::string via;       /* «package:<name>» (the distribution's), «program» (its --version) */
};
/* the Vulkan layer manifest that names this enable variable, or "" */
inline std::string layerFileWithEnv(const std::string &var) {
  for (const std::string &d : plugins::layerFolders()) {
    std::error_code ec;
    for (const auto &f : std::filesystem::directory_iterator(d, ec)) {
      std::string t;
      if (f.path().extension() == ".json" && plugins::readText(f.path().string(), &t) && t.find("\"" + var + "\"") != std::string::npos)
        return f.path().string();
    }
  }
  return {};
}
inline std::string pathOf(const std::string &program) {
  const std::string p = plugins::envOr("PATH", "/usr/bin:/bin");
  for (size_t i = 0; i <= p.size();) {
    const size_t j = std::min(p.find(':', i), p.size());
    const std::string c = p.substr(i, j - i) + "/" + program;
    if (j > i && ::access(c.c_str(), X_OK) == 0) return c;
    i = j + 1;
  }
  return {};
}
/* the distribution package that owns a file: its name and upstream version, or false */
inline bool packageOwner(const std::string &file, std::string *name, std::string *version) {
  std::string out;
  if (!pathOf("pacman").empty() && capture("LC_ALL=C pacman -Qo -- " + quote(file) + " ", &out) == 0) {
    const std::vector<std::string> w = plugins::words(out);   /* «FILE is owned by NAME VERSION» */
    if (w.size() >= 2) return *name = w[w.size() - 2], *version = versioncmp::upstreamOf(w.back()), !version->empty();
    return false;
  }
  if (!pathOf("dpkg-query").empty() && capture("dpkg-query -S -- " + quote(file) + " 2>/dev/null", &out) == 0) {
    *name = out.substr(0, out.find_first_of(":,"));   /* «NAME:ARCH: FILE» */
    if (capture("dpkg-query -W -f='${Version}' -- " + quote(*name) + " 2>/dev/null", &out) == 0)
      return *version = versioncmp::upstreamOf(plugins::trim(out)), !version->empty();
    return false;
  }
  if (!pathOf("rpm").empty() && capture("rpm -qf --qf '%{NAME} %{VERSION}\\n' -- " + quote(file) + " 2>/dev/null", &out) == 0) {
    const std::vector<std::string> w = plugins::words(out);
    if (w.size() >= 2) return *name = w[0], *version = versioncmp::upstreamOf(w[1]), !version->empty();
  }
  return false;
}
inline Found installedVersionOf(const plugins::Entry &e) {
  Found f;
  std::vector<std::string> files;
  for (const std::string &v : e.detect.layerEnv)
    if (std::string p = layerFileWithEnv(v); !p.empty()) files.push_back(p);
  for (const std::string &b : e.detect.binaries)
    if (std::string p = pathOf(b); !p.empty()) files.push_back(p);
  for (const std::string &p : e.detect.paths) files.push_back(p.front() == '/' ? p : plugins::home() + "/" + p);
  for (const std::string &file : files) {
    std::string name, version;
    if (::access(file.c_str(), F_OK) == 0 && packageOwner(file, &name, &version)) return {version, "package:" + name};
  }
  if (!e.versionOf.empty())
    if (std::string v = plugins::programVersion(e.versionOf); !v.empty()) return {versioncmp::upstreamOf(v), "program"};
  return f;
}

/* ---------------------------------------------------------------- GitHub (or the tests' file:// copy of it) */
/* SPATIALHUB_PLUGIN_RELEASES: another base for «<base>/<owner>/<repo>/releases…» (tests: file:///…) */
inline std::string apiBase() { return plugins::envOr("SPATIALHUB_PLUGIN_RELEASES", "https://api.github.com/repos"); }
inline bool localBase() { return apiBase().rfind("file://", 0) == 0; }
/* a default route (IPv4 or IPv6) is there; SPATIALHUB_OFFLINE=1 says there is none */
inline bool online() {
  if (plugins::envOr("SPATIALHUB_OFFLINE", "") == "1") return false;
  if (localBase()) return true;
  std::string t;
  if (plugins::readText("/proc/net/route", &t)) {
    std::istringstream in(t);
    std::string line;
    std::getline(in, line);
    for (; std::getline(in, line);) {
      const std::vector<std::string> w = plugins::words(line);
      if (w.size() > 2 && w[0] != "lo" && w[1] == "00000000") return true;
    }
  }
  if (plugins::readText("/proc/net/ipv6_route", &t)) {
    std::istringstream in(t);
    for (std::string line; std::getline(in, line);) {
      const std::vector<std::string> w = plugins::words(line);
      if (w.size() >= 10 && w[0] == std::string(32, '0') && w[1] == "00" && w[9] != "lo") return true;
    }
  }
  return false;
}
inline std::string curl() {
  return localBase() ? "curl -q -fsSL --proto =file --max-time 60" : "curl -q -fsSL --proto =https --proto-redir =https --max-time 60";
}
/* an address handed back by the API must be of the same kind as the base (https in use, file:// in the tests) */
inline bool sameKind(const std::string &url) { return url.rfind(localBase() ? "file://" : "https://", 0) == 0; }

struct Release {
  std::string tag, version;
  std::string asset, url;      /* the package for this machine (installable plugins) */
  std::string digest;          /* «sha256:…» from the API, or "" */
  std::string sumUrl;          /* its .sha256 asset, or "" */
};
inline bool assetOf(const json::Value &rel, Release *r) {
  const json::Value *assets = rel.get("assets");
  if (!assets || !assets->isArray()) return false;
  struct utsname u {};
  const std::string end = std::string("-") + (::uname(&u) == 0 ? u.machine : "x86_64") + ".tar.zst";
  for (const json::Value &a : assets->items) {   /* the first one, as install.sh takes it */
    const std::string n = a.text("name");
    if (n.size() > end.size() && n.compare(n.size() - end.size(), end.size(), end) == 0) {
      r->asset = n, r->url = a.text("browser_download_url"), r->digest = a.text("digest");
      break;
    }
  }
  if (r->asset.empty()) return false;
  for (const json::Value &a : assets->items)
    if (a.text("name") == r->asset + ".sha256") r->sumUrl = a.text("browser_download_url");
  return sameKind(r->url) && (r->sumUrl.empty() || sameKind(r->sumUrl));
}
/* the release to compare with: ours releases/latest; a third party's highest version among its releases (not drafts nor
   pre-releases), or among its tags when it publishes none (gamescope) */
inline bool latestRelease(const Source &src, Release *r, std::string *err) {
  std::string text;
  json::Value doc;
  const std::string base = apiBase() + "/" + src.repo;
  if (src.ours) {
    if (capture(curl() + " " + quote(base + "/releases/latest"), &text) != 0 || !json::parse(text, doc) || !doc.isObject())
      return *err = "could not read the latest release", false;
    r->tag = doc.text("tag_name"), r->version = versioncmp::fromTag(r->tag, src.tagPrefix);
    if (r->version.empty()) return *err = "the latest release's tag is not a version: " + r->tag, false;
    if (src.installable && !assetOf(doc, r)) return *err = "the latest release has no package for this machine", false;
    return true;
  }
  auto best = [&](const json::Value &list, const char *field, bool releases) {
    for (const json::Value &x : list.items) {
      if (releases && (x.flag("draft") || x.flag("prerelease"))) continue;
      const std::string v = versioncmp::fromTag(x.text(field), src.tagPrefix);
      if (!v.empty() && (r->version.empty() || versioncmp::newer(v, r->version))) r->version = v, r->tag = x.text(field);
    }
  };
  if (capture(curl() + " " + quote(base + "/releases"), &text) == 0 && json::parse(text, doc) && doc.isArray()) best(doc, "tag_name", true);
  if (r->version.empty() && capture(curl() + " " + quote(base + "/tags"), &text) == 0 && json::parse(text, doc) && doc.isArray())
    best(doc, "name", false);
  if (r->version.empty()) return *err = "no version found in its releases or tags", false;
  return true;
}

/* ---------------------------------------------------------------- fetching and checking a release */
struct Package {
  std::string root;        /* the unpacked folder (install.sh, tools/, plugin/) */
  std::string plugin;      /* the plugin's folder inside it */
  plugins::Manifest manifest;
  std::string minHost;     /* the SpatialHub it needs, "" any */
};
inline bool readPackage(const std::string &root, Package *p) {
  p->root = root;
  p->plugin = std::filesystem::exists(root + "/plugin/" SHP_MANIFEST_NAME) ? root + "/plugin" : root;
  std::string t;
  if (!plugins::readText(p->plugin + "/" SHP_MANIFEST_NAME, &t)) return false;
  p->manifest = plugins::parseManifest(t);
  const auto m = p->manifest.other.find("min_spatialhub");
  if (m != p->manifest.other.end()) p->minHost = m->second;
  else if (plugins::readText(root + "/install.sh", &t)) {   /* the neural plugin's install.sh says it: «min_host=2.7.5» */
    const size_t at = t.find("\nmin_host=");
    if (at != std::string::npos) p->minHost = plugins::trim(t.substr(at + 10, t.find('\n', at + 10) - at - 10));
  }
  return true;
}
inline std::string stagedVersion(const std::string &root) {
  Package p;
  return !root.empty() && readPackage(root, &p) ? p.manifest.version : std::string();
}
/* downloads, verifies and unpacks `r` for plugin `id` into its cache; fills `st` (status, staged, needs, detail). True when it is
   ready to install */
inline bool stage(const std::string &id, const Release &r, const std::string &host, State *st) {
  auto fail = [&](const char *status, const std::string &why) {
    st->status = status, st->detail = why, st->staged.clear();
    return false;
  };
  const std::string dir = cacheDir(id);
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);   /* one release at a time */
  std::filesystem::create_directories(dir, ec);
  if (r.asset.find('/') != std::string::npos || r.asset.empty()) return fail("failed", "bad asset name");
  const std::string file = dir + "/" + r.asset;
  std::string out;
  if (capture(curl() + " -o " + quote(file) + " " + quote(r.url), &out) != 0) return fail("failed", "download failed: " + r.url);
  std::string want;
  if (r.digest.rfind("sha256:", 0) == 0) want = r.digest.substr(7);
  else if (!r.sumUrl.empty() && capture(curl() + " " + quote(r.sumUrl), &out) == 0) want = out.substr(0, out.find_first_of(" \t\n"));
  if (!isHex(want, 64)) return std::filesystem::remove(file, ec), fail("bad-checksum", "the release has no SHA-256 to check it against");
  if (capture("sha256sum -- " + quote(file), &out) != 0 || out.substr(0, 64) != want)
    return std::filesystem::remove(file, ec), fail("bad-checksum", "the download does not match its SHA-256");
  /* nothing outside its folder: no absolute names, no «..» */
  if (capture("tar -tf " + quote(file), &out) != 0) return fail("failed", "cannot list " + r.asset + " (needs zstd)");
  {
    std::istringstream in(out);
    for (std::string n; std::getline(in, n);)
      if (n.empty() || n[0] == '/' || n == ".." || n.rfind("../", 0) == 0 || n.find("/../") != std::string::npos ||
          (n.size() >= 3 && n.compare(n.size() - 3, 3, "/..") == 0))
        return fail("failed", "unsafe name in the package: " + n);
  }
  const std::string x = dir + "/unpacked";
  std::filesystem::create_directories(x, ec);
  if (capture("tar -xf " + quote(file) + " -C " + quote(x) + " --no-same-owner --no-same-permissions", &out) != 0)
    return fail("failed", "cannot unpack " + r.asset);
  std::filesystem::remove(file, ec);
  std::vector<std::string> tops;
  for (const auto &e : std::filesystem::directory_iterator(x, ec)) tops.push_back(e.path().string());
  Package p;
  if (!(tops.size() == 1 && std::filesystem::is_directory(tops[0]) && readPackage(tops[0], &p)) && !readPackage(x, &p))
    return fail("failed", r.asset + " is not a SpatialHub plugin package");
  if (p.manifest.id != id) return fail("failed", "the package is plugin «" + p.manifest.id + "», not «" + id + "»");
  st->staged = p.root;
  if (p.manifest.abi != SHP_ABI_VERSION) {
    st->status = "abi", st->detail = "the package speaks plugin interface " + std::to_string(p.manifest.abi);
    st->needs = p.minHost;
    return false;
  }
  if (!p.minHost.empty() && versioncmp::newer(p.minHost, host)) {
    st->status = "needs-host", st->needs = p.minHost, st->detail = "it needs SpatialHub " + p.minHost;
    return false;
  }
  st->status = "available", st->needs.clear(), st->detail.clear();
  return true;
}

/* ---------------------------------------------------------------- is it in use? */
/* the pid and «comm (pid)» of every process that maps a file of `dir` (a game with its layer, the viewer with viewer.so) */
inline std::vector<std::pair<long, std::string>> processesUsing(const std::string &dir) {
  std::vector<std::pair<long, std::string>> who;
  const std::string needle = dir + "/";
  DIR *d = ::opendir("/proc");
  if (!d) return who;
  while (dirent *e = ::readdir(d)) {
    if (e->d_name[0] < '1' || e->d_name[0] > '9') continue;
    const std::string base = std::string("/proc/") + e->d_name;
    std::ifstream maps(base + "/maps");
    bool uses = false;
    for (std::string line; !uses && std::getline(maps, line);) uses = line.find(needle) != std::string::npos;
    if (!uses) continue;
    std::string comm;
    plugins::readText(base + "/comm", &comm);
    who.push_back({std::atol(e->d_name), plugins::trim(comm) + " (" + e->d_name + ")"});
  }
  ::closedir(d);
  return who;
}
inline std::vector<std::string> usersOf(const std::string &dir) {
  std::vector<std::string> who;
  for (const auto &p : processesUsing(dir)) who.push_back(p.second);
  return who;
}

/* ---------------------------------------------------------------- swapping folders */
/* what of the plugin's folder is the user's and goes from one version to the next: `keep =` of either manifest, else the neural
   plugin's (its models, its extraction and its import folder) */
inline std::set<std::string> keptOf(const std::string &a, const std::string &b) {
  std::set<std::string> keep;
  for (const std::string &dir : {a, b}) {
    std::string t;
    if (!plugins::readText(dir + "/" SHP_MANIFEST_NAME, &t)) continue;
    const plugins::Manifest m = plugins::parseManifest(t);
    if (const auto k = m.other.find("keep"); k != m.other.end())
      for (const std::string &w : plugins::words(k->second))
        if (plugins::insideFolder(w) && w.find('/') == std::string::npos) keep.insert(w);
  }
  if (keep.empty()) keep = {"models", "model", "import"};
  return keep;
}
/* moves the user's data of `from` into `to`; what was moved, to put it back */
inline bool carry(const std::string &from, const std::string &to, const std::set<std::string> &keep,
                  std::vector<std::pair<std::string, std::string>> *moved, std::string *err) {
  namespace fs = std::filesystem;
  for (const std::string &k : keep) {
    const std::string a = from + "/" + k, b = to + "/" + k;
    std::error_code ec;
    if (!fs::exists(fs::symlink_status(a, ec))) continue;
    if (!fs::exists(fs::symlink_status(b, ec))) {
      if (::rename(a.c_str(), b.c_str()) != 0) return *err = "cannot move " + a + ": " + std::strerror(errno), false;
      moved->push_back({a, b});
      continue;
    }
    if (!fs::is_directory(a, ec) || !fs::is_directory(b, ec)) continue;   /* the package's own file wins */
    std::vector<fs::path> children;
    for (const auto &c : fs::directory_iterator(a, ec)) children.push_back(c.path());
    for (const fs::path &c : children) {   /* a folder both have (models/ with the package's index.conf): the user's entries */
      const std::string dst = b + "/" + c.filename().string();
      if (fs::exists(fs::symlink_status(dst, ec))) continue;
      if (::rename(c.c_str(), dst.c_str()) != 0) return *err = "cannot move " + c.string() + ": " + std::strerror(errno), false;
      moved->push_back({c.string(), dst});
    }
  }
  return true;
}
inline void uncarry(const std::vector<std::pair<std::string, std::string>> &moved) {
  for (auto it = moved.rbegin(); it != moved.rend(); ++it) ::rename(it->second.c_str(), it->first.c_str());
}
/* puts the folder `fresh` (on the same file system, next to it) in place of `current` with one rename, carrying the user's data,
   and moves what was there to `keepAs`. `fresh` is consumed */
inline bool swapIn(const std::string &fresh, const std::string &current, const std::string &keepAs, std::string *err) {
  namespace fs = std::filesystem;
  std::vector<std::pair<std::string, std::string>> moved;
  if (!carry(current, fresh, keptOf(current, fresh), &moved, err)) return uncarry(moved), false;
  bool exchanged = ::renameat2(AT_FDCWD, fresh.c_str(), AT_FDCWD, current.c_str(), RENAME_EXCHANGE) == 0;
  const std::string displaced = fresh;   /* after the exchange, the old folder is at `fresh` */
  if (!exchanged && (errno == EINVAL || errno == ENOSYS || errno == ENOTSUP)) {   /* a file system without it: two renames */
    const std::string aside = current + ".old";
    std::error_code ec;
    fs::remove_all(aside, ec);
    if (::rename(current.c_str(), aside.c_str()) == 0) {
      if (::rename(fresh.c_str(), current.c_str()) == 0 && ::rename(aside.c_str(), displaced.c_str()) == 0) exchanged = true;
      else ::rename(aside.c_str(), current.c_str());
    }
  }
  if (!exchanged) {
    *err = std::string("cannot swap the folders: ") + std::strerror(errno);
    uncarry(moved);
    return false;
  }
  std::error_code ec;
  fs::remove_all(keepAs, ec);
  fs::create_directories(fs::path(keepAs).parent_path(), ec);
  if (::rename(displaced.c_str(), keepAs.c_str()) != 0) {   /* another file system: copied, then removed */
    fs::copy(displaced, keepAs, fs::copy_options::recursive | fs::copy_options::copy_symlinks, ec);
    fs::remove_all(displaced, ec);
  }
  return true;
}
/* the release unpacked in `pkg` as plugin `id`'s folder `current`, laid out as the plugin's install.sh does */
inline bool install(const std::string &id, const std::string &pkg, const std::string &current, std::string *err) {
  namespace fs = std::filesystem;
  Package p;
  if (!readPackage(pkg, &p) || p.manifest.id != id) return *err = "the staged release is gone or is not this plugin", false;
  const std::string fresh = fs::path(current).parent_path().string() + "/." + id + ".new";
  std::error_code ec;
  fs::remove_all(fresh, ec);
  const auto how = fs::copy_options::recursive | fs::copy_options::copy_symlinks;
  fs::copy(p.plugin, fresh, how, ec);
  if (!ec && p.plugin != p.root) {
    if (fs::exists(p.root + "/install.sh")) fs::copy(p.root + "/install.sh", fresh + "/install.sh", fs::copy_options::overwrite_existing, ec);
    if (!ec && fs::is_directory(p.root + "/tools")) fs::copy(p.root + "/tools", fresh + "/tools", how | fs::copy_options::skip_existing, ec);
  }
  if (ec) {
    fs::remove_all(fresh, ec);
    return *err = "cannot copy the release: " + ec.message(), false;
  }
  for (const char *stamp : {"/profiles/profiles.stamp", "/nr/kernels.stamp"}) fs::remove(fresh + stamp, ec);   /* as install.sh */
  if (!swapIn(fresh, current, previousDir(id), err)) {
    fs::remove_all(fresh, ec);
    return false;
  }
  return true;
}
/* «Volver a la anterior»: the kept folder back in place; the one there now is kept instead */
inline bool rollback(const std::string &id, const std::string &current, std::string *err) {
  namespace fs = std::filesystem;
  const std::string prev = previousDir(id);
  if (versionIn(prev).empty()) return *err = "no previous version is kept", false;
  const std::string fresh = fs::path(current).parent_path().string() + "/." + id + ".new";
  std::error_code ec;
  fs::remove_all(fresh, ec);
  if (::rename(prev.c_str(), fresh.c_str()) != 0) {
    fs::copy(prev, fresh, fs::copy_options::recursive | fs::copy_options::copy_symlinks, ec);
    if (ec) return *err = "cannot bring the previous version: " + ec.message(), false;
    fs::remove_all(prev, ec);
  }
  if (!swapIn(fresh, current, prev, err)) {
    ::rename(fresh.c_str(), prev.c_str());
    return false;
  }
  return true;
}

/* ---------------------------------------------------------------- one look over the catalogue */
struct Options {
  std::string host;          /* this SpatialHub's version */
  long maxAge = 86400;       /* ask GitHub again when the last look is older (seconds) */
  bool autoApply = false;    /* install what «Aplicar solas» allows (and what `plugin update` left pending) */
  std::string apply;         /* `plugin update`: this id now, whatever the mode ("*" all) */
  bool force = false;        /* ask GitHub now */
  bool look = true;          /* (3.0.2) false: never ask GitHub, only install what was already fetched */
  long now = 0;
};
struct Report {
  std::string id, name;
  Mode mode = Mode::Auto;
  Source source;
  State state;
  bool appliedNow = false;
  bool looked = false;       /* GitHub was asked this time */
};
inline std::vector<Report> run(const std::vector<plugins::Item> &items, const Options &o) {
  std::vector<Report> out;
  const auto chosen = plugins::choices();
  const long now = o.now ? o.now : (long)::time(nullptr);
  const bool net = o.look && online();
  for (const plugins::Item &it : items) {
    Report rp;
    rp.id = it.entry.id, rp.name = it.entry.name, rp.source = sourceOf(it), rp.mode = modeFor(chosen, rp.id);
    if (rp.source.repo.empty()) continue;
    const bool explicitApply = !o.apply.empty() && (o.apply == "*" || o.apply == rp.id);
    if (!o.apply.empty() && !explicitApply) continue;
    State &st = rp.state;
    st = readState(rp.id);
    std::string installed;
    if (rp.source.installable) installed = it.installed->manifest.version;
    else if (it.installed) {   /* ours from a distribution package: its package manager updates it */
      installed = it.installed->manifest.version;
      st.via = "package:" + (it.entry.package.empty() ? "spatialhub-" + rp.id : it.entry.package);
    } else {
      const Found f = installedVersionOf(it.entry);
      installed = f.version, st.via = f.via;
    }
    st.homepage = it.entry.homepage;
    if (installed.empty()) continue;   /* a version that cannot be read is never compared */
    if (rp.mode == Mode::Off && !explicitApply) {
      out.push_back(rp);
      continue;
    }
    const bool changed = st.installed != installed;
    st.installed = installed;
    const bool stale = o.force || (explicitApply && (!offered(st) || st.staged.empty())) || now - st.checked >= o.maxAge || st.checked > now || changed;
    if (stale && net) {
      Release r;
      std::string err;
      rp.looked = true;
      st.checked = now, st.inUse.clear();
      if (!latestRelease(rp.source, &r, &err)) {
        st.status = "failed", st.detail = err;
      } else {
        st.latest = r.version;
        if (!versioncmp::newer(r.version, installed)) st.status = "current", st.detail.clear(), st.staged.clear(), st.needs.clear();
        else if (!rp.source.installable) st.status = "newer", st.detail.clear();
        else if (offered(st) && stagedVersion(st.staged) == r.version) {}   /* already fetched */
        else stage(rp.id, r, o.host, &st);
      }
    } else if (!st.latest.empty() && !versioncmp::newer(st.latest, installed) && st.status != "applied") {
      st.status = "current", st.staged.clear();   /* installed by other means since (its install.sh) */
    }
    /* installing it */
    const bool wanted = explicitApply || (o.autoApply && (st.pending || (rp.mode == Mode::Auto && st.latest != st.skip)));
    if (rp.source.installable && offered(st) && wanted) {
      /* what it needs is looked at again: this SpatialHub may be another one than when it was fetched */
      Package p;
      const std::vector<std::string> users = usersOf(it.installed->dir);
      if (!readPackage(st.staged, &p) || p.manifest.id != rp.id) {
        st.status = "failed", st.detail = "the fetched release is gone", st.staged.clear(), st.checked = 0;
      } else if (p.manifest.abi != SHP_ABI_VERSION) {
        st.status = "abi", st.needs = p.minHost;
      } else if (!p.minHost.empty() && versioncmp::newer(p.minHost, o.host)) {
        st.status = "needs-host", st.needs = p.minHost;
      } else if (!users.empty()) {
        st.status = "deferred", st.inUse = users.front();
        if (explicitApply) st.pending = true;
      } else {
        std::string err;
        const std::string from = installed;
        if (install(rp.id, st.staged, it.installed->dir, &err)) {
          std::error_code ec;
          std::filesystem::remove_all(cacheDir(rp.id), ec);
          st.status = "applied", st.applied = st.latest, st.appliedFrom = from, st.appliedAt = now, st.installed = st.latest;
          st.staged.clear(), st.inUse.clear(), st.pending = false, st.detail.clear();
          rp.appliedNow = true;
        } else {
          st.status = "failed", st.detail = err;
        }
      }
    }
    writeState(rp.id, st);
    out.push_back(rp);
  }
  return out;
}
/* ---------------------------------------------------------------- (3.0.2) installing what waits, when nothing uses it */
/* an update fetched and checked that may go in without asking: «Aplicar solas», or asked for with `plugin update` while in use */
inline bool due(const State &st, Mode mode) {
  return offered(st) && !st.staged.empty() && (st.pending || (mode == Mode::Auto && st.latest != st.skip));
}
/* the plugins in the user's folder with an update due, with `inst` holding what their items point into */
inline std::vector<plugins::Item> withDue(std::vector<plugins::Installed> *inst) {
  *inst = plugins::installed();
  const auto chosen = plugins::choices();
  std::vector<plugins::Item> out;
  for (const plugins::Item &it : plugins::catalogue(*inst, plugins::Facts{}, chosen))
    if (sourceOf(it).installable && due(readState(it.entry.id), modeFor(chosen, it.entry.id))) out.push_back(it);
  return out;
}
/* installs every update that is due and free, without asking GitHub: the service calls it right before it starts the viewer and
   `spatialhub game` before the game, the moment nothing of theirs maps the plugin's folder. The caller holds lock() */
inline std::vector<Report> applyDue(const std::string &host, long now = 0) {
  std::vector<plugins::Installed> inst;
  const std::vector<plugins::Item> items = withDue(&inst);
  if (items.empty()) return {};
  Options o;
  o.host = host, o.autoApply = true, o.look = false, o.now = now;
  return run(items, o);
}
/* whether an update that is due waits only for process `pid` (the Full 3D viewer with viewer.so): relaunching it lets it in */
inline bool dueOnlyFor(long pid) {
  std::vector<plugins::Installed> inst;
  for (const plugins::Item &it : withDue(&inst)) {
    const auto users = processesUsing(it.installed->dir);
    if (!users.empty() && std::all_of(users.begin(), users.end(), [&](const auto &u) { return u.first == pid; })) return true;
  }
  return false;
}

/* `plugin rollback`: back to the kept version; the version gone back from is not applied alone again (a newer one is) */
inline bool rollbackPlugin(const plugins::Item &it, std::string *err, std::string *to) {
  if (it.state != plugins::State::InstalledUser || !it.installed) return *err = "only a plugin in the user's folder can go back", false;
  const std::vector<std::string> users = usersOf(it.installed->dir);
  if (!users.empty()) return *err = "in use by " + users.front() + ": close it first", false;
  const std::string from = it.installed->manifest.version;
  if (!rollback(it.entry.id, it.installed->dir, err)) return false;
  *to = versionIn(it.installed->dir);
  State st = readState(it.entry.id);
  st.skip = from, st.installed = *to, st.pending = false, st.staged.clear(), st.inUse.clear();
  st.status = !st.latest.empty() && versioncmp::newer(st.latest, *to) ? "rolled-back" : "current";
  writeState(it.entry.id, st);
  return true;
}

/* ---------------------------------------------------------------- one look at a time */
/* held while a look runs (`wait`: block until the other one ends); -1 when another look holds it */
inline int lock(bool wait) {
  const std::string dir = plugins::envOr("XDG_STATE_HOME", plugins::home() + "/.local/state") + "/spatialhub/plugins";
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  const int fd = ::open((dir + "/updates.lock").c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
  if (fd < 0) return -1;
  if (::flock(fd, LOCK_EX | (wait ? 0 : LOCK_NB)) != 0) {
    ::close(fd);
    return -1;
  }
  return fd;
}

/* ---------------------------------------------------------------- starting a look from the panel or the service */
/* `exe plugin updates --auto --max-age N --quiet`, detached (it outlives the panel and leaves no zombie); its output in the
   state folder's updates.log */
inline bool startLook(const std::string &exe, long maxAge) {
  const std::string log = plugins::envOr("XDG_STATE_HOME", plugins::home() + "/.local/state") + "/spatialhub/plugins/updates.log";
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::path(log).parent_path(), ec);
  const std::string age = std::to_string(maxAge);
  const pid_t pid = ::fork();
  if (pid < 0) return false;
  if (pid == 0) {
    if (::fork() != 0) ::_exit(0);
    ::setsid();
    const int null = ::open("/dev/null", O_RDONLY), out = ::open(log.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0600);
    if (null >= 0) ::dup2(null, 0);
    if (out >= 0) ::dup2(out, 1), ::dup2(out, 2);
    for (int fd = 3; fd < 256; fd++) ::close(fd);
    if (::nice(10) < 0) {}
    ::execl(exe.c_str(), exe.c_str(), "plugin", "updates", "--auto", "--max-age", age.c_str(), "--quiet", (char *)nullptr);
    ::_exit(127);
  }
  int st = 0;
  ::waitpid(pid, &st, 0);
  return true;
}

}  // namespace pluginupdates
