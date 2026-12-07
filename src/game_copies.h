#pragma once

/* One game per launch. A game's own launcher can start the game a second time while the first copy runs: Cyberpunk 2077's
   REDlauncher stays open a few seconds after Play (sometimes half a minute) and, under Wine, still reads the controller
   without the focus, so every A pressed in the game's intro starts another Cyberpunk2077.exe (MEASURED on 6 Dec: four copies
   from one Steam launch, each with `-launchedWithGamepad="Xbox360"`). `spatialhub game` marks its launch in the environment
   (every process of the game inherits it, also the ones Wine or pressure-vessel take away from our process tree) and stops a
   later copy of the game's executable with the same command line while the first one keeps running. A game that starts itself
   again and exits (a relaunch through Steam or its store) is left alone: its first copy is gone before the grace ends. */

#include <algorithm>
#include <cctype>
#include <csignal>
#include <cstdlib>
#include <dirent.h>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <unistd.h>
#include <vector>

namespace gamecopies {

inline constexpr const char *kSessionVar = "SPATIALHUB_GAME_SESSION";
/* a copy is stopped when the first one had already been running this long when it started, and both are still there this
   long after it started */
inline constexpr double kOlder = 0.5, kGrace = 2.0;

struct Proc {
  long pid = 0;
  double start = 0.0;    /* seconds since boot */
  std::string cmdline;   /* arguments joined by '\0' */
};

/* the file name of a command line's program, Windows or Unix path, in lower case */
inline std::string programOf(const std::string &cmdline) {
  std::string first = cmdline.substr(0, cmdline.find('\0'));
  const size_t slash = first.find_last_of("/\\");
  if (slash != std::string::npos) first.erase(0, slash + 1);
  std::transform(first.begin(), first.end(), first.begin(), [](unsigned char c) { return (char)std::tolower(c); });
  return first;
}

/* which copies to stop: those of `exe` that started at least kOlder after an older copy with the same command line, when that
   older copy is still there and kGrace has passed since the new one started */
inline std::vector<long> copiesToStop(const std::vector<Proc> &procs, const std::string &exe, double now) {
  std::string want = exe;
  std::transform(want.begin(), want.end(), want.begin(), [](unsigned char c) { return (char)std::tolower(c); });
  std::vector<long> out;
  if (want.empty()) return out;
  for (const Proc &p : procs) {
    if (programOf(p.cmdline) != want || now - p.start < kGrace) continue;
    for (const Proc &q : procs)
      if (q.pid != p.pid && q.cmdline == p.cmdline && p.start - q.start >= kOlder) {
        out.push_back(p.pid);
        break;
      }
  }
  return out;
}

inline bool readFile(const std::string &path, std::string &out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::ostringstream s;
  s << f.rdbuf();
  out = s.str();
  return true;
}

inline double uptimeNow() {
  std::string s;
  return readFile("/proc/uptime", s) ? std::atof(s.c_str()) : 0.0;
}

/* the processes of `exe` whose environment carries this launch's mark */
inline std::vector<Proc> scan(const std::string &exe, const std::string &session) {
  std::vector<Proc> out;
  std::string want = exe;
  std::transform(want.begin(), want.end(), want.begin(), [](unsigned char c) { return (char)std::tolower(c); });
  if (want.empty() || session.empty()) return out;
  static const long ticks = ::sysconf(_SC_CLK_TCK);
  const std::string mark = std::string(kSessionVar) + "=" + session;
  DIR *d = ::opendir("/proc");
  if (!d) return out;
  while (dirent *e = ::readdir(d)) {
    if (e->d_name[0] < '1' || e->d_name[0] > '9') continue;
    const std::string dir = std::string("/proc/") + e->d_name;
    Proc p;
    if (!readFile(dir + "/cmdline", p.cmdline) || p.cmdline.empty() || programOf(p.cmdline) != want) continue;
    while (!p.cmdline.empty() && p.cmdline.back() == '\0') p.cmdline.pop_back();
    std::string env, stat;
    if (!readFile(dir + "/environ", env)) continue;
    bool ours = false;
    for (size_t a = 0; a < env.size() && !ours;) {
      size_t b = env.find('\0', a);
      if (b == std::string::npos) b = env.size();
      ours = env.compare(a, b - a, mark) == 0;
      a = b + 1;
    }
    if (!ours || !readFile(dir + "/stat", stat)) continue;
    const size_t paren = stat.rfind(')');
    if (paren == std::string::npos) continue;
    std::istringstream fields(stat.substr(paren + 2));
    std::string field;
    for (int i = 3; i <= 22 && (fields >> field); i++)
      if (i == 22) p.start = std::atof(field.c_str()) / (double)(ticks > 0 ? ticks : 100);
    p.pid = std::atol(e->d_name);
    out.push_back(std::move(p));
  }
  ::closedir(d);
  return out;
}

/* one look: the copies stopped now (SIGTERM; SIGKILL for one still there at the next look) */
class Guard {
public:
  Guard(std::string exe, std::string session) : exe_(std::move(exe)), session_(std::move(session)) {}
  std::vector<long> step() {
    std::vector<long> stopped;
    if (exe_.empty() || session_.empty()) return stopped;
    const std::vector<Proc> procs = scan(exe_, session_);
    for (const long pid : copiesToStop(procs, exe_, uptimeNow())) {
      const int looks = looks_[pid]++;
      if (looks == 0) ::kill((pid_t)pid, SIGTERM), stopped.push_back(pid);
      else if (looks >= 2) ::kill((pid_t)pid, SIGKILL);
    }
    return stopped;
  }

private:
  std::string exe_, session_;
  std::map<long, int> looks_;
};

}  // namespace gamecopies
