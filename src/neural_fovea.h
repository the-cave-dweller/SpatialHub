/* neural_fovea.h — (2.7.9) «Detalle donde miras»: the neural plugin's foveation (plugin 0.4.0, its src/fovea.h), as the panel
   keeps it and hands it to the plugin.

   Rodolfo (6 Dec 2026): «sí, hazlo, y en usuarios con ultrawide que se use su cámara», «y mides el ahorro, y lo pones como
   opción», «que sea sencilla de entender». The network runs whole around one area of the picture and lighter towards the
   sides, and not at the far edges; the area follows the head (a camera), what moves in the picture, or stays in the middle.

   PER MONITOR (Rodolfo, 6 Dec 2026: an ultrawide keeps its own values, apart from the Odyssey or a 16:9). Everything is a
   monitor's, by its EDID key, in a `[monitor:KEY]` section of ~/.config/spatialhub/foveated.conf: whether it is on, what the
   area follows, its strength and the ring's quality, «Caras con detalle», the zones drawn over the picture, whether a webcam
   may be opened, the area's own size and the screen's size in centimetres. A monitor never set starts from its size and
   shape (initialFor: an ultrawide a wider area and its webcam). For games they are written as `foveated*` lines in the
   plugin's `[default@KEY]`, and a game changed on its own page (or in the column over it) gets them in `[<appid>@KEY]`:
   a game's memory inside each monitor's. SpatialHub's layer reads `[default]`, `[default@KEY]`, `[<appid>]`,
   `[<appid>@KEY]` in that order, KEY being SPATIALHUB_SCREEN, which the launcher sets to the screen the game goes to. The
   viewer's pages (desktop, videos, games in the viewer) are each screen's already: see «pages» below. The values of 2.7.9
   before this (one [default] for every monitor) move to the monitor they were set on (migrate). The plugin reads them
   within a second, the game running or not.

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

#include <sys/stat.h>

#include "neural_fovea_mode.h"
#include "neural_plugin_ctl.h"
#include "neural_viewer_host.h"

namespace neuralfovea {

inline const char *sizeWord(int s) { return s == 0 ? "small" : s == 2 ? "large" : "medium"; }

struct Settings {
  bool on = false;
  int follow = Depth;       /* Used only with foveation on. Explicit choices in older profiles still win. */
  int size = 1;             /* 0 small · 1 medium · 2 large */
  float contour = 0.5f;     /* the ring's quality: the network's density there, 0.25..0.9 */
  bool overlay = false;     /* the zones drawn over the picture, to tune them */
  bool webcam = false;      /* on a screen without the 3D monitor's camera: a webcam may be opened to follow the head */
  std::string webcamName;   /* (3.0.22) which one, by what its driver calls it; empty: the first one found */
  bool faces = true;        /* (3.1.2) on unless chosen otherwise. «Caras con detalle»: a full-detail box on every face SpatialHub's viewer sees (plugin 0.4.1) */
  float scale = 1.0f;       /* the area's size, times the recommended one: 0.5..2 */
  float panelCm[2] = {0, 0};
  /* (2.7.23, plugin 0.4.7) where each of the model's passes runs while the area is on: on the area (true) or on the whole
     picture. A later pass's area is the first one's, widened to fade out over the rest of the screen (the plugin's
     src/passes.h): with several passes on the old narrow area its edge showed. Rodolfo: «que a cada pase se le pueda decir
     si es completo o por área» */
  bool passArea[3] = {true, true, true};
};

/* what a monitor never set starts with, by its shape (`aspect`: width over height, 0 when not known). An ultrawide sits
   closer to the eye at its sides: a wider area, and its webcam follows the head (it has no 3D monitor's camera) */
inline Settings initialFor(double aspect) {
  Settings s;
  if (ultrawide(aspect)) {
    s.on = s.webcam = true;
    s.follow = Head;
    s.scale = 1.25f;
  }
  return s;
}

inline std::string path() { return neuralown::homeDir("XDG_CONFIG_HOME", "/.config") + "/spatialhub/foveated.conf"; }

/* one section's lines over `s` (foveated.conf's own words) */
inline void takeOwn(Settings &s, const neuralown::Lines &lines) {
  for (const auto &[k, v] : lines) {
    const bool yes = !(v == "0" || v == "no" || v == "off" || v.empty());
    const float n = (float)std::atof(v.c_str());
    if (k == "on") s.on = yes;
    else if (k == "follow") s.follow = parseFollow(v);
    else if (k == "size") s.size = v == "small" ? 0 : v == "large" ? 2 : 1;
    else if (k == "contour") s.contour = std::max(0.25f, std::min(0.9f, n));
    else if (k == "overlay") s.overlay = yes;
    else if (k == "webcam") s.webcam = yes;
    else if (k == "webcam_name") s.webcamName = v;
    else if (k == "faces") s.faces = yes;
    else if (k == "scale") s.scale = std::max(0.5f, std::min(2.0f, n));
    else if (k == "panel_cm") std::sscanf(v.c_str(), "%f %f", &s.panelCm[0], &s.panelCm[1]);
    else if (k.size() == 14 && k.compare(0, 4, "pass") == 0 && k[4] >= '1' && k[4] <= '3' && k.compare(5, 9, "_coverage") == 0) s.passArea[k[4] - '1'] = v != "whole";
  }
}

/* this monitor's settings (`monitor`: its EDID key; empty: none, the initial ones), `aspect` its shape for the initial ones.
   A [default] still there (2.7.9 before migrate ran) stands under the monitor's own */
inline Settings read(const std::string &monitor, double aspect = 0.0) {
  Settings s = initialFor(aspect);
  std::string text;
  neuralown::readFile(path(), &text);
  const std::vector<neuralown::Section> all = neuralown::sections(text);
  for (const neuralown::Section &sec : all)
    if (sec.name == "default") takeOwn(s, sec.lines);
  for (const neuralown::Section &sec : all)
    if (!monitor.empty() && sec.name == "monitor:" + monitor) takeOwn(s, sec.lines);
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
inline double share(int size, double scale, double contour, const double panelCm[2], double distanceCm = 60.0, bool faces = false) {
  const int i = std::max(0, std::min(2, size));
  const double k = std::max(0.5, std::min(2.0, scale));
  const double full = distanceCm * std::tan(std::min(80.0, kFullDeg[i] * k) * M_PI / 180.0);
  const double outer = distanceCm * std::tan(std::min(80.0, kContourDeg[i] * k) * M_PI / 180.0);
  double span[2];
  for (int axis = 0; axis < 2; axis++) {
    const double a = std::min(0.5, std::max(0.05, full / panelCm[axis])), b = std::max(a, outer / panelCm[axis]), t = 0.5 * (b - a);
    const double lo = std::max(0.0, 0.5 - b), hi = std::min(1.0, 0.5 + b);
    span[axis] = integral(hi - 0.5, a, t, contour) + integral(0.5 - lo, a, t, contour);
  }
  /* (plugin 0.4.1) «Caras con detalle» adds a column beside the grid: a fifth of the picture's height wide, and a twelfth
     of that again for its gutter (the plugin's faceLayout) */
  const double aspect = panelCm[0] / std::max(1.0, panelCm[1]);
  double out = (span[0] + (faces ? 0.2 * 13.0 / 12.0 / std::max(1.0, aspect) : 0.0)) * span[1];
  return out >= 0.95 ? 1.0 : out;   /* the plugin stands down under 5 % */
}
/* the saving in percent, for the panel */
inline int savingPercent(int size, double scale, double contour, const double panelCm[2], bool faces = false) {
  return (int)std::lround((1.0 - share(size, scale, contour, panelCm, 60.0, faces)) * 100.0);
}

/* ---- writing ---- */
inline neuralown::Section &sectionIn(std::vector<neuralown::Section> &all, const std::string &name) {
  for (neuralown::Section &sec : all)
    if (sec.name == name) return sec;
  all.push_back({name, {}});
  return all.back();
}
inline void putLine(neuralown::Section &sec, const std::string &k, const std::string &v) {
  for (auto &kv : sec.lines)
    if (kv.first == k) {
      kv.second = v;
      return;
    }
  sec.lines.push_back({k, v});
}
inline bool writeOwn(const std::vector<neuralown::Section> &all, std::string *err) {
  std::string out = "# SpatialHub · «Detalle donde miras» (Efectos › Renderizado neuronal): the neural plugin's foveation.\n"
                    "# [monitor:EDID] each monitor's own. Written to the plugin's settings by the panel.\n";
  for (const neuralown::Section &sec : all) {
    if (sec.lines.empty()) continue;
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
/* this monitor's settings, whole (`monitor` empty: [default], read under every monitor's own) */
inline bool write(const Settings &s, const std::string &monitor, std::string *err = nullptr) {
  std::string text;
  neuralown::readFile(path(), &text);
  std::vector<neuralown::Section> all = neuralown::sections(text);
  /* a screen without a key (none known): the section every monitor stands on */
  neuralown::Section &m = sectionIn(all, monitor.empty() ? std::string("default") : "monitor:" + monitor);
  putLine(m, "on", s.on ? "1" : "0");
  if (s.follow >= 0) putLine(m, "follow", followWord(s.follow));
  putLine(m, "size", sizeWord(s.size));
  putLine(m, "contour", neuralown::twoDecimals(s.contour));
  putLine(m, "overlay", s.overlay ? "1" : "0");
  putLine(m, "webcam", s.webcam ? "1" : "0");
  if (!s.webcamName.empty()) putLine(m, "webcam_name", s.webcamName);
  putLine(m, "faces", s.faces ? "1" : "0");
  putLine(m, "scale", neuralown::twoDecimals(s.scale));
  for (int k = 0; k < 3; k++) putLine(m, "pass" + std::to_string(k + 1) + "_coverage", s.passArea[k] ? "area" : "whole");
  if (s.panelCm[0] > 0.0f) {
    char b[64];
    std::snprintf(b, sizeof b, "%.1f %.1f", (double)s.panelCm[0], (double)s.panelCm[1]);
    putLine(m, "panel_cm", b);
  }
  return writeOwn(all, err);
}

/* the plugin's lines for these settings (`camera`: a camera can follow the head on this screen) */
inline neuralown::Lines pluginLines(const Settings &s, bool camera) {
  neuralown::Lines l = {{"foveated", s.on ? "1" : "0"},
                        {"foveated_follow", followWord(followOf(s, camera))},
                        {"foveated_near", s.follow == Depth ? "1" : "0"},
                        {"foveated_size", sizeWord(s.size)},
                        {"foveated_scale", neuralown::twoDecimals(s.scale)},
                        {"foveated_contour", neuralown::twoDecimals(s.contour)},
                        {"foveated_overlay", "0"},   /* (3.2) the zones' tint is no longer offered: always off */
                        {"foveated_faces", s.faces ? "1" : "0"},
                        {"pass1_coverage", s.passArea[0] ? "area" : "whole"},
                        {"pass2_coverage", s.passArea[1] ? "area" : "whole"},
                        {"pass3_coverage", s.passArea[2] ? "area" : "whole"}};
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

/* (3.1.2) what a neural profile keeps of «Detalle donde miras» (neural_profiles.h): the page's lines, without what belongs to the
   monitor (its size, its webcam) or to tuning it (the zones drawn over the picture). Put back with take() */
inline neuralown::Lines profileLines(const Settings &s) {
  neuralown::Lines l = {{"foveated", s.on ? "1" : "0"}};
  if (s.follow >= 0) {
    l.push_back({"foveated_follow", followWord(s.follow)});
    l.push_back({"foveated_near", s.follow == Depth ? "1" : "0"});
  }
  l.push_back({"foveated_size", sizeWord(s.size)});
  l.push_back({"foveated_scale", neuralown::twoDecimals(s.scale)});
  l.push_back({"foveated_contour", neuralown::twoDecimals(s.contour)});
  l.push_back({"foveated_faces", s.faces ? "1" : "0"});
  for (int k = 0; k < 3; k++) l.push_back({"pass" + std::to_string(k + 1) + "_coverage", s.passArea[k] ? "area" : "whole"});
  return l;
}
/* whether a profile says anything of it (one saved before 3.1.2 does not, and leaves the page's as it is) */
inline bool inProfile(const neuralown::Lines &profile) {
  for (const auto &kv : profile)
    if (kv.first == "foveated") return true;
  return false;
}

/* a page's `foveated*` lines over `s` */
inline void take(Settings &s, const neuralown::Lines &lines) {
  s.follow = sectionFollow(lines, s.follow);
  for (const auto &[k, v] : lines) {
    const float n = (float)std::atof(v.c_str());
    if (k == "foveated") s.on = v == "1";
    else if (k == "foveated_size") s.size = v == "small" ? 0 : v == "large" ? 2 : 1;
    else if (k == "foveated_scale") s.scale = std::max(0.5f, std::min(2.0f, n));
    else if (k == "foveated_contour") s.contour = std::max(0.25f, std::min(0.9f, n));
    else if (k == "foveated_overlay") s.overlay = v == "1";
    else if (k == "foveated_faces") s.faces = v == "1";
    else if (k.size() == 14 && k.compare(0, 4, "pass") == 0 && k[4] >= '1' && k[4] <= '3' && k.compare(5, 9, "_coverage") == 0) s.passArea[k[4] - '1'] = v != "whole";
  }
}
inline neuralown::Lines sectionLines(const std::string &text, const std::string &name) {
  for (const neuralown::Section &sec : neuralown::sections(text))
    if (sec.name == name) return sec.lines;
  return {};
}
/* the plugin's file, whole */
inline std::string renderPlugin(const std::vector<neuralown::Section> &all) {
  std::string out = "# SpatialHub · plugin «neural»: own neural rendering inside the game (Efectos › Renderizado neuronal).\n"
                    "# [default] holds for every game; [appid] is a game's own; @EDID after either, on that monitor only. Read by the layer once a second.\n";
  for (const neuralown::Section &x : all) {
    if (x.lines.empty() && x.name.find('@') != std::string::npos) continue;
    out += "\n[" + x.name + "]\n";
    for (const auto &[k, v] : x.lines) out += k + " = " + v + "\n";
  }
  return out;
}
/* a game's own section on a monitor (the layer reads it with SPATIALHUB_SCREEN = KEY) */
inline std::string onMonitor(const std::string &section, const std::string &monitor) { return monitor.empty() ? section : section + "@" + monitor; }

/* what a page shows: this monitor's settings, then a game's own lines on it; a viewer's page starts from nothing of the games' */
inline Settings readScope(const std::string &scope, const std::string &monitor, double aspect = 0.0) {
  Settings s = read(monitor, aspect);
  if (scope.empty()) return s;
  std::string text;
  neuralown::readFile(neuralown::configPath(), &text);
  if (scope.rfind("app:", 0) == 0) {
    take(s, sectionLines(text, scope.substr(4)));   /* a game's lines of before (migrate moves them) */
    take(s, sectionLines(text, onMonitor(scope.substr(4), monitor)));
  } else if (scope.rfind("sec:", 0) == 0) {
    Settings page = initialFor(aspect);
    page.webcam = s.webcam, page.webcamName = s.webcamName, page.scale = s.scale, page.panelCm[0] = s.panelCm[0], page.panelCm[1] = s.panelCm[1];
    take(page, neuralviewer::linesOf(text, scope.substr(4)));
    return page;
  }
  return s;
}
/* a page's settings into the plugin's file (and, for the general page, this monitor's in this file): only that page's
   section. Every game's: [default@KEY]; one game's: [<appid>@KEY]; a viewer's page: its section */
inline bool writeScope(const std::string &scope, const Settings &s, bool camera, const std::string &monitor, std::string *err = nullptr, double aspect = 0.0) {
  /* the general page's settings are this monitor's; another page changes in them only the webcam, which is the monitor's */
  Settings general = scope.empty() ? s : read(monitor, aspect);
  general.webcam = s.webcam, general.webcamName = s.webcamName;
  if (!write(general, monitor, err)) return false;
  std::string text;
  neuralown::readFile(neuralown::configPath(), &text);
  std::vector<neuralown::Section> all = neuralown::sections(text);
  const std::string name = scope.empty() ? onMonitor("default", monitor) : scope.rfind("app:", 0) == 0 ? onMonitor(scope.substr(4), monitor) : scope.substr(4);
  neuralown::Section &sec = sectionIn(all, name);
  for (const auto &[k, v] : pluginLines(s, camera)) putLine(sec, k, v);
  return neuralown::writeWhole(renderPlugin(all), err);
}

/* ---- (2.7.9) the values of before, one [default] for every monitor, to the monitor they were set on ----
   That monitor is the one whose [monitor:KEY] section the panel wrote then (it always wrote the area's size there); with
   none or several, `fallback` (the 3D monitor, else the panel's screen). In the plugin's file every game's and each game's
   `foveated*` lines go from [default] and [<appid>] to [default@KEY] and [<appid>@KEY]. Once: nothing is left to move */
inline bool migrate(const std::string &fallback, std::string *err = nullptr) {
  std::string own;
  neuralown::readFile(path(), &own);
  std::vector<neuralown::Section> mine = neuralown::sections(own);
  std::string key;
  int monitors = 0;
  for (const neuralown::Section &sec : mine)
    if (sec.name.rfind("monitor:", 0) == 0) monitors++, key = sec.name.substr(8);
  if (monitors != 1) key = fallback;
  if (key.empty()) return false;
  bool moved = false;
  for (neuralown::Section &sec : mine)
    if (sec.name == "default" && !sec.lines.empty()) {
      neuralown::Section copy = sec;
      sec.lines.clear();
      neuralown::Section &m = sectionIn(mine, "monitor:" + key);
      for (const auto &[k, v] : copy.lines) {
        bool there = false;
        for (const auto &kv : m.lines) there = there || kv.first == k;
        if (!there) m.lines.push_back({k, v});
      }
      moved = true;
      break;
    }
  if (moved && !writeOwn(mine, err)) return false;
  std::string text;
  neuralown::readFile(neuralown::configPath(), &text);
  std::vector<neuralown::Section> all = neuralown::sections(text);
  bool plugin = false;
  const size_t count = all.size();
  for (size_t i = 0; i < count; i++) {
    if (all[i].name.find('@') != std::string::npos || neuralviewer::viewerSection(all[i].name)) continue;
    neuralown::Lines keep, go;
    for (const auto &kv : all[i].lines) (kv.first.rfind("foveated", 0) == 0 ? go : keep).push_back(kv);
    if (go.empty()) continue;
    const std::string name = all[i].name + "@" + key;
    all[i].lines = keep;
    neuralown::Section &to = sectionIn(all, name);
    for (const auto &[k, v] : go) {
      bool there = false;
      for (const auto &kv : to.lines) there = there || kv.first == k;
      if (!there) to.lines.push_back({k, v});
    }
    plugin = true;
  }
  if (plugin && !neuralown::writeWhole(renderPlugin(all), err)) return false;
  return moved || plugin;
}

/* whether the game being launched on monitor `screen` wants a head followed: the plugin's lines for it there say so. `app`
   "*": any page at all (the viewer, which shows the desktop, videos and games) */
inline bool wantsHead(const std::string &app, const std::string &screen = std::string(), double aspect = 0.0) {
  std::string text;
  neuralown::readFile(neuralown::configPath(), &text);
  const std::vector<neuralown::Section> all = neuralown::sections(text);
  if (app == "*") {
    for (const neuralown::Section &sec : all) {
      Settings settings;
      take(settings, sec.lines);
      if (settings.on && settings.follow == Head) return true;
    }
    return false;
  }
  Settings settings = initialFor(aspect);
  std::vector<std::string> names = {"default"};
  if (!screen.empty()) names.push_back(onMonitor("default", screen));
  if (!app.empty()) {
    names.push_back(app);
    if (!screen.empty()) names.push_back(onMonitor(app, screen));
  }
  for (const std::string &name : names)
    for (const neuralown::Section &sec : all)
      if (sec.name == name) take(settings, sec.lines);
  return settings.on && settings.follow == Head;
}

/* «Ver las zonas» is for looking, not a look: switched on any page, it holds for every page that has the foveation (the
   games' and the viewer's: desktop, videos, games in the viewer). Rodolfo: «no se ve» in the viewer, switched on a game's page */
inline bool overlayEverywhere(bool on, std::string *err = nullptr) {
  std::string text;
  neuralown::readFile(neuralown::configPath(), &text);
  std::vector<neuralown::Section> all = neuralown::sections(text);
  bool any = false;
  for (neuralown::Section &sec : all) {
    bool fov = false;
    for (const auto &kv : sec.lines) fov = fov || kv.first == "foveated";
    if (fov) putLine(sec, "foveated_overlay", on ? "1" : "0"), any = true;
  }
  return !any || neuralown::writeWhole(renderPlugin(all), err);
}

/* whether any page asks for faces: the viewer looks for them only then */
inline bool wantsFaces() {
  std::string text;
  neuralown::readFile(neuralown::configPath(), &text);
  for (const neuralown::Section &sec : neuralown::sections(text)) {
    if (neuralviewer::viewerSection(sec.name)) {
      Settings page = initialFor(aspect);
      take(page, neuralviewer::linesOf(text, sec.name));
      if (page.on && page.faces) return true;
      continue;
    }
    bool on = false, faces = false;
    for (const auto &[k, v] : sec.lines) {
      if (k == "foveated") on = v == "1";
      else if (k == "foveated_faces") faces = v == "1";
    }
    if (on && faces) return true;
  }
  return false;
}

}  // namespace neuralfovea
