// The V-Cache CCD for the game while it is played (src/cpu_placement.h, src/linux/cpu_placement.cpp).
// g++ -std=c++17 -O1 -Isrc -o /tmp/test_cpu_placement tools/test_cpu_placement.cpp src/linux/cpu_placement.cpp src/json_mini.cpp && /tmp/test_cpu_placement
//
// Everything on fakes: made-up /sys trees (this PC's 9950X3D among them, a 7900X3D, a 9800X3D, single-L3 CPUs), a made-up /proc
// and cgroup tree, a fake systemctl that keeps AllowedCPUs and writes cpuset.cpus as systemd does, and a fake sched_setaffinity
// that only edits the fake status files. Nothing on this computer changes its CPUs.
#include "../src/cpu_placement.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <unistd.h>

namespace fs = std::filesystem;
using namespace cpuplace;

static int failures = 0;
static void check(bool ok, const std::string &what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) failures++;
}
static CpuSet L(const std::string &t) {
  CpuSet s;
  parseList(t, &s);
  return s;
}
static void put(const fs::path &p, const std::string &text) {
  fs::create_directories(p.parent_path());
  std::ofstream(p) << text;
}
static std::string get(const fs::path &p) {
  std::ifstream f(p);
  std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  return s;
}

/* ---- made-up /sys ---- */
static std::string makeSys(const fs::path &root, const std::string &online, const std::map<int, std::string> &l3, int l3Index = 3) {
  fs::remove_all(root);
  const fs::path cpu = root / "devices/system/cpu";
  put(cpu / "online", online + "\n");
  for (const auto &[n, size] : l3) {
    const fs::path c = cpu / ("cpu" + std::to_string(n)) / "cache";
    for (int i = 0; i < l3Index; ++i) put(c / ("index" + std::to_string(i)) / "level", i < 2 ? "1\n" : "2\n");
    put(c / ("index" + std::to_string(l3Index)) / "level", "3\n");
    put(c / ("index" + std::to_string(l3Index)) / "size", size + "\n");
  }
  return root.string();
}
static std::map<int, std::string> sizes(const std::string &cache, const std::string &cacheSize, const std::string &rest, const std::string &restSize) {
  std::map<int, std::string> m;
  for (int c : L(cache)) m[c] = cacheSize;
  for (int c : L(rest)) m[c] = restSize;
  return m;
}

static void pure(const fs::path &tmp) {
  check(listText(L("0-7,16-23")) == "0-7,16-23", "a CPU list reads and writes back the same");
  check(listText(L("3,1,2, 2 9")) == "1-3,9", "pieces out of order, repeated or separated by spaces");
  CpuSet bad;
  check(!parseList("7-3", &bad) && !parseList("a-b", &bad) && !parseList("99999", &bad), "nonsense lists are refused");
  check(parseList("", &bad) && bad.empty() && listText({}).empty(), "the empty list is the empty set");
  check(sizeKiB("98304K") == 98304 && sizeKiB("32M") == 32768 && sizeKiB("x") == 0, "cache sizes as sysfs writes them");

  /* this PC: Ryzen 9 9950X3D, read from its /sys on 14 Dec 2026 */
  Topology t = readTopology(makeSys(tmp / "sys-9950x3d", "0-31", sizes("0-7,16-23", "98304K", "8-15,24-31", "32768K")));
  check(t.split() && listText(t.cache) == "0-7,16-23" && listText(t.other) == "8-15,24-31" && t.cacheKiB == 98304 && t.otherKiB == 32768,
        "9950X3D (this PC): cache CCD 0-7,16-23 (96 MB), frequency CCD 8-15,24-31 (32 MB)");
  const Topology t7900 = readTopology(makeSys(tmp / "sys-7900x3d", "0-23", sizes("0-5,12-17", "98304K", "6-11,18-23", "32768K")));
  check(t7900.split() && listText(t7900.cache) == "0-5,12-17" && listText(t7900.other) == "6-11,18-23", "7900X3D: six cores on each side");
  check(!readTopology(makeSys(tmp / "sys-9800x3d", "0-15", sizes("0-15", "98304K", "", ""))).split(), "9800X3D: V-Cache on every core, nothing to choose");
  check(!readTopology(makeSys(tmp / "sys-9950x", "0-31", sizes("0-7,16-23", "32768K", "8-15,24-31", "32768K"))).split(),
        "9950X: two CCDs with the same L3, nothing to choose");
  check(!readTopology(makeSys(tmp / "sys-intel", "0-23", sizes("0-23", "36864K", "", ""))).split(), "one shared L3 (Intel): nothing to choose");
  const Topology idx4 = readTopology(makeSys(tmp / "sys-index4", "0-31", sizes("0-7,16-23", "98304K", "8-15,24-31", "32768K"), 4));
  check(idx4.split() && listText(idx4.cache) == "0-7,16-23", "the level-3 cache is found by its level, not by its index");
  const Topology half = readTopology(makeSys(tmp / "sys-offline", "0-15", sizes("0-7,16-23", "98304K", "8-15,24-31", "32768K")));
  check(half.split() && listText(half.cache) == "0-7" && listText(half.other) == "8-15", "offline CPUs are left out");
  check(!readTopology((tmp / "nothing").string()).split(), "no /sys: nothing");

  LaunchFacts f;
  GamePlan p = planGame(t, f);
  check(p.game == L("0-7,16-23") && p.helpers == L("8-15,24-31") && p.side == "cache", "auto: the game on the cache CCD, ours on the other");
  f.cores = Cores::Cache;
  check(planGame(t, f).game == L("0-7,16-23"), "cache: the same");
  f.cores = Cores::Frequency;
  p = planGame(t, f);
  check(p.game == L("8-15,24-31") && p.helpers == L("0-7,16-23") && p.side == "frequency", "frequency: the game on 8-15,24-31, ours on the cache CCD");
  f.cores = Cores::Off;
  p = planGame(t, f);
  check(p.game.empty() && p.helpers.empty(), "off: nothing for that game");
  f = LaunchFacts{};
  f.enabled = false;
  check(planGame(t, f).game.empty() && planGame(t, f).helpers.empty(), "cpu_placement = off: nothing");
  /* (3.6.2) off by default: only serve.conf's cpu_placement = on (or the old "auto") turns it on */
  check(!placementOn({}) && !placementOn({{"cpu_placement", "off"}}) && !placementOn({{"cpu_placement", ""}}) &&
            !placementOn({{"cpu_placement", "yes"}}),
        "cpu_placement missing, off, empty or unknown: off");
  check(placementOn({{"cpu_placement", "on"}}) && placementOn({{"cpu_placement", " auto "}}), "cpu_placement = on or auto: on");
  f = LaunchFacts{};
  f.helpers = false;
  p = planGame(t, f);
  check(!p.game.empty() && p.helpers.empty(), "cpu_helpers = any: the game is pinned, ours stay on every CPU");
  f = LaunchFacts{};
  f.ownAffinity = true;
  check(planGame(t, f).game.empty() && planGame(t, f).helpers.empty(), "a taskset in the line: the game and ours left alone");
  f = LaunchFacts{};
  f.gameModePins = true;
  p = planGame(t, f);
  check(p.game.empty() && p.helpers == L("8-15,24-31"), "GameMode pins: the game left to it, ours on the side it leaves free");
  f.gameModeCores = L("8-15");
  check(planGame(t, f).helpers == L("0-7,16-23"), "GameMode pinning to the frequency CCD: ours on the cache one");
  f.gameModeCores = L("4-11");
  check(planGame(t, f).helpers.empty(), "GameMode pinning across both: ours stay");
  check(planGame(readTopology((tmp / "nothing").string()), LaunchFacts{}).game.empty(), "one L3: no plan");

  check(launchUsesGameMode({"gamemoderun", "/x/steam-launch-wrapper"}, ""), "gamemoderun in the line");
  check(launchUsesGameMode({"/x/reaper"}, "/usr/lib/libgamemodeauto.so.0"), "gamemoderun before the wrapper: its preload");
  check(!launchUsesGameMode({"/x/reaper", "game.exe"}, ""), "no GameMode");
  check(launchSetsAffinity({"taskset", "-c", "0-7", "/x/reaper"}) && launchSetsAffinity({"/usr/bin/numactl", "-C", "0-7", "x"}),
        "taskset or numactl in the line");
  check(!launchSetsAffinity({"/x/reaper", "game.exe"}), "no taskset");
  check(affinityIsUsers(L("8-15"), t.online, {}), "a mask inherited from a taskset typed before the wrapper is the user's");
  check(!affinityIsUsers(L("0-31"), t.online, {}), "every CPU: nothing of the user's");
  check(!affinityIsUsers(L("8-15,24-31"), t.online, {L("8-15,24-31")}), "our helpers' set, inherited by a Steam serve started: not the user's");
  check(affinityIsUsers(L("8-15,24-31"), t.online, {L("0-7,16-23")}), "a mask that is not one of ours is the user's");
  check(gameModePin({}).pins, "GameMode without a pin_cores line pins (its default)");
  check(!gameModePin({"[cpu]\n;pin_cores=yes\npin_cores=no\n"}).pins, "pin_cores=no");
  check(gameModePin({"[cpu]\npin_cores=no\n", "[cpu]\npin_cores = yes\n"}).pins, "the user's gamemode.ini over the system's");
  check(gameModePin({"[general]\npin_cores=no\n"}).pins, "only the [cpu] section counts");
  check(gameModePin({"[cpu]\npin_cores=0-7,16-23\n"}).cores == L("0-7,16-23"), "pin_cores as a list");

  Marker m;
  m.pid = 4242, m.start = 987654321, m.appid = "1091500", m.side = "cache", m.why = "the game\non the cache CCD";
  m.game = L("0-7,16-23"), m.helpers = L("8-15,24-31");
  Marker back;
  check(parseMarker(markerText(m), &back) && back.pid == 4242 && back.start == 987654321 && back.appid == "1091500" && back.game == m.game &&
            back.helpers == m.helpers && back.why == "the game on the cache CCD",
        "the session marker reads back (a new line in the reason does not break it)");
  check(!parseMarker("appid=1\n", &back) && !parseMarker("pid=3\ngame=x-y\n", &back), "a marker without a pid or with a bad list is refused");
  m.extras = {{800, 1800}, {801, 99}};
  check(parseMarker(markerText(m), &back) && back.extras == m.extras, "the game's helpers outside serve read back from the marker");
  m.extras.clear();
  Marker a = m, b = m;
  b.pid = 7;
  bool clash = false;
  check(helpersWanted({a, b}, &clash) == L("8-15,24-31") && !clash, "two games with the same plan: one helper set");
  b.helpers = L("0-7,16-23");
  check(helpersWanted({a, b}, &clash).empty() && clash, "two games with different plans: ours stay on every CPU");
  b.helpers.clear();
  check(helpersWanted({b, a}, &clash) == L("8-15,24-31"), "a game that wants nothing does not block another");

  check(mayPlace(L("0-31"), L("0-31")) && !mayPlace(L("0-3"), L("0-31")), "a thread that narrowed its own mask is not placed");
  check(mayRestore(L("8-15,24-31"), L("8-15,24-31")) && !mayRestore(L("4-5"), L("8-15,24-31")), "a thread changed since is not put back");

  SceneGate g;
  check(g.step(true, 0.0) == 0 && g.step(true, 4.9) == 0 && g.step(true, 5.0) == 1 && g.on(), "the VM's vCPUs move after 5 s of a fullscreen game");
  check(g.step(false, 10.0) == 0 && g.step(true, 20.0) == 0 && g.step(false, 49.9) == 0, "a short break does not move them back");
  check(g.step(false, 50.0) == -1 && !g.on(), "30 s without the game: back");
  SceneGate g2;
  check(g2.step(true, 0.0) == 0 && g2.step(false, 3.0) == 0 && g2.step(true, 4.0) == 0 && g2.step(true, 8.9) == 0 && g2.step(true, 9.0) == 1,
        "the 5 s start again after an interruption");

  check(vmCommand("guesthouse-vcpus --machine {machine} --to {target}", "w11", "vcache") ==
            std::vector<std::string>({"guesthouse-vcpus", "--machine", "w11", "--to", "vcache"}),
        "the VM action's words, with the machine and the target");
  check(vmCommand("", "w11", "all").empty(), "no VM action configured");

  State s;
  s.session = 4242, s.helpers = L("8-15,24-31"), s.method = "tasks";
  TaskMove tm;
  tm.pid = 10, tm.tid = 11, tm.start = 5, tm.before = L("0-31"), tm.given = L("8-15,24-31");
  s.tasks = {tm};
  s.vms = {"w11"};
  State s2;
  check(parseState(stateJson(s), &s2) && s2.session == 4242 && s2.helpers == s.helpers && s2.tasks.size() == 1 && s2.tasks[0].tid == 11 &&
            s2.tasks[0].before == L("0-31") && s2.vms == s.vms,
        "the state file reads back");
  check(!parseState("{\"method\":\"systemd\"}", &s2) && !parseState("nonsense", &s2), "a state file that cannot be used is refused");
}

/* ---- made-up /proc, cgroups and systemctl ---- */
struct Fake {
  fs::path root;
  std::string allowed;   /* the unit's AllowedCPUs */
  bool ignoreEmpty = false, failSet = false;
  bool failRestore = false;   /* a set-property that gives the CPUs back (empty or every CPU) fails */
  bool noCpuset = false;      /* systemd takes AllowedCPUs but never writes cpuset.cpus */
  bool vmFail = false, vmOff = false, vmFailCache = false;
  bool wedgeShow = false, wedgeSet = false;   /* systemctl killed at its deadline (the user manager does not answer) */
  std::vector<double> deadlines;   /* the VM action fails (QMP silent), or Guesthouse says the machine is off */
  std::vector<std::vector<std::string>> calls;
  std::vector<std::pair<long, std::string>> pins;
  std::map<long, long> pidOfTid;
  const std::string unitCg = "/user.slice/user-1000.slice/user@1000.service/app.slice/odysseyvk-serve.service";

  fs::path proc() const { return root / "proc"; }
  fs::path unitDir() const { return root / ("cgroup" + unitCg); }

  void process(long pid, long ppid, const std::string &exe, const std::vector<std::string> &argv, const std::string &cgroup,
               const std::vector<std::pair<long, std::string>> &threads, const std::string &env = "") {
    const fs::path p = proc() / std::to_string(pid);
    put(p / "stat", stat(pid, ppid, 1000 + pid));
    put(p / "cgroup", "0::" + cgroup + "\n");
    std::string cmd;
    for (const std::string &a : argv) cmd += a + std::string(1, '\0');
    put(p / "cmdline", cmd);
    put(p / "environ", env);
    fs::create_directories(p);
    fs::remove(p / "exe");
    fs::create_symlink(exe, p / "exe");
    for (const auto &[tid, cpus] : threads) {
      put(p / "task" / std::to_string(tid) / "stat", stat(tid, ppid, 1000 + tid));
      put(p / "task" / std::to_string(tid) / "status", "Name:\tx\nCpus_allowed:\tffffffff\nCpus_allowed_list:\t" + cpus + "\n");
      pidOfTid[tid] = pid;
    }
  }
  static std::string stat(long pid, long ppid, unsigned long long start) {
    std::string s = std::to_string(pid) + " (sp hub) S " + std::to_string(ppid);
    for (int field = 5; field <= 21; ++field) s += " 0";
    return s + " " + std::to_string(start) + " 0 0\n";
  }
  std::string cpusOf(long tid) {
    const std::string t = get(proc() / std::to_string(pidOfTid[tid]) / "task" / std::to_string(tid) / "status");
    const size_t at = t.find("Cpus_allowed_list:\t");
    return t.substr(at + 19, t.find('\n', at) - at - 19);
  }
  void setCpus(long tid, const std::string &cpus) {
    put(proc() / std::to_string(pidOfTid[tid]) / "task" / std::to_string(tid) / "status",
        "Name:\tx\nCpus_allowed:\tffffffff\nCpus_allowed_list:\t" + cpus + "\n");
  }
  void unitHolds(const std::vector<long> &pids) {
    std::string t;
    for (long p : pids) t += std::to_string(p) + "\n";
    put(unitDir() / "cgroup.procs", t);
    put(unitDir() / "cpuset.cpus", allowed + "\n");
  }

  Os os() {
    Os o;
    o.proc = proc().string(), o.sys = (root / "sys").string(), o.cgroup = (root / "cgroup").string();
    o.runDir = (root / "run").string(), o.machines = (root / "machines").string();
    o.self = 100, o.systemd = true;
    o.setAffinity = [this](long tid, const CpuSet &cpus) {
      pins.push_back({tid, listText(cpus)});
      setCpus(tid, listText(cpus));
      return true;
    };
    o.run = [this](const std::vector<std::string> &argv, std::string *out, double deadline) {
      calls.push_back(argv);
      deadlines.push_back(deadline);
      if (argv.size() >= 3 && argv[0] == "systemctl" && argv[2] == "show") {
        if (wedgeShow) return -1;
        if (out) *out = allowed + "\n";
        return 0;
      }
      if (argv.size() >= 6 && argv[0] == "systemctl" && argv[2] == "set-property") {
        if (failSet) return 1;
        if (wedgeSet) return -1;
        const std::string v = argv[5].substr(std::string("AllowedCPUs=").size());
        if (failRestore && (v.empty() || v == "0-31")) return 1;
        if (!(v.empty() && ignoreEmpty)) allowed = v;
        if (!noCpuset) put(unitDir() / "cpuset.cpus", allowed + "\n");
        return 0;
      }
      if (out) *out = "";
      if (argv[0] == "move-vcpus" && vmOff) return (out ? *out = argv[1] + " is off, so it has no vCPUs to move.\n" : ""), 1;
      if (argv[0] == "move-vcpus" && vmFailCache && argv.back() == "vcache") return (out ? *out = "killed halfway\n" : ""), -1;
      if (argv[0] == "move-vcpus" && vmFail) return (out ? *out = "The vCPUs of W11 were not moved: QMP did not answer.\n" : ""), 1;
      return argv[0] == "move-vcpus" ? 0 : 127;
    };
    o.log = [](const std::string &line) { std::printf("     %s %s\n", kTag, line.c_str()); };
    return o;
  }
  /* serve (100) and its viewer (101) in serve's unit; a wrapper (500) somewhere else */
  void standard() {
    fs::remove_all(root);
    allowed.clear();
    process(100, 1, "/opt/sh/spatialhub", {"/opt/sh/spatialhub", "serve"}, unitCg, {{100, "0-31"}, {110, "0-31"}});
    process(101, 100, "/opt/sh/spatialhub", {"/opt/sh/spatialhub", "capture3d"}, unitCg, {{101, "0-31"}, {120, "0-31"}, {121, "16"}});
    process(500, 300, "/opt/sh/spatialhub", {"/opt/sh/spatialhub", "game", "--", "/steam/reaper"}, "/user.slice/x/app.slice/steam.scope",
            {{500, "0-31"}});
    process(300, 1, "/usr/lib/steam/steam", {"steam"}, "/user.slice/x/app.slice/steam.scope", {{300, "0-31"}});
    unitHolds({100, 101});
    put(proc() / "uptime", "100000.00 1.00\n");   /* every made-up process started long ago (start times are ticks) */
    calls.clear(), pins.clear();
  }
  void marker(long pid, const std::string &helpers, unsigned long long start = 0) {
    Marker m;
    m.pid = pid, m.start = start ? start : 1000 + pid, m.appid = "1091500", m.side = "cache", m.why = "test";
    m.game = L("0-7,16-23");
    parseList(helpers, &m.helpers);
    put(root / "run" / (std::string(kMarkerPrefix) + std::to_string(pid)), markerText(m));
  }
  int called(const std::string &word) const {
    int n = 0;
    for (const auto &c : calls)
      for (const std::string &w : c) n += w == word;
    return n;
  }
};

static Topology pc(const fs::path &tmp) {
  return readTopology(makeSys(tmp / "sys-9950x3d", "0-31", sizes("0-7,16-23", "98304K", "8-15,24-31", "32768K")));
}

static void applier(const fs::path &tmp) {
  const Topology t = pc(tmp);
  Fake f;
  f.root = tmp / "sys-a";

  /* 1. serve's unit holds only our own programs: one set-property, then the empty reset */
  f.standard();
  {
    Controller c(f.os(), t);
    c.begin();
    c.step(0.0);
    check(f.called("set-property") == 0, "no game: nothing placed");
    f.marker(500, "8-15,24-31");
    c.step(0.5);
    check(f.called("AllowedCPUs=8-15,24-31") == 1 && f.allowed == "8-15,24-31" && f.pins.empty(),
          "a game starts: serve's unit AllowedCPUs=8-15,24-31 in one write, no thread touched");
    check(c.state().method == "systemd" && fs::exists(f.root / "run/cpu-placement.json"), "the state file says what changed");
    c.step(1.0);
    check(f.called("set-property") == 1, "while it runs nothing is written again");
    fs::remove(f.root / "run" / "cpu-game-500");
    c.step(5.0);
    check(f.allowed == "8-15,24-31", "the game ended 4 s ago: still placed");
    c.step(11.5);
    check(f.called("AllowedCPUs=") == 1 && f.allowed.empty() && get(f.unitDir() / "cpuset.cpus") == "\n" && !fs::exists(f.root / "run/cpu-placement.json"),
          "10 s without a live wrapper: AllowedCPUs= (empty), cpuset.cpus empty again, state file gone");
  }

  /* 2. a Steam started from the hub lives in serve's unit: thread by thread instead, never past Steam */
  f.standard();
  f.process(300, 100, "/usr/lib/steam/steam", {"steam"}, f.unitCg, {{300, "0-31"}});
  f.process(500, 300, "/opt/sh/spatialhub", {"/opt/sh/spatialhub", "game", "--", "/steam/reaper"}, f.unitCg, {{500, "0-31"}});
  f.process(501, 500, "/games/game.exe", {"game.exe"}, f.unitCg, {{501, "0-7,16-23"}});
  f.process(102, 100, "/opt/sh/spatialhub", {"/opt/sh/spatialhub", "headstream"}, f.unitCg, {{102, "0-31"}}, "SPATIALHUB_GAME_SESSION=500");
  f.unitHolds({100, 101, 102, 300, 500, 501});
  f.calls.clear(), f.pins.clear();
  {
    Controller c(f.os(), t);
    c.begin();
    f.marker(500, "8-15,24-31");
    c.step(0.0);
    check(f.called("set-property") == 0, "something not ours in the unit: no set-property (it would hold Steam's next game too)");
    check(f.cpusOf(100) == "8-15,24-31" && f.cpusOf(110) == "8-15,24-31" && f.cpusOf(101) == "8-15,24-31" && f.cpusOf(120) == "8-15,24-31",
          "serve's and the viewer's threads on 8-15,24-31");
    check(f.cpusOf(121) == "16", "a viewer thread that narrowed itself keeps its mask");
    check(f.cpusOf(300) == "0-31" && f.cpusOf(500) == "0-31" && f.cpusOf(501) == "0-7,16-23" && f.cpusOf(102) == "0-31",
          "Steam, the wrapper, the game and a process carrying the game's session are never touched");
    /* a new viewer thread started by a placed one inherits our mask; another narrows itself after being placed; and a program
       that is not ours, started by serve during the game, inherited it too */
    f.process(101, 100, "/opt/sh/spatialhub", {"/opt/sh/spatialhub", "capture3d"}, f.unitCg,
              {{101, "8-15,24-31"}, {120, "4-5"}, {121, "16"}, {122, "8-15,24-31"}});
    f.process(104, 100, "/usr/bin/mpv", {"mpv", "wallpaper.mkv"}, f.unitCg, {{104, "8-15,24-31"}});
    c.step(5.5);
    check(f.pins.size() == 4, "nothing is placed twice, and a program not ours is never placed");
    fs::remove(f.root / "run" / "cpu-game-500");
    c.step(6.0);
    /* the game ended: serve brings back the Full 3D viewer at once, and later in the grace a thread starts in serve */
    f.process(105, 100, "/opt/sh/spatialhub", {"/opt/sh/spatialhub", "full3d"}, f.unitCg, {{105, "8-15,24-31"}, {130, "8-15,24-31"}});
    c.step(11.0);
    check(f.pins.size() == 4 && c.state().tasks.size() == 8, "in the grace nothing new is placed, but the new viewer's threads are recorded");
    f.process(100, 1, "/opt/sh/spatialhub", {"/opt/sh/spatialhub", "serve"}, f.unitCg, {{100, "8-15,24-31"}, {110, "8-15,24-31"}, {111, "8-15,24-31"}});
    c.step(16.5);
    check(f.cpusOf(100) == "0-31" && f.cpusOf(110) == "0-31" && f.cpusOf(101) == "0-31" && f.cpusOf(122) == "0-31" && f.cpusOf(104) == "0-31",
          "after the game every thread we placed is back on 0-31, also those that inherited our mask (an mpv serve started meanwhile)");
    check(f.cpusOf(105) == "0-31" && f.cpusOf(130) == "0-31" && f.cpusOf(111) == "0-31",
          "a viewer started right after the game and a thread started in the last moment of the grace go back too");
    check(f.cpusOf(300) == "0-31" && f.cpusOf(501) == "0-7,16-23", "the game and Steam were never touched, also not on the way back");
    check(f.cpusOf(120) == "4-5" && f.cpusOf(121) == "16", "a thread that changed its mask since is left as it is");
  }

  /* 2c. `spatialhub cpu restore` walks the tree of the serve that placed the threads, for what started since its last look */
  f.standard();
  f.process(100, 1, "/opt/sh/spatialhub", {"/opt/sh/spatialhub", "serve"}, f.unitCg, {{100, "8-15,24-31"}, {110, "0-31"}});
  f.process(106, 100, "/opt/sh/spatialhub", {"/opt/sh/spatialhub", "full3d"}, f.unitCg, {{106, "8-15,24-31"}});
  {
    State s;
    s.session = 500, s.helpers = L("8-15,24-31"), s.method = "tasks", s.owner = 100, s.ownerStart = 1100, s.free = L("0-31");
    TaskMove tm;
    tm.pid = 100, tm.tid = 100, tm.start = 1100, tm.before = L("0-31"), tm.given = L("8-15,24-31");
    s.tasks = {tm};
    put(f.root / "run/cpu-placement.json", stateJson(s));
    std::string said;
    check(restoreAll(f.os(), "", &said) && f.cpusOf(100) == "0-31" && f.cpusOf(106) == "0-31" && f.cpusOf(110) == "0-31",
          "cpu restore: also a viewer that serve started after its last look goes back");
  }

  /* 2b. a command serve runs for a moment (here 2 s old) does not keep the unit from being placed */
  f.standard();
  f.process(103, 100, "/usr/bin/kscreen-doctor", {"kscreen-doctor", "-o"}, f.unitCg, {{103, "0-31"}});
  put(f.proc() / "103" / "stat", Fake::stat(103, 100, 100000 * 100 - 200));
  f.unitHolds({100, 101, 103});
  {
    Controller c(f.os(), t);
    c.begin();
    f.marker(500, "8-15,24-31");
    c.step(0.0);
    check(f.called("AllowedCPUs=8-15,24-31") == 1, "a 2 s old command in serve's unit: the unit is placed all the same");
  }

  /* 3. serve crashed with the unit placed: the next serve gives it back first */
  f.standard();
  f.allowed = "8-15,24-31";
  f.unitHolds({100, 101});
  {
    State s;
    s.session = 500, s.helpers = L("8-15,24-31"), s.method = "systemd", s.unit = "odysseyvk-serve.service", s.unitCgroup = f.unitCg;
    put(f.root / "run/cpu-placement.json", stateJson(s));
    Controller c(f.os(), t);
    c.begin();
    check(f.allowed.empty() && f.called("AllowedCPUs=") == 1 && !fs::exists(f.root / "run/cpu-placement.json"),
          "serve starts after a crash: the unit's AllowedCPUs is reset from the state file");
  }

  /* 4. the unit has AllowedCPUs of the user's own: left alone */
  f.standard();
  f.allowed = "0-3";
  f.unitHolds({100, 101});
  {
    Controller c(f.os(), t);
    c.begin();
    f.marker(500, "8-15,24-31");
    c.step(0.0);
    c.step(0.5);
    check(f.called("set-property") == 0 && f.pins.empty() && f.allowed == "0-3", "AllowedCPUs set by the user: neither the unit nor a thread is touched");
  }

  /* 5. a marker whose wrapper is gone (killed, pid reused): removed, nothing placed */
  f.standard();
  {
    Controller c(f.os(), t);
    c.begin();
    f.marker(500, "8-15,24-31", 77);
    c.step(0.0);
    check(f.called("set-property") == 0 && !fs::exists(f.root / "run/cpu-game-500"), "a marker of a dead or reused pid is removed and ignored");
  }

  /* 6. the empty reset does not take: every CPU named, and checked */
  f.standard();
  f.ignoreEmpty = true;
  {
    Controller c(f.os(), t);
    c.begin();
    f.marker(500, "8-15,24-31");
    c.step(0.0);
    fs::remove(f.root / "run" / "cpu-game-500");
    c.step(10.5);
    check(f.allowed == "0-31" && f.called("AllowedCPUs=0-31") == 1, "AllowedCPUs= ignored: AllowedCPUs=0-31, which reads back as every CPU");
    /* the next game: that leftover is ours, not the user's, so the unit is placed again */
    f.process(600, 300, "/opt/sh/spatialhub", {"/opt/sh/spatialhub", "game", "--", "/x"}, "/user.slice/x/app.slice/steam.scope", {{600, "0-31"}});
    f.marker(600, "8-15,24-31");
    c.step(20.0);
    State s;
    check(f.allowed == "8-15,24-31" && f.called("AllowedCPUs=8-15,24-31") == 2 && parseState(get(f.root / "run/cpu-placement.json"), &s) &&
              s.method == "systemd" && s.unitBefore.empty(),
          "after the fallback a second game places the unit again, and its restore tries the empty reset again");
    fs::remove(f.root / "run" / "cpu-game-600");
    c.step(31.0);
    check(f.allowed == "0-31" && f.called("AllowedCPUs=") == 2, "given back the same way");
  }
  f.ignoreEmpty = false;

  /* 7. set-property fails: thread by thread */
  f.standard();
  f.failSet = true;
  {
    Controller c(f.os(), t);
    c.begin();
    f.marker(500, "8-15,24-31");
    c.step(0.0);
    check(c.state().method == "tasks" && f.cpusOf(110) == "8-15,24-31", "set-property refused: the threads are moved instead");
    c.end();
    check(f.cpusOf(110) == "0-31" && !fs::exists(f.root / "run/cpu-placement.json"), "serve stops: everything back");
  }
  f.failSet = false;

  /* 7b. giving the unit its CPUs back fails: kept in the state, nothing new placed, tried again until it works */
  f.standard();
  f.process(600, 300, "/opt/sh/spatialhub", {"/opt/sh/spatialhub", "game", "--", "/x"}, "/user.slice/x/app.slice/steam.scope", {{600, "0-31"}});
  {
    Controller c(f.os(), t);
    c.begin();
    f.marker(500, "8-15,24-31");
    c.step(0.0);
    fs::remove(f.root / "run" / "cpu-game-500");
    f.failRestore = true;
    c.step(10.5);
    State s;
    check(parseState(get(f.root / "run/cpu-placement.json"), &s) && s.method == "systemd" && s.unitPending && s.unit == "odysseyvk-serve.service" &&
              f.allowed == "8-15,24-31",
          "the reset fails: the state file keeps the unit, marked as still to give back");
    f.marker(600, "8-15,24-31");
    c.step(11.0);
    check(f.called("AllowedCPUs=8-15,24-31") == 1 && f.pins.empty(), "a new game while the restore is pending: nothing new is placed");
    f.failRestore = false;
    c.step(11.5);
    c.step(12.0);
    check(f.allowed == "8-15,24-31" && f.called("AllowedCPUs=8-15,24-31") == 2, "the reset works again: given back, then the live game is placed again");
    fs::remove(f.root / "run" / "cpu-game-600");
    c.step(30.0);
    check(f.allowed.empty() && !fs::exists(f.root / "run/cpu-placement.json"), "and given back after that game");
  }
  /* 7c. the same at serve's start, and from `spatialhub cpu restore` */
  f.standard();
  f.allowed = "8-15,24-31";
  f.unitHolds({100, 101});
  {
    State s;
    s.session = 500, s.helpers = L("8-15,24-31"), s.method = "systemd", s.unit = "odysseyvk-serve.service", s.unitCgroup = f.unitCg;
    put(f.root / "run/cpu-placement.json", stateJson(s));
    f.failRestore = true;
    std::string said;
    State back;
    check(!restoreAll(f.os(), "", &said) && parseState(get(f.root / "run/cpu-placement.json"), &back) && back.unitPending && back.unit == s.unit,
          "cpu restore that fails keeps the unit in the state file and says so");
    Controller c(f.os(), t);
    c.begin();
    check(fs::exists(f.root / "run/cpu-placement.json") && f.allowed == "8-15,24-31", "serve's start that fails keeps it too");
    f.failRestore = false;
    c.step(1.0);
    check(f.allowed.empty() && !fs::exists(f.root / "run/cpu-placement.json"), "and its next look gives it back");
  }
  /* 7d. set-property does not take and the undo fails too: remembered, no threads moved meanwhile; then thread by thread */
  f.standard();
  {
    Controller c(f.os(), t);
    c.begin();
    f.marker(500, "8-15,24-31");
    f.noCpuset = true, f.failRestore = true;
    c.step(0.0);
    State s;
    check(parseState(get(f.root / "run/cpu-placement.json"), &s) && s.unitPending && f.pins.empty(),
          "the fallback's undo fails: the unit stays in the state, nothing moved thread by thread yet");
    f.noCpuset = false, f.failRestore = false;
    c.step(0.5);
    c.step(1.0);
    check(f.allowed.empty() && c.state().method == "tasks" && f.cpusOf(110) == "8-15,24-31",
          "once the unit is back, this game's helpers go thread by thread");
    c.end();
  }
  f.noCpuset = false, f.failRestore = false;

  /* 7e. a user manager that does not answer: never waited on more than one call, and nothing lost */
  f.standard();
  f.wedgeShow = true;
  {
    Controller c(f.os(), t);
    c.begin();
    f.marker(500, "8-15,24-31");
    const auto since = std::chrono::steady_clock::now();
    c.step(0.0);
    const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - since).count();
    check(took < 0.5 && f.called("set-property") == 0 && c.state().method == "tasks" && f.cpusOf(110) == "8-15,24-31",
          "systemctl show does not answer: thread by thread at once, nothing asked of the unit");
    f.wedgeShow = false;
    c.end();
  }
  f.standard();
  {
    Controller c(f.os(), t);
    c.begin();
    f.marker(500, "8-15,24-31");
    f.wedgeSet = true;
    const auto since = std::chrono::steady_clock::now();
    c.step(0.0);
    const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - since).count();
    State s;
    check(took < 0.5 && parseState(get(f.root / "run/cpu-placement.json"), &s) && s.unitPending && f.pins.empty() && f.called("show") == 1,
          "set-property does not answer: kept as a restore to retry, no more systemctl calls now");
    c.step(0.5);
    check(f.called("show") == 1 && f.called("AllowedCPUs=") == 1, "the retry gives up at once while it still does not answer");
    f.wedgeSet = false;
    c.step(2.0);
    c.step(2.5);
    check(!c.state().unitPending && c.state().method == "tasks" && f.cpusOf(110) == "8-15,24-31",
          "it answers again: the unit given back, this game's helpers thread by thread");
    c.end();
  }

  /* 8. `spatialhub cpu restore` during a game: back now, and serve leaves that game alone */
  f.standard();
  {
    Controller c(f.os(), t);
    c.begin();
    f.marker(500, "8-15,24-31");
    c.step(0.0);
    std::string said;
    check(restoreAll(f.os(), "", &said) && f.allowed.empty() && fs::exists(f.root / "run/cpu-hold"), "cpu restore: the unit back, the game held");
    c.step(0.5);
    c.step(1.0);
    check(f.called("AllowedCPUs=8-15,24-31") == 1, "serve does not place the held game's helpers again");
    fs::remove(f.root / "run" / "cpu-game-500");
    c.step(1.5);
    check(!fs::exists(f.root / "run/cpu-hold"), "the hold goes with the game");
  }

  /* 9. two games with different plans: ours stay on every CPU */
  f.standard();
  f.process(600, 300, "/opt/sh/spatialhub", {"/opt/sh/spatialhub", "game", "--", "/x"}, "/user.slice/x/app.slice/steam.scope", {{600, "0-31"}});
  f.calls.clear();
  {
    Controller c(f.os(), t);
    c.begin();
    f.marker(500, "8-15,24-31");
    f.marker(600, "0-7,16-23");
    c.step(0.0);
    check(f.called("set-property") == 0 && f.pins.empty(), "two games, two plans: nothing");
  }

  /* 10. the VM: Guesthouse's action from serve.conf, Core Pinning respected, hysteresis */
  f.standard();
  put(f.root / "machines/w11/machine.json", "{\"name\": \"W11\", \"cores\": 8, \"vcache_pin\": false}");
  put(f.root / "machines/pinned/machine.json", "{\"name\": \"P\", \"cores\": 8, \"vcache_pin\": true}");
  {
    std::string said;
    check(!moveVm(f.os(), t, "", "w11", "cache", &said) && said.find("cpu_vm_action") != std::string::npos,
          "no VM action yet: says how to name it once Guesthouse has one");
    check(!moveVm(f.os(), t, "move-vcpus {machine} {target}", "pinned", "cache", &said) && f.called("move-vcpus") == 0,
          "a machine with Core Pinning (vcache_pin) is left to Guesthouse");
    check(!moveVm(f.os(), t, "move-vcpus {machine} {target}", "nope", "cache", &said), "an unknown machine");
    f.vmFailCache = true;
    check(!moveVm(f.os(), t, "move-vcpus {machine} {target}", "w11", "cache", &said) && f.calls.back() == std::vector<std::string>({"move-vcpus", "w11", "all"}) &&
              !fs::exists(f.root / "run/cpu-placement.json"),
          "a cache move that fails or is killed halfway: the restore runs at once, and the machine is forgotten once it worked");
    f.vmFail = true;
    State half;
    check(!moveVm(f.os(), t, "move-vcpus {machine} {target}", "w11", "cache", &said) && parseState(get(f.root / "run/cpu-placement.json"), &half) &&
              half.vmsPending == std::vector<std::string>({"w11"}),
          "and when that restore fails too, the machine stays in the state to be given back");
    f.vmFail = f.vmFailCache = false;
    check(f.deadlines.back() == kVmDeadline && kVmDeadline > kSystemctlDeadline, "the VM action has its own, longer deadline");
    check(moveVm(f.os(), t, "move-vcpus {machine} {target}", "w11", "cache", &said) && f.calls.back() == std::vector<std::string>({"move-vcpus", "w11", "vcache"}),
          "cpu vm w11 cache: Guesthouse's action with target vcache");
    State s;
    parseState(get(f.root / "run/cpu-placement.json"), &s);
    check(s.vms == std::vector<std::string>({"w11"}), "and the state file remembers it");
    check(restoreAll(f.os(), "move-vcpus {machine} {target}", &said) && f.calls.back() == std::vector<std::string>({"move-vcpus", "w11", "all"}),
          "cpu restore: the VM's vCPUs back on every CPU");
    Controller c(f.os(), t);
    c.setVmAction("move-vcpus {machine} {target}");
    c.begin();
    f.calls.clear();
    c.guestScene("w11", true, 0.0);
    c.guestScene("w11", true, 4.0);
    check(f.called("move-vcpus") == 0, "a guest fullscreen game for 4 s: nothing yet");
    c.guestScene("w11", true, 5.0);
    check(f.called("vcache") == 1, "5 s: its vCPUs to the cache CCD");
    c.guestScene("w11", false, 20.0);
    c.guestScene("w11", false, 34.0);
    check(f.called("all") == 0, "14 s without it: still there");
    c.guestScene("w11", false, 35.0);
    check(f.called("all") == 1, "30 s without it: back");
    f.marker(500, "8-15,24-31");
    f.calls.clear();
    for (double s2 = 40.0; s2 <= 46.0; s2 += 1.0) c.guestScene("w11", true, s2);
    check(f.called("vcache") == 0, "a Linux game holds the cache CCD: the VM's vCPUs stay");
    /* the VM placed, then a Linux game comes and goes: its end gives back our helpers, not the VM's vCPUs */
    fs::remove(f.root / "run" / "cpu-game-500");
    for (double s2 = 100.0; s2 <= 106.0; s2 += 1.0) c.guestScene("w11", true, s2);
    check(f.called("vcache") == 1, "no Linux game: the VM's vCPUs go to the cache CCD");
    f.marker(600, "8-15,24-31");
    f.process(600, 300, "/opt/sh/spatialhub", {"/opt/sh/spatialhub", "game", "--", "/x"}, "/user.slice/x/app.slice/steam.scope", {{600, "0-31"}});
    c.step(110.0);
    fs::remove(f.root / "run" / "cpu-game-600");
    c.step(121.0);
    check(f.called("all") == 0 && f.allowed.empty(), "a Linux game that ends gives back our helpers and leaves the VM where its scene put it");
    c.end();
    check(f.called("all") == 1, "serve stops: the VM's vCPUs back too");
    check(statusText(f.os(), t, {}).find("CPUs 0-7,16-23: 96 MB") != std::string::npos, "status names the two sides");
  }

  /* 12. the game's helpers outside serve: MAKO's FG host (the wrapper moves it) and Neural Forge's app (serve, from the marker) */
  f.standard();
  {
    const std::string game = "SPATIALHUB_GAME_SESSION=500";
    f.process(700, 501, "/usr/lib/mako-fg/mako-fg-host", {"mako-fg-host"}, "/user.slice/x/app.slice/steam.scope",
              {{700, "0-7,16-23"}, {701, "0-7,16-23"}, {702, "3"}}, std::string("A=1") + '\0' + game + '\0');
    f.process(710, 601, "/usr/lib/mako-fg/mako-fg-host", {"mako-fg-host"}, "/user.slice/x/app.slice/steam.scope", {{710, "0-7,16-23"}},
              "SPATIALHUB_GAME_SESSION=600");
    f.process(720, 501, "/games/game.exe", {"game.exe"}, "/user.slice/x/app.slice/steam.scope", {{720, "0-7,16-23"}}, game);
    check(placeMakoHost(f.os(), 500, "", L("0-7,16-23"), L("8-15,24-31")) == 2 && f.cpusOf(700) == "8-15,24-31" && f.cpusOf(701) == "8-15,24-31",
          "MAKO's FG host of this session: its threads with the game's mask go with our helpers");
    check(f.cpusOf(702) == "3" && f.cpusOf(710) == "0-7,16-23" && f.cpusOf(720) == "0-7,16-23",
          "a host thread that narrowed itself, another game's host and the game itself are left alone");
    check(placeMakoHost(f.os(), 500, "", L("0-7,16-23"), L("8-15,24-31")) == 0, "nothing is moved twice");

    f.process(800, 1, "/opt/nf/neural-forge", {"neural-forge"}, "/user.slice/x/app.slice/run-nf.service", {{800, "0-31"}, {801, "0-31"}});
    Controller c(f.os(), t);
    c.begin();
    Marker mk;
    mk.pid = 500, mk.start = 1500, mk.game = L("0-7,16-23"), mk.helpers = L("8-15,24-31"), mk.extras = {{800, 1800}};
    put(f.root / "run/cpu-game-500", markerText(mk));
    c.step(0.0);
    check(f.allowed == "8-15,24-31" && f.cpusOf(800) == "8-15,24-31" && f.cpusOf(801) == "8-15,24-31",
          "Neural Forge's app named in the marker goes with our helpers, beside serve's unit");
    f.process(800, 1, "/opt/nf/neural-forge", {"neural-forge"}, "/user.slice/x/app.slice/run-nf.service",
              {{800, "8-15,24-31"}, {801, "8-15,24-31"}, {802, "8-15,24-31"}});
    fs::remove(f.root / "run" / "cpu-game-500");
    c.step(11.0);
    check(f.allowed.empty() && f.cpusOf(800) == "0-31" && f.cpusOf(801) == "0-31" && f.cpusOf(802) == "0-31" &&
              !fs::exists(f.root / "run/cpu-placement.json"),
          "the game ends: the app is given back with the rest, also a thread it started meanwhile");
    mk.extras = {{800, 77}};   /* a reused pid */
    put(f.root / "run/cpu-game-500", markerText(mk));
    c.step(20.0);
    check(f.cpusOf(800) == "0-31", "a pid whose start time differs is not the app: left alone");
    c.end();
  }

  /* 10b. the sets our helpers were given: those of live sessions and of the state file */
  f.standard();
  {
    f.marker(500, "8-15,24-31");
    f.marker(777, "0-7,16-23", 5);   /* its wrapper is gone */
    check(helperSets(f.os()) == std::vector<CpuSet>({L("8-15,24-31")}), "a live session's helper set counts, a dead one's does not");
  }

  /* 11. giving a VM's vCPUs back fails: the machine stays in the state and is tried again; a machine that is off is dropped */
  f.standard();
  put(f.root / "machines/w11/machine.json", "{\"name\": \"W11\", \"cores\": 8, \"vcache_pin\": false}");
  {
    State s;
    s.vms = {"w11"};
    put(f.root / "run/cpu-placement.json", stateJson(s));
    f.vmFail = true;
    Controller c(f.os(), t);
    c.setVmAction("move-vcpus {machine} {target}");
    c.begin();
    State back;
    check(parseState(get(f.root / "run/cpu-placement.json"), &back) && back.vmsPending == std::vector<std::string>({"w11"}) && back.vms.empty(),
          "serve's start cannot give the VM's vCPUs back: kept as still to give back");
    c.step(0.0);
    check(f.called("all") == 2 && fs::exists(f.root / "run/cpu-placement.json"), "tried again on the next look, still kept");
    f.vmFail = false;
    c.step(1.0);
    check(f.called("all") == 2, "not again before the gap");
    c.step(2.5);
    check(f.called("all") == 3 && !fs::exists(f.root / "run/cpu-placement.json"), "it works: the machine is forgotten");
    c.end();
  }
  f.standard();
  {
    State s;
    s.vms = {"w11"};
    put(f.root / "run/cpu-placement.json", stateJson(s));
    f.vmOff = true;
    Controller c(f.os(), t);
    c.setVmAction("move-vcpus {machine} {target}");
    c.begin();
    check(!fs::exists(f.root / "run/cpu-placement.json"), "a machine that is off has nothing to give back: dropped");
    f.vmOff = false;
  }
  f.standard();
  {
    State s;
    s.vms = {"w11"};
    put(f.root / "run/cpu-placement.json", stateJson(s));
    f.vmFail = true;
    std::string said;
    State back;
    check(!restoreAll(f.os(), "move-vcpus {machine} {target}", &said) && said.find("kept in the state file") != std::string::npos &&
              parseState(get(f.root / "run/cpu-placement.json"), &back) && back.vmsPending == std::vector<std::string>({"w11"}),
          "cpu restore that cannot give the VM back keeps it in the state file and says so");
    f.vmFail = false;
    check(restoreAll(f.os(), "move-vcpus {machine} {target}", &said) && !fs::exists(f.root / "run/cpu-placement.json"), "and the next cpu restore does it");
  }

  check(!pinSelf({}), "an empty pin is refused without a system call");
}

int main() {
  const fs::path tmp = fs::temp_directory_path() / ("test_cpu_placement-" + std::to_string((long)::getpid()));
  fs::create_directories(tmp);
  pure(tmp);
  applier(tmp);
  fs::remove_all(tmp);
  std::printf("%s (%d failed)\n", failures ? "FAILED" : "all passed", failures);
  return failures ? 1 : 0;
}
