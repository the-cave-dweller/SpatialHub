/* aspect.h — (v1.57) the shape a game draws in on a 4:3 monitor. Rodolfo, with Raji sent to the CRT from the settings: «al crt me lo
   puso en 16:9, siempre que no soporten 4:3 que se pongan 16:10». A game inside gamescope goes in 4:3 there; if it does not fill it
   (it paints its own bars, or ignores the change), in 16:10, which leaves smaller bars than 16:9. Off the 4:3 monitor, what its Steam
   line says.
   Whether it fills 4:3 is not written anywhere: the viewer measures the image's bars once per second (Watch) and it is remembered, one
   line per game in ~/.config/spatialhub/proporcion-juegos (before, in ~/.local/state): «730390 = auto no fijo». The first word is
   what was chosen in Integraciones (auto, 4:3, 16:10, 16:9); then, whether it fills 4:3 (si | no) and whether it takes a change of shape while it is
   open (sigue | alterna | fijo, and «fijo?» while Alt+Enter has not been tried yet).
   (v1.59) Many do not: Proton gives an Unreal game an emulated mode of the size it started with, and Raji went on drawing at 3840x2160
   with 4:3 and 16:10 set (its DLSS never changed size). (v1.60) Those are first given Alt+Enter twice: on going back to full screen a
   game usually takes the desktop's size, the new one. The ones that do not are closed and opened again, asking first. So 4:3 is
   only tried on a game that starts there or that is known to follow; sent there live, it is given 16:10.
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
  int rigid = 0;   /* (v1.59) 1 it keeps the shape it started with, -1 it follows, 0 not seen yet; (v1.60) 2 it takes it with Alt+Enter, 3 it does not follow and that has not been tried */
  bool forces = false;   /* it started in 16:10 and goes on drawing in 16:9: it is the game's own */
  bool takes() const { return rigid == -1 || rigid == 2; }
};
inline constexpr int kFollowsIt = -1, kRigidIt = 1, kTogglesIt = 2, kTryToggle = 3;

inline std::string path() { return rutaAjusteOdyssey("proporcion-juegos"); }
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
    std::string a, w;
    in >> a;
    Kept v;
    v.choice = choiceOf(a);
    while (in >> w) {
      if (w == "fuerza") v.forces = true;
      if (w == "si" || w == "no") v.fills = w == "si" ? 1 : -1;
      if (w == "fijo" || w == "sigue" || w == "alterna" || w == "fijo?")
        v.rigid = w == "sigue" ? kFollowsIt : w == "alterna" ? kTogglesIt : w == "fijo?" ? kTryToggle : kRigidIt;
    }
    const std::string k = strTrim(line.substr(0, eq));
    if (!k.empty() && !a.empty()) out[k] = v;
  }
  return out;
}
inline bool save(const std::map<std::string, Kept> &all) {
  const std::string to = path(), tmp = to + ".tmp";
  std::ofstream f(tmp, std::ios::trunc);
  if (!f) return false;
  f << "# the shape of each game on a 4:3 monitor: what was chosen (auto | 4:3 | 16:10 | 16:9), whether it fills 4:3 (si | no) and whether\n"
       "# it takes a change of shape while it is open (sigue | alterna: with Alt+Enter | fijo: it has to be opened again)\n";
  for (const auto &kv : all)
    f << kv.first << " = " << nameOf(kv.second.choice) << (kv.second.fills > 0 ? " si" : kv.second.fills < 0 ? " no" : "")
      << (kv.second.rigid == kRigidIt ? " fijo" : kv.second.rigid == kTogglesIt ? " alterna" : kv.second.rigid == kTryToggle ? " fijo?" : kv.second.rigid < 0 ? " sigue" : "")
      << (kv.second.forces ? " fuerza" : "") << "\n";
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
  if (c == kAuto && k.choice == kAuto) k.fills = k.rigid = 0, k.forces = false;   /* auto again: it is looked at once more */
  k.choice = c;
  return save(all);
}
inline bool learn(const std::string &key, int fills, int rigid, bool forces = false) {   /* 0 = as it was */
  if (key.empty() || key.find_first_of("=\n") != std::string::npos) return false;
  auto all = load();
  if (fills) all[key].fills = fills;
  if (rigid) all[key].rigid = rigid;
  if (forces) all[key].forces = true;
  return save(all);
}

/* the size a gamescope had before it was changed here and the one its game started with, while it lives (its process and when it
   started). Off the 4:3 monitor it goes back to the first. Without it, nothing was touched */
struct Held {
  Size original, started;   /* started: what the game draws in; with Alt+Enter it changes */
  bool valid() const { return original.valid(); }
};
inline std::string heldPath() { return rutaEstadoOdyssey("gamescope-original"); }
inline std::string startOf(long pid) {
  std::string st;
  if (!readSmallFile("/proc/" + std::to_string(pid) + "/stat", st)) return {};
  const size_t end = st.rfind(')');
  std::istringstream in(end == std::string::npos ? std::string() : st.substr(end + 1));
  std::string v;
  for (int k = 3; k <= 22; k++) in >> v;   /* the 22nd: when it started */
  return v;
}
inline Held heldOf(long pid) {
  std::ifstream f(heldPath());
  std::string line;
  while (std::getline(f, line)) {
    std::istringstream in(line);
    long p = 0;
    std::string start;
    Held h;
    if (!(in >> p >> start >> h.original.w >> h.original.h) || p != pid || start != startOf(pid)) continue;
    if (!(in >> h.started.w >> h.started.h)) h.started = h.original;   /* up to 1.58 the second was not kept */
    return h;
  }
  return {};
}
inline void hold(long pid, const Held &h) {
  std::ostringstream keep;
  {
    std::ifstream f(heldPath());
    std::string line;
    while (std::getline(f, line)) {
      std::istringstream in(line);
      long p = 0;
      std::string start;
      if (in >> p >> start && p != pid && start == startOf(p)) keep << line << "\n";
    }
  }
  std::ofstream(heldPath(), std::ios::trunc) << keep.str() << pid << " " << startOf(pid) << " " << h.original.w << " " << h.original.h << " "
                                             << h.started.w << " " << h.started.h << "\n";
}
inline bool sameShape(Size a, Size b) { return a.valid() && b.valid() && std::fabs((double)a.w * b.h / ((double)a.h * b.w) - 1.0) < 0.02; }

/* 4:3 or squarer (a monitor, not one turned on its side) */
inline bool squarer(int w, int h) { return w > 0 && h > 0 && w * 10 < h * 15 && w >= h; }
inline bool about169(Size s) { return s.valid() && std::abs((double)s.w / s.h - 16.0 / 9.0) < 0.06; }
inline bool is1610(Size s) { return s.valid() && s.w * 10 == s.h * 16; }

/* the size the game has to see. `own`: the one of its Steam line. A line in another shape (4:3, 21:9) was set by hand: it is left,
   unless something was chosen; one in 16:10 is what the panel wrote until 1.56 for the 4:3 monitor, and on a 16:9 one it goes back to
   16:9 (Rodolfo: «remember to return to the correct proportion if you return to a 16:9 monitor»). The width is the line's, without going over what is seen there: the monitor's in
   4:3; 2560 (or the monitor's) in 16:10, Rodolfo's 2560 x 1600 */
inline Size inner(Size own, int outW, int outH, const Kept &k, bool starting = true) {
  auto even = [](double v) { return (int)std::lround(v / 2.0) * 2; };
  if (!own.valid()) return own;
  if (!squarer(outW, outH)) return is1610(own) && about169({outW, outH}) ? Size{own.w, even(own.w * 9.0 / 16.0)} : own;
  if (k.choice == kAuto && !about169(own) && !is1610(own)) return own;
  Choice c = k.choice;
  /* not seen yet: 4:3 is tried on a game that starts there or that is known to follow; otherwise, 16:10 */
  if (c == kAuto) c = k.fills > 0 ? k43 : k.fills < 0 ? k1610 : (k.takes() || (starting && !k.rigid)) ? k43 : k1610;
  if (c == k43) {
    const int w = even(std::min(own.w, outW));
    return {w, even((double)w * outH / outW)};
  }
  const int w = std::min(own.w, std::max(2560, outW));
  return {w, even(c == k1610 ? w * 10.0 / 16.0 : w * 9.0 / 16.0)};
}

/* (v1.92) what an image of that shape is upscaled to on a screen in that mode: as big as it goes without cutting it */
inline Size upscaled(Size image, int outW, int outH) {
  if (!image.valid() || outW <= 0 || outH <= 0) return {};
  const double k = std::min((double)outW / image.w, (double)outH / image.h);
  return {(int)std::lround(image.w * k / 2.0) * 2, (int)std::lround(image.h * k / 2.0) * 2};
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

/* the size of a line that says none (gsmode::Line::native), on that monitor, which has to come in its own pixels: the monitor's. On a 4:3
   one, as a 16:9 line of its width, so that the shape is chosen as with the others */
inline Size nativeOn(int outW, int outH) {
  return squarer(outW, outH) ? Size{outW, (int)std::lround(outW * 9.0 / 32.0) * 2} : Size{outW, outH};
}

/* a gamescope on an output of that size, given the size it should have. With a line that says no size, it is the monitor's: gamescope on its
   own gives 1280x720. MEASURED in a separate KWin (gamescope 3.17.0, 3840x2160 at 150 %): given it from inside, a pattern of one pixel comes
   out the same, dot by dot, as with -w -h -W -H. 1 = changed, 0 = there was nothing to do, -1 = it could not
   be (its Xwayland did not answer). `starting`: its game has not started yet. `now`: the size it is left with */
inline int fit(long gamescope, const std::string &display, int outW, int outH, const Kept &k, Size *now, bool starting = false) {
  Held h = heldOf(gamescope);
  const gsmode::Line l = gsmode::lineOfPid(gamescope);
  if (!h.valid() && !l.native && !squarer(outW, outH) && !(is1610(l.own) && about169({outW, outH})))
    return 0;   /* not touched, and there is no reason to */
  const Size cur = gsmode::get(display);
  if (now) *now = cur;
  if (!cur.valid()) return -1;
  const bool first = !h.valid();
  if (first) h = {l.native ? nativeOn(outW, outH) : cur, cur};   /* a native one's own is the monitor's, not gamescope's 1280x720 */
  Size want = inner(l.native ? nativeOn(outW, outH) : h.original, outW, outH, k, starting);
  /* 4:3 being tried from its start: it is left until it is known */
  if (!starting && squarer(outW, outH) && k.choice == kAuto && !k.fills && !sameShape(h.started, h.original) && (!l.native || squarer(h.started.w, h.started.h))) want = h.started;
  /* (a native one changes size between any two monitors: only what it started with on a 4:3 one is a try of 4:3) */
  if (starting) h.started = want;
  if (first || starting) hold(gamescope, h);
  if (cur == want) return 0;
  if (!gsmode::set(display, want, want == l.own && !squarer(outW, outH) ? scalerOf(l.scaler) : scalerFor(l.own, outW, outH, want))) return -1;
  if (now) *now = want;
  return 1;
}

/* the bars of the image: the luminances (0..255) from one edge inwards, along two lines. -1 = all black, nothing is known */
inline int barOf(const std::vector<uint8_t> &a, const std::vector<uint8_t> &b, int lit = 14) {
  const size_t n = std::min(a.size(), b.size());
  for (size_t y = 0; y < n; y++)
    if (a[y] >= lit || b[y] >= lit) return (int)y;
  return -1;
}
/* the shape of what is inside the bars; 0 = not known (dark, or a bar on one side only) */
inline double imageShape(Size frame, int top, int bottom, int left, int right) {
  if (!frame.valid() || top < 0 || bottom < 0 || left < 0 || right < 0) return 0.0;
  if (std::abs(top - bottom) > frame.h / 60 || std::abs(left - right) > frame.w / 60) return 0.0;
  const double w = frame.w - left - right, h = frame.h - top - bottom;
  return w > 0.0 && h > 0.0 ? w / h : 0.0;
}

/* what a game does with the shape it is given, from the shape of its image: three looks per second */
struct Watch {
  enum Said { kNothing = 0, kFollows, kRigid, kToggles, kFills, kDoesNot, kForces };
  int took = 0, kept = 0;
  static bool near(double a, double b) { return std::fabs(a / b - 1.0) < 0.03; }
  /* there is something to find out */
  static bool needed(Size given, Size started, const Kept &k, bool toggled) {
    if (!given.valid() || !started.valid()) return false;
    const bool is43 = (double)given.w / given.h < 1.5;
    if (sameShape(given, started)) return is43 ? !k.fills : is1610(given) && !k.forces;
    return !k.rigid || (k.rigid == kTryToggle && toggled) || (is43 && !k.fills && k.rigid == kFollowsIt);
  }
  /* `toggled`: Alt+Enter was already sent for this shape */
  Said look(double image, Size given, Size started, const Kept &k, bool toggled) {
    if (image <= 0.0 || !given.valid() || !started.valid()) return kNothing;
    const double g = (double)given.w / given.h, s = (double)started.w / started.h;
    const bool live = !sameShape(given, started), is43 = g < 1.5, asking = live && k.rigid != kFollowsIt;
    if (near(image, g)) took++, kept = 0;
    else if (asking ? near(image, s) : near(image, 16.0 / 9.0) || near(image, 1.6)) kept++, took = 0;
    else took = 0;   /* a film's bars, a logo: it says nothing */
    Said r = kNothing;
    if (asking && k.rigid == kTryToggle) r = !toggled ? kNothing : took >= 5 ? kToggles : kept >= 9 ? kRigid : kNothing;
    else if (asking && !k.rigid) r = took >= 5 ? kFollows : kept >= 6 ? kRigid : kNothing;
    else if (!asking && is43 && !k.fills) r = took >= (live ? 12 : 45) ? kFills : kept >= 15 ? kDoesNot : kNothing;
    /* what it started in is 16:10: 12 looks in 16:10 and it is not looked at again this time; 30 in 16:9, it forces it */
    else if (!live && is1610(given)) r = kept >= 30 && near(image, 16.0 / 9.0) ? kForces : kNothing;
    if (r) took = kept = 0;
    return r;
  }
};

}  // namespace aspect
