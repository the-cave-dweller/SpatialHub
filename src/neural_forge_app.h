/* neural_forge_app.h — (2.7.0) Neural Forge's own app, opened in the background for a game that runs with it.

   Rodolfo: «Neural Forge suele exigir tener la ventana activa para correr; si un usuario no lo ha abierto, que se abra la
   ventana en el fondo». What Neural Forge's window does for a game, READ in its source (4.6.0) and MEASURED with 4.7.0:
     - the model runs inside the game: since 3.0 the network is in its Vulkan layer, the layer creates the shared-memory
       channel (/tmp/neural-forge-$UID/shm.bin) and applies the saved settings by itself. MEASURED on 6 Dec 2026 with Raji
       inside gamescope and NO Neural Forge process: «native network running», «holding before the upscaler», holds counting up;
     - what only the app does is at its start (crates/gui/src/main.rs, auto_install): it puts its AppImage's layer and NGX
       wrapper in place of the installed ones (~/.local/share/neural-forge, every Neural Forge Proton). After the AppImage is
       updated, a game runs the OLD layer until the app has been opened once. And its window is where the toggle key, the
       status and the settings are.
   It has no headless or minimized start (no option of the kind in its source or in its 4.7.0 binary) and it lets only one
   copy run: a second launch raises the first one's window. So: when it is not running, it is started from its AppImage (its
   desktop entry: that is what installs), outside the game's environment, and on KDE a KWin rule of ours opens its window
   minimized and with focus stealing prevention at its highest, so that the game keeps the focus (and the foreground booster's
   CPU) and nothing covers it, nor the Full 3D session. The rule is taken off once the window had time to open, so that a
   Neural Forge the user opens later comes up as usual. It is left running after the game: it is the user's app.

   Started through `systemd-run --user` where there is a user manager: a child of ours would be a child of Steam's reaper,
   which waits for every process under it (Steam would show the game running while Neural Forge is open) and may kill it at
   the end. Without systemd, forked twice in a session of its own. Either way with the desktop's display, not gamescope's. */
#pragma once

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

#include "gamescope_mode.h"
#include "linux/kde_config.h"
#include "util.h"

#ifndef _WIN32
extern char **environ;
#endif

namespace nfapp {

inline constexpr char kAppId[] = "io.github.labj1987.NeuralForge";   /* its window's app id (StartupWMClass) */
inline constexpr char kRuleGroup[] = "spatialhub-neural-forge";
inline constexpr char kSetting[] = "nf_app_background";              /* serve.conf; on unless it says 0 */
inline constexpr int kRuleSeconds = 25;                              /* the rule is taken off this long after the start */

/* ---- pure: text in, values out ---- */

/* A desktop entry's Exec= as words: quotes and backslashes as the spec has them, field codes (%U, %f...) dropped, %% kept */
inline std::vector<std::string> execWords(const std::string &exec) {
  std::vector<std::string> words;
  std::string w;
  bool any = false, quoted = false;
  for (size_t i = 0; i < exec.size(); i++) {
    const char c = exec[i];
    if (quoted) {
      if (c == '"') quoted = false;
      else if (c == '\\' && i + 1 < exec.size()) w += exec[++i];
      else w += c;
    } else if (c == '"') {
      quoted = any = true;
    } else if (c == ' ' || c == '\t') {
      if (any) words.push_back(w), w.clear(), any = false;
    } else if (c == '%' && i + 1 < exec.size()) {
      if (exec[++i] == '%') w += '%', any = true;
    } else if (c == '\\' && i + 1 < exec.size()) {
      w += exec[++i], any = true;
    } else {
      w += c, any = true;
    }
  }
  if (any) words.push_back(w);
  return words;
}

/* The [Desktop Entry] group's Exec= of a desktop file that is Neural Forge's app (its StartupWMClass, or an Exec that names
   its AppImage or its program), or empty */
inline std::string execOfEntry(const std::string &text) {
  std::string exec, wmclass;
  bool inMain = false;
  size_t a = 0;
  while (a < text.size()) {
    size_t b = text.find('\n', a);
    if (b == std::string::npos) b = text.size();
    const std::string line = strTrim(text.substr(a, b - a));
    a = b + 1;
    if (!line.empty() && line[0] == '[') {
      inMain = line == "[Desktop Entry]";
      continue;
    }
    if (!inMain) continue;
    if (line.rfind("Exec=", 0) == 0 && exec.empty()) exec = strTrim(line.substr(5));
    if (line.rfind("StartupWMClass=", 0) == 0) wmclass = strTrim(line.substr(15));
  }
  if (exec.empty()) return {};
  if (wmclass == kAppId) return exec;
  const std::vector<std::string> words = execWords(exec);
  if (words.empty()) return {};
  const std::string name = strLower(std::string(hubidentity::basename(words[0])));
  return name == "neural-forge" || (name.rfind("neural-forge", 0) == 0 && name.find(".appimage") != std::string::npos) ? exec : std::string();
}

/* a process name (comm, 15 letters) that is Neural Forge's app: its program, or its AppImage's runtime («neural-forge-4.») */
inline bool isAppName(const std::string &comm) {
  return comm == "neural-forge" || (comm.rfind("neural-forge-", 0) == 0 && comm.rfind("neural-forge-cl", 0) != 0);
}

/* ---- what is on this computer ---- */

/* the user's Neural Forge app is running (any copy of it, this user's) */
inline bool running() {
  DIR *d = ::opendir("/proc");
  if (!d) return false;
  bool found = false;
  const uid_t me = ::getuid();
  while (!found) {
    const dirent *e = ::readdir(d);
    if (!e) break;
    if (e->d_name[0] < '1' || e->d_name[0] > '9') continue;
    const std::string dir = std::string("/proc/") + e->d_name;
    struct stat st{};
    if (::stat(dir.c_str(), &st) != 0 || st.st_uid != me) continue;
    std::string comm;
    if (readSmallFile(dir + "/comm", comm) && isAppName(strTrim(comm))) found = true;
  }
  ::closedir(d);
  return found;
}

/* How to start it, as words: its desktop entry (the AppImage, which installs its layer on starting), else the installed
   program, else one in PATH. `from` says which. Empty when there is none */
inline std::vector<std::string> command(std::string *from = nullptr) {
  std::vector<std::string> dirs;
  const std::string home = envText("HOME");
  const std::string dataHome = envText("XDG_DATA_HOME");
  dirs.push_back(!dataHome.empty() ? dataHome : home + "/.local/share");
  std::string sys = envText("XDG_DATA_DIRS");
  if (sys.empty()) sys = "/usr/local/share:/usr/share";
  for (size_t a = 0; a <= sys.size();) {
    size_t b = sys.find(':', a);
    if (b == std::string::npos) b = sys.size();
    if (b > a) dirs.push_back(sys.substr(a, b - a));
    a = b + 1;
  }
  for (const std::string &dir : dirs) {
    const std::string apps = dir + "/applications";
    DIR *d = ::opendir(apps.c_str());
    if (!d) continue;
    std::vector<std::string> names;
    while (const dirent *e = ::readdir(d)) {
      const std::string n = e->d_name;
      if (n.size() > 8 && n.compare(n.size() - 8, 8, ".desktop") == 0 && strLower(n).find("neural") != std::string::npos) names.push_back(n);
    }
    ::closedir(d);
    std::sort(names.begin(), names.end());
    for (const std::string &n : names) {
      const std::string exec = execOfEntry(readFileText(apps + "/" + n));
      std::vector<std::string> words = execWords(exec);
      if (words.empty()) continue;
      const std::string program = words[0].find('/') == std::string::npos ? findInPath(words[0].c_str()) : words[0];
      if (program.empty() || ::access(program.c_str(), X_OK) != 0) continue;
      if (from) *from = apps + "/" + n;
      return words;
    }
  }
  if (const std::string p = home + "/.local/share/neural-forge/bin/neural-forge"; !home.empty() && ::access(p.c_str(), X_OK) == 0) {
    if (from) *from = p;
    return {p};
  }
  if (const std::string p = findInPath("neural-forge"); !p.empty()) {
    if (from) *from = p;
    return {p};
  }
  return {};
}

/* ---- the KWin rule: its window opens minimized and does not take the focus ---- */

inline std::vector<std::string> ruleList(std::string &key) {
  std::string listed;
  key = "Order";
  kdeconfig::read("kwinrulesrc", {"General"}, "Order", listed);
  if (strTrim(listed).empty()) {
    std::string old;
    if (kdeconfig::read("kwinrulesrc", {"General"}, "rules", old) && !strTrim(old).empty()) key = "rules", listed = old;
  }
  std::vector<std::string> rules;
  for (size_t a = 0; a <= listed.size();) {
    size_t b = listed.find(',', a);
    if (b == std::string::npos) b = listed.size();
    if (const std::string one = strTrim(listed.substr(a, b - a)); !one.empty()) rules.push_back(one);
    a = b + 1;
  }
  return rules;
}
inline void writeRuleList(const std::string &key, const std::vector<std::string> &rules) {
  std::string list;
  for (const std::string &r : rules) list += (list.empty() ? "" : ",") + r;
  kdeconfig::write("kwinrulesrc", {"General"}, key, list);
  if (key == "rules") kdeconfig::write("kwinrulesrc", {"General"}, "count", std::to_string(rules.size()));
  const char *tool = !findInPath("qdbus6").empty() ? "qdbus6" : !findInPath("qdbus").empty() ? "qdbus" : nullptr;
  if (tool) kdeconfig::run({tool, "org.kde.KWin", "/KWin", "reconfigure"}, nullptr, true);
}
inline constexpr const char *kRuleKeys[] = {"Description", "wmclass", "wmclassmatch", "wmclasscomplete", "minimize", "minimizerule",
                                             "fsplevel", "fsplevelrule"};

/* on KDE with its config tools (the rule only means something to KWin) */
inline bool kde() {
  const std::string desktop = strLower(envText("XDG_CURRENT_DESKTOP"));
  return desktop.find("kde") != std::string::npos && kdeconfig::toolsThere();
}

/* KWin's rules, as KWin 6 keeps them (`Order`; see integ::gamescopePlacementRule): ours first, so that it decides */
inline bool putRule() {
  std::string key;
  std::vector<std::string> rules = ruleList(key);
  rules.erase(std::remove(rules.begin(), rules.end(), std::string(kRuleGroup)), rules.end());
  rules.insert(rules.begin(), kRuleGroup);
  const std::vector<std::string> g{kRuleGroup};
  /* KWin compares the class as it is (a Wayland app id keeps its capitals): a pattern that ignores them */
  const bool ok = kdeconfig::write("kwinrulesrc", g, "Description", "SpatialHub: Neural Forge opens minimized for a game (temporary)") &&
                  kdeconfig::write("kwinrulesrc", g, "wmclass", "(?i)^io\\.github\\.labj1987\\.neuralforge$") &&
                  kdeconfig::write("kwinrulesrc", g, "wmclassmatch", "3") && kdeconfig::write("kwinrulesrc", g, "wmclasscomplete", "false") &&
                  kdeconfig::write("kwinrulesrc", g, "minimize", "true") && kdeconfig::write("kwinrulesrc", g, "minimizerule", "3") &&
                  kdeconfig::write("kwinrulesrc", g, "fsplevel", "4") && kdeconfig::write("kwinrulesrc", g, "fsplevelrule", "2");
  if (!ok) return false;
  writeRuleList(key, rules);
  return true;
}
/* takes our rule off; true if it was there */
inline bool removeRule() {
  if (!kdeconfig::toolsThere()) return false;
  std::string key;
  std::vector<std::string> rules = ruleList(key);
  const bool listed = std::find(rules.begin(), rules.end(), kRuleGroup) != rules.end();
  std::string there;
  kdeconfig::read("kwinrulesrc", {kRuleGroup}, "wmclass", there);
  if (!listed && strTrim(there).empty()) return false;
  for (const char *k : kRuleKeys) kdeconfig::remove("kwinrulesrc", {kRuleGroup}, k);
  rules.erase(std::remove(rules.begin(), rules.end(), std::string(kRuleGroup)), rules.end());
  writeRuleList(key, rules);
  return true;
}

/* ---- starting it ---- */

/* the desktop's WAYLAND_DISPLAY, DISPLAY and XAUTHORITY: gamescope's own environment when this runs inside it (what it gives
   its children is its nested display), else ours */
inline std::vector<std::string> desktopDisplay() {
  std::vector<std::string> out;
  const long g = gsmode::gamescopeAbove((long)::getpid());
  std::string env;
  if (g > 0 && readSmallFile("/proc/" + std::to_string(g) + "/environ", env)) {
    for (size_t a = 0; a < env.size();) {
      size_t b = env.find('\0', a);
      if (b == std::string::npos) b = env.size();
      const std::string kv = env.substr(a, b - a);
      for (const char *k : {"WAYLAND_DISPLAY=", "DISPLAY=", "XAUTHORITY="})
        if (kv.rfind(k, 0) == 0) out.push_back(kv);
      a = b + 1;
    }
    return out;
  }
  for (const char *k : {"WAYLAND_DISPLAY", "DISPLAY", "XAUTHORITY"})
    if (const std::string v = envText(k); !v.empty()) out.push_back(std::string(k) + "=" + v);
  return out;
}

/* what of a game's environment never reaches the app: Steam's preloads and libraries, the game's ids, every layer's switch,
   gamescope's and Proton's variables, and a launch's activation token (the window would take the focus with it) */
inline bool keptOut(const std::string &kv) {
  static const char *const prefixes[] = {"LD_PRELOAD=", "LD_LIBRARY_PATH=", "SteamAppId=", "SteamGameId=", "SteamOverlayGameId=",
                                         "STEAM_COMPAT_", "SteamEnv=", "ODYSSEYVK", "SPATIALHUB", "NEURAL_FORGE_", "VK_",
                                         "ENABLE_", "DISABLE_", "MANGOHUD", "GAMESCOPE", "__NV_", "__GL_", "DXVK_", "VKD3D_",
                                         "PROTON_", "WINE", "XDG_ACTIVATION_TOKEN=", "DESKTOP_STARTUP_ID=", "WAYLAND_DISPLAY=",
                                         "DISPLAY=", "XAUTHORITY=", "SDL_", "PRESSURE_VESSEL", "MAKO_", "APPDIR=", "APPIMAGE=",
                                         "ARGV0=", "OWD="};
  for (const char *p : prefixes)
    if (kv.rfind(p, 0) == 0) return true;
  return false;
}

/* starts it, detached; `how` says how. False when nothing could be started */
inline bool start(const std::vector<std::string> &words, std::string *how) {
  if (words.empty()) return false;
#ifdef _WIN32
  /* (M8) Neural Forge's app is a Linux one */
  if (how) *how = "not on Windows";
  return false;
#else
  const std::vector<std::string> display = desktopDisplay();
  /* through the user's service manager: not a child of ours, so not under Steam's reaper */
  std::string active;
  if (!findInPath("systemd-run").empty() && !findInPath("systemctl").empty())
    kdeconfig::run({"systemctl", "--user", "is-system-running"}, &active, true);   /* «degraded» ends with 1 and still runs units */
  if (strTrim(active) == "running" || strTrim(active) == "degraded") {
    std::vector<std::string> a{"systemd-run", "--user", "--quiet", "--collect", "--no-block",
                               "--unit=spatialhub-neural-forge-" + std::to_string((long)::getpid()) + "-" + std::to_string((long)::time(nullptr)),
                               "--description=Neural Forge, opened by SpatialHub for a game"};
    for (const std::string &kv : display) a.push_back("--setenv=" + kv);
    a.push_back("--");
    a.insert(a.end(), words.begin(), words.end());
    if (kdeconfig::run(a, nullptr, true)) {
      if (how) *how = "through the user's service manager";
      return true;
    }
  }
  /* without it: forked twice, in a session of its own, with the game's environment cleaned */
  std::vector<std::string> env;
  for (char **e = environ; e && *e; e++)
    if (!keptOut(*e)) env.push_back(*e);
  env.insert(env.end(), display.begin(), display.end());
  std::vector<char *> argv, envp;
  std::vector<std::string> w = words;
  for (std::string &s : w) argv.push_back(s.data());
  argv.push_back(nullptr);
  for (std::string &s : env) envp.push_back(s.data());
  envp.push_back(nullptr);
  const pid_t p = ::fork();
  if (p < 0) return false;
  if (p == 0) {
    ::setsid();
    if (::fork() != 0) ::_exit(0);
    const int null = ::open("/dev/null", O_RDWR | O_CLOEXEC);
    if (null >= 0) ::dup2(null, 0), ::dup2(null, 1), ::dup2(null, 2);
    for (int fd = 3; fd < 1024; fd++) ::close(fd);
    const std::string &prog = w[0];
    if (prog.find('/') != std::string::npos) ::execve(prog.c_str(), argv.data(), envp.data());
    else ::execvpe(prog.c_str(), argv.data(), envp.data());
    ::_exit(127);
  }
  int st = 0;
  while (::waitpid(p, &st, 0) < 0 && errno == EINTR) {}
  if (how) *how = "detached, in a session of its own";
  return WIFEXITED(st) && WEXITSTATUS(st) == 0;
#endif
}

}  // namespace nfapp
