/* cpu_placement.h — (3.5.12) the big-cache CCD for the game, only while it is played.

   Rodolfo, 14 Dec 2026: «solo cuando se juegue, y que se regresen a linux al terminar el juego». On a CPU with two L3 sizes
   (his Ryzen 9 9950X3D: CPUs 0-7,16-23 share 96 MB, CPUs 8-15,24-31 share 32 MB) a game runs best on the big-cache CCD with
   our background processes on the other CCD.
     - amd_x3d_mode is never written. In its boot default ("frequency") the scheduler already prefers the other CCD for work
       nobody pinned, so the background drifts off the game's cores by itself; "cache" would pull it onto them.
     - The game: one sched_setaffinity in `spatialhub game`'s child, before execvp. Every process of the game inherits it, also
       the ones Wine or pressure-vessel take out of our process tree. A running game is never pinned again: its thread pools
       were sized at start, and a move leaves its L3 behind.
     - Our helpers (serve, the viewer and their children, headstream): on the other CCD while a game runs, back on every CPU
       when it ends. serve is the one controller: the wrapper leaves a session marker and serve applies and restores
       (src/linux/cpu_placement.cpp), with a state file so a crash still gives everything back.
     - Per game `cpu_cores` = auto | cache | frequency | off (integraciones.conf), shown only on CPUs with two L3 sizes.
     - (3.6.2) Off unless serve.conf says `cpu_placement = on` (placementOn): until then nothing is pinned or moved, and the
       hub has no row for it.
     - It stands aside for GameMode's pin_cores, for a taskset or numactl in the launch line, and for a thread that narrowed
       its own mask.
     - A Windows game in a Guesthouse VM: the VM's vCPUs move through a Guesthouse action (proposed upstream), started and
       stopped with hysteresis from the guest's fullscreen report; until that report exists, `spatialhub cpu vm`.

   The top part is pure: CPU lists, the topology from each CPU's cache size, the plans, the marker, the GameMode rules and the
   hysteresis. Only readTopology() reads files (a /sys root can be given). tools/test_cpu_placement.cpp tests it with made-up
   /sys trees, among them this PC's. What runs is declared at the end and lives in src/linux/cpu_placement.cpp. */
#ifndef SPATIALHUB_CPU_PLACEMENT_H
#define SPATIALHUB_CPU_PLACEMENT_H

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace cpuplace {

/* sorted CPU numbers, without repeats */
using CpuSet = std::vector<int>;

inline constexpr int kMaxCpu = 8191;
inline constexpr double kStep = 0.5;           /* serve's loop looks this often */
inline constexpr double kRestoreAfter = 10.0;  /* everything goes back after this long without a live wrapper */
inline constexpr double kRescan = 5.0;         /* new helper threads are looked for this often */
inline constexpr double kVmStart = 5.0;        /* a guest's fullscreen game this long before its vCPUs move */
inline constexpr double kVmStop = 30.0;        /* and gone this long before they go back */
inline constexpr double kForeignGrace = 10.0;  /* a program not ours this old in serve's unit keeps the unit's CPUs untouched */
inline constexpr double kSystemctlDeadline = 5.0;  /* a systemctl call is killed after this long */
inline constexpr double kUnitReadWindow = 1.0; /* how long a unit's AllowedCPUs is waited for, in all, after a set-property */
inline constexpr double kVmDeadline = 30.0;    /* and Guesthouse's VM action (QMP, a taskset per thread) after this long */
inline constexpr const char *kTag = "[cpu]";
inline constexpr const char *kMarkerPrefix = "cpu-game-";

inline CpuSet normalized(CpuSet s) {
  std::sort(s.begin(), s.end());
  s.erase(std::unique(s.begin(), s.end()), s.end());
  return s;
}

/* "0-7,16-23"; "" for an empty set */
inline std::string listText(const CpuSet &s) {
  std::string out;
  for (size_t i = 0; i < s.size();) {
    size_t j = i;
    while (j + 1 < s.size() && s[j + 1] == s[j] + 1) ++j;
    if (!out.empty()) out += ',';
    out += std::to_string(s[i]);
    if (j > i) out += '-' + std::to_string(s[j]);
    i = j + 1;
  }
  return out;
}

/* the kernel's list format ("0-7,16-23", also with spaces or newlines between pieces). An empty text is the empty set */
inline bool parseList(const std::string &text, CpuSet *out) {
  CpuSet s;
  std::string piece;
  auto number = [](const std::string &t, int *v) {
    if (t.empty() || t.size() > 5 || t.find_first_not_of("0123456789") != std::string::npos) return false;
    *v = std::atoi(t.c_str());
    return *v <= kMaxCpu;
  };
  std::string all;
  for (char c : text) all += (c == ',' || std::isspace((unsigned char)c)) ? ' ' : c;
  std::istringstream words(all);
  while (words >> piece) {
    const size_t dash = piece.find('-');
    int a = 0, b = 0;
    if (dash == std::string::npos) {
      if (!number(piece, &a)) return false;
      b = a;
    } else if (!number(piece.substr(0, dash), &a) || !number(piece.substr(dash + 1), &b) || b < a) {
      return false;
    }
    for (int c = a; c <= b; ++c) s.push_back(c);
  }
  *out = normalized(s);
  return true;
}

inline CpuSet minus(const CpuSet &a, const CpuSet &b) {
  CpuSet out;
  std::set_difference(a.begin(), a.end(), b.begin(), b.end(), std::back_inserter(out));
  return out;
}
inline CpuSet both(const CpuSet &a, const CpuSet &b) {
  CpuSet out;
  std::set_intersection(a.begin(), a.end(), b.begin(), b.end(), std::back_inserter(out));
  return out;
}
inline bool within(const CpuSet &inner, const CpuSet &outer) {
  return !inner.empty() && std::includes(outer.begin(), outer.end(), inner.begin(), inner.end());
}

/* a cache size as sysfs writes it ("98304K"; also "96M", "1G" or plain bytes), in KiB; 0 if it cannot be read */
inline long sizeKiB(const std::string &text) {
  std::string t;
  for (char c : text)
    if (!std::isspace((unsigned char)c)) t += c;
  if (t.empty() || !std::isdigit((unsigned char)t[0])) return 0;
  size_t used = 0;
  long v = 0;
  try {
    v = std::stol(t, &used);
  } catch (...) {
    return 0;
  }
  const std::string unit = t.substr(used);
  if (unit == "K" || unit == "KB" || unit == "KiB") return v;
  if (unit == "M" || unit == "MB" || unit == "MiB") return v * 1024;
  if (unit == "G" || unit == "GB" || unit == "GiB") return v * 1024 * 1024;
  if (unit.empty()) return v / 1024;
  return 0;
}

/* ---- the topology ---- */
struct Topology {
  CpuSet online;
  CpuSet cache;   /* the CPUs with the largest of at least two different L3 sizes */
  CpuSet other;   /* every other online CPU */
  long cacheKiB = 0, otherKiB = 0;
  /* two L3 sizes: the only CPUs where any of this applies (a 9800X3D has V-Cache on every core: nothing to choose) */
  bool split() const { return !cache.empty() && !other.empty(); }
};

/* Guesthouse's rule (linux/app-core host.rs): the cache set is the CPUs with the largest of at least two distinct L3 sizes.
   `l3` maps each CPU to its L3 size in KiB (CPUs without one are left out of it) */
inline Topology topologyOf(const std::map<int, long> &l3, const CpuSet &online) {
  Topology t;
  t.online = normalized(online);
  std::vector<long> sizes;
  for (const auto &[cpu, kib] : l3)
    if (kib > 0 && std::binary_search(t.online.begin(), t.online.end(), cpu)) sizes.push_back(kib);
  std::sort(sizes.begin(), sizes.end());
  sizes.erase(std::unique(sizes.begin(), sizes.end()), sizes.end());
  if (sizes.size() < 2) return t;
  t.cacheKiB = sizes.back();
  for (const auto &[cpu, kib] : l3)
    if (kib == t.cacheKiB && std::binary_search(t.online.begin(), t.online.end(), cpu)) t.cache.push_back(cpu);
  t.cache = normalized(t.cache);
  t.other = minus(t.online, t.cache);
  for (const auto &[cpu, kib] : l3)
    if (kib > 0 && kib != t.cacheKiB && std::binary_search(t.other.begin(), t.other.end(), cpu)) t.otherKiB = std::max(t.otherKiB, kib);
  return t;
}

inline std::string readLine(const std::string &path) {
  std::ifstream f(path);
  std::string s;
  std::getline(f, s);
  while (!s.empty() && std::isspace((unsigned char)s.back())) s.pop_back();
  return s;
}

/* the one place here that reads files: <sys>/devices/system/cpu/online and each online CPU's level-3 cache index */
inline Topology readTopology(const std::string &sys = "/sys") {
  const std::string base = sys + "/devices/system/cpu";
  CpuSet online;
  if (!parseList(readLine(base + "/online"), &online) || online.empty()) return {};
  std::map<int, long> l3;
  for (int cpu : online) {
    const std::string cache = base + "/cpu" + std::to_string(cpu) + "/cache/index";
    for (int i = 0; i < 16; ++i) {
      const std::string level = readLine(cache + std::to_string(i) + "/level");
      if (level.empty() && i > 3) break;
      if (level == "3") {
        if (const long kib = sizeKiB(readLine(cache + std::to_string(i) + "/size")); kib > 0) l3[cpu] = kib;
        break;
      }
    }
  }
  return topologyOf(l3, online);
}

/* "96 MB" */
inline std::string sizeText(long kib) {
  if (kib >= 1024 && kib % 1024 == 0) return std::to_string(kib / 1024) + " MB";
  return std::to_string(kib) + " KB";
}

/* ---- the per-game choice and the plan ---- */
/* (3.6.2) whether serve.conf turns CPU placement on: `cpu_placement = on`, or "auto" as 3.5.12 wrote its default. Off when the
   key is missing or says anything else, as it has not been tried with a real game yet */
inline bool placementOn(const std::map<std::string, std::string> &serveConf) {
  const auto it = serveConf.find("cpu_placement");
  if (it == serveConf.end()) return false;
  std::string v = it->second;
  v.erase(0, v.find_first_not_of(" \t"));
  v.erase(v.find_last_not_of(" \t\r") + 1);
  return v == "on" || v == "auto";
}

enum class Cores { Auto, Cache, Frequency, Off };
inline Cores coresOf(const std::string &v) {
  if (v == "cache") return Cores::Cache;
  if (v == "frequency") return Cores::Frequency;
  if (v == "off") return Cores::Off;
  return Cores::Auto;
}
inline const char *nameOf(Cores c) {
  switch (c) {
    case Cores::Cache: return "cache";
    case Cores::Frequency: return "frequency";
    case Cores::Off: return "off";
    default: return "auto";
  }
}

/* what a launch brings that the plan depends on */
struct LaunchFacts {
  bool enabled = true;          /* serve.conf turns it on (placementOn; the launch reads it, and it is off by default) */
  bool helpers = true;          /* serve.conf `cpu_helpers` is not "any" */
  Cores cores = Cores::Auto;    /* the game's `cpu_cores` */
  bool gameModePins = false;    /* GameMode is in the launch and its pin_cores is not off (gameModePin) */
  CpuSet gameModeCores;         /* pin_cores given as a list; empty: GameMode's own detection (the cache CCD) */
  bool ownAffinity = false;     /* the launch line runs taskset or numactl (launchSetsAffinity), or the wrapper inherited a
                                   mask of the user's own (affinityIsUsers) */
};

struct GamePlan {
  CpuSet game;        /* the game's child gets this mask before execvp; empty: not pinned */
  CpuSet helpers;     /* where our helpers go while it runs; empty: left where they are */
  std::string side;   /* "cache" or "frequency" (where the game goes), or "" */
  std::string why;    /* one English sentence for the log and `spatialhub cpu status` */
};

inline GamePlan planGame(const Topology &t, const LaunchFacts &f) {
  GamePlan p;
  if (!t.split()) {
    p.why = "this CPU has one L3 size: nothing to place";
    return p;
  }
  if (!f.enabled) {
    p.why = "CPU placement is off (cpu_placement = on in serve.conf turns it on)";
    return p;
  }
  if (f.cores == Cores::Off) {
    p.why = "cpu_cores = off for this game";
    return p;
  }
  if (f.ownAffinity) {
    p.why = "the launch sets the game's CPUs itself (a taskset or numactl, or a launcher's CPU affinity): leaving the game and our helpers alone";
    return p;
  }
  if (f.gameModePins) {
    /* GameMode pins the game itself; ours go to the side it leaves free when that side is known */
    const CpuSet gm = f.gameModeCores.empty() ? t.cache : both(f.gameModeCores, t.online);
    if (f.helpers && within(gm, t.cache)) p.helpers = t.other;
    else if (f.helpers && within(gm, t.other)) p.helpers = t.cache;
    p.why = "GameMode pins this game's cores (pin_cores): leaving the game to it";
    if (!p.helpers.empty()) p.why += "; our helpers on " + listText(p.helpers);
    return p;
  }
  const bool frequency = f.cores == Cores::Frequency;
  p.side = frequency ? "frequency" : "cache";
  p.game = frequency ? t.other : t.cache;
  if (f.helpers) p.helpers = frequency ? t.cache : t.other;
  p.why = std::string("the game on the ") + (frequency ? "frequency" : "cache") + " CCD (CPUs " + listText(p.game) + ")" +
          (p.helpers.empty() ? std::string("; our helpers left on every CPU (cpu_helpers = any)")
                             : "; our helpers on " + listText(p.helpers) + " while it runs");
  return p;
}

/* ---- what the launch line says ---- */
inline std::string baseName(const std::string &path) {
  const size_t slash = path.find_last_of('/');
  return slash == std::string::npos ? path : path.substr(slash + 1);
}
/* gamemoderun after `spatialhub game` in the line (the user's commands go there), or before it (its preload is then in ours) */
inline bool launchUsesGameMode(const std::vector<std::string> &words, const std::string &ldPreload) {
  if (ldPreload.find("libgamemodeauto") != std::string::npos) return true;
  for (const std::string &w : words)
    if (baseName(w) == "gamemoderun") return true;
  return false;
}
/* a taskset or numactl the user put in the line runs after our pin and wins: the right order, so we stay out of its way */
inline bool launchSetsAffinity(const std::vector<std::string> &words) {
  for (const std::string &w : words) {
    const std::string b = baseName(w);
    if (b == "taskset" || b == "numactl") return true;
  }
  return false;
}

/* the mask `spatialhub game` started with is the user's own: narrower than every online CPU (a `taskset -c 8-15 spatialhub game`
   typed before us, a launcher's CPU affinity, a restricted cpuset) and not one we gave (`ours`: our helpers' sets, which a Steam
   started from a placed serve inherits) */
inline bool affinityIsUsers(const CpuSet &mask, const CpuSet &online, const std::vector<CpuSet> &ours) {
  if (!within(mask, online) || mask == online) return false;
  return std::find(ours.begin(), ours.end(), mask) == ours.end();
}

struct GameModePin {
  bool pins = true;   /* GameMode 1.8 and later pin by default ("pin_cores=yes") */
  CpuSet cores;       /* a list given in pin_cores */
};
/* [cpu] pin_cores of the gamemode.ini texts, in GameMode's order (system, /etc, the user's): a later one rules */
inline GameModePin gameModePin(const std::vector<std::string> &iniTexts) {
  GameModePin out;
  for (const std::string &text : iniTexts) {
    std::istringstream in(text);
    std::string line, section;
    while (std::getline(in, line)) {
      const size_t hash = line.find_first_of(";#");
      if (hash != std::string::npos) line.erase(hash);
      line.erase(0, line.find_first_not_of(" \t\r"));
      while (!line.empty() && std::isspace((unsigned char)line.back())) line.pop_back();
      if (line.empty()) continue;
      if (line.front() == '[' && line.back() == ']') {
        section = line.substr(1, line.size() - 2);
        continue;
      }
      const size_t eq = line.find('=');
      if (section != "cpu" || eq == std::string::npos) continue;
      std::string key = line.substr(0, eq), value = line.substr(eq + 1);
      while (!key.empty() && std::isspace((unsigned char)key.back())) key.pop_back();
      value.erase(0, value.find_first_not_of(" \t"));
      if (key != "pin_cores") continue;
      std::string low;
      for (char c : value) low += (char)std::tolower((unsigned char)c);
      CpuSet list;
      if (low == "no" || low == "false" || low == "0") out = {false, {}};
      else if (low == "yes" || low == "true" || low == "1") out = {true, {}};
      else if (parseList(value, &list) && !list.empty()) out = {true, list};
    }
  }
  return out;
}

/* ---- the session marker: $XDG_RUNTIME_DIR/spatialhub/cpu-game-PID, written by the wrapper, read by serve ---- */
struct Marker {
  long pid = 0;
  unsigned long long start = 0;   /* the wrapper's start time (field 22 of /proc/PID/stat): a reused pid is not it */
  std::string appid, side, why;
  CpuSet game, helpers;
  /* helpers of this game outside serve's tree that serve places with ours (Neural Forge's app): pid and start time */
  std::vector<std::pair<long, unsigned long long>> extras;
};

inline std::string markerText(const Marker &m) {
  auto oneLine = [](std::string s) {
    for (char &c : s)
      if (c == '\n' || c == '\r') c = ' ';
    return s;
  };
  std::string extras;
  for (const auto &[pid, start] : m.extras) extras += (extras.empty() ? "" : ",") + std::to_string(pid) + ":" + std::to_string(start);
  return "pid=" + std::to_string(m.pid) + "\nstart=" + std::to_string(m.start) + "\nappid=" + oneLine(m.appid) +
         "\nside=" + oneLine(m.side) + "\ngame=" + listText(m.game) + "\nhelpers=" + listText(m.helpers) +
         "\nwhy=" + oneLine(m.why) + "\nextras=" + extras + "\n";
}
inline bool parseMarker(const std::string &text, Marker *out) {
  Marker m;
  std::istringstream in(text);
  std::string line;
  bool sawPid = false;
  while (std::getline(in, line)) {
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
    if (k == "pid") m.pid = std::atol(v.c_str()), sawPid = m.pid > 0;
    else if (k == "start") m.start = std::strtoull(v.c_str(), nullptr, 10);
    else if (k == "appid") m.appid = v;
    else if (k == "side") m.side = v;
    else if (k == "why") m.why = v;
    else if (k == "game" && !parseList(v, &m.game)) return false;
    else if (k == "helpers" && !parseList(v, &m.helpers)) return false;
    else if (k == "extras") {
      std::istringstream items(v);
      std::string item;
      while (std::getline(items, item, ',')) {
        const size_t colon = item.find(':');
        const long pid = std::atol(item.substr(0, colon).c_str());
        const unsigned long long start = colon == std::string::npos ? 0 : std::strtoull(item.c_str() + colon + 1, nullptr, 10);
        if (pid > 1 && start != 0) m.extras.push_back({pid, start});
      }
    }
  }
  if (!sawPid) return false;
  *out = m;
  return true;
}

/* which helper set the live sessions want: the newest session's; two sessions that want different sets get none (their games
   would sit on each other's helpers) */
inline CpuSet helpersWanted(const std::vector<Marker> &live, bool *clash = nullptr) {
  if (clash) *clash = false;
  CpuSet want;
  bool first = true;
  for (const Marker &m : live) {
    if (m.helpers.empty()) continue;
    if (first) want = m.helpers, first = false;
    else if (m.helpers != want) {
      if (clash) *clash = true;
      return {};
    }
  }
  return want;
}

/* ---- threads: never override one that narrowed its own mask ---- */
/* a thread is ours to place while it still has every CPU it may use (`free`): a narrower mask is its own choice (a game's
   SetThreadAffinityMask through Wine, face_mesh's own placement), and it stays */
inline bool mayPlace(const CpuSet &current, const CpuSet &free) { return !free.empty() && current == free; }
/* and goes back only while it still has exactly what we gave it */
inline bool mayRestore(const CpuSet &current, const CpuSet &given) { return !given.empty() && current == given; }

/* ---- the VM: start after kVmStart of a guest's fullscreen game, stop after kVmStop without it ---- */
class SceneGate {
 public:
  /* +1: start now; -1: stop now; 0: nothing changes */
  int step(bool fullscreenGame, double now) {
    if (fullscreenGame) {
      lastGame_ = now;
      if (since_ < 0.0) since_ = now;
      if (!on_ && now - since_ >= kVmStart) return on_ = true, 1;
    } else {
      since_ = -1.0;
      if (on_ && now - lastGame_ >= kVmStop) return on_ = false, -1;
    }
    return 0;
  }
  bool on() const { return on_; }

 private:
  bool on_ = false;
  double since_ = -1.0, lastGame_ = -1e9;
};

/* the command that moves a running machine's vCPUs, from serve.conf `cpu_vm_action` (Guesthouse's action, proposed upstream):
   whitespace-separated words, with {machine} and {target} replaced; empty when nothing is configured. Never a shell */
inline std::vector<std::string> vmCommand(const std::string &tmpl, const std::string &machine, const std::string &target) {
  std::vector<std::string> out;
  std::istringstream in(tmpl);
  std::string w;
  while (in >> w) {
    for (const auto &[key, value] : {std::pair<std::string, std::string>{"{machine}", machine}, {"{target}", target}})
      for (size_t at = w.find(key); at != std::string::npos; at = w.find(key, at + value.size())) w.replace(at, key.size(), value);
    out.push_back(w);
  }
  return out;
}

/* ---- what runs (src/linux/cpu_placement.cpp) ---- */
struct Os {
  std::string proc = "/proc", sys = "/sys", cgroup = "/sys/fs/cgroup";
  std::string runDir;     /* $XDG_RUNTIME_DIR/spatialhub: markers, the state file, the hold and the lock */
  std::string machines;   /* Guesthouse's machines: $XDG_DATA_HOME/guesthouse/machines */
  long self = 0;          /* this process */
  bool systemd = false;   /* the service runs under the systemd user manager */
  std::function<bool(long tid, const CpuSet &cpus)> setAffinity;
  /* runs argv without a shell, killing it after `deadline` seconds; its exit status, -1 when it did not exit by itself */
  std::function<int(const std::vector<std::string> &argv, std::string *out, double deadline)> run;
  std::function<void(const std::string &line)> log;   /* one line; the tag is added */
};
/* the real system: /proc, /sys, sched_setaffinity, fork+exec without a shell, stderr */
Os systemOs();

struct TaskMove {
  long pid = 0, tid = 0;
  unsigned long long start = 0;
  CpuSet before, given;
};
struct State {
  long session = 0;               /* the wrapper whose plan is applied */
  CpuSet helpers;                 /* what our helpers were given */
  std::string method;             /* "systemd" or "tasks" ("" nothing applied) */
  std::string unit, unitBefore;   /* systemd: the unit and its AllowedCPUs before ("" none) */
  std::string unitCgroup;         /* systemd: the unit's cgroup, as /proc/PID/cgroup writes it */
  bool unitPending = false;       /* systemd: the game is over but giving the unit its CPUs back failed; tried again */
  std::vector<TaskMove> tasks;    /* every thread moved: with tasks, ours; with either, the game's helpers (Marker::extras) */
  long owner = 0;                 /* tasks: the serve that placed them, so `spatialhub cpu restore` can walk its tree too */
  unsigned long long ownerStart = 0;
  CpuSet free;                    /* tasks: what serve's threads had before (a thread that inherited our mask goes back to it) */
  std::vector<std::string> vms;   /* machines whose vCPUs went to the cache CCD */
  std::vector<std::string> vmsPending;   /* machines whose vCPUs did not go back yet: tried again */
  bool empty() const { return method.empty() && vms.empty() && vmsPending.empty(); }
};
std::string stateJson(const State &s);
bool parseState(const std::string &text, State *out);
std::string statePath(const Os &os);

/* the wrapper's side */
std::vector<Marker> readMarkers(const Os &os);
unsigned long long startTime(const Os &os, long pid);
/* the marker's wrapper still runs (same pid and start time) */
bool isAlive(const Os &os, const Marker &m);
/* the sets our helpers have been given and may still have: those of the live sessions and of the state file */
std::vector<CpuSet> helperSets(const Os &os);
/* writes this wrapper's marker; the destructor removes it */
class SessionMarker {
 public:
  SessionMarker(const Os &os, Marker m);
  ~SessionMarker();
  SessionMarker(const SessionMarker &) = delete;
  SessionMarker &operator=(const SessionMarker &) = delete;
  bool written() const { return !path_.empty(); }
  /* the same marker with what changed since (a helper found after the start) */
  bool rewrite(const Marker &m);

 private:
  std::string path_;
};
/* in a fork child before exec: this thread (the whole new process) to `cpus`; errno is kept for the caller */
bool pinSelf(const CpuSet &cpus);
/* the wrapper, while its game runs: MAKO's FG host of this session (`session`, the wrapper's pid). MAKO's layer starts it inside
   the game, so it has the game's mask; it is not the game, and goes with our helpers. Each of its threads that still has exactly
   the game's mask is moved to `helpers` (once: a thread it starts after inherits that); it ends with the game. The number moved */
int placeMakoHost(const Os &os, long session, const std::string &hostPath, const CpuSet &game, const CpuSet &helpers);

/* serve's side */
class Controller {
 public:
  Controller(Os os, Topology topo);
  /* end(), if begin() ran and end() did not (serve left by another way) */
  ~Controller();
  Controller(const Controller &) = delete;
  Controller &operator=(const Controller &) = delete;
  /* serve starts: what an earlier serve left (the state file) goes back */
  void begin();
  /* every kStep: places our helpers while a game's session is live, gives them back kRestoreAfter after the last one */
  void step(double now);
  /* serve stops: everything back */
  void end();
  /* the VM hook: what the guest channel says about a machine's screen. A fullscreen game for kVmStart moves its vCPUs to the
     cache CCD through Guesthouse's action; kVmStop without one moves them back. Not called yet: the guest's report does not
     exist (vm-seamless-ui); `spatialhub cpu vm` is the manual way meanwhile */
  void guestScene(const std::string &machine, bool fullscreenGame, double now);
  void setVmAction(const std::string &tmpl) { vmAction_ = tmpl; }
  const State &state() const { return state_; }

 private:
  void apply(const CpuSet &helpers, long session);
  /* our helpers back; with `vms`, the VMs' vCPUs too (serve's start and end) */
  void restore(const std::string &why, bool vms = false);
  void rescan(bool first);
  /* the live sessions' helpers outside serve's tree (Marker::extras): placed thread by thread, given back with the rest */
  void placeExtras(const std::vector<Marker> &live, const CpuSet &want);
  /* records the threads that inherited our mask since the last look; places nothing */
  int collectInherited();
  bool unitHoldsOthers() const;
  void save();
  void say(const std::string &line);
  Os os_;
  Topology topo_;
  State state_;
  CpuSet free_;
  std::string unit_, unitCgroup_;
  std::string vmAction_;
  double lastLive_ = -1e9, lastScan_ = -1e9;
  long leftAlone_ = 0;   /* a session whose helpers stay where they are (the unit has AllowedCPUs of the user's own) */
  long unitFailedFor_ = 0;   /* a session whose set-property did not take: its helpers go thread by thread */
  double unitRetryAt_ = 0.0, unitRetryGap_ = 0.0;   /* the next try at a pending unit restore */
  double vmRetryAt_ = 0.0, vmRetryGap_ = 0.0;       /* and at the machines whose vCPUs did not go back */
  bool running_ = false;
  std::string lastSaid_;
  std::map<std::string, SceneGate> gates_;
};

/* `spatialhub cpu status|restore|vm` */
std::string statusText(const Os &os, const Topology &t, const std::map<std::string, std::string> &serveConf);
/* everything in the state file back, and the live sessions held so serve does not place them again */
bool restoreAll(const Os &os, const std::string &vmActionTmpl, std::string *said);
/* a Guesthouse machine's vCPUs: target "cache" (to the cache CCD) or "restore" (back to every CPU) */
bool moveVm(const Os &os, const Topology &t, const std::string &actionTmpl, const std::string &machine, const std::string &target,
            std::string *said);

}  // namespace cpuplace

#endif
