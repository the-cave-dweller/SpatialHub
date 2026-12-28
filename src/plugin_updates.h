/* plugin_updates.h — (3.0.2) updates of SpatialHub's plugins. Rodolfo: «que detecte actualizaciones de complementos y las
   ofrezca también, o las aplique solo».

   WHAT IS LOOKED AT
     - a plugin in the user's folder whose manifest names a GitHub repository (`repository = owner/repo`, `update = github:owner/repo`
       or a github.com `homepage`), or whose catalogue entry has one (Entry::releaseRepo: the neural plugin). Its latest release
       (releases/latest, as the plugin's own install.sh takes it) is compared with the installed version with the program
       updater's rules (version_compare.h). Only these are ever installed by SpatialHub;
     - a third-party tool the catalogue only detects (gamescope, lsfg-vk, vkBasalt, MAKO…), when its installed version can be read
       (the distribution package that owns its file, or its `--version`) and its project publishes versions: «hay versión nueva»
       with its developer's link, and the package manager when the distribution installed it. (3.0.20) Never installed alone:
       only «Actualizar» updates it, the way it came (updateTool; MAKO Renderer from its official release or the AUR).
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
#include <chrono>
#include <atomic>
#include <functional>
#include <mutex>
#include <set>
#include <thread>

#include "json_mini.h"
#include "plugin_catalog.h"
#include "plugin_zip_reader.h"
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
  /* (3.0.8) what the panel says while and after it is installed */
  std::string inUseKind;      /* deferred: «viewer» (only SpatialHub's viewer holds it) or «game» */
  std::string waitsFor;       /* the service could not relaunch the viewer now: «game» or «viewer» (a 3D session, not Full 3D) */
  long applyingAt = 0;        /* the service is relaunching the viewer to install it */
  /* (3.0.8) a tool from a distribution package (via package:NAME) */
  std::string pkgSource;      /* «repo» (the distribution's repositories), «foreign» (AUR or built by hand), "" unknown */
  std::string repoVersion;    /* repo: the version its repositories have now, "" unknown */
  std::string result;         /* the last «Actualizar» of a package: ok · cancelled · failed · no-pkexec · foreign · repo-behind */
  std::string resultDetail;   /* English, for the log; the panel words it from `result` */
  long resultAt = 0;
  /* (3.0.20) a tool's «Actualizar» running now (updateTool): its process, and where it is: «waiting-game» (a game holds the tool's
     layer), «terminal» (the AUR helper in a terminal window), «download», «install» */
  long jobPid = 0;
  std::string jobStep;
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
    else if (k == "in_use_kind") s.inUseKind = v;
    else if (k == "waits_for") s.waitsFor = v;
    else if (k == "applying_at") s.applyingAt = std::atol(v.c_str());
    else if (k == "pkg_source") s.pkgSource = v;
    else if (k == "repo_version") s.repoVersion = v;
    else if (k == "result") s.result = v;
    else if (k == "result_detail") s.resultDetail = v;
    else if (k == "result_at") s.resultAt = std::atol(v.c_str());
    else if (k == "job_pid") s.jobPid = std::atol(v.c_str());
    else if (k == "job_step") s.jobStep = v;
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
    kv("in_use_kind", s.inUseKind), kv("waits_for", s.waitsFor);
    if (s.applyingAt) f << "applying_at = " << s.applyingAt << "\n";
    kv("pkg_source", s.pkgSource), kv("repo_version", s.repoVersion), kv("result", s.result), kv("result_detail", s.resultDetail);
    if (s.resultAt) f << "result_at = " << s.resultAt << "\n";
    if (s.jobPid) f << "job_pid = " << s.jobPid << "\n";
    kv("job_step", s.jobStep);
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
  /* (3.0.20) published by SpatialHub's own GitHub account (the neural plugin). Rodolfo: «esas que no se autoapliquen, que solo
     avisen»: only these are installed by «Aplicar solas»; anything else (MAKO, gamescope, lsfg-vk, vkBasalt, Neural Forge, a third
     party's plugin in the user's folder) only says it has a new version, and goes in when the user presses «Actualizar» */
  bool own = false;
};
/* SpatialHub's own GitHub accounts (SPATIALHUB_OWN_REPO_OWNERS, separated by spaces, says others: tests) */
inline bool ownRepo(const std::string &repo) {
  const size_t slash = repo.find('/');
  if (slash == std::string::npos) return false;
  for (const std::string &o : plugins::words(plugins::envOr("SPATIALHUB_OWN_REPO_OWNERS", "the-cave-dweller")))
    if (repo.compare(0, slash, o) == 0 && o.size() == slash) return true;
  return false;
}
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
    s.own = ownRepo(s.repo);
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
/* (3.0.44) the package manager is asked about the same files again on every fill of Complementos (pacman -Qo/-Si took 30–130 ms each,
   and the page took 260 ms): its answers are kept for two minutes, unless SPATIALHUB_TEST_STANDINS (tests change them on purpose) */
/* (3.0.56) with `keptOnly` on (this thread), an answer older than that is still given, and one never asked is not asked: `keptMissed` says
   so, and the asking is done apart (removalsWarm). Ajustes' one list carries Complementos, and the panel must not wait 200 ms for pacman */
inline thread_local bool keptOnly = false, keptMissed = false;
inline std::mutex &askedMutex() {
  static std::mutex m;
  return m;
}
inline bool askedRecently(const std::string &key, std::vector<std::string> *values, size_t n, bool store = false) {
  static std::map<std::string, std::pair<long, std::vector<std::string>>> kept;
  if (std::getenv("SPATIALHUB_TEST_STANDINS")) return false;
  const std::lock_guard<std::mutex> lock(askedMutex());
  const long now = (long)::time(nullptr);
  if (store) {
    kept[key] = {now, *values};
    return true;
  }
  const auto it = kept.find(key);
  const bool old = it != kept.end() && now - it->second.first > 120;
  if (it == kept.end() || it->second.second.size() != n || (old && !keptOnly)) {
    if (keptOnly) keptMissed = true, *values = std::vector<std::string>(n);
    return keptOnly;
  }
  if (old) keptMissed = true;
  *values = it->second.second;
  return true;
}
inline bool packageOwnerAsked(const std::string &file, std::string *name, std::string *version);
inline bool packageOwner(const std::string &file, std::string *name, std::string *version) {
  std::vector<std::string> v;
  if (askedRecently("owner " + file, &v, 3)) return *name = v[0], *version = v[1], v[2] == "1";
  const bool ok = packageOwnerAsked(file, name, version);
  v = {*name, *version, ok ? "1" : "0"};
  askedRecently("owner " + file, &v, 3, true);
  return ok;
}
inline bool packageOwnerAsked(const std::string &file, std::string *name, std::string *version) {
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
/* (3.0.8) where the distribution's package `name` comes from: «repo» with the version its repositories have now (from the package
   manager's own lists, never the network), «foreign» (installed but in no repository: the AUR or built by hand), "" unknown */
inline void packageSourceAsked(const std::string &name, std::string *source, std::string *repoVersion);
inline void packageSourceOf(const std::string &name, std::string *source, std::string *repoVersion) {
  std::vector<std::string> v;
  if (askedRecently("source " + name, &v, 2)) {
    *source = v[0], *repoVersion = v[1];
    return;
  }
  packageSourceAsked(name, source, repoVersion);
  v = {*source, *repoVersion};
  askedRecently("source " + name, &v, 2, true);
}
inline void packageSourceAsked(const std::string &name, std::string *source, std::string *repoVersion) {
  source->clear(), repoVersion->clear();
  std::string out;
  if (!pathOf("pacman").empty()) {
    if (capture("LC_ALL=C pacman -Si -- " + quote(name), &out) == 0) {
      *source = "repo";
      std::istringstream in(out);
      for (std::string line; std::getline(in, line);)
        if (line.rfind("Version", 0) == 0 && line.find(':') != std::string::npos) {
          *repoVersion = versioncmp::upstreamOf(plugins::trim(line.substr(line.find(':') + 1)));
          break;
        }
    } else if (capture("pacman -Qq -- " + quote(name), &out) == 0) {
      *source = "foreign";
    }
    return;
  }
  if (!pathOf("apt-cache").empty() && capture("LC_ALL=C apt-cache policy -- " + quote(name), &out) == 0) {
    const size_t at = out.find("Candidate:");
    if (at == std::string::npos) return;
    const std::string v = plugins::trim(out.substr(at + 10, out.find('\n', at) - at - 10));
    if (v == "(none)") *source = "foreign";
    else *source = "repo", *repoVersion = versioncmp::upstreamOf(v);
  }
}
/* the command that updates package `name` through polkit on this distribution (tools/distro-tag.sh's tag); `shown`: the one to
   copy into a terminal (it asks before installing) */
inline std::string packageUpgradeCommand(const std::string &distro, const std::string &name, bool shown = false) {
  const std::string q = shown ? name : quote(name);
  if (distro == "arch") return std::string("pkexec pacman -S --needed ") + (shown ? "" : "--noconfirm ") + q;
  if (distro.rfind("debian", 0) == 0 || distro.rfind("ubuntu", 0) == 0) return std::string("pkexec apt-get install --only-upgrade ") + (shown ? "" : "-y ") + q;
  if (distro.rfind("fedora", 0) == 0) return std::string("pkexec dnf upgrade ") + (shown ? "" : "-y ") + q;
  if (distro.rfind("opensuse", 0) == 0) return std::string("pkexec zypper ") + (shown ? "" : "--non-interactive ") + "update " + q;
  return {};
}
/* (3.0.20) the tests' guard: with SPATIALHUB_TEST_STANDINS=DIR only programs inside DIR may be run for an update (the AUR
   helper, the terminal, pkexec); a real one found on PATH is refused, said in the log, and the update fails instead. A test that
   forgot a stand-in can then never reach the user's real yay, Konsole or pkexec */
inline bool standInAllowed(const std::string &path) {
  const std::string dir = plugins::envOr("SPATIALHUB_TEST_STANDINS", "");
  if (dir.empty()) return true;
  if (path.rfind(dir + "/", 0) == 0) return true;
  std::fprintf(stderr, "[plugins] test guard: refused to run %s (not a stand-in in %s)\n", path.c_str(), dir.c_str());
  return false;
}
/* a program for an update: its path on PATH (or the path given), "" when missing or refused by the tests' guard */
inline std::string runnable(const std::string &program) {
  const std::string p = program.find('/') != std::string::npos ? (::access(program.c_str(), X_OK) == 0 ? program : std::string()) : pathOf(program);
  return !p.empty() && standInAllowed(p) ? p : std::string();
}
/* a package from the AUR is built by the user's helper, as the user (never through pkexec): its command, or "" when none is there.
   (3.0.20) SPATIALHUB_AUR_HELPER names the helper (a name or a path) instead of looking for paru, yay, pikaur, trizen */
inline std::string aurCommand(const std::string &name) {
  if (const std::string own = plugins::envOr("SPATIALHUB_AUR_HELPER", ""); !own.empty())
    return runnable(own).empty() ? std::string() : own + " -S " + name;
  for (const char *helper : {"paru", "yay", "pikaur", "trizen"})
    if (!pathOf(helper).empty()) return runnable(helper).empty() ? std::string() : std::string(helper) + " -S " + name;
  return {};
}
inline std::string aurPage(const std::string &name) { return "https://aur.archlinux.org/packages/" + name; }

/* the files that say a tool is here: its layer's manifest, its programs, its paths */
inline std::vector<std::string> detectedFiles(const plugins::Entry &e) {
  std::vector<std::string> files;
  for (const std::string &v : e.detect.layerEnv)
    if (std::string p = layerFileWithEnv(v); !p.empty()) files.push_back(p);
  for (const std::string &b : e.detect.binaries)
    if (std::string p = pathOf(b); !p.empty()) files.push_back(p);
  for (const std::string &p : e.detect.paths) files.push_back(p.front() == '/' ? p : plugins::home() + "/" + p);
  return files;
}
/* (3.0.34) flatpak, when it may be asked: "" when there is none (or the tests' guard has not a stand-in for it: silently, a query is no update) */
inline std::string flatpakProgram() {
  const std::string p = pathOf("flatpak");
  const std::string dir = plugins::envOr("SPATIALHUB_TEST_STANDINS", "");
  return !p.empty() && (dir.empty() || p.rfind(dir + "/", 0) == 0) ? p : std::string();
}
/* the Flatpak `id`'s version when it is installed, else "" */
inline std::string flatpakVersionAsked(const std::string &id);
inline std::string flatpakVersion(const std::string &id) {
  std::vector<std::string> v;
  if (askedRecently("flatpak " + id, &v, 1)) return v[0];
  v = {flatpakVersionAsked(id)};
  askedRecently("flatpak " + id, &v, 1, true);
  return v[0];
}
inline std::string flatpakVersionAsked(const std::string &id) {
  const std::string fp = flatpakProgram();
  std::string out;
  if (fp.empty() || capture(quote(fp) + " info " + quote(id) + " 2>/dev/null", &out) != 0) return {};
  std::istringstream in(out);
  for (std::string line; std::getline(in, line);) {
    const std::string t = plugins::trim(line);
    if (t.rfind("Version:", 0) == 0) return versioncmp::upstreamOf(plugins::trim(t.substr(8)));
  }
  return "0";   /* installed, but it does not say */
}
/* (3.0.34) the version of an AppImage «<prefix>-<version>-…AppImage»: from the launcher its integrator wrote (Exec=) and from ~/Applications;
   the newest when there are several, "" none */
inline std::string appImageVersion(const std::string &prefix) {
  std::string best;
  auto consider = [&](const std::string &path) {
    const std::string base = std::filesystem::path(path).filename().string();
    if (base.rfind(prefix + "-", 0) != 0) return;
    std::string v;
    for (size_t i = prefix.size() + 1; i < base.size() && (std::isdigit((unsigned char)base[i]) || base[i] == '.'); i++) v += base[i];
    while (!v.empty() && v.back() == '.') v.pop_back();
    if (!v.empty() && (best.empty() || versioncmp::newer(v, best))) best = v;
  };
  std::error_code ec;
  const std::string data = plugins::envOr("XDG_DATA_HOME", plugins::home() + "/.local/share");
  for (const auto &f : std::filesystem::directory_iterator(data + "/applications", ec)) {
    std::string t;
    if (f.path().extension() != ".desktop" || !plugins::readText(f.path().string(), &t)) continue;
    std::istringstream in(t);
    for (std::string line; std::getline(in, line);)
      if (line.rfind("Exec=", 0) == 0 && ::access(plugins::words(line.substr(5)).empty() ? "/" : plugins::words(line.substr(5))[0].c_str(), F_OK) == 0)
        consider(plugins::words(line.substr(5))[0]);
  }
  for (const auto &f : std::filesystem::directory_iterator(plugins::home() + "/Applications", ec))
    if (f.path().extension() == ".AppImage") consider(f.path().string());
  return best;
}

inline Found makoFound();
inline Found installedVersionOf(const plugins::Entry &e) {
  if (e.id == "mako") return makoFound();   /* (3.0.20) its per-user install has no package (makoInstall) */
  Found f;
  for (const std::string &file : detectedFiles(e)) {
    std::string name, version;
    if (::access(file.c_str(), F_OK) == 0 && packageOwner(file, &name, &version)) return {version, "package:" + name};
  }
  if (!e.flatpakId.empty())
    if (std::string v = flatpakVersion(e.flatpakId); !v.empty()) return {v, "flatpak:" + e.flatpakId};
  if (!e.appImage.empty())
    if (std::string v = appImageVersion(e.appImage); !v.empty()) return {v, "appimage"};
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
// A shared repository may ship several plugins and platforms together.
// Match the installed ID, prefer a native ZIP, then keep legacy tar support.
inline bool assetOf(const json::Value &rel, Release *r, const std::string &id = {}) {
  const auto *assets = rel.get("assets");
  if (!assets || !assets->isArray()) return false;
  struct utsname u {};
  const std::string arch = ::uname(&u) == 0 ? u.machine : "x86_64";
  const auto matches = [&](const std::string &name, const std::string &suffix) {
    for (const auto &base : {id, "spatialhub-" + id}) {
      if (name == base + suffix || name == base + "-" + r->version + suffix || name == base + "-v" + r->version + suffix)
        return true;
    }
    return false;
  };
  int best = 0;
  bool ambiguous = false;
  for (const auto &a : assets->items) {
    const auto name = a.text("name");
    const auto tar = "-" + arch + ".tar.zst";
    int score = 0;
    if (!id.empty()) {
      if (matches(name, "-linux-" + arch + ".zip")) score = 6;
      else if (matches(name, "-" + arch + ".zip")) score = 5;
      else if (matches(name, ".zip")) score = 4;
      else if (matches(name, tar)) score = 3;
    }
    if (!score && name.size() > tar.size() && name.compare(name.size() - tar.size(), tar.size(), tar) == 0) score = 1;
    if (score == 0 || score < best) continue;
    if (score == best) { ambiguous = true; continue; }
    best = score;
    ambiguous = false;
    r->asset = name;
    r->url = a.text("browser_download_url");
    r->digest = a.text("digest");
    r->sumUrl.clear();
  }
  if (!best || ambiguous) return false;
  for (const auto &a : assets->items)
    if (a.text("name") == r->asset + ".sha256") r->sumUrl = a.text("browser_download_url");
  return sameKind(r->url) && (r->sumUrl.empty() || sameKind(r->sumUrl));
}
/* the release to compare with: ours releases/latest; a third party's highest version among its releases (not drafts nor
   pre-releases), or among its tags when it publishes none (gamescope) */
inline bool latestRelease(const Source &src, Release *r, std::string *err, const std::string &id = {}) {
  std::string text;
  json::Value doc;
  const std::string base = apiBase() + "/" + src.repo;
  if (src.ours && src.installable && src.tagPrefix != "v") {
    // Per-plugin tags (for example hello-v1.2.0) in a shared repository.
    if (capture(curl() + " " + quote(base + "/releases"), &text) != 0 || !json::parse(text, doc) || !doc.isArray())
      return *err = "could not read the release list", false;
    for (const auto &candidate : doc.items) {
      if (candidate.flag("draft") || candidate.flag("prerelease")) continue;
      Release next;
      next.tag = candidate.text("tag_name");
      next.version = versioncmp::fromTag(next.tag, src.tagPrefix);
      if (next.version.empty() || (!r->version.empty() && !versioncmp::newer(next.version, r->version))) continue;
      if (assetOf(candidate, &next, id)) *r = next;
    }
    if (r->version.empty()) return *err = "no matching stable plugin package", false;
    return true;
  }
  if (src.ours) {
    if (capture(curl() + " " + quote(base + "/releases/latest"), &text) != 0 || !json::parse(text, doc) || !doc.isObject())
      return *err = "could not read the latest release", false;
    r->tag = doc.text("tag_name"), r->version = versioncmp::fromTag(r->tag, src.tagPrefix);
    if (r->version.empty()) return *err = "the latest release's tag is not a version: " + r->tag, false;
    if (doc.flag("draft") || doc.flag("prerelease")) return *err = "expected a stable release", false;
    if (src.installable && !assetOf(doc, r, id)) return *err = "the latest release has no package for this machine", false;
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
// `min_neo` is the name `min_spatialhub` had in preview builds.
inline bool needsNewerHost(const Package &p, State *st) {
  const auto it = p.manifest.other.find("min_neo");
  if (it == p.manifest.other.end()) return false;
  if (versioncmp::fromTag(it->second, "").empty()) {
    st->status = "failed";
    st->detail = "invalid min_neo in plugin.conf";
    st->staged.clear();
    return true;
  }
  if (!versioncmp::newer(it->second, pluginzip::hostVersion)) return false;
  st->status = "needs-host";
  st->needs = it->second;
  st->detail = "requires SpatialHub " + it->second;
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
  const bool zip = r.asset.size() >= 4 && r.asset.compare(r.asset.size() - 4, 4, ".zip") == 0;
  if (capture(curl() + (zip ? " --max-filesize 545259520" : "") + " -o " + quote(file) + " " + quote(r.url), &out) != 0) return fail("failed", "download failed: " + r.url);
  std::string want;
  if (r.digest.rfind("sha256:", 0) == 0) want = r.digest.substr(7);
  else if (!r.sumUrl.empty() && capture(curl() + " " + quote(r.sumUrl), &out) == 0) want = out.substr(0, out.find_first_of(" \t\n"));
  if (!isHex(want, 64)) return std::filesystem::remove(file, ec), fail("bad-checksum", "the release has no SHA-256 to check it against");
  if (capture("sha256sum -- " + quote(file), &out) != 0 || out.substr(0, 64) != want)
    return std::filesystem::remove(file, ec), fail("bad-checksum", "the download does not match its SHA-256");
  if (zip) {
    const auto folder = dir + "/unpacked";
    std::string err;
    const bool ready = pluginzip::prepare(file, folder, id, r.version, host, &err);
    std::filesystem::remove(file, ec);
    if (!ready) return fail("failed", err);
    st->staged = folder;
    st->status = "available";
    st->needs.clear();
    st->detail.clear();
    return true;
  }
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
  if (needsNewerHost(p, st)) return false;
  st->status = "available", st->needs.clear(), st->detail.clear();
  return true;
}

/* ---------------------------------------------------------------- is it in use? */
/* the pid and «comm (pid)» of every process that maps a file of `dir` (a game with its layer, the viewer with viewer.so) */
inline std::vector<std::pair<long, std::string>> processesMapping(const std::string &needle);
inline std::vector<std::pair<long, std::string>> processesUsing(const std::string &dir) { return processesMapping(dir + "/"); }
/* (3.0.20) the processes that map a file whose path holds `needle` (MAKO's layer: «/libmako-render», wherever the Steam runtime's
   container shows it) */
inline std::vector<std::pair<long, std::string>> processesMapping(const std::string &needle) {
  std::vector<std::pair<long, std::string>> who;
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
/* (3.0.8) «viewer» when every process holding it is SpatialHub's own (the viewer the service starts: its name as the kernel keeps
   it, «spatialhub», or «odysseyvk» before 2.6.29), else «game» (a game with the plugin's layer). The panel says «Actualizando…»
   for the first, since the service relaunches the viewer at once, and «Se actualizará al cerrar el juego» for the second */
inline bool spatialHubProcess(long pid) {
  std::string comm;
  plugins::readText("/proc/" + std::to_string(pid) + "/comm", &comm);
  comm = plugins::trim(comm);
  return comm == "spatialhub" || comm == "odysseyvk";
}
inline std::string holderKind(const std::vector<std::pair<long, std::string>> &who) {
  if (who.empty()) return {};
  for (const auto &p : who)
    if (!spatialHubProcess(p.first)) return "game";
  return "viewer";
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
      if (!latestRelease(rp.source, &r, &err, rp.id)) {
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
    const bool wanted = explicitApply || (o.autoApply && (st.pending || (rp.mode == Mode::Auto && rp.source.own && st.latest != st.skip)));
    if (rp.source.installable && offered(st) && wanted) {
      /* what it needs is looked at again: this SpatialHub may be another one than when it was fetched */
      Package p;
      const std::vector<std::pair<long, std::string>> users = processesUsing(it.installed->dir);
      if (explicitApply) st.waitsFor.clear();   /* asked again: the service is asked again */
      if (!readPackage(st.staged, &p) || p.manifest.id != rp.id || p.manifest.version != st.latest) {
        st.status = "failed", st.detail = "the fetched release is gone", st.staged.clear(), st.checked = 0;
      } else if (p.manifest.abi != SHP_ABI_VERSION) {
        st.status = "abi", st.needs = p.minHost;
      } else if (!p.minHost.empty() && versioncmp::newer(p.minHost, o.host)) {
        st.status = "needs-host", st.needs = p.minHost;
      } else if (needsNewerHost(p, &st)) {
        // A different SpatialHub version may have populated this cache.
        st.pending = false;
      } else if (!users.empty()) {
        st.status = "deferred", st.inUse = users.front().second, st.inUseKind = holderKind(users);
        if (explicitApply) st.pending = true;
      } else {
        std::string err;
        const std::string from = installed;
        if (install(rp.id, st.staged, it.installed->dir, &err)) {
          std::error_code ec;
          std::filesystem::remove_all(cacheDir(rp.id), ec);
          st.status = "applied", st.applied = st.latest, st.appliedFrom = from, st.appliedAt = now, st.installed = st.latest;
          st.staged.clear(), st.inUse.clear(), st.pending = false, st.detail.clear();
          st.inUseKind.clear(), st.waitsFor.clear(), st.applyingAt = 0;
          rp.appliedNow = true;
        } else {
          st.status = "failed", st.detail = err, st.applyingAt = 0;
        }
      }
    }
    /* (3.0.8) a tool from a distribution package with a newer version: whether its repositories have it, or it came from elsewhere */
    if (st.status == "newer" && st.via.rfind("package:", 0) == 0 && (rp.looked || st.pkgSource.empty()))
      packageSourceOf(st.via.substr(8), &st.pkgSource, &st.repoVersion);
    writeState(rp.id, st);
    out.push_back(rp);
  }
  return out;
}
/* ---------------------------------------------------------------- (3.0.2) installing what waits, when nothing uses it */
/* an update fetched and checked that may go in without asking: «Aplicar solas», or asked for with `plugin update` while in use */
inline bool due(const State &st, Mode mode, bool own = true) {
  return offered(st) && !st.staged.empty() && (st.pending || (mode == Mode::Auto && own && st.latest != st.skip));
}
/* the plugins in the user's folder with an update due, with `inst` holding what their items point into */
inline std::vector<plugins::Item> withDue(std::vector<plugins::Installed> *inst) {
  *inst = plugins::installed();
  const auto chosen = plugins::choices();
  std::vector<plugins::Item> out;
  for (const plugins::Item &it : plugins::catalogue(*inst, plugins::Facts{}, chosen))
    if (const Source src = sourceOf(it); src.installable && due(readState(it.entry.id), modeFor(chosen, it.entry.id), src.own)) out.push_back(it);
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

/* ---------------------------------------------------------------- (3.0.8) «Actualizar» on a tool from a distribution package */
/* Rodolfo: «me dijo actualización en rojo pero no me dejó descargar nada»: the badge of MAKO and gamescope offered nothing. Now
   «Actualizar» runs the distribution's package manager through pkexec (polkit asks for the password in a window, as gamescope's
   «Instalar»), unless there is nothing it can do: the package is not from the distribution's repositories (MAKO's mako-render comes
   from the AUR: the user's helper builds it, «yay -S mako-render»), or the repositories do not have the new version yet. What became
   of it is left in update.conf's `result` for the panel. Returns 0 updated, 4 foreign, 5 the repositories do not have it, 6 no
   pkexec, 7 the password was not given, 1 failed */
inline int upgradePackage(const plugins::Item &it, const std::string &distro, long now, State *st) {
  auto done = [&](const char *result, const std::string &detail, int rc) {
    st->result = result, st->resultDetail = detail, st->resultAt = now;
    writeState(it.entry.id, *st);
    return rc;
  };
  if (st->via.rfind("package:", 0) != 0) return done("failed", "it was not installed by a distribution package", 1);
  const std::string name = st->via.substr(8);
  packageSourceOf(name, &st->pkgSource, &st->repoVersion);
  if (st->pkgSource == "foreign") return done("foreign", name + " is in none of the distribution's repositories (the AUR or built by hand)", 4);
  if (!st->latest.empty() && !st->repoVersion.empty() && !versioncmp::newer(st->repoVersion, st->installed))
    return done("repo-behind", "the distribution's repositories still have " + st->repoVersion, 5);
  const std::string cmd = packageUpgradeCommand(distro, name);
  if (cmd.empty()) return done("failed", "no known package manager for this distribution", 1);
  if (pathOf("pkexec").empty()) return done("no-pkexec", "pkexec is not installed", 6);
  if (runnable("pkexec").empty()) return done("failed", "pkexec refused by the tests' guard", 1);
  std::printf("[plugins] %s: %s\n", it.entry.id.c_str(), cmd.c_str());
  std::fflush(stdout);
  const int status = std::system(cmd.c_str());
  const int rc = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
  if (rc == 126 || rc == 127) return done("cancelled", "pkexec: the password was not given (" + std::to_string(rc) + ")", 7);
  if (rc != 0) return done("failed", "the package manager ended with " + std::to_string(rc), 1);
  const std::string from = st->installed;
  const Found f = installedVersionOf(it.entry);
  if (!f.version.empty()) st->installed = f.version;
  if (!st->latest.empty() && versioncmp::newer(st->latest, st->installed)) {
    packageSourceOf(name, &st->pkgSource, &st->repoVersion);
    return done("repo-behind", "the package manager left " + st->installed, 5);
  }
  st->status = "applied", st->applied = st->installed, st->appliedFrom = from, st->appliedAt = now;
  return done("ok", std::string(), 0);
}

/* ---------------------------------------------------------------- (3.0.8) asking the service to relaunch the viewer */
/* Rodolfo: «si lo haces tú mejor pon actualizando». An update that waits only for the Full 3D viewer goes in at once: `plugin
   update` (the panel's «Actualizar») leaves this request, the service takes it, closes the viewer, installs the update right before
   the new viewer starts (applyDue) and says «Actualizando…» on the 3D screen meanwhile. It answers in update.conf: `applied`, or
   `waits_for` when it cannot now (a game on screen, a 3D session that is not Full 3D) */
inline std::string relaunchRequestPath() {
  return plugins::envOr("XDG_STATE_HOME", plugins::home() + "/.local/state") + "/spatialhub/plugins/relaunch-viewer";
}
inline bool requestViewerRelaunch(const std::string &id) {
  const std::string path = relaunchRequestPath(), tmp = path + ".tmp";
  std::error_code ec;
  std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
  {
    std::ofstream f(tmp, std::ios::trunc);
    f << id << "\n";
    if (!f) return false;
  }
  return ::rename(tmp.c_str(), path.c_str()) == 0;
}
/* the service: whether a request is there (taken: removed) */
inline bool takeViewerRelaunchRequest() {
  const std::string path = relaunchRequestPath();
  if (::access(path.c_str(), F_OK) != 0) return false;
  ::unlink(path.c_str());
  return true;
}
/* (3.0.8) what is due and where it stands: nothing holds one (install it now), only the viewer `viewer` holds them (relaunch it),
   or something else (a game) holds them */
enum class DueHold { Nothing, Free, OnlyViewer, Other };
inline DueHold dueHold(long viewer, std::vector<std::string> *ids = nullptr) {
  std::vector<plugins::Installed> inst;
  DueHold h = DueHold::Nothing;
  for (const plugins::Item &it : withDue(&inst)) {
    const auto users = processesUsing(it.installed->dir);
    if (ids) ids->push_back(it.entry.id);
    if (users.empty()) return DueHold::Free;
    const bool onlyViewer = viewer > 0 && std::all_of(users.begin(), users.end(), [&](const auto &u) { return u.first == viewer; });
    if (onlyViewer) h = DueHold::OnlyViewer;
    else if (h == DueHold::Nothing) h = DueHold::Other;
  }
  return h;
}
/* marks the updates due: the service is relaunching the viewer (`applying`), or they wait for `waitsFor` */
inline void markDue(const std::vector<std::string> &ids, long applyingAt, const std::string &waitsFor) {
  for (const std::string &id : ids) {
    State st = readState(id);
    if (!offered(st)) continue;
    st.applyingAt = applyingAt, st.waitsFor = waitsFor;
    writeState(id, st);
  }
}

/* ---------------------------------------------------------------- (3.0.20) «Actualizar» on a tool SpatialHub does not install */
/* Rodolfo: «que haya un actualizador de MAKO que baje la última versión si el user ya lo tiene, y que la busque». MAKO Renderer
   (eugeniosegala/MAKO, GPL-3.0-or-later; its MAKO FG model is CC BY-NC 4.0 and ships inside the same official archive) reaches a
   machine in one of these ways, and each is updated the way it came:
     - «aur»: a package from the AUR (Arch User Repository), `mako-render` (+ `lib32-mako-render`). Built from source by the user's
       helper (paru, yay…), as the user: SpatialHub opens a terminal window running «yay -S mako-render» and nothing else, so the
       PKGBUILD review, the build and the password happen there, answered by the user (never --noconfirm, never sudo by SpatialHub).
       It waits for that window's command to end and reads the version back. Any other tool from the AUR (lsfg-vk…) goes the same way;
     - «official-pkg»: the official Arch package from MAKO's release (`mako-renderer-bin-X-1-x86_64.pkg.tar.zst`, which `spatialhub
       mako install-layer` installs): downloaded from MAKO's own GitHub release, checked against the SHA-256 GitHub gives for the
       asset, and installed with `pkexec pacman -U` (polkit asks for the password);
     - «standalone»: the official per-user install (`MAKO-Renderer-vX-linux.tar.xz`, «Install MAKO Renderer», in ~/.local, no root):
       downloaded and checked the same way, unpacked in SpatialHub's cache and its own installer run again («Run the installer
       again to update», MAKO's README), which stages every file, checks it against the archive's manifest and swaps them in with
       backups it restores on failure;
     - «repo»: a distribution package from its repositories: its package manager through pkexec (upgradePackage, 3.0.8);
     - «decky»: installed by MAKO Decky, which updates it itself: nothing is done here.
   SpatialHub only fetches MAKO's official release from MAKO's own GitHub for the user who asked; nothing of MAKO is hosted by
   SpatialHub. For «official-pkg» and «standalone» the version replaced is kept (its official release, fetched and checked the same
   way) in plugin-previous/mako for «Volver a la anterior». While a game holds MAKO's layer the update waits for it to close
   («Se actualizará al cerrar el juego», or «Cerrar y aplicar» closes it). Never started by «Aplicar solas»: only by «Actualizar» */

/* MAKO's own per-user install: its prefix (the installer's MAKO_INSTALL_PREFIX) and what its active-renderer.json says */
inline std::string makoPrefix() { return plugins::envOr("MAKO_INSTALL_PREFIX", plugins::home() + "/.local"); }
struct MakoActive {
  std::string owner, version;   /* «standalone» or «decky»; "" none */
};
inline MakoActive makoActive() {
  MakoActive a;
  std::string t;
  json::Value doc;
  if (plugins::readText(makoPrefix() + "/share/mako-render/active-renderer.json", &t) && json::parse(t, doc) && doc.isObject())
    a.owner = doc.text("owner"), a.version = doc.text("version");
  return a;
}
inline Found makoFound() {
  /* the user's own install, when its layer is where the Vulkan loader looks first */
  const MakoActive a = makoActive();
  if (!a.version.empty() && ::access((makoPrefix() + "/share/vulkan/implicit_layer.d/VkLayer_MAKO_render.json").c_str(), F_OK) == 0)
    return {versioncmp::upstreamOf(a.version), a.owner == "standalone" ? "mako:standalone" : "mako:decky"};
  const std::string layer = layerFileWithEnv("ENABLE_MAKO");
  std::string name, version;
  if (!layer.empty() && packageOwner(layer, &name, &version)) return {version, "package:" + name};
  return {};
}
/* how a tool with a newer version is updated, from what the look left: aur · official-pkg · standalone · repo · decky · "" (it
   came from somewhere SpatialHub cannot update: the developer's link) */
inline std::string toolKind(const State &st) {
  if (st.via == "mako:standalone") return "standalone";
  if (st.via == "mako:decky") return "decky";
  if (st.via.rfind("flatpak:", 0) == 0) return "flatpak";   /* (3.0.34) `flatpak update` */
  if (st.via.rfind("package:", 0) != 0) return {};
  if (st.pkgSource != "foreign") return "repo";   /* its repositories, or unknown: the package manager says */
  return st.via == "package:mako-renderer-bin" ? "official-pkg" : "aur";
}
/* the files whose mapping says a game uses the tool now ("" none looked at) */
inline std::string toolLayerNeedle(const std::string &id) { return id == "mako" ? "/libmako-render" : std::string(); }
inline std::string previousToolFile(const std::string &id) { return previousDir(id) + "/kept.conf"; }
/* the version of a tool kept for «Volver a la anterior», "" none */
inline std::string previousToolVersion(const std::string &id) {
  std::string t;
  if (!plugins::readText(previousToolFile(id), &t)) return {};
  std::istringstream in(t);
  for (std::string line; std::getline(in, line);)
    if (line.rfind("version = ", 0) == 0) return plugins::trim(line.substr(10));
  return {};
}
inline std::string previousToolKind(const std::string &id) {
  std::string t;
  if (!plugins::readText(previousToolFile(id), &t)) return {};
  const size_t at = t.find("kind = ");
  return at == std::string::npos ? std::string() : plugins::trim(t.substr(at + 7, t.find('\n', at) - at - 7));
}

/* one asset of a release named by its tag, with the SHA-256 GitHub gives for it: `pick` says which */
inline bool releaseAsset(const std::string &repo, const std::string &tag, const std::function<bool(const std::string &)> &pick, Release *r,
                         std::string *err) {
  std::string text;
  json::Value list;
  const std::string url = apiBase() + "/" + repo + "/releases" + (localBase() ? "" : "?per_page=100");
  if (capture(curl() + " " + quote(url), &text) != 0 || !json::parse(text, list) || !list.isArray()) return *err = "could not read the releases", false;
  const json::Value *rel = nullptr;
  for (const json::Value &x : list.items)
    if (x.text("tag_name") == tag && !x.flag("draft")) rel = &x;
  if (!rel) return *err = "no release " + tag, false;
  const json::Value *assets = rel->get("assets");
  r->tag = tag;
  if (assets && assets->isArray())
    for (const json::Value &a : assets->items)
      if (pick(a.text("name"))) {
        r->asset = a.text("name"), r->url = a.text("browser_download_url"), r->digest = a.text("digest");
        break;
      }
  for (const json::Value &a : (assets && assets->isArray() ? assets->items : std::vector<json::Value>{}))
    if (!r->asset.empty() && a.text("name") == r->asset + ".sha256") r->sumUrl = a.text("browser_download_url");
  if (r->asset.empty() || r->asset.find('/') != std::string::npos) return *err = "release " + tag + " has no such package", false;
  if (!sameKind(r->url) || (!r->sumUrl.empty() && !sameKind(r->sumUrl))) return *err = "release " + tag + " points somewhere else", false;
  return true;
}
/* downloads `r` into `dir` and checks it against its SHA-256 (none or a mismatch: removed, false). The file's path in `file` */
inline bool fetchChecked(const Release &r, const std::string &dir, std::string *file, std::string *err) {
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  *file = dir + "/" + r.asset;
  std::string out, want;
  if (capture(curl() + " --max-time 600 -o " + quote(*file) + " " + quote(r.url), &out) != 0) return *err = "download failed: " + r.url, false;
  if (r.digest.rfind("sha256:", 0) == 0) want = r.digest.substr(7);
  else if (!r.sumUrl.empty() && capture(curl() + " " + quote(r.sumUrl), &out) == 0) want = out.substr(0, out.find_first_of(" \t\n"));
  if (!isHex(want, 64)) return std::filesystem::remove(*file, ec), *err = "the release has no SHA-256 to check it against", false;
  if (capture("sha256sum -- " + quote(*file), &out) != 0 || out.substr(0, 64) != want)
    return std::filesystem::remove(*file, ec), *err = "the download does not match its SHA-256", false;
  return true;
}
/* unpacks a checked archive into `into` (nothing outside it: no absolute names, no «..») */
inline bool unpackSafe(const std::string &file, const std::string &into, std::string *err) {
  std::string out;
  if (capture("tar -tf " + quote(file), &out) != 0) return *err = "cannot list " + file, false;
  std::istringstream in(out);
  for (std::string n; std::getline(in, n);)
    if (n.empty() || n[0] == '/' || n == ".." || n.rfind("../", 0) == 0 || n.find("/../") != std::string::npos ||
        (n.size() >= 3 && n.compare(n.size() - 3, 3, "/..") == 0))
      return *err = "unsafe name in the archive: " + n, false;
  std::error_code ec;
  std::filesystem::remove_all(into, ec);
  std::filesystem::create_directories(into, ec);
  if (capture("tar -xf " + quote(file) + " -C " + quote(into) + " --no-same-owner --no-same-permissions", &out) != 0)
    return *err = "cannot unpack " + file, false;
  return true;
}

/* MAKO's official assets of version `v`: the Arch package, or the per-user archive */
inline std::function<bool(const std::string &)> makoAssetPick(const std::string &kind, const std::string &v) {
  if (kind == "official-pkg")
    return [v](const std::string &n) {
      const std::string end = "-x86_64.pkg.tar.zst";
      return n.rfind("mako-renderer-bin-" + v + "-", 0) == 0 && n.size() > end.size() && n.compare(n.size() - end.size(), end.size(), end) == 0;
    };
  return [v](const std::string &n) { return n == "MAKO-Renderer-v" + v + "-linux.tar.xz"; };
}
/* MAKO's official release `v` for `kind`, fetched and checked into `dir`; for the per-user archive, unpacked there too and its
   installer's folder in `ready` */
inline bool fetchMako(const std::string &repo, const std::string &tagPrefix, const std::string &kind, const std::string &v, const std::string &dir,
                      std::string *ready, std::string *err) {
  Release r;
  if (!releaseAsset(repo, tagPrefix + v, makoAssetPick(kind, v), &r, err)) return false;
  std::string file;
  if (!fetchChecked(r, dir, &file, err)) return false;
  if (kind == "official-pkg") return *ready = file, true;
  const std::string x = dir + "/unpacked";
  if (!unpackSafe(file, x, err)) return false;
  std::error_code ec;
  std::filesystem::remove(file, ec);
  std::string t;
  if (!plugins::readText(x + "/MAKO-Renderer-version.txt", &t) || plugins::trim(t) != v || ::access((x + "/Install MAKO Renderer").c_str(), R_OK) != 0)
    return *err = r.asset + " is not MAKO Renderer " + v, false;
  return *ready = x, true;
}
/* runs MAKO's own installer from an unpacked official archive, without its questions and without opening its window after */
inline int runMakoInstaller(const std::string &unpacked) {
  const std::string cmd = "MAKO_INSTALLER_ASSUME_YES=1 MAKO_INSTALLER_NO_LAUNCH=1 bash " + quote(unpacked + "/Install MAKO Renderer") + " --install";
  std::printf("[plugins] mako: %s\n", cmd.c_str());
  std::fflush(stdout);
  const int status = std::system(cmd.c_str());
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}
inline int runPacmanU(const std::string &file) {
  if (runnable("pkexec").empty()) return 1;
  const std::string cmd = "pkexec pacman -U --noconfirm " + quote(file);
  std::printf("[plugins] mako: %s\n", cmd.c_str());
  std::fflush(stdout);
  const int status = std::system(cmd.c_str());
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}
/* keeps the version being replaced (its official release, fetched and checked) for «Volver a la anterior»; false when it could
   not be fetched (the update still goes on, without a way back) */
inline bool keepPreviousMako(const std::string &repo, const std::string &tagPrefix, const std::string &kind, const std::string &v, std::string *err) {
  if (previousToolVersion("mako") == v && previousToolKind("mako") == kind) return true;
  const std::string prev = previousDir("mako"), fresh = prev + ".new";
  std::error_code ec;
  std::filesystem::remove_all(fresh, ec);
  std::string ready;
  if (!fetchMako(repo, tagPrefix, kind, v, fresh, &ready, err)) return std::filesystem::remove_all(fresh, ec), false;
  {
    std::ofstream f(fresh + "/kept.conf");
    f << "# SpatialHub: MAKO Renderer's previous version, its official release (plugin_updates.h)\nversion = " << v << "\nkind = " << kind
      << "\nready = " << std::filesystem::path(ready).filename().string() << "\n";
  }
  std::filesystem::remove_all(prev, ec);
  std::filesystem::rename(fresh, prev, ec);
  return !ec;
}

/* ---- the AUR helper in a terminal window */
/* the terminal to open, and how it is told to run a program: its argv up to the program. The desktop's own first (Konsole on
   KDE), then the usual ones; SPATIALHUB_TERMINAL names one (tests) */
inline std::vector<std::string> terminalPrefix() {
  struct T {
    const char *name;
    std::vector<std::string> args;
  };
  static const std::vector<T> known = {
      {"konsole", {"-e"}}, {"ptyxis", {"--"}}, {"kgx", {"--"}}, {"gnome-terminal", {"--"}}, {"xfce4-terminal", {"-x"}},
      {"mate-terminal", {"-x"}}, {"qterminal", {"-e"}}, {"lxterminal", {"-e"}}, {"kitty", {}}, {"alacritty", {"-e"}},
      {"foot", {}}, {"wezterm", {"start", "--"}}, {"xterm", {"-e"}}, {"x-terminal-emulator", {"-e"}}};
  std::vector<std::string> order;
  /* SPATIALHUB_TERMINAL (a name or a path): that one and no other */
  if (const std::string want = plugins::envOr("SPATIALHUB_TERMINAL", ""); !want.empty()) {
    const std::string path = runnable(want);
    if (path.empty()) return {};
    std::vector<std::string> argv = {path};
    const std::string base = std::filesystem::path(want).filename().string();
    bool knownOne = false;
    for (const T &t : known)
      if (base == t.name) argv.insert(argv.end(), t.args.begin(), t.args.end()), knownOne = true;
    if (!knownOne) argv.push_back("-e");
    return argv;
  }
  std::string desk = plugins::envOr("XDG_CURRENT_DESKTOP", "");
  for (char &c : desk) c = (char)std::toupper((unsigned char)c);
  if (desk.find("KDE") != std::string::npos) order.push_back("konsole");
  if (desk.find("GNOME") != std::string::npos) order.insert(order.end(), {"ptyxis", "kgx", "gnome-terminal"});
  if (desk.find("XFCE") != std::string::npos) order.push_back("xfce4-terminal");
  if (desk.find("MATE") != std::string::npos) order.push_back("mate-terminal");
  if (desk.find("LXQT") != std::string::npos) order.push_back("qterminal");
  if (desk.find("CINNAMON") != std::string::npos) order.push_back("gnome-terminal");
  for (const T &t : known) order.push_back(t.name);
  for (const std::string &name : order) {
    if (pathOf(name).empty()) continue;
    const std::string path = runnable(name);
    if (path.empty()) return {};   /* refused by the tests' guard: none at all */
    std::vector<std::string> argv = {path};
    for (const T &t : known)
      if (name == t.name) argv.insert(argv.end(), t.args.begin(), t.args.end());
    return argv;
  }
  return {};
}
/* the AUR helper's command for package `name`, and its 32-bit companion when that is installed too */
inline std::string aurUpdateCommand(const std::string &name) {
  std::string cmd = aurCommand(name), out;
  if (!cmd.empty() && !pathOf("pacman").empty() && capture("pacman -Qq -- " + quote("lib32-" + name), &out) == 0) cmd += " lib32-" + name;
  return cmd;
}
struct TerminalTexts {
  std::string title;   /* the first line in the window */
  std::string close;   /* after the command: press Enter to close */
  std::string windowTitle;   /* (3.0.34) the window's own title, set by the script: how the window is found to be brought to the front */
};
/* (3.0.34) Rodolfo: «al dar Actualizar se dé foco a la terminal de atrás». The terminal opened for an AUR helper came up BEHIND the
   panel. The one that knows the compositor (main.cpp, with wm.h) sets this: it is called about twice a second while the window is
   awaited, with the window's title, and says true once the window was found and activated (or when there is nothing to do), so it
   is not called again. Unset (tests, a build without the window manager): the window is left where the desktop puts it */
inline std::function<bool(const std::string &windowTitle)> &terminalRaiser() {
  static std::function<bool(const std::string &)> raiser;
  return raiser;
}
/* runs `command` in a terminal window and waits for it: its exit status, -2 when the window was closed before it ended, -3 when no
   terminal could be opened */
inline int runInTerminal(const std::string &id, const std::string &command, const TerminalTexts &tx) {
  const std::vector<std::string> term = terminalPrefix();
  if (term.empty()) return -3;
  const std::string dir = plugins::stateDir(id) + "/terminal";
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  std::filesystem::create_directories(dir, ec);
  const std::string pidFile = dir + "/pid", result = dir + "/result", script = dir + "/run.sh";
  {
    std::ofstream f(script);
    /* Ctrl+C stops the helper, not this script (it says how it ended and waits for Enter); Ctrl+C at the end closes it cleanly.
       Killed by a signal, Konsole said «Program 'sh' crashed» */
    f << "#!/bin/sh\n# SpatialHub: an update the user answers in this window (plugin_updates.h runInTerminal)\n"
      << "trap 'echo' INT\n"
      << "echo $$ > " << quote(pidFile) << "\n";
    if (!tx.windowTitle.empty()) f << "printf '\\033]0;%s\\007' " << quote(tx.windowTitle) << "\n";
    f << "printf '%s\\n\\n$ %s\\n\\n' " << quote(tx.title) << " " << quote(command) << "\n"
      << "( " << command << " )\nrc=$?\n"
      << "echo \"$rc\" > " << quote(result + ".tmp") << " && mv " << quote(result + ".tmp") << " " << quote(result) << "\n"
      << "trap 'exit 0' INT\n"
      << "printf '\\n%s ' " << quote(tx.close) << "\nread -r _ || true\nexit 0\n";
  }
  std::vector<std::string> argv = term;
  argv.insert(argv.end(), {"sh", script});
  std::printf("[plugins] %s: in a terminal window (%s): %s\n", id.c_str(), argv[0].c_str(), command.c_str());
  std::fflush(stdout);
  const pid_t p = ::fork();
  if (p < 0) return -3;
  if (p == 0) {
    ::setsid();
    const int null = ::open("/dev/null", O_RDWR);
    if (null >= 0) ::dup2(null, 0), ::dup2(null, 1), ::dup2(null, 2);
    for (int fd = 3; fd < 256; fd++) ::close(fd);
    std::vector<char *> a;
    for (const std::string &s : argv) a.push_back(const_cast<char *>(s.c_str()));
    a.push_back(nullptr);
    ::execv(a[0], a.data());
    ::_exit(127);
  }
  const auto start = std::chrono::steady_clock::now();
  bool termGone = false, raised = !terminalRaiser() || tx.windowTitle.empty();
  int termStatus = 0;
  auto lastTry = start - std::chrono::seconds(1);
  for (;;) {
    std::string t;
    /* the window comes up behind the panel: found by its title, activated and kept above, for up to 30 s */
    if (!raised && std::chrono::steady_clock::now() - lastTry >= std::chrono::milliseconds(500)) {
      lastTry = std::chrono::steady_clock::now();
      raised = terminalRaiser()(tx.windowTitle) || lastTry - start > std::chrono::seconds(30);
    }
    if (plugins::readText(result, &t)) return std::atoi(plugins::trim(t).c_str());
    if (!termGone && ::waitpid(p, &termStatus, WNOHANG) == p) termGone = true;
    if (plugins::readText(pidFile, &t)) {
      const long pid = std::atol(t.c_str());
      if (pid > 0 && ::kill((pid_t)pid, 0) != 0 && !plugins::readText(result, &t)) return -2;
    } else if (std::chrono::steady_clock::now() - start > std::chrono::seconds(30) ||
               (termGone && WIFEXITED(termStatus) && WEXITSTATUS(termStatus) == 127)) {
      return -3;   /* the window never ran the command */
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
  }
}

/* ---- the whole «Actualizar» */
struct ToolTexts {
  TerminalTexts terminal;
};
/* updates the tool of `it` (its state `st`, from a look that said «newer») the way it was installed. Returns 0 updated, 4 nothing
   SpatialHub can run (MAKO Decky's, or the AUR without a helper), 5 the repositories do not have it, 6 no pkexec, 7 cancelled
   (password not given, the terminal's command stopped or its window closed), 8 no terminal to open, 1 failed. What became of it
   is in update.conf's `result` */
inline int updateTool(const plugins::Item &it, const Source &src, const std::string &distro, const ToolTexts &tx, long now, State *st) {
  const std::string id = it.entry.id;
  const std::string kind = toolKind(*st);
  const std::string from = st->installed;
  auto done = [&](const char *result, const std::string &detail, int rc) {
    st->result = result, st->resultDetail = detail, st->resultAt = now ? now : (long)::time(nullptr);
    st->jobPid = 0, st->jobStep.clear(), st->inUse.clear(), st->inUseKind.clear(), st->pending = false;
    writeState(id, *st);
    return rc;
  };
  auto step = [&](const char *what) {
    st->jobPid = (long)::getpid(), st->jobStep = what;
    writeState(id, *st);
  };
  auto readBack = [&](const char *how) {
    const Found f = installedVersionOf(it.entry);
    if (!f.version.empty()) st->installed = f.version, st->via = f.via;
    if (!st->latest.empty() && versioncmp::newer(st->latest, st->installed))
      return done("failed", std::string(how) + " ended, but " + (st->installed.empty() ? std::string("no version") : st->installed) + " is installed", 1);
    st->status = "applied", st->applied = st->installed, st->appliedFrom = from, st->appliedAt = now ? now : (long)::time(nullptr);
    return done("ok", std::string(), 0);
  };
  if (kind == "decky") return done("decky", "installed by MAKO Decky, which updates it", 4);
  if (kind.empty()) return done("failed", "it was not installed in a way SpatialHub can update", 1);
  if (kind == "aur" && aurCommand(st->via.substr(8)).empty()) return done("foreign", "no AUR helper (paru, yay…) is installed", 4);
  if ((kind == "official-pkg" || kind == "repo") && pathOf("pkexec").empty()) return done("no-pkexec", "pkexec is not installed", 6);
  if (kind == "aur" && terminalPrefix().empty()) return done("no-terminal", "no terminal program to open", 8);
  /* a game holding its layer: wait for it («Se actualizará al cerrar el juego»; «Cerrar y aplicar» closes it) */
  if (const std::string needle = toolLayerNeedle(id); !needle.empty()) {
    for (auto users = processesMapping(needle); !users.empty(); users = processesMapping(needle)) {
      if (st->jobStep != "waiting-game" || st->inUse != users.front().second) {
        st->inUse = users.front().second, st->inUseKind = "game", st->pending = true;
        step("waiting-game");
        std::printf("[plugins] %s: %s uses it: it is updated when it closes\n", id.c_str(), users.front().second.c_str());
        std::fflush(stdout);
      }
      std::this_thread::sleep_for(std::chrono::seconds(2));
    }
    st->inUse.clear(), st->inUseKind.clear();
  }
  if (kind == "flatpak") {
    const std::string fp = runnable("flatpak");
    if (fp.empty()) return done("failed", "flatpak is not available", 1);
    step("install");
    const std::string cmd = quote(fp) + " update -y " + quote(st->via.substr(8));
    std::printf("[plugins] %s: %s\n", id.c_str(), cmd.c_str());
    std::fflush(stdout);
    const int status = std::system(cmd.c_str());
    const int rc = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    if (rc != 0) return done("failed", "flatpak ended with " + std::to_string(rc), 1);
    return readBack("flatpak");
  }
  if (kind == "repo") {
    st->jobPid = (long)::getpid(), st->jobStep = "install";
    const int rc = upgradePackage(it, distro, now ? now : (long)::time(nullptr), st);
    st->jobPid = 0, st->jobStep.clear(), st->pending = false;
    writeState(id, *st);
    return rc;
  }
  if (kind == "aur") {
    step("terminal");
    const int rc = runInTerminal(id, aurUpdateCommand(st->via.substr(8)), tx.terminal);
    if (rc == -3) return done("no-terminal", "no terminal window could be opened", 8);
    if (rc == -2) return done("cancelled", "the terminal window was closed before the helper ended", 7);
    if (rc != 0) return done("cancelled", "the AUR helper ended with " + std::to_string(rc), 7);
    return readBack("the AUR helper");
  }
  /* MAKO's official release: the Arch package, or the per-user archive */
  if (st->latest.empty()) return done("failed", "no newer version is known", 1);
  std::string err, ready;
  step("download");
  if (!from.empty() && !keepPreviousMako(src.repo, src.tagPrefix, kind, from, &err)) {
    std::printf("[plugins] %s: the version %s could not be kept for going back: %s\n", id.c_str(), from.c_str(), err.c_str());
    std::fflush(stdout);
  }
  const std::string cache = cacheDir(id);
  std::error_code ec;
  std::filesystem::remove_all(cache, ec);
  if (!fetchMako(src.repo, src.tagPrefix, kind, st->latest, cache, &ready, &err))
    return done(err.find("SHA-256") != std::string::npos ? "bad-checksum" : "failed", err, 1);
  step("install");
  const int rc = kind == "official-pkg" ? runPacmanU(ready) : runMakoInstaller(ready);
  std::filesystem::remove_all(cache, ec);
  if (kind == "official-pkg" && (rc == 126 || rc == 127)) return done("cancelled", "pkexec: the password was not given (" + std::to_string(rc) + ")", 7);
  if (rc != 0) return done("failed", (kind == "official-pkg" ? "pacman" : "MAKO's installer") + std::string(" ended with ") + std::to_string(rc), 1);
  return readBack(kind == "official-pkg" ? "pacman" : "MAKO's installer");
}
/* «Volver a la anterior» of a tool: the kept official release installed again; the version gone back from is noted */
inline int rollbackTool(const plugins::Item &it, long now, State *st, std::string *to) {
  const std::string id = it.entry.id, prev = previousDir(id), v = previousToolVersion(id), kind = previousToolKind(id);
  std::string t, ready;
  if (v.empty() || !plugins::readText(previousToolFile(id), &t)) return 1;
  const size_t at = t.find("ready = ");
  if (at != std::string::npos) ready = prev + "/" + plugins::trim(t.substr(at + 8, t.find('\n', at) - at - 8));
  if (const std::string needle = toolLayerNeedle(id); !needle.empty() && !processesMapping(needle).empty()) return 3;
  const int rc = kind == "official-pkg" ? runPacmanU(ready) : kind == "standalone" ? runMakoInstaller(ready) : 1;
  if (rc != 0) return kind == "official-pkg" && (rc == 126 || rc == 127) ? 7 : 1;
  const std::string from = st->installed;
  const Found f = installedVersionOf(it.entry);
  *to = f.version.empty() ? v : f.version;
  st->installed = *to, st->skip = from, st->resultAt = now ? now : (long)::time(nullptr), st->result = "rolled-back";
  st->status = !st->latest.empty() && versioncmp::newer(st->latest, *to) ? "newer" : "current";
  writeState(id, *st);
  return 0;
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

/* ---------------------------------------------------------------- removing a tool, only the ways SpatialHub can really do
   (3.0.34) Rodolfo: «si les vas a decir que no puedes, no lo ofrezcas». For a tool SpatialHub only detects, «Quitar» exists when:
     - its Flatpak is installed: `flatpak uninstall -y ID`;
     - a distribution package owns its file: pkexec and the package manager, unattended (polkit asks for the password in its window;
       an AUR package is removed the same way, pacman owns it);
     - it has its own uninstaller (Entry::ownUninstaller) and that file is there.
   Otherwise `how` is Not with no hint: the panel shows the developer's link, or nothing. Ours go as plugins::removal says */
inline plugins::Removal removalOf(const plugins::Item &it, const std::string &distro) {
  plugins::Removal r = plugins::removal(it, distro);
  if (it.state == plugins::State::InstalledSystem) {   /* ours, from a package: pkexec and the package manager, unattended; unknown manager: nothing to offer */
    const std::string pkg = it.entry.package.empty() ? "spatialhub-" + it.entry.id : it.entry.package;
    r.command = plugins::packageRemoveCommand(distro, quote(pkg), true);
    r.how = r.command.empty() ? plugins::RemoveHow::Not : plugins::RemoveHow::PackageManager, r.hint.clear();
    return r;
  }
  if (it.state != plugins::State::Detected) return r;
  r.how = plugins::RemoveHow::Not, r.hint.clear(), r.command.clear();
  const plugins::Entry &e = it.entry;
  if (!e.flatpakId.empty() && !flatpakVersion(e.flatpakId).empty()) {
    r.how = plugins::RemoveHow::Command, r.command = quote(flatpakProgram()) + " uninstall -y " + quote(e.flatpakId);
    return r;
  }
  for (const std::string &file : detectedFiles(e)) {
    std::string name, version;
    if (::access(file.c_str(), F_OK) != 0 || !packageOwner(file, &name, &version)) continue;
    if (const std::string cmd = plugins::packageRemoveCommand(distro, quote(name), true); !cmd.empty())
      r.how = plugins::RemoveHow::PackageManager, r.command = cmd;
    return r;
  }
  if (!e.ownUninstaller.empty()) {
    const size_t space = e.ownUninstaller.find(' ');
    const std::string program = e.ownUninstaller.substr(0, space);
    const std::string path = program.front() == '/' ? program : plugins::home() + "/" + program;
    if (::access(path.c_str(), X_OK) == 0)
      r.how = plugins::RemoveHow::Command, r.command = quote(path) + (space == std::string::npos ? std::string() : e.ownUninstaller.substr(space));
  }
  return r;
}
/* (3.0.56) removalOf with only the answers already kept (keptOnly); `missed` true when one was not there or was old */
inline plugins::Removal removalKept(const plugins::Item &it, const std::string &distro, bool *missed) {
  keptOnly = true, keptMissed = false;
  plugins::Removal r = removalOf(it, distro);
  if (missed) *missed = *missed || keptMissed;
  keptOnly = keptMissed = false;
  return r;
}
/* and the asking it left, on a thread of its own (one at a time): removalsWarmed() is true once, when it has finished */
inline std::atomic<bool> &removalsBusy() {
  static std::atomic<bool> b{false};
  return b;
}
inline std::atomic<bool> &removalsDone() {
  static std::atomic<bool> d{false};
  return d;
}
inline void removalsWarm(std::vector<plugins::Item> items, std::string distro) {
  if (items.empty() || removalsBusy().exchange(true)) return;
  std::thread([items = std::move(items), distro = std::move(distro)] {
    for (const plugins::Item &it : items) removalOf(it, distro);
    removalsDone() = true;
    removalsBusy() = false;
  }).detach();
}
inline bool removalsWarmed() { return removalsDone().exchange(false); }
/* runs a PackageManager or Command removal and waits: 0 removed, 7 the password was not given, 126 refused by the tests' guard, 1 failed */
inline int runRemoval(const plugins::Removal &r) {
  if (r.command.empty() || (r.how != plugins::RemoveHow::PackageManager && r.how != plugins::RemoveHow::Command)) return 1;
  const std::string first = r.command[0] == '\'' ? r.command.substr(1, r.command.find('\'', 1) - 1) : r.command.substr(0, r.command.find(' '));
  if (runnable(first).empty()) return 126;
  std::printf("[plugins] remove: %s\n", r.command.c_str());
  std::fflush(stdout);
  const int status = std::system(r.command.c_str());
  const int rc = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
  return rc == 0 ? 0 : rc == 126 || rc == 127 ? 7 : 1;
}

}  // namespace pluginupdates
