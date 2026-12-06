/* neural_fovea.h — (2.7.9) «Detalle donde miras»: the neural plugin's foveation (plugin 0.4.0, its src/fovea.h), as the panel
   keeps it and hands it to the plugin.

   Rodolfo (6 Dec 2026): «sí, hazlo, y en usuarios con ultrawide que se use su cámara», «y mides el ahorro, y lo pones como
   opción», «que sea sencilla de entender». The network runs whole around one area of the picture and lighter towards the
   sides, and not at the far edges; the area follows the head (a camera), what moves in the picture, or stays in the middle.

   A general choice for every game, kept in ~/.config/spatialhub/foveated.conf (whether it is on, what the area follows, its
   strength and the ring's quality, the zones drawn over the picture, and whether a webcam may be opened on a screen without
   the 3D monitor's camera; per monitor, by its EDID, in a `[monitor:KEY]` section, the area's own size and the screen's size
   in centimetres) and written as `foveated*` lines in the plugin's [default]. A game changed on its own page (or in the
   column over it) gets the lines in its own section, and the viewer's pages (desktop, videos, games in the viewer) have
   their own: see «pages» below. The plugin reads them within a second, the game running or not.

   The size of the area: three strengths, «Ligero», «Moderado» and «Intenso» (cones of 30°, 25° and 20° around where it points,
   rings out to 56°, 45° and 36°), and
   a scale of the user's own on top, 1 being the size recommended for the screen. What it saves is worked out here with the
   plugin's own formula; the panel shows it next to each choice, and the measured network time once a game or the viewer
   runs. */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "neural_plugin_ctl.h"
#include "neural_viewer_host.h"

namespace neuralfovea {

enum Follow { Head = 0, Motion = 1, Middle = 2 };
inline const char *followWord(int f) { return f == Head ? "head" : f == Middle ? "middle" : "motion"; }
inline const char *sizeWord(int s) { return s == 0 ? "small" : s == 2 ? "large" : "medium"; }

struct Settings {
  bool on = false;
  int follow = -1;          /* -1: not chosen yet (the head with a camera, else the motion) */
  int size = 1;             /* 0 small · 1 medium · 2 large */
  float contour = 0.5f;     /* the ring's quality: the network's density there, 0.25..0.9 */
  bool overlay = false;     /* the zones drawn over the picture, to tune them */
  bool webcam = false;      /* on a screen without the 3D monitor's camera: a webcam may be opened to follow the head */
  /* this monitor's */
  float scale = 1.0f;       /* the area's size, times the recommended one: 0.5..2 */
  float panelCm[2] = {0, 0};
};

inline std::string path() { return neuralown::homeDir("XDG_CONFIG_HOME", "/.config") + "/spatialhub/foveated.conf"; }

/* the settings, with this monitor's (`monitor`: its EDID key; empty: none) */
inline Settings read(const std::string &monitor) {
  Settings s;
  std::string text;
  neuralown::readFile(path(), &text);
  for (const neuralown::Section &sec : neuralown::sections(text)) {
    const bool mine = !monitor.empty() && sec.name == "monitor:" + monitor;
    if (sec.name != "default" && !mine) continue;
    for (const auto &[k, v] : sec.lines) {
      const bool yes = !(v == "0" || v == "no" || v == "off" || v.empty());
      const float n = (float)std::atof(v.c_str());
      if (k == "on") s.on = yes;
      else if (k == "follow") s.follow = v == "head" ? Head : v == "middle" ? Middle : Motion;
      else if (k == "size") s.size = v == "small" ? 0 : v == "large" ? 2 : 1;
      else if (k == "contour") s.contour = std::max(0.25f, std::min(0.9f, n));
      else if (k == "overlay") s.overlay = yes;
      else if (k == "webcam") s.webcam = yes;
      else if (mine && k == "scale") s.scale = std::max(0.5f, std::min(2.0f, n));
      else if (mine && k == "panel_cm") std::sscanf(v.c_str(), "%f %f", &s.panelCm[0], &s.panelCm[1]);
    }
  }
  return s;
}

/* what the area follows: the user's choice, or the head where a camera can follow it, else the motion. The head without a
   camera is the motion (the plugin does the same when the head is lost) */
inline int followOf(const Settings &s, bool camera) {
  const int f = s.follow < 0 ? (camera ? Head : Motion) : s.follow;
  return f == Head && !camera ? Motion : f;
}

/* ---- what it saves: the plugin's formula (its src/fovea.h), for the panel's numbers ---- */
inline double integral(double x, double a, double t, double r) {
  if (x <= a) return x;
  const double u = t > 1e-6 ? std::min((x - a) / t, 1.0) : 1.0;
  return a + r * (x - a) + (1.0 - r) * t * (u - u * u * u + 0.5 * u * u * u * u);
}
constexpr double kFullDeg[3] = {10.0, 12.5, 15.0}, kContourDeg[3] = {18.0, 22.5, 28.0};
/* a screen of this shape when its EDID does not say its size: 32" at 16:9, 34" at 21:9, 49" at 32:9 (the plugin's guess) */
inline void panelGuess(double aspect, double cm[2]) {
  if (aspect > 3.0) cm[0] = 119.5, cm[1] = 33.6;
  else if (aspect > 2.1) cm[0] = 79.7, cm[1] = 33.4;
  else cm[0] = 70.8, cm[1] = 39.8;
  if (aspect <= 2.1 && std::fabs(aspect - 16.0 / 9.0) > 0.05) cm[0] = cm[1] * aspect;
}
/* the part of the network's pixels that runs (1: no saving), for a size, a scale and a ring's quality, on a screen of these
   centimetres at 60 cm, the area in the middle */
inline double share(int size, double scale, double contour, const double panelCm[2], double distanceCm = 60.0) {
  const int i = std::max(0, std::min(2, size));
  const double k = std::max(0.5, std::min(2.0, scale));
  const double full = distanceCm * std::tan(std::min(80.0, kFullDeg[i] * k) * M_PI / 180.0);
  const double outer = distanceCm * std::tan(std::min(80.0, kContourDeg[i] * k) * M_PI / 180.0);
  double out = 1.0;
  for (int axis = 0; axis < 2; axis++) {
    const double a = std::min(0.5, std::max(0.05, full / panelCm[axis])), b = std::max(a, outer / panelCm[axis]), t = 0.5 * (b - a);
    const double lo = std::max(0.0, 0.5 - b), hi = std::min(1.0, 0.5 + b);
    out *= integral(hi - 0.5, a, t, contour) + integral(0.5 - lo, a, t, contour);
  }
  return out >= 0.95 ? 1.0 : out;   /* the plugin stands down under 5 % */
}
/* the saving in percent, for the panel */
inline int savingPercent(int size, double scale, double contour, const double panelCm[2]) {
  return (int)std::lround((1.0 - share(size, scale, contour, panelCm)) * 100.0);
}

/* ---- writing ---- */
inline bool write(const Settings &s, const std::string &monitor, std::string *err = nullptr) {
  std::string text;
  neuralown::readFile(path(), &text);
  std::vector<neuralown::Section> all = neuralown::sections(text);
  const auto section = [&](const std::string &name) -> neuralown::Section & {
    for (neuralown::Section &sec : all)
      if (sec.name == name) return sec;
    all.push_back({name, {}});
    return all.back();
  };
  const auto put = [](neuralown::Section &sec, const std::string &k, const std::string &v) {
    for (auto &kv : sec.lines)
      if (kv.first == k) {
        kv.second = v;
        return;
      }
    sec.lines.push_back({k, v});
  };
  neuralown::Section &d = section("default");
  put(d, "on", s.on ? "1" : "0");
  if (s.follow >= 0) put(d, "follow", followWord(s.follow));
  put(d, "size", sizeWord(s.size));
  put(d, "contour", neuralown::twoDecimals(s.contour));
  put(d, "overlay", s.overlay ? "1" : "0");
  put(d, "webcam", s.webcam ? "1" : "0");
  if (!monitor.empty()) {
    neuralown::Section &m = section("monitor:" + monitor);
    put(m, "scale", neuralown::twoDecimals(s.scale));
    if (s.panelCm[0] > 0.0f) {
      char b[64];
      std::snprintf(b, sizeof b, "%.1f %.1f", (double)s.panelCm[0], (double)s.panelCm[1]);
      put(m, "panel_cm", b);
    }
  }
  std::string out = "# SpatialHub · «Detalle donde miras» (Efectos › Renderizado neuronal): the neural plugin's foveation.\n"
                    "# [default] for every screen; [monitor:EDID] what belongs to one monitor. Written to the plugin's settings by the panel.\n";
  for (const neuralown::Section &sec : all) {
    out += "\n[" + sec.name + "]\n";
    for (const auto &[k, v] : sec.lines) out += k + " = " + v + "\n";
  }
  const std::string dir = path().substr(0, path().rfind('/'));
  for (size_t at = 1; at != std::string::npos; at = dir.find('/', at + 1)) ::mkdir(dir.substr(0, at).c_str(), 0755);
  ::mkdir(dir.c_str(), 0755);
  const std::string tmp = path() + ".tmp";
  FILE *f = std::fopen(tmp.c_str(), "w");
  if (!f || std::fputs(out.c_str(), f) < 0) {
    if (f) std::fclose(f);
    if (err) *err = "cannot write " + tmp;
    return false;
  }
  std::fclose(f);
  if (std::rename(tmp.c_str(), path().c_str()) != 0) {
    if (err) *err = "cannot rename " + tmp;
    return false;
  }
  return true;
}

/* the plugin's lines for these settings (`camera`: a camera can follow the head on this screen) */
inline neuralown::Lines pluginLines(const Settings &s, bool camera) {
  neuralown::Lines l = {{"foveated", s.on ? "1" : "0"},
                        {"foveated_follow", followWord(followOf(s, camera))},
                        {"foveated_size", sizeWord(s.size)},
                        {"foveated_scale", neuralown::twoDecimals(s.scale)},
                        {"foveated_contour", neuralown::twoDecimals(s.contour)},
                        {"foveated_overlay", s.overlay ? "1" : "0"}};
  if (s.panelCm[0] > 0.0f) {
    char b[64];
    std::snprintf(b, sizeof b, "%.1f %.1f", (double)s.panelCm[0], (double)s.panelCm[1]);
    l.push_back({"foveated_panel_cm", b});
  }
  return l;
}

/* ---- pages ----
   Rodolfo: a change made for one game is that game's; the other games keep the general one, and the desktop and videos their
   own. A page is a SCOPE: "" the general one (every game: [default], and this file for the monitor's size), "app:<id>" one
   game ([<id>], read live by its layer), "sec:<section>" one of the viewer's pages ([desktop], [video], [viewer],
   [viewer:<id>], each maybe @screen), whose lines the viewer hands its module with their inheritance */

/* a page's `foveated*` lines over `s` */
inline void take(Settings &s, const neuralown::Lines &lines) {
  for (const auto &[k, v] : lines) {
    const float n = (float)std::atof(v.c_str());
    if (k == "foveated") s.on = v == "1";
    else if (k == "foveated_follow") s.follow = v == "head" ? Head : v == "middle" ? Middle : Motion;
    else if (k == "foveated_size") s.size = v == "small" ? 0 : v == "large" ? 2 : 1;
    else if (k == "foveated_scale") s.scale = std::max(0.5f, std::min(2.0f, n));
    else if (k == "foveated_contour") s.contour = std::max(0.25f, std::min(0.9f, n));
    else if (k == "foveated_overlay") s.overlay = v == "1";
  }
}
inline neuralown::Lines sectionLines(const std::string &text, const std::string &name) {
  for (const neuralown::Section &sec : neuralown::sections(text))
    if (sec.name == name) return sec.lines;
  return {};
}
/* what a page shows: the general settings, then a game's own lines; a viewer's page starts from nothing of the games' */
inline Settings readScope(const std::string &scope, const std::string &monitor) {
  Settings s = read(monitor);
  if (scope.empty()) return s;
  std::string text;
  neuralown::readFile(neuralown::configPath(), &text);
  if (scope.rfind("app:", 0) == 0) {
    take(s, sectionLines(text, scope.substr(4)));
  } else if (scope.rfind("sec:", 0) == 0) {
    Settings page;
    page.webcam = s.webcam, page.scale = s.scale, page.panelCm[0] = s.panelCm[0], page.panelCm[1] = s.panelCm[1];
    take(page, neuralviewer::linesOf(text, scope.substr(4)));
    return page;
  }
  return s;
}
/* a page's settings into the plugin's file (and, for the general page, this file): only that page's section */
inline bool writeScope(const std::string &scope, const Settings &s, bool camera, const std::string &monitor, std::string *err = nullptr) {
  /* the general page's settings are this file's; another page changes in it only the webcam, which is everybody's */
  Settings general = scope.empty() ? s : read(monitor);
  general.webcam = s.webcam;
  if (!write(general, monitor, err)) return false;
  std::string text;
  neuralown::readFile(neuralown::configPath(), &text);
  std::vector<neuralown::Section> all = neuralown::sections(text);
  const std::string name = scope.empty() ? std::string("default") : scope.substr(4);
  neuralown::Section *sec = nullptr;
  for (neuralown::Section &x : all)
    if (x.name == name) sec = &x;
  if (!sec) {
    all.push_back({name, {}});
    sec = &all.back();
  }
  for (const auto &[k, v] : pluginLines(s, camera)) {
    bool found = false;
    for (auto &kv : sec->lines)
      if (kv.first == k) kv.second = v, found = true;
    if (!found) sec->lines.push_back({k, v});
  }
  std::string out = "# SpatialHub · plugin «neural»: own neural rendering inside the game (Efectos › Renderizado neuronal).\n"
                    "# [default] holds for every game; [appid] is a game's own. Read by the layer once a second.\n";
  for (const neuralown::Section &x : all) {
    out += "\n[" + x.name + "]\n";
    for (const auto &[k, v] : x.lines) out += k + " = " + v + "\n";
  }
  return neuralown::writeWhole(out, err);
}

/* whether the game being launched wants a head followed: the plugin's lines for it say so. `app` "*": any page at all (the
   viewer, which shows the desktop, videos and games) */
inline bool wantsHead(const std::string &app) {
  std::string text;
  neuralown::readFile(neuralown::configPath(), &text);
  bool on = false, head = false, any = false;
  for (const neuralown::Section &sec : neuralown::sections(text)) {
    const bool mine = sec.name == "default" || (!app.empty() && sec.name == app);
    if (!mine && app != "*") continue;
    bool secOn = app == "*" ? false : on, secHead = app == "*" ? false : head;
    for (const auto &[k, v] : sec.lines) {
      if (k == "foveated") secOn = v == "1";
      else if (k == "foveated_follow") secHead = v == "head";
    }
    if (app == "*") any = any || (secOn && secHead);
    else on = secOn, head = secHead;
  }
  return app == "*" ? any : on && head;
}

}  // namespace neuralfovea
