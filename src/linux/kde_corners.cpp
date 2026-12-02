/* kde_corners.cpp — (2.2) KDE's screen corners held while the hub is open: see src/kde_corners.h */
#include "../kde_corners.h"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <unistd.h>

std::string rutaEstadoOdyssey(const char *nombre);

namespace kdecorners {
namespace {
std::string env(const char *k) {
  const char *v = std::getenv(k);
  return v ? v : "";
}
std::string readAll(const std::string &path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}
std::string notePath() { return rutaEstadoOdyssey("corners"); }
std::string kwinrc() { return (!env("XDG_CONFIG_HOME").empty() ? env("XDG_CONFIG_HOME") : env("HOME") + "/.config") + "/kwinrc"; }
bool quietly(const std::string &order) { return std::system((order + " >/dev/null 2>&1").c_str()) == 0; }
/* KDE's: its desktop, and its tool to write the settings, looked for once in the PATH without a shell */
bool kde() {
  static const bool there = [] {
    if (env("XDG_CURRENT_DESKTOP").find("KDE") == std::string::npos) return false;
    std::stringstream dirs(env("PATH").empty() ? std::string("/usr/bin") : env("PATH"));
    for (std::string d; std::getline(dirs, d, ':');)
      if (!d.empty() && ::access((d + "/kwriteconfig6").c_str(), X_OK) == 0) return true;
    return false;
  }();
  return there;
}
/* a hub that is still there: that pid, alive and ours (a pid is reused) */
bool alive(long pid) {
  if (pid <= 0 || (::kill((pid_t)pid, 0) != 0 && errno != EPERM)) return false;
  char to[512] = {0};
  const ssize_t n = ::readlink(("/proc/" + std::to_string(pid) + "/exe").c_str(), to, sizeof to - 1);
  return n > 0 && std::string(to, (size_t)n).find("odysseyvk") != std::string::npos;
}
bool writeNote(const Held &h) {
  const std::string to = notePath(), part = to + ".part";
  {
    std::ofstream f(part, std::ios::trunc);
    f << heldText(h);
    if (!f.flush()) return false;
  }
  return ::rename(part.c_str(), to.c_str()) == 0;
}
void reconfigure() { quietly("dbus-send --session --type=method_call --dest=org.kde.KWin /KWin org.kde.KWin.reconfigure"); }
bool writeKey(const char *key, long v) {   /* -1: the key removed */
  const std::string base = std::string("kwriteconfig6 --file kwinrc --group Windows --key ") + key + " ";
  return quietly(v < 0 ? base + "--delete" : base + std::to_string(v));
}
void letGo(const Held &h, const char *why) {
  const std::string text = readAll(kwinrc());
  const long to = restoreTo(h, delayIn(text)), push = pushbackBack(h, pushbackIn(text));
  if (to != -2) writeKey("ElectricBorderDelay", to);
  if (push != -2) writeKey("ElectricBorderPushbackPixels", push);
  if (to != -2 || push != -2) reconfigure();
  ::unlink(notePath().c_str());
  std::printf("[corners] KDE's screen edges given back (%s): %s\n", why,
              to == -2 ? "the delay was changed in KDE meanwhile, it stays" : to < 0 ? "KDE's own delay" : (std::to_string(to) + " ms").c_str());
  std::fflush(stdout);
}
}  // namespace

bool hold(std::string *err) {
  if (!kde()) {
    if (err) *err = "not KDE (or kwriteconfig6 is not there)";
    return false;
  }
  Held h;
  const bool noted = heldOf(readAll(notePath()), h);
  const std::string text = readAll(kwinrc());
  const long now = delayIn(text), pushNow = pushbackIn(text);
  if (noted && h.pid != (long)::getpid() && alive(h.pid)) {   /* another hub holds them (two at once): it gives them back */
    if (err) *err = "another hub holds them";
    return false;
  }
  /* what kwinrc has now is the original, unless it is held already: then the note's (this same hub moved to another screen, or
     one that died), or KDE's own if there is no note */
  if (now != kHeld) h.original = now;
  else if (!noted) h.original = -1;
  const bool pushToo = pushNow == 0;   /* without a pushback KWin does not wait the delay */
  if (pushToo) h.pushback = 0;
  else if (pushNow != kPushback || !noted) h.pushback = kUntouched;
  h.pid = (long)::getpid();
  if (!writeNote(h)) {   /* first the note: what is changed can always be undone */
    if (err) *err = std::string("could not write ") + notePath() + ": " + std::strerror(errno);
    return false;
  }
  if (now == kHeld && !pushToo) return true;   /* this same hub, started again on another screen */
  if (!writeKey("ElectricBorderDelay", kHeld) || (pushToo && !writeKey("ElectricBorderPushbackPixels", kPushback))) {
    writeKey("ElectricBorderDelay", now == kHeld ? -1 : now);
    ::unlink(notePath().c_str());
    if (err) *err = "kwriteconfig6 could not write kwinrc";
    return false;
  }
  reconfigure();
  std::printf("[corners] KDE's screen edges held while the hub is open (delay was %s)\n", h.original < 0 ? "KDE's own" : (std::to_string(h.original) + " ms").c_str());
  std::fflush(stdout);
  return true;
}

void release() {
  Held h;
  if (!heldOf(readAll(notePath()), h)) return;
  if (h.pid != (long)::getpid() && alive(h.pid)) return;   /* not this one's */
  letGo(h, "the hub closed");
}

void releaseIfOrphan() {
  Held h;
  if (!heldOf(readAll(notePath()), h) || alive(h.pid)) return;
  letGo(h, "its hub is gone");
}

}  // namespace kdecorners
