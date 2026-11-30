/* aspect.h — (v1.57) the shape a game draws in on a 4:3 monitor. Rodolfo, with Raji sent to the CRT from the settings: «al crt me lo
   puso en 16:9, siempre que no soporten 4:3 que se pongan 16:10». A game inside gamescope goes in 4:3 there; if it does not fill it
   (it paints its own bars, or ignores the change), in 16:10, which leaves smaller bars than 16:9. Off the 4:3 monitor, what its Steam
   line says.
   Whether it fills 4:3 is not written anywhere: the viewer looks at the rows at the top and bottom of the image once per second the
   first time (Watch) and it is remembered, one line per game in ~/.local/state/odysseyvk/proporcion-juegos: «730390 = auto no».
   The first word is what was chosen in Integraciones (auto, 4:3, 16:10, 16:9), the second what was seen (si | no).
   tools/prueba_aspect.cpp */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "gamescope_mode.h"
#include "util.h"

namespace aspect {

using gsmode::Size;

enum Choice { kAuto = 0, k43, k1610, k169 };
inline const char *nameOf(Choice c) { return c == k43 ? "4:3" : c == k1610 ? "16:10" : c == k169 ? "16:9" : "auto"; }
inline Choice choiceOf(const std::string &s) { return s == "4:3" ? k43 : s == "16:10" ? k1610 : s == "16:9" ? k169 : kAuto; }

struct Kept {
  Choice choice = kAuto;
  int fills = 0;   /* 1 it fills 4:3, -1 it does not, 0 not seen yet */
};

inline std::string path() { return rutaEstadoOdyssey("proporcion-juegos"); }
inline bool enabled() {
  const char *e = std::getenv("ODYSSEYVK_ASPECT");
  return !e || e[0] != '0';
}

inline std::map<std::string, Kept> load() {
  std::map<std::string, Kept> out;
  std::ifstream f(path());
  std::string line;
  while (std::getline(f, line)) {
    const size_t eq = line.find('=');
    if (eq == std::string::npos || line[0] == '#') continue;
    std::istringstream in(line.substr(eq + 1));
    std::string a, b;
    in >> a >> b;
    const std::string k = strTrim(line.substr(0, eq));
    if (!k.empty() && !a.empty()) out[k] = {choiceOf(a), b == "si" ? 1 : b == "no" ? -1 : 0};
  }
  return out;
}
inline bool save(const std::map<std::string, Kept> &all) {
  const std::string to = path(), tmp = to + ".tmp";
  std::ofstream f(tmp, std::ios::trunc);
  if (!f) return false;
  f << "# the shape of each game on a 4:3 monitor: what was chosen (auto | 4:3 | 16:10 | 16:9) and whether it fills 4:3 (si | no)\n";
  for (const auto &kv : all) f << kv.first << " = " << nameOf(kv.second.choice) << (kv.second.fills > 0 ? " si" : kv.second.fills < 0 ? " no" : "") << "\n";
  f.close();
  return f.good() && std::rename(tmp.c_str(), to.c_str()) == 0;
}
/* a game without a choice of its own goes with everybody's («*») */
inline Kept of(const std::string &key) {
  const auto all = load();
  Kept k;
  const auto it = all.find(key), any = all.find("*");
  if (it != all.end()) k = it->second;
  if (k.choice == kAuto && any != all.end()) k.choice = any->second.choice;
  return k;
}
inline bool choose(const std::string &key, Choice c) {
  auto all = load();
  Kept &k = all[key.empty() ? "*" : key];
  if (c == kAuto && k.choice == kAuto) k.fills = 0;   /* auto again: it is looked at once more */
  k.choice = c;
  return save(all);
}
inline bool learn(const std::string &key, bool fills) {
  if (key.empty() || key.find_first_of("=\n") != std::string::npos) return false;
  auto all = load();
  all[key].fills = fills ? 1 : -1;
  return save(all);
}

/* the size a gamescope had before it was changed here, while it lives (its process and when it started): it is the one it goes back
   to off the 4:3 monitor. Without it, nothing was touched */
inline std::string originalsPath() { return rutaEstadoOdyssey("gamescope-original"); }
inline std::string startOf(long pid) {
  std::string st;
  if (!readSmallFile("/proc/" + std::to_string(pid) + "/stat", st)) return {};
  const size_t end = st.rfind(')');
  std::istringstream in(end == std::string::npos ? std::string() : st.substr(end + 1));
  std::string v;
  for (int k = 3; k <= 22; k++) in >> v;   /* the 22nd: when it started */
  return v;
}
inline Size originalOf(long pid) {
  std::ifstream f(originalsPath());
  long p = 0;
  std::string start;
  Size s;
  while (f >> p >> start >> s.w >> s.h)
    if (p == pid && start == startOf(pid)) return s;
  return {};
}
inline void noteOriginal(long pid, Size s) {
  std::ostringstream keep;
  {
    std::ifstream f(originalsPath());
    long p = 0;
    std::string start;
    Size o;
    while (f >> p >> start >> o.w >> o.h)
      if (p != pid && start == startOf(p)) keep << p << " " << start << " " << o.w << " " << o.h << "\n";
  }
  std::ofstream(originalsPath(), std::ios::trunc) << keep.str() << pid << " " << startOf(pid) << " " << s.w << " " << s.h << "\n";
}

/* 4:3 or squarer (a monitor, not one turned on its side) */
inline bool squarer(int w, int h) { return w > 0 && h > 0 && w * 10 < h * 15 && w >= h; }
inline bool about169(Size s) { return s.valid() && std::abs((double)s.w / s.h - 16.0 / 9.0) < 0.06; }
inline bool is1610(Size s) { return s.valid() && s.w * 10 == s.h * 16; }

/* the size the game has to see. `own`: the one of its Steam line. A line in another shape (4:3, 21:9) was set by hand: it is left,
   unless something was chosen; one in 16:10 is what the panel wrote until 1.56 for the 4:3 monitor, and on a 16:9 one it goes back to
   16:9 (Rodolfo: «remember to return to the correct proportion if you return to a 16:9 monitor»). The width is the line's, without going over what is seen there: the monitor's in
   4:3; 2560 (or the monitor's) in 16:10, Rodolfo's 2560 x 1600 */
inline Size inner(Size own, int outW, int outH, const Kept &k) {
  auto even = [](double v) { return (int)std::lround(v / 2.0) * 2; };
  if (!own.valid()) return own;
  if (!squarer(outW, outH)) return is1610(own) && about169({outW, outH}) ? Size{own.w, even(own.w * 9.0 / 16.0)} : own;
  if (k.choice == kAuto && !about169(own) && !is1610(own)) return own;
  Choice c = k.choice;
  if (c == kAuto) c = k.fills < 0 ? k1610 : k43;
  if (c == k43) {
    const int w = even(std::min(own.w, outW));
    return {w, even((double)w * outH / outW)};
  }
  const int w = std::min(own.w, std::max(2560, outW));
  return {w, even(c == k1610 ? w * 10.0 / 16.0 : w * 9.0 / 16.0)};
}

/* gamescope's scaler (2 = fit, 3 = fill) that shows an image of that size whole and as big as it can be. gamescope does not fit it in
   the monitor but in the shape of its line (-w -h) and then that in the monitor, so in another shape «fit» leaves it small: MEASURED,
   1920x1440 with a line of 1920x1080 came out at 1536x1152 on a 2048x1536 one; with «fill», whole */
inline int scalerFor(Size line, int outW, int outH, Size image) {
  if (!line.valid() || !image.valid() || outW <= 0 || outH <= 0) return 2;
  const double out = std::min((double)outW / line.w, (double)outH / line.h);
  const double x = (double)line.w / image.w, y = (double)line.h / image.h;
  const double fit = std::min(x, y) * out, fill = std::max(x, y) * out, best = std::min((double)outW / image.w, (double)outH / image.h);
  return fill <= best * 1.002 && fill > fit * 1.002 ? 3 : 2;
}
inline int scalerOf(const std::string &name) { return name == "integer" ? 1 : name == "fit" ? 2 : name == "fill" ? 3 : name == "stretch" ? 4 : 0; }

/* a gamescope on an output of that size, given the size it should have. 1 = changed, 0 = there was nothing to do, -1 = it could not
   be (its Xwayland did not answer). `now`: the size it is left with */
inline int fit(long gamescope, const std::string &display, int outW, int outH, const Kept &k, Size *now) {
  const Size before = originalOf(gamescope);
  if (!before.valid() && !squarer(outW, outH) && !(is1610(gsmode::lineOfPid(gamescope).own) && about169({outW, outH})))
    return 0;   /* not touched, and there is no reason to */
  const Size cur = gsmode::get(display);
  if (now) *now = cur;
  if (!cur.valid()) return -1;
  const Size own = before.valid() ? before : cur, want = inner(own, outW, outH, k);
  if (cur == want) return 0;
  if (!before.valid()) noteOriginal(gamescope, cur);
  const gsmode::Line l = gsmode::lineOfPid(gamescope);
  if (!gsmode::set(display, want, want == l.own && !squarer(outW, outH) ? scalerOf(l.scaler) : scalerFor(l.own, outW, outH, want))) return -1;
  if (now) *now = want;
  return 1;
}

/* the bars of the image: `rows` are the luminances (0..255) of the rows from one edge inwards, three columns of them */
inline int barOf(const std::vector<uint8_t> &a, const std::vector<uint8_t> &b, const std::vector<uint8_t> &c, int lit = 14) {
  const size_t n = std::min(a.size(), std::min(b.size(), c.size()));
  for (size_t y = 0; y < n; y++)
    if ((a[y] >= lit) + (b[y] >= lit) + (c[y] >= lit) >= 2) return (int)y;
  return -1;   /* all black: nothing is known */
}

/* whether a game that is being given 4:3 fills it. One look per second: 8 in a row with the bars of a 16:9 or 16:10 image say it does
   not; 20 with the image up to one of the edges, that it does (and then 20 in a row can still say the opposite: an intro or a menu
   may fill what the game does not) */
struct Watch {
  int no = 0, yes = 0, verdict = 0;
  /* a look: the bars in rows (-1 = not known) of an image `h` high. Returns 1 or -1 if that has just been decided */
  int look(int top, int bottom, int h) {
    if (top < 0 || bottom < 0 || h <= 0) return 0;
    const double t = (double)top / h, b = (double)bottom / h;
    auto near = [&](double v) { return std::fabs(t - v) < 0.012 && std::fabs(b - v) < 0.012; };
    if (std::abs(top - bottom) <= h / 150 && (near(0.125) || near(1.0 / 12.0))) no++;
    else if (t < 0.02 || b < 0.02) yes++, no = 0;
    else no = 0;
    if (verdict >= 0 && no >= (verdict > 0 ? 20 : 8)) return verdict = -1;
    if (verdict == 0 && yes >= 20) return verdict = 1;
    return 0;
  }
};

}  // namespace aspect
