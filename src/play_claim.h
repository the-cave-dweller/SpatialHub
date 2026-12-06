/* play_claim.h — (2.8.5) `spatialhub play FILE` hands the file to mpv and the service shows it in 3D.

   The command starts mpv on the 3D monitor and writes a claim with mpv's PID and the format it was asked for. When that
   window goes full screen, the service takes it as the video at once, with no card and no remembered 2D choice, and the
   viewer applies the usual video settings (depth, relief, Weft). The command removes the claim when mpv exits. A claim whose
   process is gone is ignored.

   The part here runs nothing (tools/test_play_claim.cpp). */
#pragma once

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <unistd.h>

namespace playclaim {

struct Claim {
  long pid = 0;
  std::string mode;   /* sbs, tb, or empty: the viewer decides, unless the player has a 3D format noted */
  explicit operator bool() const { return pid > 0; }
};

inline bool validMode(const std::string &mode) { return mode.empty() || mode == "sbs" || mode == "tb"; }

inline std::string text(const Claim &c) { return "pid = " + std::to_string(c.pid) + "\nmode = " + c.mode + "\n"; }

inline Claim parse(const std::string &body) {
  Claim c;
  std::istringstream lines(body);
  for (std::string line; std::getline(lines, line);) {
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    auto trim = [](std::string s) {
      while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.pop_back();
      size_t a = 0;
      while (a < s.size() && (s[a] == ' ' || s[a] == '\t')) a++;
      return s.substr(a);
    };
    const std::string key = trim(line.substr(0, eq)), value = trim(line.substr(eq + 1));
    if (key == "pid") c.pid = std::strtol(value.c_str(), nullptr, 10);
    else if (key == "mode") c.mode = value;
  }
  if (!validMode(c.mode)) c.mode.clear();
  return c;
}

/* The mode the viewer starts with. An explicit --sbs or --tb wins. Otherwise a 3D format noted for the player is kept
   (a «flat» note is not: the user asked for 3D), and with nothing noted the viewer looks at the first seconds. */
inline std::string viewerMode(const Claim &c, const std::string &noted) {
  if (!c.mode.empty()) return c.mode;
  if (noted == "sbs" || noted == "tb" || noted == "conv" || noted == "suave") return noted;
  return "detectar";
}

inline bool alive(long pid) { return pid > 0 && (::kill((pid_t)pid, 0) == 0 || errno == EPERM); }

/* `path` comes from rutaEstadoOdyssey("play-claim"). */
inline bool write(const std::string &path, const Claim &c) {
  const std::string tmp = path + ".tmp";
  {
    std::ofstream f(tmp, std::ios::trunc);
    f << text(c);
    if (!f.good()) return false;
  }
  return std::rename(tmp.c_str(), path.c_str()) == 0;
}

inline Claim read(const std::string &path) {
  std::ifstream f(path);
  if (!f) return {};
  std::stringstream s;
  s << f.rdbuf();
  Claim c = parse(s.str());
  return alive(c.pid) ? c : Claim{};
}

/* Removes the claim only if it is still this process's: a second `play` may have written its own. */
inline void clear(const std::string &path, long pid) {
  std::ifstream f(path);
  if (!f) return;
  std::stringstream s;
  s << f.rdbuf();
  if (parse(s.str()).pid == pid) ::unlink(path.c_str());
}

}  // namespace playclaim
