/* screensavers.cpp — what of the screen savers touches the system: what is chosen, the drawings there are, and bringing the others (screensavers.h) */
#include "../screensavers.h"
#include "../meshes.h"
#include "../sha256.h"

#include "../util.h"
#include "../wallpaper.h"
#include "ball_spv.h"
#include "bubbles_spv.h"
#include "lights_spv.h"
#include "recorded_spv.h"
#include "snow_spv.h"
#include "stars_spv.h"

#include <cctype>
#include <chrono>
#include <set>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <spawn.h>
#include <sstream>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

extern char **environ;

namespace screensavers {
namespace fs = std::filesystem;
namespace {
std::string folderOf(int abi) {
  const std::string x = envText("XDG_DATA_HOME");
  return (!x.empty() ? x : envText("HOME") + "/.local/share") + "/odysseyvk/screensavers/" + std::to_string(abi);
}
std::string folder() { return folderOf(kAbi); }
std::string fileOf(const std::string &id) { return folder() + "/" + id + ".spv"; }
std::string solidsOf(const std::string &id) { return folder() + "/" + id + ".mesh"; }
bool hasSolids(const std::string &id) { return isSolid(folkOf(id)); }
struct Inside {
  const char *id;
  const unsigned char *bytes;
  unsigned n;
};
const Inside kInside[] = {{"bubbles", bubblesSpv, bubblesSpv_len}, {"snow", snowSpv, snowSpv_len}, {"stars", starsSpv, starsSpv_len},
                          {"lights", lightsSpv, lightsSpv_len},    {"ball", ballSpv, ballSpv_len}, {kX, recordedSpv, recordedSpv_len}};
bool get(const std::string &url, const std::string &to) {
  std::vector<std::string> a = {"curl", "-fsSL", "--proto", "=https,file", "--max-time", "60", "--max-filesize", "8000000",   /* (2.3) a .mesh can reach some 7.8 MB (meshes.h); 600 KB cut the knots and the superquadrics */ "-o", to, "--", url};
  std::vector<char *> v;
  for (std::string &s : a) v.push_back(s.data());
  v.push_back(nullptr);
  posix_spawn_file_actions_t fa;
  posix_spawn_file_actions_init(&fa);
  for (int f = 0; f < 3; f++) posix_spawn_file_actions_addopen(&fa, f, "/dev/null", O_RDWR, 0);
  pid_t p = 0;
  const int r = posix_spawnp(&p, "curl", &fa, nullptr, v.data(), environ);
  posix_spawn_file_actions_destroy(&fa);
  int st = 0;
  return r == 0 && ::waitpid(p, &st, 0) == p && WIFEXITED(st) && WEXITSTATUS(st) == 0;
}
std::mutex g_lock;
std::string g_now, g_failed;   /* the one being brought; why the last one did not come */
}  // namespace

/* (2.8.0) where the scenes come from. The scenes are content of their own (the plugins repository's backgrounds/scenes, the same layout:
   <abi>/index and <abi>/<name>.spv|.mesh), so the address is not fixed in the code: SPATIALHUB_SCENES_URL (or the older
   ODYSSEYVK_SCREENSAVERS_RAW, tests) names the folder of this ABI outright; else `scenes_url` in
   ~/.config/spatialhub/plugins/backgrounds.conf names the folder that holds the ABI folders; else the build's
   (CMake SPATIALHUB_SCENES_URL), which is (2.8.2) the plugins repository's backgrounds/scenes on its main branch */
#ifndef SPATIALHUB_SCENES_URL
#define SPATIALHUB_SCENES_URL "https://raw.githubusercontent.com/the-cave-dweller/spatialhub-plugins/main/backgrounds/scenes/"
#endif
std::string base() {
  for (const char *var : {"SPATIALHUB_SCENES_URL", "ODYSSEYVK_SCREENSAVERS_RAW"})
    if (const std::string t = envText(var); !t.empty()) return t.back() == '/' ? t : t + "/";
  std::string root = SPATIALHUB_SCENES_URL;
  if (std::ifstream f(rutaConfigOdyssey("plugins/backgrounds.conf")); f)
    for (std::string line; std::getline(f, line);) {
      const size_t eq = line.find('=');
      if (eq == std::string::npos) continue;
      std::string k = line.substr(0, eq), v = line.substr(eq + 1);
      k.erase(0, k.find_first_not_of(" \t")), k.erase(k.find_last_not_of(" \t") + 1);
      v.erase(0, v.find_first_not_of(" \t")), v.erase(v.find_last_not_of(" \t\r") + 1);
      if (k == "scenes_url" && v.rfind("https://", 0) == 0) root = v;
    }
  if (root.back() != '/') root += '/';
  return root + std::to_string(kAbi) + "/";
}

std::string keptFile() { return rutaConfigOdyssey("screensaver"); }

/* ---- (2.0) KDE's lock and screen, connected to the screen savers (screensavers.h) ---- */
namespace {
std::string movedPath() { return rutaEstadoOdyssey("kde-idle"); }   /* what was moved: «what original written», one per line */
std::string configHome() { return !envText("XDG_CONFIG_HOME").empty() ? envText("XDG_CONFIG_HOME") : envText("HOME") + "/.config"; }
std::string numberText(double v) {
  char b[32];
  std::snprintf(b, sizeof b, "%g", v);
  return b;
}
bool quietly(const std::string &order) { return std::system((order + " >/dev/null 2>&1").c_str()) == 0; }
/* with KDE's own tool; and KDE told to read it again, as its settings do */
bool writeKde(const std::string &what, bool on, double minutes, std::string *err) {
  const bool lock = what == "lock";
  const std::string file = lock ? "kscreenlockerrc --group Daemon" : "powerdevilrc --group AC --group Display";
  const std::string flag = lock ? "Autolock" : what == "dim" ? "DimDisplayWhenIdle" : "TurnOffDisplayWhenIdle";
  const std::string key = lock ? "Timeout" : what == "dim" ? "DimDisplayIdleTimeoutSec" : "TurnOffDisplayIdleTimeoutSec";
  bool good = quietly("kwriteconfig6 --file " + file + " --key " + flag + " --type bool " + (on ? "true" : "false"));
  if (on) good = good && quietly("kwriteconfig6 --file " + file + " --key " + key + " " + numberText(lock ? minutes : std::lround(minutes * 60.0)));
  if (!good) {
    if (err) *err = "kwriteconfig6 could not write it";
    return false;
  }
  if (lock) quietly("dbus-send --session --type=method_call --dest=org.freedesktop.ScreenSaver /ScreenSaver org.kde.screensaver.configure");
  else {
    quietly("dbus-send --session --type=method_call --dest=org.kde.Solid.PowerManagement /org/kde/Solid/PowerManagement org.kde.Solid.PowerManagement.reparseConfiguration");
    quietly("dbus-send --session --type=method_call --dest=org.kde.Solid.PowerManagement /org/kde/Solid/PowerManagement org.kde.Solid.PowerManagement.refreshStatus");
  }
  std::printf("[screensaver] KDE: %s %s\n", what.c_str(), on ? (numberText(minutes) + " min").c_str() : "never");
  std::fflush(stdout);
  return true;
}
struct Moved {
  double original = 0.0, written = 0.0;
};
std::map<std::string, Moved> moved() {
  std::map<std::string, Moved> out;
  std::stringstream f(readFileText(movedPath()));
  std::string what;
  Moved m;
  while (f >> what >> m.original >> m.written) out[what] = m;
  return out;
}
void keepMoved(const std::map<std::string, Moved> &all) {
  std::error_code ec;
  if (all.empty()) {
    fs::remove(movedPath(), ec);
    return;
  }
  std::ofstream f(movedPath(), std::ios::trunc);
  for (const auto &[what, m] : all) f << what << " " << numberText(m.original) << " " << numberText(m.written) << "\n";
}
}  // namespace

KdeIdle kdeIdle() {
  /* read again only when one of its four files changed: the panel asks for it each time it fills its rows */
  static std::mutex m;
  static std::string stamp;
  static KdeIdle last;
  const std::string files[4] = {"/etc/xdg/kscreenlockerrc", "/etc/xdg/powerdevilrc", configHome() + "/kscreenlockerrc", configHome() + "/powerdevilrc"};
  std::string now;
  for (const std::string &f : files) {
    struct stat st {};
    now += ::stat(f.c_str(), &st) == 0 ? std::to_string(st.st_mtim.tv_sec) + "." + std::to_string(st.st_mtim.tv_nsec) + "/" + std::to_string(st.st_size) + ";" : "-;";
  }
  std::lock_guard<std::mutex> g(m);
  if (now != stamp) {
    stamp = now;
    last = parseKdeIdle(readFileText(files[2]), readFileText(files[3]), parseKdeIdle(readFileText(files[0]), readFileText(files[1]), KdeIdle{}));
  }
  return last;
}

bool syncKdeIdle(int first, std::string *err) {
  static const bool kde = [] {   /* looked for once, in the PATH, without a shell */
    const char *path = std::getenv("PATH");
    std::stringstream dirs(path ? path : "/usr/bin");
    for (std::string d; std::getline(dirs, d, ':');)
      if (!d.empty() && ::access((d + "/kwriteconfig6").c_str(), X_OK) == 0) return true;
    return false;
  }();
  if (!kde) {   /* not KDE's: nothing of it to move */
    if (err) *err = "kwriteconfig6 is not there";
    return false;
  }
  const KdeIdle k = kdeIdle();
  std::map<std::string, Moved> was = moved();
  for (auto it = was.begin(); it != was.end();)   /* changed in KDE since: someone chose it there, it is theirs */
    it = sameMinutes(idleValue(k, it->first), it->second.written) ? std::next(it) : was.erase(it);
  bool good = true;
  std::map<std::string, bool> fixed;
  for (const IdleFix &f : idleFixes(k, first)) {
    fixed[f.what] = true;
    if (!was.count(f.what)) was[f.what] = {idleValue(k, f.what), f.minutes};
    was[f.what].written = f.minutes;
    good = writeKde(f.what, true, f.minutes, err) && good;
  }
  for (auto it = was.begin(); it != was.end();) {   /* no longer needed: back, if it no longer comes before a screen saver */
    if (!fixed.count(it->first) && (first <= 0 || it->second.original > first)) {
      good = writeKde(it->first, true, it->second.original, err) && good;
      it = was.erase(it);
    } else {
      ++it;
    }
  }
  keepMoved(was);
  return good;
}

bool setKdeIdle(const std::string &what, int minutes, int first, std::string *err) {
  if (what != "lock" && what != "off") return false;
  if (!writeKde(what, minutes > 0, (double)minutes, err)) return false;
  std::map<std::string, Moved> was = moved();
  was.erase(what);   /* chosen: it is not moved back */
  keepMoved(was);
  return syncKdeIdle(first, err);
}

void giveKdeIdleBack() { syncKdeIdle(0, nullptr); }
std::map<std::string, Choice> savedChoices() { return parse(readFileText(keptFile())); }
Choice of(const std::string &key) {
  const auto kept = savedChoices();
  const auto it = kept.find(key);
  return it == kept.end() ? Choice{} : it->second;
}
bool choose(const std::string &key, const Choice &c, std::string *err) {
  auto kept = savedChoices();
  kept[key] = c;
  std::string text;
  for (const auto &[k, v] : kept) text += lineOf(k, v) + "\n";
  const std::string to = keptFile(), part = to + ".part";
  std::error_code ec;
  fs::create_directories(fs::path(to).parent_path(), ec);
  {
    std::ofstream f(part, std::ios::trunc);
    f << text;
    if (!f.flush()) {
      if (err) *err = std::strerror(errno);
      return false;
    }
  }
  if (::rename(part.c_str(), to.c_str()) == 0) return true;
  if (err) *err = std::strerror(errno);
  return false;
}

bool here(const std::string &id) {
  for (const Inside &i : kInside)
    if (id == i.id) return true;
  return find(id) && fs::exists(fileOf(id)) && (!hasSolids(id) || fs::exists(solidsOf(id)));
}
bool drawing(const std::string &id, std::vector<uint32_t> &words, std::string *err) {
  std::string bytes;
  for (const Inside &i : kInside)
    if (id == i.id) bytes.assign((const char *)i.bytes, i.n);
  if (bytes.empty() && find(id)) bytes = readFileText(fileOf(id));
  if (!isDrawing(bytes)) {
    if (err) *err = id + " is not downloaded";
    return false;
  }
  words.resize(bytes.size() / 4);
  std::memcpy(words.data(), bytes.data(), bytes.size());
  return true;
}

std::string solids(const std::string &id) { return find(id) && hasSolids(id) ? readFileText(solidsOf(id)) : std::string(); }

bool canFetch() {
  static const bool there = !findInPath("curl").empty();
  return there;
}
std::string fetching() {
  std::lock_guard<std::mutex> g(g_lock);
  return g_now;
}
std::string failed() {
  std::lock_guard<std::mutex> g(g_lock);
  return g_failed;
}
namespace {
std::mutex g_newLock;
std::set<std::string> g_changed;   /* under g_newLock */
bool g_looking = false;
double g_lookedAt = -1e9;
double secondsNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
}  // namespace
void lookForNew() {
  keepUpToDate();   /* (2.6.29) once, also from the panel */
  {
    std::lock_guard<std::mutex> g(g_newLock);
    if (g_looking || secondsNow() - g_lookedAt < 6 * 3600.0 || !canFetch() || !fs::is_directory(folder())) return;
    g_looking = true, g_lookedAt = secondsNow();
  }
  std::thread([] {
    const std::string index = folder() + "/.index-new";
    std::set<std::string> now;
    const bool got = get(base() + "index", index) && interfaceOf(readFileText(index)) == kAbi;   /* (2.6.29) not a list for another interface */
    if (got)
      now = changedOf(readIndex(readFileText(index)), [](const std::string &name) {
        const std::string path = folder() + "/" + name;
        return fs::exists(path) ? sha256Hex(readFileText(path)) : std::string();
      });
    ::unlink(index.c_str());
    if (!now.empty()) {
      std::string list;
      for (const std::string &id : now) list += " " + id;
      std::printf("[screensaver] GitHub has new versions of:%s\n", list.c_str()), std::fflush(stdout);
    }
    std::lock_guard<std::mutex> g(g_newLock);
    if (got) g_changed = now;
    g_looking = false;
  }).detach();
}
bool changed(const std::string &id) {
  std::lock_guard<std::mutex> g(g_newLock);
  return g_changed.count(id) != 0;
}
namespace {
/* (2.6.29) GitHub's list, if it is for this interface; `why` empty if it came */
std::vector<Entry> fetchIndex(const std::string &to, std::string &why) {
  std::vector<Entry> list;
  if (!get(base() + "index", to)) why = "there is no connection, or it is not there";
  else if (const std::string text = readFileText(to); interfaceOf(text) != kAbi)
    why = "GitHub's list is for interface " + std::to_string(interfaceOf(text)) + ", and this program takes " + std::to_string(kAbi);
  else list = readIndex(text);
  ::unlink(to.c_str());
  return list;
}
/* one, by GitHub's list, into its folder: its drawing and its solids, each checked against the list before it takes the place of the one
   there. `tag` names its partial files, so that two bringing at once do not mix them; "" if it came */
std::string bring(const std::string &id, const std::vector<Entry> &list, const std::string &tag) {
  std::error_code ec;
  fs::create_directories(folder(), ec);
  const std::string part = folder() + "/." + tag + id + ".part";
  std::string why;
  std::vector<std::pair<std::string, std::string>> files = {{id, ".spv"}};   /* its name in the list, and its ending */
  if (hasSolids(id)) files.push_back({id + ".mesh", ""});
  for (const auto &[name, ending] : files) {
    Entry e;
    for (const Entry &x : list)
      if (x.name == name) e = x;
    if (e.name.empty()) why = "it is not in the list";
    else if (!get(base() + name + ending, part)) why = "it did not come whole";
    if (!why.empty()) break;
    const std::string bytes = readFileText(part);
    meshes::File m;
    if (bytes.size() != e.bytes || sha256Hex(bytes) != e.sha || !(ending.empty() ? meshes::read(bytes, m) : isDrawing(bytes))) why = "it is not what the list says";
    else if (::rename(part.c_str(), (folder() + "/" + name + ending).c_str()) != 0) why = std::strerror(errno);
    if (!why.empty()) break;
  }
  ::unlink(part.c_str());
  return why;
}
/* (2.6.29) its copies for an older interface, once it is here for this one (or taken away) */
bool dropStale(const std::string &id) {
  bool had = false;
  std::error_code ec;
  for (int abi = 1; abi < kAbi; abi++) {
    had = fs::remove(folderOf(abi) + "/" + id + ".spv", ec) || had;
    fs::remove(folderOf(abi) + "/" + id + ".mesh", ec);
    fs::remove(folderOf(abi), ec);   /* only if nothing is left in it */
  }
  return had;
}
}  // namespace
bool stale(const std::string &id) {
  const One *o = find(id);
  if (!o || o->elegant || here(id)) return false;
  for (int abi = 1; abi < kAbi; abi++)
    if (fs::exists(folderOf(abi) + "/" + id + ".spv")) return true;
  return false;
}
bool fetch(const std::string &id, std::string *err) {
  const One *o = find(id);
  if (!o || o->elegant || (here(id) && !changed(id))) return false;   /* (2.2) one that GitHub has changed is brought again */
  {
    std::lock_guard<std::mutex> g(g_lock);
    if (!g_now.empty()) {
      if (err) *err = "another one is on its way";
      return false;
    }
    g_now = id, g_failed.clear();
  }
  std::thread([id] {
    std::error_code ec;
    fs::create_directories(folder(), ec);
    std::string why;
    const std::vector<Entry> list = fetchIndex(folder() + "/.index", why);
    if (why.empty()) why = bring(id, list, "");
    if (!why.empty()) std::fprintf(stderr, "[screensaver] %s: %s\n", id.c_str(), why.c_str());
    if (why.empty()) {
      dropStale(id);
      std::lock_guard<std::mutex> g(g_newLock);
      g_changed.erase(id);
    }
    std::lock_guard<std::mutex> g(g_lock);
    g_now.clear(), g_failed = why.empty() ? std::string() : id;
  }).detach();
  return true;
}
namespace {
std::string programVersion() {
#ifdef ODYSSEYVK_VERSION
  return ODYSSEYVK_VERSION;
#else
  return "";
#endif
}
std::string trimmed(std::string s) {
  while (!s.empty() && std::isspace((unsigned char)s.back())) s.pop_back();
  return s;
}
}  // namespace
bool refreshNow() {
  std::set<std::string> downloaded;
  bool anyStale = false;
  for (const One &o : all()) {
    if (o.elegant) continue;
    if (here(o.id)) downloaded.insert(o.id);
    else if (stale(o.id)) downloaded.insert(o.id), anyStale = true;
  }
  const std::string stamp = folder() + "/program_version", version = programVersion();
  if (downloaded.empty() || (!anyStale && trimmed(readFileText(stamp)) == version) || !canFetch()) return true;
  std::error_code ec;
  fs::create_directories(folder(), ec);
  /* the service and the panel may both try: one at a time, and the other one finds it done */
  const int lock = ::open((folder() + "/.refresh.lock").c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
  if (lock < 0 || ::flock(lock, LOCK_EX | LOCK_NB) != 0) {
    if (lock >= 0) ::close(lock);
    return false;
  }
  std::string why;
  const std::vector<Entry> list = fetchIndex(folder() + "/.index-refresh", why);
  std::string done, bad;
  if (why.empty())
    for (const std::string &id : toRefresh(list, downloaded, [](const std::string &name) {
           const std::string path = folder() + "/" + name;
           return fs::exists(path) ? sha256Hex(readFileText(path)) : std::string();
         })) {
      const std::string w = bring(id, list, "refresh-");
      if (!w.empty()) {
        bad += " " + id + " (" + w + ")";
        continue;
      }
      done += " " + id;
      dropStale(id);
      std::lock_guard<std::mutex> g(g_newLock);
      g_changed.erase(id);
    }
  const bool good = why.empty() && bad.empty();
  if (!done.empty()) std::printf("[screensaver] updated after program update:%s\n", done.c_str());
  if (!good)
    std::fprintf(stderr, "[screensaver] could not update after program update: %s; trying again in half an hour, and the ones there stay meanwhile\n",
                 why.empty() ? ("not all came:" + bad).c_str() : why.c_str());
  else if (done.empty())
    std::printf("[screensaver] the downloaded scenes are already GitHub's for %s\n", version.empty() ? "this program" : version.c_str());
  std::fflush(stdout), std::fflush(stderr);
  if (good) {
    std::ofstream f(stamp, std::ios::trunc);
    f << version << "\n";
  }
  ::close(lock);
  return good;
}
void keepUpToDate() {
  static std::once_flag once;
  std::call_once(once, [] {
    std::thread([] {
      while (!refreshNow()) std::this_thread::sleep_for(std::chrono::minutes(30));
    }).detach();
  });
}
bool remove(const std::string &id) {
  const One *o = find(id);
  if (!o || o->elegant) return false;
  if (hasSolids(id)) ::unlink(solidsOf(id).c_str());
  const bool here = ::unlink(fileOf(id).c_str()) == 0;
  return dropStale(id) || here;   /* (2.6.29) and its copies for an older interface, or the update after the program's would bring it back */
}

}  // namespace screensavers
