/* handover.h — (v1.55) the open game goes to the monitor clicked in the settings. Rodolfo: «que en el hub de settings cambiar el
   monitor con un juego puesto haga en automatico el traspaso, o que si no se puede advierta lo cierre y lo reabra alla».
   The panel leaves the order in ~/.local/state/odysseyvk/traspaso (one line, the connector); the service takes it and carries it
   out: the session over the game leaves (the lens, the mode and the window's place are given back by the usual way), the window
   is sent to the other output and it is looked at until it stays there, full screen if it was and of that output's size, 1.5 s in
   a row. If after a few attempts it does not, a card says so with a countdown: the game is closed (asking it, as its cross does;
   at 12 s, SIGTERM; never SIGKILL) and when Steam lets it go it is opened again on that monitor, unless it is told to leave it.
   Apart from the service, with its hands as functions, so that it can be tested with a clock in hand: tools/prueba_traspaso.cpp */
#pragma once

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <functional>
#include <string>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include "util.h"
#include "wm.h"

namespace handover {

inline std::string orderPath() { return rutaEstadoOdyssey("traspaso"); }

/* the panel's order. True if it was written */
inline bool order(const std::string &connector) {
  if (connector.empty()) return false;
  std::ofstream f(orderPath(), std::ios::trunc);
  f << connector << "\n";
  f.close();
  return f.good();
}
/* the service takes it: one that is more than 20 s old (the service was not running) is thrown away */
inline std::string takeOrder() {
  struct stat sb{};
  const std::string p = orderPath();
  if (::stat(p.c_str(), &sb) != 0) return {};
  std::string t;
  const bool fresh = ::time(nullptr) - sb.st_mtime < 20 && readSmallFile(p, t);
  ::unlink(p.c_str());
  return fresh ? strTrim(t) : std::string();
}

struct LaunchTarget {
  std::string output, game;
  long long request = 0;
  std::string outputIdentity;
  explicit operator bool() const { return !output.empty() && !game.empty(); }
};

inline std::string launchPath() { return rutaEstadoOdyssey("lanzado-en"); }

inline LaunchTarget launchTarget() {
  struct stat info{};
  const std::string path = launchPath();
  if (::stat(path.c_str(), &info) != 0 || ::time(nullptr) - info.st_mtime >= 180) return {};
  std::ifstream file(path);
  LaunchTarget target;
  if (!std::getline(file, target.output) || !std::getline(file, target.game)) return {};
  std::getline(file, target.outputIdentity);
  return {strTrim(target.output), strTrim(target.game), (long long)info.st_mtim.tv_sec * 1000000000LL + info.st_mtim.tv_nsec,
          strTrim(target.outputIdentity)};
}

inline bool noteLaunch(const LaunchTarget &target) {
  const std::string path = launchPath();
  std::string tmp = path + ".XXXXXX";
  const int fd = ::mkstemp(tmp.data());
  if (fd < 0) return false;
  FILE *file = ::fdopen(fd, "w");
  if (!file) {
    ::close(fd);
    ::unlink(tmp.c_str());
    return false;
  }
  const bool wrote = std::fprintf(file, "%s\n%s\n%s\n", target.output.c_str(), target.game.c_str(), target.outputIdentity.c_str()) > 0;
  const bool closed = std::fclose(file) == 0;
  const bool saved = wrote && closed && std::rename(tmp.c_str(), path.c_str()) == 0;
  if (!saved) ::unlink(tmp.c_str());
  return saved;
}

/* one variable of a process's environment */
inline std::string envOf(long pid, const char *name) {
  std::string env;
  if (pid <= 0 || !readSmallFile("/proc/" + std::to_string(pid) + "/environ", env)) return {};
  const std::string key = std::string(name) + "=";
  for (size_t a = 0; a < env.size();) {
    size_t b = env.find('\0', a);
    if (b == std::string::npos) b = env.size();
    if (env.compare(a, key.size(), key) == 0) return env.substr(a + key.size(), b - a - key.size());
    a = b + 1;
  }
  return {};
}
inline bool isNumber(const std::string &s) { return !s.empty() && s != "0" && s.find_first_not_of("0123456789") == std::string::npos; }

/* what Steam calls the game of a window: what `steam://rungameid/` takes (a shortcut's is the 64-bit one). `inner` is the game's
   own process when the window is gamescope's, whose environment may not be readable (it carries a capability) */
inline std::string steamIdOf(const std::string &appId, long pid, long inner) {
  for (const long p : {inner, pid})
    for (const char *n : {"SteamGameId", "SteamAppId"})
      if (const std::string v = envOf(p, n); isNumber(v)) return v;
  const std::string a = strLower(appId);
  if (a.rfind("steam_app_", 0) == 0 && isNumber(a.substr(10))) return a.substr(10);
  return {};
}
/* Steam still has it open: its `reaper SteamLaunch AppId=N` is there */
inline bool steamHasItOpen(const std::string &steamId) {
  if (steamId.empty()) return false;
  const unsigned long long id = std::strtoull(steamId.c_str(), nullptr, 10);
  const std::string app = "AppId=" + std::to_string(id > 0xffffffffull ? id >> 32 : id);
  DIR *d = ::opendir("/proc");
  if (!d) return false;
  bool open = false;
  while (!open) {
    dirent *e = ::readdir(d);
    if (!e) break;
    if (!isNumber(e->d_name)) continue;
    std::string c;
    if (!readSmallFile(std::string("/proc/") + e->d_name + "/cmdline", c) || c.find("SteamLaunch") == std::string::npos) continue;
    c.insert(0, 1, '\0'), c.push_back('\0');
    open = c.find(std::string(1, '\0') + app + std::string(1, '\0')) != std::string::npos;
  }
  ::closedir(d);
  return open;
}

struct Game {
  std::string uuid, appId, title;
  std::string steamId;   /* empty = Steam does not know it: it cannot be opened again from here */
  std::string output;    /* the one it is on */
  long pid = 0;
};

/* what the service does for it */
struct Hands {
  std::function<bool(const std::string &uuid, WindowInfo &out)> find;
  std::function<bool(const Game &, Game &out)> again;                            /* its window now, if it was remade */
  std::function<std::string(const WindowInfo &)> outputOf;                       /* the output its centre is on */
  std::function<bool(const WindowInfo &, const std::string &output)> fills;      /* it covers that output */
  std::function<bool(const std::string &uuid, const std::string &output)> send;
  std::function<void(const std::string &uuid, uint32_t state, bool on)> set;
  std::function<void(const std::string &uuid)> close;
  std::function<void(long pid)> terminate;
  std::function<bool(const std::string &uuid)> sessionOver;                      /* a viewer is open over that window */
  std::function<void()> endSession;
  std::function<bool(const std::string &steamId)> running;
  std::function<void(const std::string &steamId, const std::string &output)> launch;
  std::function<bool(const Game &, const std::string &output)> ask;              /* the card; false = it cannot come out yet */
  std::function<void(const Game &, const std::string &output, int what)> tell;   /* kCannot, kStillOpen */
  std::function<void(const Game &, bool moved)> settled;                         /* it is over: on the other output, or left */
};

enum Tell { kCannot = 1, kStillOpen = 2 };

class Handover {
 public:
  enum Step { Idle, EndingSession, Moving, Asking, Closing };
  Step step() const { return step_; }
  /* the service launches nothing by itself meanwhile */
  bool busy() const { return step_ != Idle; }
  const Game &game() const { return game_; }
  const std::string &target() const { return to_; }

  /* true if there is something to do. The order of another monitor while it is under way changes where it goes */
  bool start(const Game &g, const std::string &to, bool wasFull, double now, Hands &h) {
    if (step_ == Closing) {   /* it is already on its way out: it opens where was last asked */
      to_ = to;
      return true;
    }
    if (step_ == EndingSession) {   /* the viewer is already leaving: only where to changes */
      to_ = to;
      return true;
    }
    if (to == g.output && !busy()) return false;
    game_ = g, to_ = to, why_ = kMove;
    wasFull_ = wasFull;
    since_ = now;
    if (h.sessionOver(g.uuid)) {
      h.endSession();
      enter(EndingSession, now);
    } else {
      begin(now, 0.0);
    }
    return true;
  }
  /* (v1.59) the game is where it has to be, but it does not take the shape of that monitor while it is open (aspect.h): the card is
     put up, and nothing is closed without a click on it */
  enum Why { kMove = 0, kShape = 1 };
  Why why() const { return why_; }
  bool reopen(const Game &g, double now) {
    if (busy() || g.steamId.empty()) return false;
    game_ = g, to_ = g.output, why_ = kShape;
    enter(Asking, now);
    return true;
  }
  /* the card's answer */
  void answer(bool reopen, double now, Hands &h) {
    if (step_ != Asking) return;
    if (!reopen) return leave(now, h);
    std::printf("[traspaso] it is closed and opened again on %s\n", to_.c_str());
    std::fflush(stdout);
    enter(Closing, now);
    h.close(game_.uuid);
  }

  void tick(double now, Hands &h) {
    switch (step_) {
      case Idle: return;
      case EndingSession:
        if (!h.sessionOver(game_.uuid)) {
          begin(now, 1.2);   /* the monitor changes mode on leaving 3D and KWin shuffles the windows */
        } else if (now - since_ > 15.0) {
          std::printf("[traspaso] the session over the game does not leave: it stays where it is\n");
          leave(now, h);
        }
        return;
      case Moving: return move(now, h);
      case Asking:
        if (!asked_) {
          if (!(asked_ = h.ask(game_, to_)) && now - since_ > 20.0) leave(now, h);
        } else if (now - since_ > 120.0) {   /* the card went without an answer */
          leave(now, h);
        }
        return;
      case Closing: return closing(now, h);
    }
  }

 private:
  static constexpr double kHold = 1.5, kLimit = 9.0;

  void enter(Step s, double now) { step_ = s, since_ = now, asked_ = told_ = termed_ = false, goneSince_ = -1.0; }
  void begin(double now, double wait) {
    enter(Moving, now + wait);
    next_ = now + wait, tries_ = 0, heldSince_ = -1.0;
  }
  void leave(double now, Hands &h) { finish(now, h, false); }
  void finish(double, Hands &h, bool moved) {
    const Game g = game_;
    step_ = Idle;
    std::fflush(stdout);
    h.settled(g, moved);
  }

  void move(double now, Hands &h) {
    WindowInfo w{};
    if (now < next_ && tries_ == 0) return;
    if (!h.find(game_.uuid, w)) {   /* some remake it on changing monitor */
      Game g;
      if (h.again && h.again(game_, g)) {
        game_.uuid = g.uuid, game_.pid = g.pid;
        goneSince_ = heldSince_ = -1.0;
        return;
      }
      if (goneSince_ < 0.0) goneSince_ = now;
      if (now - goneSince_ < 4.0) return;
      std::printf("[traspaso] the game's window is gone\n");
      return leave(now, h);
    }
    goneSince_ = -1.0;
    const bool there = h.outputOf(w) == to_ && !w.minimized() && (!wasFull_ || (w.fullscreen() && h.fills(w, to_)));
    if (there) {
      if (heldSince_ < 0.0) heldSince_ = now;
      if (now - heldSince_ >= kHold) {
        std::printf("[traspaso] %s is on %s (%s%d attempt%s)\n", game_.appId.c_str(), to_.c_str(),
                    wasFull_ ? "full screen, " : "", tries_, tries_ == 1 ? "" : "s");
        finish(now, h, true);
      }
      return;
    }
    heldSince_ = -1.0;
    if (now - since_ > kLimit) {
      std::printf("[traspaso] %s does not stay on %s: on %s, %s, %d,%d %ux%u\n", game_.appId.c_str(), to_.c_str(),
                  h.outputOf(w).c_str(), w.minimized() ? "minimised" : w.fullscreen() ? "full screen" : "in a window", w.x, w.y, w.w, w.h);
      std::fflush(stdout);
      if (game_.steamId.empty()) {
        h.tell(game_, to_, kCannot);
        return leave(now, h);
      }
      return enter(Asking, now);
    }
    if (now < next_) return;
    /* 1: sent as it is. 2: out of full screen, sent and back in full screen. Then again, as in 1 */
    tries_++;
    if (tries_ == 1 || tries_ >= 5) {
      if (w.minimized()) h.set(game_.uuid, WindowInfo::Minimized, false);
      sendIt(h);
      if (tries_ > 1 && wasFull_ && !w.fullscreen()) h.set(game_.uuid, WindowInfo::Fullscreen, true);
      h.set(game_.uuid, WindowInfo::Active, true);
      next_ = now + 2.0;
    } else if (tries_ == 2) {
      if (wasFull_ && w.fullscreen()) h.set(game_.uuid, WindowInfo::Fullscreen, false);
      next_ = now + 0.4;
    } else if (tries_ == 3) {
      sendIt(h);
      next_ = now + 0.5;
    } else {
      if (wasFull_) h.set(game_.uuid, WindowInfo::Fullscreen, true);
      h.set(game_.uuid, WindowInfo::Active, true);
      next_ = now + 2.0;
    }
  }
  void sendIt(Hands &h) {
    const bool ok = h.send(game_.uuid, to_);
    std::printf("[traspaso] %s to %s%s\n", game_.appId.c_str(), to_.c_str(), ok ? "" : ": the compositor does not take it");
    std::fflush(stdout);
  }
  void closing(double now, Hands &h) {
    WindowInfo w{};
    const bool window = h.find(game_.uuid, w), open = window || h.running(game_.steamId);
    if (!open) {
      if (goneSince_ < 0.0) goneSince_ = now;
      if (now - goneSince_ < 2.0) return;   /* Steam takes a moment to see that it can be opened again */
      std::printf("[traspaso] closed: %s is opened on %s\n", game_.steamId.c_str(), to_.c_str());
      h.launch(game_.steamId, to_);
      return finish(now, h, true);
    }
    goneSince_ = -1.0;
    if (!termed_ && now - since_ > 12.0) {
      termed_ = true;
      std::printf("[traspaso] it does not close by itself: SIGTERM to %ld\n", game_.pid);
      std::fflush(stdout);
      h.terminate(game_.pid);
    }
    if (!told_ && now - since_ > 30.0) told_ = true, h.tell(game_, to_, kStillOpen);
    if (now - since_ > 180.0) {
      std::printf("[traspaso] the game is still open after three minutes: it is left\n");
      leave(now, h);
    }
  }

  Step step_ = Idle;
  Why why_ = kMove;
  Game game_;
  std::string to_;
  bool wasFull_ = false, asked_ = false, told_ = false, termed_ = false;
  double since_ = 0.0, next_ = 0.0, heldSince_ = -1.0, goneSince_ = -1.0;
  int tries_ = 0;
};

}  // namespace handover
