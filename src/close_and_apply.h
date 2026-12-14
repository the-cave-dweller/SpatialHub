#pragma once
/* close_and_apply.h — (3.0.4) «Cerrar y aplicar»: the launch options waiting for Steam to close, applied now.
   Rodolfo, 6 Dec 2026: «siempre que haya parámetros pendientes ofrece cerrar y aplicar los nuevos».

   Steam reads a game's launch options when it starts and writes its own copy back when it exits, so SpatialHub only writes
   them with Steam closed (integ::aplicar, the mark integ::ponerMarca and the service's integ::vigilar). That waits for the
   user to close Steam. This closes it instead, when asked:
     1. a running Steam game is closed first, but only if the caller says so (the panel and the notice ask before): SIGTERM to
        its Steam reaper, which ends the game's process tree the way Steam's own «Stop» does, and a wait. A game that does not
        close is left running and nothing else is done: nothing is ever killed by force;
     2. Steam is asked to shut down (`steam -shutdown`, its own way out, which saves its settings), and its processes waited
        for. If it does not close, nothing is written;
     3. the pending lines are written (integ::aplicar, with its backup of Steam's settings), and (3.2.28) the Guide settings
        that were waiting too (integ::syncSteamGuide): before Steam is back, not left to the service's two-second look;
     4. Steam is opened again, with the game that was running, if any (steam://rungameid/APPID).
   `spatialhub integrations apply-now [--close-game]` runs it (the panel and the service start it apart with spawnApply, so
   neither waits for Steam). */
#include "integraciones.h"
#include "util.h"

#include <dirent.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef _WIN32
/* (Windows) Steam's running games are not looked for yet (no /proc: none is found); Steam is asked to exit by its own
   steam://exit, and programs start on their own through the platform layer */
#include "plataforma.h"
#else
#include <sys/wait.h>
#include <linux/close_range.h>
#endif

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

namespace closeapply {

/* a Steam game running now: its reaper (`reaper SteamLaunch AppId=N -- ...`), which owns the game's process tree */
struct RunningGame {
  std::string appid;
  pid_t reaper = 0;
};

inline std::vector<RunningGame> runningSteamGames() {
  std::vector<RunningGame> out;
  DIR *d = ::opendir("/proc");
  if (!d) return out;
  while (dirent *de = ::readdir(d)) {
    if (de->d_name[0] < '0' || de->d_name[0] > '9') continue;
    const std::string base = std::string("/proc/") + de->d_name;
    struct stat sb {};
    if (::stat(base.c_str(), &sb) != 0 || sb.st_uid != ::getuid()) continue;
    std::string cmd;
    if (!readSmallFile(base + "/cmdline", cmd) || cmd.empty()) continue;
    std::vector<std::string> args;
    for (size_t i = 0; i < cmd.size();) {
      const size_t f = std::min(cmd.find('\0', i), cmd.size());
      args.push_back(cmd.substr(i, f - i));
      i = f + 1;
    }
    const std::string &exe = args[0];
    if (exe.size() < 7 || exe.compare(exe.size() - 7, 7, "/reaper") != 0) continue;
    bool launch = false;
    std::string appid;
    for (size_t k = 1; k < args.size() && args[k] != "--"; k++) {
      if (args[k] == "SteamLaunch") launch = true;
      if (args[k].rfind("AppId=", 0) == 0) appid = args[k].substr(6);
    }
    if (launch && !appid.empty() && appid != "0") out.push_back({appid, (pid_t)std::atol(de->d_name)});
  }
  ::closedir(d);
  return out;
}

inline bool alive(pid_t p) { return p > 0 && ::kill(p, 0) == 0; }

/* starts a program apart from this process (its own session, no terminal), without waiting for it */
inline bool startApart(const std::vector<std::string> &argv, const std::string &logPath = std::string()) {
#ifdef _WIN32
  (void)logPath;
  return plat::lanzarSuelto(argv);
#else
  const pid_t p = ::fork();
  if (p < 0) return false;
  if (p == 0) {
    ::setsid();
    if (::fork() != 0) ::_exit(0);
    const int null = ::open("/dev/null", O_RDWR);
    if (null >= 0) ::dup2(null, 0), ::dup2(null, 1), ::dup2(null, 2);
    if (!logPath.empty())
      if (const int lf = ::open(logPath.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644); lf >= 0) ::dup2(lf, 1), ::dup2(lf, 2);
    /* nothing else of the caller's: a reopened Steam lives on, and would keep any file or lock the caller had open */
    ::close_range(3, ~0U, 0);
    std::vector<char *> a;
    for (const std::string &s : argv) a.push_back(const_cast<char *>(s.c_str()));
    a.push_back(nullptr);
    ::execvp(a[0], a.data());
    ::_exit(127);
  }
  int st = 0;
  ::waitpid(p, &st, 0);
  return true;
#endif
}

/* runs `steam -shutdown` and waits for it (it only asks the running Steam to exit) */
inline void askSteamToExit() {
#ifdef _WIN32
  plat::abrirDireccion("steam://exit");
#else
  const pid_t p = ::fork();
  if (p == 0) {
    const int null = ::open("/dev/null", O_RDWR);
    if (null >= 0) ::dup2(null, 0), ::dup2(null, 1), ::dup2(null, 2);
    ::close_range(3, ~0U, 0);
    ::execlp("steam", "steam", "-shutdown", (char *)nullptr);
    ::_exit(127);
  }
  if (p > 0)
    for (int k = 0; k < 300; k++) {   /* up to 30 s; it returns at once when Steam takes the request */
      int st = 0;
      if (::waitpid(p, &st, WNOHANG) == p) break;
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
#endif
}

/* what happened, for the log and for the user */
struct Result {
  bool ok = false;
  int written = 0;
  bool guideWritten = false;   /* (3.2.28) the Guide settings were waiting for Steam to close and were written */
  bool steamReopened = false;
  std::string closedGame;   /* the appid of the game that was closed, and opened again */
  std::string error;        /* why it stopped, in English for the log */
};

/* the whole thing (see the top of this file). `closeGame` false and a Steam game running: nothing is done */
inline Result run(const std::vector<std::string> &ids, bool closeGame, bool reopen = true) {
  Result r;
  const auto log = [](const char *fmt, const std::string &a = std::string()) {
    std::fprintf(stderr, fmt, a.c_str());
    std::fflush(stderr);
  };
  const std::vector<RunningGame> games = runningSteamGames();
  if (!games.empty() && !closeGame) {
    r.error = "a Steam game is running (" + games.front().appid + ") and closing it was not confirmed";
    return r;
  }
  const bool steamWasOpen = integ::steamAbierto();
  /* (3.2.28) the Guide settings that wait for Steam to close, as the file is now: the service may write them first once Steam
     is gone, and the result still has to say they were applied */
  const std::string guideWant = integ::guideWanted();
  const bool guideWaited = steamWasOpen && !integ::steamGuidePending(guideWant).empty();
  /* the write is this one's: the service's own (integ::vigilar, when it sees Steam closed with the mark) would race with it */
  const bool hadMark = integ::hayMarca();
  integ::quitarMarca();
  const auto giveBack = [&] {
    if (hadMark) integ::ponerMarca();
  };
  for (const RunningGame &g : games) {
    log("[apply] closing game %s (SIGTERM to its Steam reaper)\n", g.appid);
    ::kill(g.reaper, SIGTERM);
  }
  for (const RunningGame &g : games) {
    for (int k = 0; k < 300 && alive(g.reaper); k++) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    if (alive(g.reaper)) {
      r.error = "game " + g.appid + " did not close in 30 s; nothing was forced, close it yourself";
      giveBack();
      return r;
    }
    if (r.closedGame.empty()) r.closedGame = g.appid;
  }
  if (steamWasOpen) {
    log("[apply] asking Steam to exit (steam -shutdown)%s\n");
    askSteamToExit();
    for (int k = 0; k < 900 && !integ::steamCerradoDeVerdad(); k++) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    if (!integ::steamCerradoDeVerdad()) {
      r.error = "Steam did not close in 90 s; nothing was written or forced";
      giveBack();
      return r;
    }
    std::this_thread::sleep_for(std::chrono::seconds(2));   /* its own settings, written on the way out */
  }
  const integ::Resultado w = integ::aplicar(ids, true);
  if (!w.ok) r.error = "could not write Steam's launch options: " + w.error, giveBack();
  r.written = w.escritos;
  r.ok = w.ok;
  log("[apply] launch options written: %s\n", std::to_string(w.escritos) + (w.respaldo.empty() ? "" : " (backup: " + w.respaldo + ")"));
  if (!integ::steamAbierto()) {
    std::string backup, guideError;
    if (!integ::syncSteamGuide(guideWant, &backup, &guideError)) log("[apply] could not write Steam's Guide settings: %s\n", guideError);
    r.guideWritten = guideWaited && integ::steamGuidePending(guideWant).empty();
    if (r.guideWritten) log("[apply] Steam Guide settings written%s\n", backup.empty() ? std::string(" (by the service)") : " (backup: " + backup + ")");
  }
  if (reopen && steamWasOpen) {
    std::vector<std::string> argv = {"steam"};
    if (!r.closedGame.empty()) argv.push_back("steam://rungameid/" + r.closedGame);
    r.steamReopened = startApart(argv);
    log("[apply] Steam opened again%s\n", r.closedGame.empty() ? std::string() : " with game " + r.closedGame);
  }
  return r;
}

/* `spatialhub integrations apply-now [--close-game]`, started apart so that the caller does not wait for Steam */
inline bool spawnApply(bool closeGame) {
  std::vector<std::string> argv = {rutaProgramaPrincipal(), "integrations", "apply-now"};
  if (closeGame) argv.push_back("--close-game");
  return startApart(argv, rutaEstadoOdyssey("apply-now.log"));
}

}  // namespace closeapply
