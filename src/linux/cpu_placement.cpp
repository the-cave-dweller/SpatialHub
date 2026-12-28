/* cpu_placement.cpp — (3.5.12) what runs of the CPU placement (src/cpu_placement.h): the wrapper's marker and its pin, serve's
   controller that moves our helpers while a game is played and gives them back after, the state file, and the commands.

   Two ways to move our helpers, the first one when it is safe:
     - systemd: `systemctl --user set-property --runtime UNIT AllowedCPUs=LIST` on serve's own unit moves serve, the viewer
       and their children, present and future threads, in one write; `AllowedCPUs=` (empty) gives it back (systemd writes
       the empty set to cpuset.cpus, which then follows the parent again). Only while every process in the unit's cgroup is
       one of our own programs and none is a game's: a Steam started from the hub lives there too, and a cpuset would hold
       its next game on our side. Both the set and the reset are checked against the cgroup's cpuset.cpus.
     - tasks: without systemd (`spatialhub service run`), or with something foreign in the unit: sched_setaffinity on each
       thread of our own processes under serve, never past a process that is not ours, never on a game's.
   A thread whose mask is narrower than every CPU it may use set it itself, and keeps it; a thread goes back only while it
   still has what we gave it. The state file says what was changed and what was there before, so serve's next start (after
   a crash) or `spatialhub cpu restore` can give it back. */
#include "../cpu_placement.h"

#include "../json_mini.h"

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <sched.h>
#include <signal.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

namespace cpuplace {
namespace {

constexpr const char *kSessionVar = "SPATIALHUB_GAME_SESSION";   /* gamecopies::kSessionVar */

std::string readAll(const std::string &path) {
  std::ifstream f(path, std::ios::binary);
  std::ostringstream s;
  s << f.rdbuf();
  return s.str();
}

std::string trim(std::string s) {
  while (!s.empty() && std::isspace((unsigned char)s.back())) s.pop_back();
  s.erase(0, s.find_first_not_of(" \t\r\n"));
  return s;
}

bool writeAtomic(const std::string &path, const std::string &text) {
  const std::string tmp = path + ".tmp";
  const int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
  if (fd < 0) return false;
  bool ok = ::write(fd, text.data(), text.size()) == (ssize_t)text.size();
  ok = ::close(fd) == 0 && ok;
  if (ok && ::rename(tmp.c_str(), path.c_str()) == 0) return true;
  ::unlink(tmp.c_str());
  return false;
}

std::vector<long> numbersIn(const std::string &dir) {
  std::vector<long> out;
  if (DIR *d = ::opendir(dir.c_str())) {
    while (const dirent *e = ::readdir(d)) {
      char *end = nullptr;
      const long n = std::strtol(e->d_name, &end, 10);
      if (n > 0 && end && *end == 0) out.push_back(n);
    }
    ::closedir(d);
  }
  std::sort(out.begin(), out.end());
  return out;
}

/* the fields of a stat line after the command (which may hold spaces and parentheses): field 3 is the first */
std::vector<std::string> statFields(const std::string &stat) {
  std::vector<std::string> out;
  const size_t close = stat.rfind(')');
  if (close == std::string::npos) return out;
  std::istringstream in(stat.substr(close + 1));
  std::string w;
  while (in >> w) out.push_back(w);
  return out;
}

long ppidOf(const Os &os, long pid) {
  const std::vector<std::string> f = statFields(readLine(os.proc + "/" + std::to_string(pid) + "/stat"));
  return f.size() > 1 ? std::atol(f[1].c_str()) : 0;
}

unsigned long long startOf(const std::string &statPath) {
  const std::vector<std::string> f = statFields(readLine(statPath));
  return f.size() > 19 ? std::strtoull(f[19].c_str(), nullptr, 10) : 0;   /* field 22 */
}

bool cpusOf(const Os &os, long pid, long tid, CpuSet *out) {
  std::istringstream in(readAll(os.proc + "/" + std::to_string(pid) + "/task/" + std::to_string(tid) + "/status"));
  std::string line;
  while (std::getline(in, line))
    if (line.rfind("Cpus_allowed_list:", 0) == 0) return parseList(trim(line.substr(18)), out);
  return false;
}

std::string exeOf(const Os &os, long pid) {
  char buf[4096];
  const ssize_t n = ::readlink((os.proc + "/" + std::to_string(pid) + "/exe").c_str(), buf, sizeof buf - 1);
  if (n <= 0) return {};
  std::string s(buf, (size_t)n);
  const std::string deleted = " (deleted)";   /* the program was updated while it runs */
  if (s.size() > deleted.size() && s.compare(s.size() - deleted.size(), deleted.size(), deleted) == 0) s.erase(s.size() - deleted.size());
  return s;
}

std::vector<std::string> zeroSeparated(const std::string &text) {
  std::vector<std::string> out;
  size_t at = 0;
  while (at < text.size()) {
    const size_t end = text.find('\0', at);
    out.push_back(text.substr(at, end == std::string::npos ? std::string::npos : end - at));
    if (end == std::string::npos) break;
    at = end + 1;
  }
  return out;
}

/* one of our own programs: next to serve's and named like it (spatialhub, spatialhub-panel, the legacy odysseyvk names) */
bool ours(const Os &os, long pid, const std::string &selfExe) {
  const std::string exe = exeOf(os, pid);
  if (exe.empty() || selfExe.empty()) return false;
  const size_t a = exe.find_last_of('/'), b = selfExe.find_last_of('/');
  if (a == std::string::npos || b == std::string::npos || exe.compare(0, a, selfExe, 0, b) != 0) return false;
  const std::string name = exe.substr(a + 1);
  return name.rfind("spatialhub", 0) == 0 || name.rfind("odysseyvk", 0) == 0;
}

/* `spatialhub game` itself */
bool isWrapper(const Os &os, long pid, const std::string &selfExe) {
  if (!ours(os, pid, selfExe)) return false;
  const std::vector<std::string> argv = zeroSeparated(readAll(os.proc + "/" + std::to_string(pid) + "/cmdline"));
  return argv.size() > 1 && argv[1] == "game";
}

/* a game's process: the wrapper, anything under it, or anything that carries its session (the processes Wine or
   pressure-vessel take out of its tree) */
bool isGame(const Os &os, long pid, const std::string &selfExe) {
  const std::string env = readAll(os.proc + "/" + std::to_string(pid) + "/environ");
  if (env.find(std::string(kSessionVar) + "=") != std::string::npos) return true;
  long p = pid;
  for (int up = 0; up < 64 && p > 1; ++up) {
    if (isWrapper(os, p, selfExe)) return true;
    p = ppidOf(os, p);
  }
  return false;
}

/* the cgroup a process is in (cgroup v2: the "0::" line) */
std::string cgroupOf(const Os &os, long pid) {
  std::istringstream in(readAll(os.proc + "/" + std::to_string(pid) + "/cgroup"));
  std::string line;
  while (std::getline(in, line))
    if (line.rfind("0::", 0) == 0) return trim(line.substr(3));
  return {};
}

/* the pids in a cgroup and every cgroup under it */
void pidsUnder(const std::string &dir, std::vector<long> *out, int depth = 0) {
  std::istringstream in(readAll(dir + "/cgroup.procs"));
  long pid = 0;
  while (in >> pid) out->push_back(pid);
  if (depth > 8) return;
  if (DIR *d = ::opendir(dir.c_str())) {
    std::vector<std::string> subs;
    while (const dirent *e = ::readdir(d)) {
      const std::string n = e->d_name;
      struct stat st {};
      if (n != "." && n != ".." && ::stat((dir + "/" + n).c_str(), &st) == 0 && S_ISDIR(st.st_mode)) subs.push_back(n);
    }
    ::closedir(d);
    for (const std::string &n : subs) pidsUnder(dir + "/" + n, out, depth + 1);
  }
}

/* held off for the rest of their sessions by `spatialhub cpu restore`: "pid start" lines */
std::vector<std::pair<long, unsigned long long>> readHold(const Os &os) {
  std::vector<std::pair<long, unsigned long long>> out;
  std::istringstream in(readAll(os.runDir + "/cpu-hold"));
  long pid = 0;
  unsigned long long start = 0;
  while (in >> pid >> start) out.push_back({pid, start});
  return out;
}

class Lock {
 public:
  Lock(const Os &os, bool wait) {
    ::mkdir(os.runDir.c_str(), 0700);
    fd_ = ::open((os.runDir + "/cpu-placement.lock").c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (fd_ >= 0 && ::flock(fd_, LOCK_EX | (wait ? 0 : LOCK_NB)) != 0) ::close(fd_), fd_ = -1;
  }
  ~Lock() {
    if (fd_ >= 0) ::close(fd_);
  }
  explicit operator bool() const { return fd_ >= 0; }

 private:
  int fd_ = -1;
};

State loadState(const Os &os) {
  State s;
  parseState(readAll(statePath(os)), &s);
  return s;
}
void saveState(const Os &os, const State &s) {
  ::mkdir(os.runDir.c_str(), 0700);
  if (s.empty()) ::unlink(statePath(os).c_str());
  else writeAtomic(statePath(os), stateJson(s));
}

int systemctl(const Os &os, const std::vector<std::string> &args, std::string *out) {
  std::vector<std::string> argv = {"systemctl", "--user"};
  argv.insert(argv.end(), args.begin(), args.end());
  return os.run ? os.run(argv, out, kSystemctlDeadline) : -1;
}

/* systemctl answered, whatever it said: not killed at its deadline (-1) and not missing (127) */
bool answered(int rc) { return rc >= 0 && rc != 127; }

/* the unit's AllowedCPUs as systemd and the kernel see it: both have to say `want`. systemd may write cpuset.cpus a moment
   after set-property answers (its cgroup queue), so it is looked at for up to kUnitReadWindow in all, by the monotonic clock.
   A systemctl that does not answer ends it at once (`stuck`): a wedged user manager must not hold serve's loop */
bool unitReads(const Os &os, const std::string &unit, const std::string &cgroupPath, const CpuSet &want, std::string *seen,
               bool *stuck = nullptr) {
  if (stuck) *stuck = false;
  const auto since = std::chrono::steady_clock::now();
  for (int look = 0;; ++look) {
    if (look) ::usleep(100000);
    std::string shown;
    CpuSet a, b;
    const int rc = systemctl(os, {"show", "-p", "AllowedCPUs", "--value", unit}, &shown);
    if (!answered(rc)) {
      if (seen) *seen = "systemctl did not answer (exit " + std::to_string(rc) + ")";
      if (stuck) *stuck = true;
      return false;
    }
    const bool told = rc == 0 && parseList(trim(shown), &a);
    const std::string file = cgroupPath.empty() ? std::string() : readLine(os.cgroup + cgroupPath + "/cpuset.cpus");
    const bool kernel = cgroupPath.empty() || parseList(file, &b);
    if (seen) *seen = "systemd says \"" + trim(shown) + "\", cpuset.cpus \"" + file + "\"";
    if (told && kernel && a == want && (cgroupPath.empty() || b == want)) return true;
    if (std::chrono::duration<double>(std::chrono::steady_clock::now() - since).count() >= kUnitReadWindow) return false;
  }
}

/* the unit back to what it had; checked, and with every CPU named if the empty reset does not take. A systemctl that does not
   answer gives up at once: the caller keeps the record and tries again later */
bool restoreUnit(const Os &os, const State &s, const Topology *t, std::string *said) {
  CpuSet before;
  parseList(s.unitBefore, &before);
  const int rc = systemctl(os, {"set-property", "--runtime", s.unit, "AllowedCPUs=" + s.unitBefore}, nullptr);
  std::string seen;
  bool stuck = !answered(rc);
  if (stuck) seen = "systemctl did not answer (exit " + std::to_string(rc) + ")";
  if (!stuck && unitReads(os, s.unit, s.unitCgroup, before, &seen, &stuck)) {
    if (said) *said = s.unit + " AllowedCPUs back to " + (s.unitBefore.empty() ? std::string("none (every CPU)") : s.unitBefore);
    return true;
  }
  if (!stuck && s.unitBefore.empty() && t && !t->online.empty() &&
      answered(systemctl(os, {"set-property", "--runtime", s.unit, "AllowedCPUs=" + listText(t->online)}, nullptr))) {
    std::string again;
    if (unitReads(os, s.unit, s.unitCgroup, t->online, &again)) {
      if (said) *said = s.unit + " AllowedCPUs= did not reset (" + seen + "): set to every CPU, " + listText(t->online);
      return true;
    }
    seen = again;
  }
  if (said) *said = "could not give " + s.unit + " its CPUs back: " + seen;
  return false;
}

/* serve's process tree from `root`: (pid, one of our own programs). A game's process is not even looked at, nor anything under
   it */
std::vector<std::pair<long, bool>> treeOf(const Os &os, long root, const std::string &selfExe) {
  std::map<long, std::vector<long>> children;
  for (long pid : numbersIn(os.proc)) children[ppidOf(os, pid)].push_back(pid);
  std::vector<long> todo = {root};
  std::vector<std::pair<long, bool>> tree;
  while (!todo.empty() && tree.size() < 100000) {
    const long pid = todo.back();
    todo.pop_back();
    if (pid != root && isGame(os, pid, selfExe)) continue;
    tree.push_back({pid, pid == root || ours(os, pid, selfExe)});
    for (long c : children[pid]) todo.push_back(c);
  }
  return tree;
}

bool knownTask(const State &s, long tid) {
  for (const TaskMove &m : s.tasks)
    if (m.tid == tid) return true;
  return false;
}

/* the threads in `tree` that have exactly our helpers' mask and are not recorded yet: started since by a thread we placed, so
   they inherited it. Recorded with `before` so they go back with the others; nothing new is placed */
int collectInheritedIn(const Os &os, const std::vector<std::pair<long, bool>> &tree, const CpuSet &before, State *s) {
  int inherited = 0;
  if (s->helpers.empty() || before.empty()) return 0;
  for (const auto &entry : tree) {
    const long pid = entry.first;
    for (long tid : numbersIn(os.proc + "/" + std::to_string(pid) + "/task")) {
      CpuSet now;
      if (knownTask(*s, tid) || !cpusOf(os, pid, tid, &now) || now != s->helpers) continue;
      TaskMove m;
      m.pid = pid, m.tid = tid, m.given = s->helpers, m.before = before;
      m.start = startOf(os.proc + "/" + std::to_string(pid) + "/task/" + std::to_string(tid) + "/stat");
      s->tasks.push_back(m), ++inherited;
    }
  }
  return inherited;
}

/* the systemd part of a state whose unit could not be given its CPUs back: kept, and tried again later */
State unitPart(const State &s) {
  State u;
  u.session = s.session, u.helpers = s.helpers;
  u.method = "systemd", u.unit = s.unit, u.unitBefore = s.unitBefore, u.unitCgroup = s.unitCgroup;
  u.unitPending = true;
  return u;
}

/* the processes of the recorded threads that still run (their main thread recorded with the same start), as a tree to look
   for threads started since that inherited our mask: the game's helpers outside serve's tree too */
std::vector<std::pair<long, bool>> recordedProcesses(const Os &os, const State &s) {
  std::vector<std::pair<long, bool>> out;
  for (const TaskMove &m : s.tasks)
    if (m.tid == m.pid && m.start != 0 && startOf(os.proc + "/" + std::to_string(m.pid) + "/stat") == m.start) out.push_back({m.pid, false});
  return out;
}

/* each moved thread back, when it is still the same thread and still has what we gave it */
void restoreTasks(const Os &os, const State &s, int *back, int *left) {
  for (const TaskMove &m : s.tasks) {
    CpuSet now;
    const std::string stat = os.proc + "/" + std::to_string(m.pid) + "/task/" + std::to_string(m.tid) + "/stat";
    if (startOf(stat) == m.start && m.start != 0 && cpusOf(os, m.pid, m.tid, &now) && mayRestore(now, m.given) && os.setAffinity &&
        os.setAffinity(m.tid, m.before))
      ++*back;
    else
      ++*left;
  }
}

bool readMachine(const Os &os, const std::string &machine, bool *pinned, std::string *why) {
  if (machine.empty() || machine.find('/') != std::string::npos || machine[0] == '.') {
    *why = "not a machine name: " + machine;
    return false;
  }
  const std::string path = os.machines + "/" + machine + "/machine.json";
  json::Value v;
  if (!json::parse(readAll(path), v) || !v.isObject()) {
    *why = "no Guesthouse machine \"" + machine + "\" (" + path + ")";
    return false;
  }
  *pinned = v.flag("vcache_pin");
  return true;
}

/* runs the action; no lock taken, no state written. `gone`: it failed because the machine is off (Guesthouse says so) */
bool runVmAction(const Os &os, const std::string &tmpl, const std::string &machine, const std::string &target, std::string *said,
                 bool *gone = nullptr) {
  if (gone) *gone = false;
  const std::vector<std::string> argv = vmCommand(tmpl, machine, target == "cache" ? "vcache" : "all");
  if (argv.empty()) {
    *said = "Guesthouse has no action yet to move a running machine's vCPUs (it is proposed upstream). When it has one, "
            "name it in serve.conf: cpu_vm_action = COMMAND {machine} {target}  ({target} is vcache or all)";
    return false;
  }
  std::string out;
  const int rc = os.run ? os.run(argv, &out, kVmDeadline) : -1;
  if (rc != 0) {
    *said = "the VM action failed (exit " + std::to_string(rc) + "): " + trim(out);
    if (gone) *gone = out.find(" is off") != std::string::npos;
    return false;
  }
  *said = target == "cache" ? "VM " + machine + ": its vCPUs on the cache CCD" : "VM " + machine + ": its vCPUs back on every CPU";
  return true;
}

/* a machine's vCPUs back where its start puts them. True when nothing is left to give back: done, or the machine is off (its
   next start places them anew). False keeps it in the state, to be tried again */
bool vmBack(const Os &os, const std::string &tmpl, const std::string &machine, std::string *said) {
  bool gone = false;
  if (runVmAction(os, tmpl, machine, "restore", said, &gone)) return true;
  if (gone) {
    *said = "VM " + machine + " is off: nothing to give back";
    return true;
  }
  *said = "VM " + machine + ": its vCPUs not back yet, " + *said + " (kept, tried again)";
  return false;
}

}  // namespace

/* ---- the state file ---- */
std::string statePath(const Os &os) { return os.runDir + "/cpu-placement.json"; }

std::string stateJson(const State &s) {
  auto num = [](unsigned long long n) {
    json::Value v;
    v.kind = json::Value::Number, v.s = std::to_string(n);
    return v;
  };
  json::Value o = json::Value::object();
  o.at("version") = num(1);
  o.at("session") = num((unsigned long long)s.session);
  o.at("helpers") = json::Value::str(listText(s.helpers));
  o.at("method") = json::Value::str(s.method);
  o.at("unit") = json::Value::str(s.unit);
  o.at("unit_cgroup") = json::Value::str(s.unitCgroup);
  o.at("unit_before") = json::Value::str(s.unitBefore);
  o.at("unit_pending") = json::Value::boolean(s.unitPending);
  json::Value tasks = json::Value::array();
  for (const TaskMove &m : s.tasks) {
    json::Value t = json::Value::object();
    t.at("pid") = num((unsigned long long)m.pid);
    t.at("tid") = num((unsigned long long)m.tid);
    t.at("start") = num(m.start);
    t.at("before") = json::Value::str(listText(m.before));
    t.at("given") = json::Value::str(listText(m.given));
    tasks.items.push_back(t);
  }
  o.at("tasks") = tasks;
  o.at("owner") = num((unsigned long long)s.owner);
  o.at("owner_start") = num(s.ownerStart);
  o.at("free") = json::Value::str(listText(s.free));
  json::Value vms = json::Value::array(), pending = json::Value::array();
  for (const std::string &m : s.vms) vms.items.push_back(json::Value::str(m));
  for (const std::string &m : s.vmsPending) pending.items.push_back(json::Value::str(m));
  o.at("vms") = vms;
  o.at("vms_pending") = pending;
  return json::write(o) + "\n";
}

bool parseState(const std::string &text, State *out) {
  json::Value v;
  if (!json::parse(text, v) || !v.isObject()) return false;
  auto number = [](const json::Value *x) { return x && x->kind == json::Value::Number ? std::strtoull(x->s.c_str(), nullptr, 10) : 0ULL; };
  State s;
  s.session = (long)number(v.get("session"));
  if (!parseList(v.text("helpers"), &s.helpers)) return false;
  s.method = v.text("method");
  s.unit = v.text("unit");
  s.unitCgroup = v.text("unit_cgroup");
  s.unitBefore = v.text("unit_before");
  s.unitPending = v.flag("unit_pending");
  if (const json::Value *tasks = v.get("tasks"); tasks && tasks->isArray())
    for (const json::Value &t : tasks->items) {
      TaskMove m;
      m.pid = (long)number(t.get("pid")), m.tid = (long)number(t.get("tid")), m.start = number(t.get("start"));
      if (m.pid > 0 && m.tid > 0 && parseList(t.text("before"), &m.before) && parseList(t.text("given"), &m.given)) s.tasks.push_back(m);
    }
  s.owner = (long)number(v.get("owner"));
  s.ownerStart = number(v.get("owner_start"));
  if (!parseList(v.text("free"), &s.free)) s.free.clear();
  if (const json::Value *vms = v.get("vms"); vms && vms->isArray())
    for (const json::Value &m : vms->items)
      if (m.kind == json::Value::String && !m.s.empty()) s.vms.push_back(m.s);
  if (const json::Value *vms = v.get("vms_pending"); vms && vms->isArray())
    for (const json::Value &m : vms->items)
      if (m.kind == json::Value::String && !m.s.empty()) s.vmsPending.push_back(m.s);
  if (s.method == "systemd" && s.unit.empty()) return false;
  *out = s;
  return true;
}

/* ---- the real system ---- */
Os systemOs() {
  Os os;
  const char *rt = std::getenv("XDG_RUNTIME_DIR");
  os.runDir = rt && *rt ? std::string(rt) + "/spatialhub" : "/tmp/spatialhub-" + std::to_string((long)::getuid());
  const char *data = std::getenv("XDG_DATA_HOME"), *home = std::getenv("HOME");
  os.machines = (data && *data ? std::string(data) : std::string(home ? home : "") + "/.local/share") + "/guesthouse/machines";
  os.self = (long)::getpid();
  os.systemd = ::access("/run/systemd/system", F_OK) == 0 && rt && *rt && ::access((std::string(rt) + "/systemd").c_str(), F_OK) == 0;
  os.setAffinity = [](long tid, const CpuSet &cpus) {
    cpu_set_t *set = CPU_ALLOC(kMaxCpu + 1);
    if (!set) return false;
    const size_t size = CPU_ALLOC_SIZE(kMaxCpu + 1);
    CPU_ZERO_S(size, set);
    for (int c : cpus)
      if (c >= 0 && c <= kMaxCpu) CPU_SET_S(c, size, set);
    const bool ok = ::sched_setaffinity((pid_t)tid, size, set) == 0;
    CPU_FREE(set);
    return ok;
  };
  os.run = [](const std::vector<std::string> &argv, std::string *out, double deadline) {
    int pipefd[2];
    if (argv.empty() || ::pipe2(pipefd, O_CLOEXEC) != 0) return -1;
    std::vector<char *> v;   /* ready before fork: the child of a threaded serve allocates nothing */
    for (const std::string &a : argv) v.push_back(const_cast<char *>(a.c_str()));
    v.push_back(nullptr);
    const pid_t child = ::fork();
    if (child < 0) {
      ::close(pipefd[0]), ::close(pipefd[1]);
      return -1;
    }
    if (child == 0) {
      ::dup2(pipefd[1], 1), ::dup2(pipefd[1], 2);
      const int null = ::open("/dev/null", O_RDONLY);
      if (null >= 0) ::dup2(null, 0);
      ::execvp(v[0], v.data());
      ::_exit(127);
    }
    ::close(pipefd[1]);
    std::string text;
    char buf[4096];
    double waited = 0.0;   /* past `deadline` the command is killed: a wedged user manager must not hold serve's loop */
    int status = 0;
    bool done = false;
    while (!done) {
      struct pollfd p = {pipefd[0], POLLIN, 0};
      const int r = ::poll(&p, 1, 100);
      if (r > 0) {
        const ssize_t n = ::read(pipefd[0], buf, sizeof buf);
        if (n > 0) text.append(buf, (size_t)n);
        else done = true;
      } else if (r == 0 && (waited += 0.1) >= deadline) {
        ::kill(child, SIGKILL);
        done = true;
      } else if (r < 0 && errno != EINTR) done = true;
    }
    ::close(pipefd[0]);
    while (::waitpid(child, &status, 0) < 0 && errno == EINTR) {}
    if (out) *out = text;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
  };
  os.log = [](const std::string &line) {
    std::fprintf(stderr, "%s %s\n", kTag, line.c_str());
    std::fflush(stderr);
  };
  return os;
}

/* ---- the wrapper's side ---- */
unsigned long long startTime(const Os &os, long pid) { return startOf(os.proc + "/" + std::to_string(pid) + "/stat"); }

bool isAlive(const Os &os, const Marker &m) { return m.pid > 0 && m.start != 0 && startTime(os, m.pid) == m.start; }

std::vector<Marker> readMarkers(const Os &os) {
  std::vector<Marker> out;
  if (DIR *d = ::opendir(os.runDir.c_str())) {
    while (const dirent *e = ::readdir(d)) {
      const std::string n = e->d_name;
      Marker m;
      if (n.rfind(kMarkerPrefix, 0) == 0 && n.find(".tmp") == std::string::npos && parseMarker(readAll(os.runDir + "/" + n), &m)) out.push_back(m);
    }
    ::closedir(d);
  }
  std::sort(out.begin(), out.end(), [](const Marker &a, const Marker &b) { return a.start > b.start; });   /* newest first */
  return out;
}

std::vector<CpuSet> helperSets(const Os &os) {
  std::vector<CpuSet> out;
  for (const Marker &m : readMarkers(os))
    if (!m.helpers.empty() && isAlive(os, m)) out.push_back(m.helpers);
  const State s = loadState(os);
  if (!s.helpers.empty()) out.push_back(s.helpers);
  return out;
}

SessionMarker::SessionMarker(const Os &os, Marker m) {
  ::mkdir(os.runDir.c_str(), 0700);
  const std::string path = os.runDir + "/" + kMarkerPrefix + std::to_string(m.pid);
  if (writeAtomic(path, markerText(m))) path_ = path;
}
SessionMarker::~SessionMarker() {
  if (!path_.empty()) ::unlink(path_.c_str());
}

bool SessionMarker::rewrite(const Marker &m) { return !path_.empty() && writeAtomic(path_, markerText(m)); }

int placeMakoHost(const Os &os, long session, const std::string &hostPath, const CpuSet &game, const CpuSet &helpers) {
  if (game.empty() || helpers.empty() || !os.setAffinity) return 0;
  const std::string tag = std::string(kSessionVar) + "=" + std::to_string(session);
  int moved = 0;
  for (long pid : numbersIn(os.proc)) {
    const std::string exe = exeOf(os, pid);   /* another user's process cannot be read: left out */
    if (exe.empty() || (baseName(exe) != "mako-fg-host" && (hostPath.empty() || exe != hostPath))) continue;
    const std::vector<std::string> env = zeroSeparated(readAll(os.proc + "/" + std::to_string(pid) + "/environ"));
    if (std::find(env.begin(), env.end(), tag) == env.end()) continue;   /* another game's */
    for (long tid : numbersIn(os.proc + "/" + std::to_string(pid) + "/task")) {
      CpuSet now;
      if (cpusOf(os, pid, tid, &now) && now == game && os.setAffinity(tid, helpers)) ++moved;
    }
  }
  return moved;
}

bool pinSelf(const CpuSet &cpus) {
  /* in a fork child: nothing allocated */
  cpu_set_t set;
  CPU_ZERO(&set);
  int n = 0;
  for (int c : cpus)
    if (c >= 0 && c < CPU_SETSIZE) CPU_SET(c, &set), ++n;
  return n > 0 && ::sched_setaffinity(0, sizeof set, &set) == 0;
}

/* ---- serve's side ---- */
Controller::Controller(Os os, Topology topo) : os_(std::move(os)), topo_(std::move(topo)) {
  /* serve's own user unit, when it runs in one (…/user@1000.service/app.slice/odysseyvk-serve.service) */
  const std::string cg = cgroupOf(os_, os_.self);
  const size_t slash = cg.find_last_of('/');
  const std::string last = slash == std::string::npos ? std::string() : cg.substr(slash + 1);
  const bool service = last.size() > 8 && last.compare(last.size() - 8, 8, ".service") == 0 && last.rfind("user@", 0) != 0;
  if (os_.systemd && service && cg.find("/user@") != std::string::npos) unit_ = last, unitCgroup_ = cg;
}

void Controller::say(const std::string &line) {
  if (os_.log && line != lastSaid_) os_.log(line);
  lastSaid_ = line;
}

void Controller::save() { saveState(os_, state_); }

Controller::~Controller() {
  if (running_) end();
}

void Controller::begin() {
  running_ = true;
  Lock lock(os_, true);
  state_ = loadState(os_);
  if (!state_.empty()) restore("an earlier serve left them placed", true);
  CpuSet mine;
  if (cpusOf(os_, os_.self, os_.self, &mine)) free_ = mine;
  if (free_.empty()) free_ = topo_.online;
  if (os_.log)
    os_.log("two L3 sizes: CPUs " + listText(topo_.cache) + " (" + sizeText(topo_.cacheKiB) + ") and " + listText(topo_.other) + " (" +
            sizeText(topo_.otherKiB) + "); games go to their CCD while played, our helpers " +
            (unit_.empty() ? std::string("by thread") : "through " + unit_ + " AllowedCPUs") + "; amd_x3d_mode is left as it is");
}

void Controller::end() {
  running_ = false;
  Lock lock(os_, true);
  state_ = loadState(os_);
  if (!state_.empty()) restore("serve stops", true);
}

bool Controller::unitHoldsOthers() const {
  if (unitCgroup_.empty()) return true;
  const std::string selfExe = exeOf(os_, os_.self);
  std::vector<long> pids;
  pidsUnder(os_.cgroup + unitCgroup_, &pids);
  const double uptime = std::atof(readLine(os_.proc + "/uptime").c_str());
  const double tick = (double)::sysconf(_SC_CLK_TCK);
  for (long pid : pids) {
    if (isGame(os_, pid, selfExe)) return true;
    if (ours(os_, pid, selfExe)) continue;
    /* a command serve runs for a moment (systemctl, kscreen-doctor) goes with it; a program that stays (a Steam started
       from the hub) would hold its own games on our side */
    const double age = tick > 0 ? uptime - (double)startTime(os_, pid) / tick : 1e9;
    if (age >= kForeignGrace) return true;
  }
  return pids.empty();
}

void Controller::apply(const CpuSet &helpers, long session) {
  if (state_.unitPending) return;   /* the unit has not got its CPUs back yet: nothing new until it has */
  state_.session = session, state_.helpers = helpers;
  state_.unit.clear(), state_.unitBefore.clear(), state_.unitCgroup.clear(), state_.tasks.clear();
  if (!unit_.empty() && unitFailedFor_ != session && !unitHoldsOthers()) {
    std::string before;
    if (systemctl(os_, {"show", "-p", "AllowedCPUs", "--value", unit_}, &before) == 0) {
      before = trim(before);
      /* every CPU (or more) restricts nothing: that is what restoreUnit() leaves when the empty reset does not take, so it is
         ours, and the unit counts as having none (its restore tries the empty reset again) */
      CpuSet listed;
      const bool everything = !before.empty() && parseList(before, &listed) && !topo_.online.empty() &&
                              std::includes(listed.begin(), listed.end(), topo_.online.begin(), topo_.online.end());
      if (everything) before.clear();
      if (!before.empty()) {
        /* somebody set it: theirs, and our helpers stay with it for this session */
        state_.method.clear();
        leftAlone_ = session;
        say(unit_ + " already has AllowedCPUs=" + before + ", not ours: leaving our helpers there for this game");
        return;
      }
      state_.method = "systemd", state_.unit = unit_, state_.unitCgroup = unitCgroup_, state_.free = free_;
      save();   /* first what is about to change: a crash in between still gives it back */
      const int rc = systemctl(os_, {"set-property", "--runtime", unit_, "AllowedCPUs=" + listText(helpers)}, nullptr);
      std::string seen;
      bool stuck = !answered(rc);
      if (!stuck && unitReads(os_, unit_, unitCgroup_, helpers, &seen, &stuck)) {
        say("our helpers on CPUs " + listText(helpers) + " while the game runs (" + unit_ + " AllowedCPUs)");
        return;
      }
      if (stuck) {
        /* the user manager stopped answering after the set was asked for: it may still apply it. Kept as a restore to retry
           (with a growing gap), without waiting on more systemctl calls now */
        unitFailedFor_ = session;
        state_ = unitPart(state_);
        save();
        say("systemctl stopped answering while placing our helpers: " + unit_ + " is given back as soon as it answers again");
        return;
      }
      unitFailedFor_ = session;   /* this game's helpers go thread by thread from now on */
      std::string undo;
      if (!restoreUnit(os_, state_, &topo_, &undo)) {
        /* the unit may still hold part of what was asked: remembered, and given back before anything else is placed */
        state_ = unitPart(state_);
        save();
        say("set-property did not take (" + seen + ") and " + undo + "; trying again shortly, nothing else placed meanwhile");
        return;
      }
      if (os_.log) os_.log("set-property did not take (" + seen + "): moving our helpers thread by thread instead");
      state_.unit.clear(), state_.unitCgroup.clear();
    }
  }
  state_.method = "tasks";
  state_.owner = os_.self, state_.ownerStart = startTime(os_, os_.self), state_.free = free_;
  save();
  rescan(true);
}

int Controller::collectInherited() {
  const int n = collectInheritedIn(os_, treeOf(os_, os_.self, exeOf(os_, os_.self)), free_, &state_);
  if (n) save();
  return n;
}

void Controller::rescan(bool first) {
  const std::string selfExe = exeOf(os_, os_.self);
  /* serve's tree. Our own programs are placed; a program that is not ours (a Steam or an mpv started from the hub) is never
     placed, only given back what it inherited from us if it started during the game; a game's process is not even looked at */
  const std::vector<std::pair<long, bool>> tree = treeOf(os_, os_.self, selfExe);
  size_t mine = 0;
  for (const auto &entry : tree) mine += entry.second;
  const int inherited = collectInheritedIn(os_, tree, free_, &state_);
  int moved = 0, narrowed = 0;
  for (const auto &[pid, own] : tree)
    for (long tid : numbersIn(os_.proc + "/" + std::to_string(pid) + "/task")) {
      if (!own || knownTask(state_, tid)) continue;
      CpuSet now;
      if (!cpusOf(os_, pid, tid, &now)) continue;
      TaskMove m;
      m.pid = pid, m.tid = tid, m.given = state_.helpers;
      m.start = startOf(os_.proc + "/" + std::to_string(pid) + "/task/" + std::to_string(tid) + "/stat");
      if (!mayPlace(now, free_)) {
        ++narrowed;
        continue;
      }
      m.before = now;
      if (os_.setAffinity && os_.setAffinity(tid, state_.helpers)) state_.tasks.push_back(m), ++moved;
    }
  if (moved || inherited) save();
  if (first || moved)
    say("our helpers on CPUs " + listText(state_.helpers) + " while the game runs: " + std::to_string(moved) + " threads of " +
        std::to_string(mine) + " processes moved" +
        (narrowed ? ", " + std::to_string(narrowed) + " left with a narrower mask of their own" : std::string()));
}

void Controller::placeExtras(const std::vector<Marker> &live, const CpuSet &want) {
  int moved = 0, inherited = 0;
  std::string pids;
  for (const Marker &m : live) {
    if (m.helpers != want) continue;
    for (const auto &[pid, start] : m.extras) {
      /* named by the game's wrapper, which found it; checked by its start time, so a reused pid is not it */
      if (pid <= 1 || pid == os_.self || startTime(os_, pid) != start) continue;
      inherited += collectInheritedIn(os_, {{pid, false}}, free_, &state_);
      int here = 0;
      for (long tid : numbersIn(os_.proc + "/" + std::to_string(pid) + "/task")) {
        CpuSet now;
        if (knownTask(state_, tid) || !cpusOf(os_, pid, tid, &now) || !mayPlace(now, free_)) continue;
        TaskMove t;
        t.pid = pid, t.tid = tid, t.before = now, t.given = want;
        t.start = startOf(os_.proc + "/" + std::to_string(pid) + "/task/" + std::to_string(tid) + "/stat");
        if (os_.setAffinity && os_.setAffinity(tid, want)) state_.tasks.push_back(t), ++here;
      }
      if (here) moved += here, pids += (pids.empty() ? "" : ", ") + std::to_string(pid);
    }
  }
  if (moved || inherited) save();
  if (moved) say("the game's helpers outside serve (pid " + pids + ") on CPUs " + listText(want) + ": " + std::to_string(moved) + " threads moved");
}

void Controller::restore(const std::string &why, bool vms) {
  std::string said;
  bool unitBack = true;
  if (state_.method == "systemd") {
    unitBack = restoreUnit(os_, state_, &topo_, &said);
    if (!state_.tasks.empty()) {
      /* the game's helpers outside the unit (Neural Forge's app), placed thread by thread */
      collectInheritedIn(os_, recordedProcesses(os_, state_), free_, &state_);
      int back = 0, left = 0;
      restoreTasks(os_, state_, &back, &left);
      said += "; " + std::to_string(back) + " threads of the game's helpers back" + (left ? ", " + std::to_string(left) + " gone or changed since" : std::string());
    }
  } else if (state_.method == "tasks") {
    /* what serve or the viewer started since the last look (a viewer brought back right after the game) inherited our mask, and
       what the game's helpers outside serve's tree started */
    collectInherited();
    if (collectInheritedIn(os_, recordedProcesses(os_, state_), free_, &state_)) save();
    int back = 0, left = 0;
    restoreTasks(os_, state_, &back, &left);
    said = std::to_string(back) + " threads back on their CPUs" +
           (left ? ", " + std::to_string(left) + " gone or changed since (left as they are)" : std::string());
  }
  if (!state_.method.empty())
    say(unitBack ? "our helpers back on every CPU (" + why + "): " + said
                 : "our helpers not back yet (" + why + "): " + said + "; trying again shortly");
  std::vector<std::string> keep = state_.vms, pending = state_.vmsPending;
  if (vms) {
    /* a machine is forgotten only once its vCPUs are back or it is off; the others are tried again from step() */
    std::vector<std::string> all = state_.vms;
    all.insert(all.end(), state_.vmsPending.begin(), state_.vmsPending.end());
    keep.clear(), pending.clear();
    for (const std::string &m : all) {
      std::string vm;
      if (!vmBack(os_, vmAction_, m, &vm) && std::find(pending.begin(), pending.end(), m) == pending.end()) pending.push_back(m);
      say(vm + " (" + why + ")");
    }
  }
  /* the unit's part stays until it really is back: forgetting it would leave serve on the other CCD for the whole login, and
     the next game would take that AllowedCPUs for the user's own */
  state_ = unitBack ? State{} : unitPart(state_);
  state_.vms = keep;   /* a VM's vCPUs follow its own scene, not the Linux game's end */
  state_.vmsPending = pending;
  save();
}

void Controller::step(double now) {
  if (!topo_.split()) return;
  Lock lock(os_, false);
  if (!lock) return;   /* `spatialhub cpu` is at it: next time */
  state_ = loadState(os_);   /* the file rules: `spatialhub cpu restore` may have emptied it */
  const auto hold = readHold(os_);
  std::vector<Marker> live;
  bool held = false;
  for (const Marker &m : readMarkers(os_)) {
    if (!isAlive(os_, m)) {
      ::unlink((os_.runDir + "/" + kMarkerPrefix + std::to_string(m.pid)).c_str());   /* a wrapper that was killed */
      continue;
    }
    lastLive_ = now;
    bool isHeld = false;
    for (const auto &[pid, start] : hold) isHeld = isHeld || (pid == m.pid && start == m.start);
    if (isHeld) held = true;
    else if (m.pid != leftAlone_) live.push_back(m);
  }
  if (!hold.empty() && !held) ::unlink((os_.runDir + "/cpu-hold").c_str());
  if (!state_.vmsPending.empty() && now >= vmRetryAt_) {
    /* machines whose vCPUs did not go back (QMP silent, the machine starting or stopping): tried again, less often each time */
    std::vector<std::string> still;
    for (const std::string &m : state_.vmsPending) {
      std::string vm;
      if (!vmBack(os_, vmAction_, m, &vm)) still.push_back(m);
      say(vm);
    }
    state_.vmsPending = still;
    save();
    vmRetryGap_ = still.empty() ? 0.0 : std::min(60.0, std::max(2.0, vmRetryGap_ * 2.0));
    vmRetryAt_ = now + vmRetryGap_;
  }
  if (state_.unitPending) {
    /* giving the unit its CPUs back failed: tried again, less often each time, and nothing new is placed until it works */
    if (now >= unitRetryAt_) {
      restore("trying again");
      unitRetryGap_ = state_.unitPending ? std::min(30.0, std::max(1.0, unitRetryGap_ * 2.0)) : 0.0;
      unitRetryAt_ = now + unitRetryGap_;
    }
    if (state_.unitPending) return;
  }
  bool clash = false;
  const CpuSet want = helpersWanted(live, &clash);
  if (clash) say("two games want our helpers on different CPUs: leaving them on every CPU");
  if (!want.empty()) {
    if (state_.method.empty()) apply(want, live.front().pid);
    else if (state_.helpers != want) {
      restore("another game's plan");
      apply(want, live.front().pid);   /* nothing, while the unit's restore is pending */
    } else if (state_.method == "systemd" && unitHoldsOthers()) {
      restore("something that is not ours started in " + state_.unit);
      apply(want, live.front().pid);
    } else if (state_.method == "tasks" && now - lastScan_ >= kRescan) {
      lastScan_ = now;
      rescan(false);
    }
    if (!state_.method.empty() && !state_.unitPending) placeExtras(live, want);
  } else if (!state_.method.empty() && (!live.empty() || clash || now - lastLive_ >= kRestoreAfter)) {
    restore(live.empty() && !clash ? "no game for " + std::to_string((int)kRestoreAfter) + " s" : "the game asks for nothing");
  } else if (state_.method == "tasks" && now - lastScan_ >= kRescan) {
    lastScan_ = now;   /* the grace after a game: nothing new is placed, but what starts now is recorded to go back */
    collectInherited();
  }
  if (live.empty() && leftAlone_) {
    bool still = false;
    for (const Marker &m : readMarkers(os_)) still = still || (m.pid == leftAlone_ && isAlive(os_, m));
    if (!still) leftAlone_ = 0;
  }
}

void Controller::guestScene(const std::string &machine, bool fullscreenGame, double now) {
  if (!topo_.split()) return;
  const int change = gates_[machine].step(fullscreenGame, now);
  if (!change) return;
  Lock lock(os_, true);
  state_ = loadState(os_);
  const bool placed = std::find(state_.vms.begin(), state_.vms.end(), machine) != state_.vms.end();
  if (change > 0 && !placed) {
    for (const Marker &m : readMarkers(os_))
      if (isAlive(os_, m) && !m.game.empty() && within(m.game, topo_.cache)) {
        say("VM " + machine + ": a Linux game holds the cache CCD, its vCPUs stay where they are");
        gates_[machine] = SceneGate{};   /* counted again from now: once that game ends, the VM's game gets the CCD */
        gates_[machine].step(true, now);
        return;
      }
    bool pinned = false;
    std::string why;
    if (!readMachine(os_, machine, &pinned, &why)) return say("VM: " + why);
    if (pinned) return say("VM " + machine + ": Guesthouse pins its vCPUs itself (Core Pinning): leaving it");
    /* first what is about to change: an action that fails or is killed halfway may have moved part of the threads */
    state_.vms.push_back(machine);
    state_.vmsPending.erase(std::remove(state_.vmsPending.begin(), state_.vmsPending.end(), machine), state_.vmsPending.end());
    save();
    if (!runVmAction(os_, vmAction_, machine, "cache", &why)) {
      std::string back;
      state_.vms.erase(std::remove(state_.vms.begin(), state_.vms.end(), machine), state_.vms.end());
      if (!vmBack(os_, vmAction_, machine, &back)) state_.vmsPending.push_back(machine);
      save();
      why += "; " + back;
    }
    say(why);
  } else if (change < 0 && placed) {
    std::string why;
    state_.vms.erase(std::remove(state_.vms.begin(), state_.vms.end(), machine), state_.vms.end());
    if (!vmBack(os_, vmAction_, machine, &why) && std::find(state_.vmsPending.begin(), state_.vmsPending.end(), machine) == state_.vmsPending.end())
      state_.vmsPending.push_back(machine);
    save();
    say(why + " (no fullscreen game for " + std::to_string((int)kVmStop) + " s)");
  }
}

/* ---- the commands ---- */
std::string statusText(const Os &os, const Topology &t, const std::map<std::string, std::string> &conf) {
  std::ostringstream o;
  auto value = [&](const char *k, const char *def) {
    const auto it = conf.find(k);
    return it == conf.end() || trim(it->second).empty() ? std::string(def) : trim(it->second);
  };
  if (!t.split()) {
    o << "L3 cache   one size on every CPU: nothing to place\n";
    return o.str();
  }
  o << "L3 cache   CPUs " << listText(t.cache) << ": " << sizeText(t.cacheKiB) << " · CPUs " << listText(t.other) << ": " << sizeText(t.otherKiB)
    << "\n";
  std::string mode;
  if (DIR *d = ::opendir((os.sys + "/devices/platform").c_str())) {
    while (const dirent *e = ::readdir(d))
      if (mode.empty()) mode = readLine(os.sys + "/devices/platform/" + e->d_name + "/amd_x3d_mode");
    ::closedir(d);
  }
  o << "x3d mode   " << (mode.empty() ? std::string("(no amd_x3d_mode)") : mode) << " (read only: never written)\n";
  o << "settings   cpu_placement = " << (placementOn(conf) ? "on" : "off (cpu_placement = on in serve.conf turns it on)")
    << " · cpu_helpers = " << value("cpu_helpers", "other_ccd")
    << " · cpu_vm_action = " << value("cpu_vm_action", "(none yet)") << "\n";
  const auto hold = readHold(os);
  bool any = false;
  for (const Marker &m : readMarkers(os)) {
    if (!isAlive(os, m)) continue;
    bool held = false;
    for (const auto &[pid, start] : hold) held = held || (pid == m.pid && start == m.start);
    o << "game       " << (m.appid.empty() ? std::string("(no id)") : m.appid) << ", wrapper pid " << m.pid << ": " << m.why
      << (held ? " [held by `spatialhub cpu restore`]" : "") << "\n";
    any = true;
  }
  if (!any) o << "game       none running: nothing placed\n";
  const State s = loadState(os);
  if (s.method == "systemd")
    o << "placed     our helpers on CPUs " << listText(s.helpers) << " through " << s.unit << " AllowedCPUs (before: "
      << (s.unitBefore.empty() ? std::string("none") : s.unitBefore) << ")"
      << (s.unitPending ? "; giving it back failed, serve tries again" : "")
      << (s.tasks.empty() ? std::string() : "; " + std::to_string(s.tasks.size()) + " threads of the game's helpers") << "\n";
  else if (s.method == "tasks")
    o << "placed     our helpers on CPUs " << listText(s.helpers) << ": " << s.tasks.size() << " threads\n";
  else
    o << "placed     our helpers on every CPU\n";
  for (const std::string &m : s.vms) o << "vm         " << m << ": vCPUs on the cache CCD (moved by SpatialHub)\n";
  for (const std::string &m : s.vmsPending) o << "vm         " << m << ": giving its vCPUs back failed; serve tries again\n";
  if (DIR *d = ::opendir(os.machines.c_str())) {
    std::vector<std::string> names;
    while (const dirent *e = ::readdir(d))
      if (e->d_name[0] != '.') names.push_back(e->d_name);
    ::closedir(d);
    std::sort(names.begin(), names.end());
    for (const std::string &n : names) {
      bool pinned = false;
      std::string why;
      if (readMachine(os, n, &pinned, &why))
        o << "machine    " << n
          << (pinned ? ": Guesthouse pins its vCPUs itself (Core Pinning), left alone"
                     : ": Core Pinning off; its vCPUs can go to the cache CCD (`spatialhub cpu vm " + n + " cache`)")
          << "\n";
    }
  }
  return o.str();
}

bool restoreAll(const Os &os, const std::string &vmActionTmpl, std::string *said) {
  Lock lock(os, true);
  State s = loadState(os);
  std::ostringstream o;
  bool ok = true, unitBack = true;
  if (s.method == "systemd") {
    std::string line;
    const Topology t = readTopology(os.sys);
    unitBack = restoreUnit(os, s, &t, &line);
    ok = unitBack && ok;
    o << line << (unitBack ? "" : " (kept in the state file: serve tries again, or run `spatialhub cpu restore` again)") << "\n";
    if (!s.tasks.empty()) {
      collectInheritedIn(os, recordedProcesses(os, s), s.free.empty() ? t.online : s.free, &s);
      int back = 0, left = 0;
      restoreTasks(os, s, &back, &left);
      o << back << " threads of the game's helpers back on their CPUs" << (left ? ", " + std::to_string(left) + " gone or changed since" : std::string()) << "\n";
    }
  } else if (s.method == "tasks") {
    /* what the serve that placed them started since its last look inherited our mask: it goes back too */
    const CpuSet before = s.free.empty() ? readTopology(os.sys).online : s.free;
    if (s.owner > 0 && s.ownerStart != 0 && startTime(os, s.owner) == s.ownerStart)
      collectInheritedIn(os, treeOf(os, s.owner, exeOf(os, s.owner)), before, &s);
    collectInheritedIn(os, recordedProcesses(os, s), before, &s);
    int back = 0, left = 0;
    restoreTasks(os, s, &back, &left);
    o << back << " threads back on their CPUs" << (left ? ", " + std::to_string(left) + " gone or changed since" : std::string()) << "\n";
  }
  std::vector<std::string> vmsLeft, vms = s.vms;
  vms.insert(vms.end(), s.vmsPending.begin(), s.vmsPending.end());
  for (const std::string &m : vms) {
    std::string line;
    if (!vmBack(os, vmActionTmpl, m, &line)) {
      ok = false;
      if (std::find(vmsLeft.begin(), vmsLeft.end(), m) == vmsLeft.end()) vmsLeft.push_back(m);
      line += "; kept in the state file: serve tries again, or run `spatialhub cpu restore` again";
    }
    o << line << "\n";
  }
  /* the games still running keep their own pin (it is never taken back); serve leaves their helpers alone from now on */
  std::string hold;
  for (const Marker &m : readMarkers(os))
    if (isAlive(os, m)) hold += std::to_string(m.pid) + " " + std::to_string(m.start) + "\n";
  if (!hold.empty()) {
    writeAtomic(os.runDir + "/cpu-hold", hold);
    o << "the running game keeps the pin it started with; serve leaves our helpers alone until it ends\n";
  }
  State left = unitBack ? State{} : unitPart(s);
  left.vmsPending = vmsLeft;
  saveState(os, left);
  if (s.empty()) o << "nothing was placed\n";
  if (said) *said = o.str();
  return ok;
}

bool moveVm(const Os &os, const Topology &t, const std::string &actionTmpl, const std::string &machine, const std::string &target,
            std::string *said) {
  if (target != "cache" && target != "restore") return *said = "the target is cache or restore", false;
  if (!t.split()) return *said = "this CPU has one L3 size: nothing to place", false;
  bool pinned = false;
  std::string why;
  if (!readMachine(os, machine, &pinned, &why)) return *said = why, false;
  if (pinned) return *said = "Guesthouse pins " + machine + "'s vCPUs itself (Core Pinning, vcache_pin): leaving it", false;
  Lock lock(os, true);
  State s = loadState(os);
  auto drop = [&machine](std::vector<std::string> *list) { list->erase(std::remove(list->begin(), list->end(), machine), list->end()); };
  if (target == "cache") {
    /* recorded first: a move that fails or is killed halfway may have moved part of the threads, and every restore must see it */
    drop(&s.vms), drop(&s.vmsPending);
    s.vms.push_back(machine);
    saveState(os, s);
    if (runVmAction(os, actionTmpl, machine, target, said)) return true;
    std::string back;
    drop(&s.vms);
    if (!vmBack(os, actionTmpl, machine, &back)) s.vmsPending.push_back(machine);
    saveState(os, s);
    *said += "; " + back;
    return false;
  }
  if (!runVmAction(os, actionTmpl, machine, target, said)) return false;
  s.vms.erase(std::remove(s.vms.begin(), s.vms.end(), machine), s.vms.end());
  s.vmsPending.erase(std::remove(s.vmsPending.begin(), s.vmsPending.end(), machine), s.vmsPending.end());
  if (target == "cache") s.vms.push_back(machine);
  saveState(os, s);
  return true;
}

}  // namespace cpuplace
