/* service_children.h — (2.8.0) what `spatialhub serve` keeps running besides the viewer: a registry of service children.

   Two kinds, ticked from serve's loop in the order they were added:
     - a BUILT-IN one: a function of serve's that runs every turn (the screen savers' keeper, which starts and stops one
       `spatialhub screensaver` per idle screen, is registered this way, with the same code it had inline);
     - a PROCESS one: a plugin's `service` (include/spatialhub/plugin.h). Started when `wanted()` says so, with
       SPATIALHUB_PLUGIN_ID, SPATIALHUB_PLUGIN_DIR, SPATIALHUB_CONFIG and SPATIALHUB_STATE in its environment; stopped with SIGTERM
       (SIGKILL two seconds later) when it is no longer wanted or serve ends; after a crash started again with a growing wait
       (1, 2, 4… up to 60 s), and left down after five crashes in a minute until serve starts again.
   No systemd is needed for any of it: serve is the supervisor (and `spatialhub service run` supervises serve where there is no
   systemd). The viewer is not here: its launch carries a panel channel, a signal mask and a dozen settings of the previous
   session, and its exit decides what comes next (main.cpp, spawnViewer).

   tools/test_service_children.cpp */
#pragma once

#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace svcchildren {

struct Process {
  std::string id;
  std::vector<std::string> argv;                            /* argv[0] is the program's full path */
  std::vector<std::pair<std::string, std::string>> env;     /* added to serve's own */
  std::function<bool()> wanted;                             /* none: always */
};

class Registry {
 public:
  void addBuiltin(const std::string &id, std::function<void(double now)> tick) { builtins_.push_back({id, std::move(tick)}); }
  void addProcess(Process p) {
    Run r;
    r.p = std::move(p);
    procs_.push_back(std::move(r));
  }
  /* one turn of serve's loop: the built-in ones, then each process started, reaped or stopped as needed */
  void tick(double now) {
    for (auto &b : builtins_) b.second(now);
    for (Run &r : procs_) step(r, now);
  }
  /* serve is ending: every process is stopped (blocking, at most two seconds each) */
  void stopAll() {
    for (Run &r : procs_) stop(r, true);
  }
  /* what the log and `spatialhub plugin list` say of each process */
  struct Status {
    std::string id;
    pid_t pid;
    int crashes;
    bool gaveUp;
  };
  std::vector<Status> status() const {
    std::vector<Status> s;
    for (const Run &r : procs_) s.push_back({r.p.id, r.pid, (int)r.crashes.size(), r.gaveUp});
    return s;
  }
  std::vector<std::string> ids() const {
    std::vector<std::string> v;
    for (const auto &b : builtins_) v.push_back(b.first);
    for (const Run &r : procs_) v.push_back(r.p.id);
    return v;
  }

  static constexpr double kCrashWindow = 60.0, kMostWait = 60.0;
  static constexpr int kMostCrashes = 5;

 private:
  struct Run {
    Process p;
    pid_t pid = -1;
    double startAt = 0.0, wait = 1.0;
    std::deque<double> crashes;   /* when each happened, within kCrashWindow */
    bool gaveUp = false;
  };
  std::vector<std::pair<std::string, std::function<void(double)>>> builtins_;
  std::vector<Run> procs_;

  static pid_t spawn(const Process &p) {
    if (p.argv.empty()) return -1;
    const pid_t pid = ::fork();
    if (pid != 0) return pid;
    ::setpgid(0, 0);
    for (const auto &[k, v] : p.env) ::setenv(k.c_str(), v.c_str(), 1);
    std::vector<char *> a;
    for (const std::string &s : p.argv) a.push_back(const_cast<char *>(s.c_str()));
    a.push_back(nullptr);
    ::execv(a[0], a.data());
    ::_exit(127);
  }
  static void stop(Run &r, bool wait) {
    if (r.pid <= 0) return;
    ::kill(r.pid, SIGTERM);
    for (int i = 0; i < 20 && wait; i++) {
      if (::waitpid(r.pid, nullptr, WNOHANG) == r.pid) {
        r.pid = -1;
        return;
      }
      ::usleep(100000);
    }
    if (wait) {
      ::kill(r.pid, SIGKILL);
      ::waitpid(r.pid, nullptr, 0);
    }
    r.pid = -1;
  }
  void step(Run &r, double now) {
    const bool want = !r.p.wanted || r.p.wanted();
    if (r.pid > 0) {
      int status = 0;
      if (::waitpid(r.pid, &status, WNOHANG) == r.pid) {
        r.pid = -1;
        const bool clean = WIFEXITED(status) && WEXITSTATUS(status) == 0;
        if (!clean) {
          r.crashes.push_back(now);
          while (!r.crashes.empty() && now - r.crashes.front() > kCrashWindow) r.crashes.pop_front();
          if ((int)r.crashes.size() >= kMostCrashes) {
            r.gaveUp = true;
            std::fprintf(stderr, "[serve] %s: %d crashes in a minute, left down until serve starts again\n", r.p.id.c_str(), kMostCrashes);
          }
          r.startAt = now + r.wait;
          r.wait = std::min(kMostWait, r.wait * 2.0);
        } else {
          r.startAt = now, r.wait = 1.0;
        }
      } else if (!want) {
        stop(r, true);
        return;
      }
    }
    if (r.pid <= 0 && want && !r.gaveUp && now >= r.startAt) {
      r.pid = spawn(r.p);
      if (r.pid > 0) std::fprintf(stderr, "[serve] %s started (process %ld)\n", r.p.id.c_str(), (long)r.pid);
    }
  }
};

}  // namespace svcchildren
