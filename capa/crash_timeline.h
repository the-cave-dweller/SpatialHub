/* crash_timeline.h — (3.0.5x) Smoke's timeline of a game session: what happened, and when, so that a game that dies can be told
   about in steps. Rodolfo: «que smoke tenga capacidad de detectar una irregularidad que mate un juego y en base a ello, sugerir,
   elaborar un reporte para git», and «que pueda él meter el log o de pasos de cómo».

   One small text file per game session, /tmp/odysseyvk-capa-<uid>/timeline-<session>.log, where <session> is the PID of
   `spatialhub game` (SPATIALHUB_GAME_SESSION, game_copies.h). Each line is one event:
       <unix time with milliseconds> <pid> <kind> <text>
   Written by (all with O_APPEND, one write per line, so writers in different processes do not mix their lines):
     - the layer, inside the game: its device (which card), each swapchain (size and present mode, the first ones), the first
       frame each of its features worked in, Smoke's decisions, the layers it shares the game with, a lost device, a closed
       device (the game shut down cleanly);
     - `spatialhub game`: the launch and the game's options, the 3D session changing mode (from the watcher's `hub` file), the
       picture standing still and coming back (the heartbeat, below), and the end;
     - the settings panel: a setting changed while the game runs.
   A ring buffer in effect: a writer stops at kMaxBytes (a game in a loop cannot fill /tmp, which is memory) and the reader keeps
   the last kMaxEvents.

   The heartbeat: /tmp/odysseyvk-capa-<uid>/heartbeat-<session>-<pid>, the time of the game's last present, written at most once a
   second (one pwrite of a few bytes into a file kept open). `spatialhub game` reads it to tell a frozen picture from a game that
   still draws.

   Plain C++ and POSIX: the layer includes it. The parsing is tested in tools/test_crash_report.cpp. */
#pragma once
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

namespace crashline {

inline constexpr long kMaxBytes = 128 * 1024;
inline constexpr size_t kMaxEvents = 400;
inline constexpr const char *kSessionVar = "SPATIALHUB_GAME_SESSION";

inline std::string dir() { return "/tmp/odysseyvk-capa-" + std::to_string((long)::getuid()); }
inline std::string session() {
  const char *s = std::getenv(kSessionVar);
  return s && *s ? s : "";
}
inline std::string timelinePath(const std::string &session) { return dir() + "/timeline-" + session + ".log"; }
inline std::string heartbeatPrefix(const std::string &session) { return "heartbeat-" + session + "-"; }
inline std::string heartbeatPath(const std::string &session, long pid) { return dir() + "/" + heartbeatPrefix(session) + std::to_string(pid); }

inline double wallNow() {
  struct timespec ts{};
  ::clock_gettime(CLOCK_REALTIME, &ts);
  return (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec;
}

/* one event, appended. Newlines in the text become spaces (one event, one line) */
inline bool noteAt(const std::string &path, double t, long pid, const std::string &kind, const std::string &text) {
  ::mkdir(dir().c_str(), 0700);
  const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
  if (fd < 0) return false;
  struct stat st{};
  if (::fstat(fd, &st) == 0 && st.st_size >= kMaxBytes && kind != "exit") {   /* full: only the end still goes in */
    ::close(fd);
    return false;
  }
  char head[64];
  std::snprintf(head, sizeof head, "%.3f %ld ", t, pid);
  std::string line = head + kind + " " + text;
  for (char &c : line)
    if (c == '\n' || c == '\r') c = ' ';
  if (line.size() > 600) line.resize(600);
  line += '\n';
  const bool ok = ::write(fd, line.data(), line.size()) == (ssize_t)line.size();
  ::close(fd);
  return ok;
}
inline bool note(const std::string &session, const std::string &kind, const std::string &text) {
  if (session.empty()) return false;
  return noteAt(timelinePath(session), wallNow(), (long)::getpid(), kind, text);
}

struct Event {
  double t = 0.0;
  long pid = 0;
  std::string kind, text;
};

inline std::vector<Event> parse(const std::string &content, size_t maxEvents = kMaxEvents) {
  std::vector<Event> v;
  size_t i = 0;
  while (i < content.size()) {
    size_t e = content.find('\n', i);
    if (e == std::string::npos) e = content.size();
    const std::string l = content.substr(i, e - i);
    i = e + 1;
    char *end = nullptr;
    Event ev;
    ev.t = std::strtod(l.c_str(), &end);
    if (!end || *end != ' ' || ev.t <= 0.0) continue;
    char *end2 = nullptr;
    ev.pid = std::strtol(end + 1, &end2, 10);
    if (!end2 || *end2 != ' ') continue;
    const char *k = end2 + 1;
    const char *sp = std::strchr(k, ' ');
    ev.kind = sp ? std::string(k, (size_t)(sp - k)) : std::string(k);
    ev.text = sp ? std::string(sp + 1) : std::string();
    if (ev.kind.empty()) continue;
    v.push_back(ev);
  }
  if (v.size() > maxEvents) v.erase(v.begin(), v.end() - (std::ptrdiff_t)maxEvents);
  return v;
}

inline std::vector<Event> read(const std::string &path, size_t maxEvents = kMaxEvents) {
  std::string s;
  if (FILE *f = std::fopen(path.c_str(), "re")) {
    char buf[8192];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) s.append(buf, n);
    std::fclose(f);
  }
  return parse(s, maxEvents);
}

/* the game's side: the time of its last present, at most once a second */
class Heartbeat {
public:
  ~Heartbeat() {
    if (fd_ >= 0) ::close(fd_);
  }
  void beat(double t) {
    if (t - last_ < 1.0) return;
    last_ = t;
    if (fd_ == -1) {
      const std::string s = session();
      if (s.empty()) {
        fd_ = -2;   /* not launched through `spatialhub game`: nobody reads it */
        return;
      }
      ::mkdir(dir().c_str(), 0700);
      fd_ = ::open(heartbeatPath(s, (long)::getpid()).c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
      if (fd_ < 0) fd_ = -2;
    }
    if (fd_ < 0) return;
    char b[32];
    const int n = std::snprintf(b, sizeof b, "%.3f\n", wallNow());
    if (n > 0) (void)!::pwrite(fd_, b, (size_t)n, 0);
  }

private:
  int fd_ = -1;
  double last_ = -10.0;
};

inline double readHeartbeat(const std::string &path) {
  char b[40] = {};
  const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
  if (fd < 0) return 0.0;
  const ssize_t n = ::read(fd, b, sizeof b - 1);
  ::close(fd);
  return n > 0 ? std::atof(b) : 0.0;
}

}  // namespace crashline
