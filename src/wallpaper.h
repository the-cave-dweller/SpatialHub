/* wallpaper.h — (v1.96) the desktop's wallpaper, per monitor: the system's, or a video. Rodolfo: «que tambien se ofrezca poner videos en loop o sin
   loop de wallpaper, para que puedan poner de los sbs 3d si quieren, indicar que deben ir en la carpeta de videos y Wallpapers, pon un boton para
   bajarlos de youtube si se quiere», «que Shaderhub tambien tenga fondos de video, solo no 3d, para su pantalla», «o pon fondo de pantalla del sistema
   para respettarlo», «como opcion», «bubbles and moving elements are not wallpapers, they are and must always be screensaver» (screensavers.h); «recuerda
   que en shaderhub no van a ocupar sbs»: a video in 3D is of the 3D monitor, so here nothing is asked about it; if one by its name is put on a screen
   without 3D, its left image is seen.

   It is a wallpaper of Plasma (plasma/org.spatialhub.wallpaper), so the icons, the widgets and the panels stay on top of it as always. Plasma keeps
   what each of its wallpapers had, so turning ours off is giving it back the one there was. Off, the system's, is how it comes.
   The part here does not touch the system (tools/prueba_wallpaper.cpp); what does, in src/linux/wallpaper.cpp */
#pragma once

#include "media_volume.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace pantallas { struct Pantalla; }
struct sd_bus;

namespace wallpaper {

// Owning this session-bus name suspends animated backgrounds across all outputs.
inline constexpr char kGameActivity[] = "org.spatialhub.GameActive";
// A video wallpaper belongs to Full 3D. Only foreground viewers and visible
// games own the display budget. A viewer may return to Full 3D with the same PID.
inline constexpr bool pauseBackgrounds(bool visibleGame, bool viewerRunning, bool full3d, bool forcedDesktop) {
  return visibleGame || (viewerRunning && !full3d && !forcedDesktop);
}
inline std::string saverActivityName(const std::string &connector) {
  if (connector.empty()) return {};
  constexpr char hex[] = "0123456789abcdef";
  std::string name = "org.spatialhub.ScreenSaver.o";
  for (unsigned char byte : connector) {
    name += hex[byte >> 4];
    name += hex[byte & 15];
  }
  return name;
}

class Activity {
public:
  explicit Activity(const std::string &name = kGameActivity) : name_(name) {}
  Activity(const Activity &) = delete;
  Activity &operator=(const Activity &) = delete;
  ~Activity();
  void set(bool playing);

private:
  std::string name_;
  sd_bus *bus_ = nullptr;
};

constexpr const char *kPackage = "org.spatialhub.wallpaper";
constexpr const char *kVideo = "video";
/* (2.0) Plasma's own one, in relief: only Full 3D mode gives it, so without it there is nothing of ours on the desktop */
constexpr const char *kRelief = "relief";
struct Choice {
  bool on = false;                /* off = the system's */
  std::string mode = kVideo;      /* or kRelief */
  std::string file;               /* the video's, its whole path */
  bool loop = true;
  int stereo = 0;                 /* two images side by side: 0 = by its name, 1 = no, 2 = yes */
  std::string before;             /* Plasma's wallpaper there was: what is given back */
  bool sound = false;
  int volume = media_volume::initial;
};

/* ---- (2.6.27) Fondos' «Qué se ve», in the order its options are shown. Rodolfo: «El de pantalla» on the left, «En relieve» in the middle and
   «Un vídeo» on the right. What is kept is `on` and `mode`, never an option's place, so a file written by any version reads the same ---- */
enum What { kWhatScreen, kWhatRelief, kWhatVideo, kWhats };
inline int whatOf(const Choice &c) { return !c.on ? kWhatScreen : c.mode == kRelief ? kWhatRelief : kWhatVideo; }
/* the option picked, into what is kept; which video it is stays the caller's business. False if it is not one of the options */
inline bool pickWhat(Choice &c, int what) {
  if (what < 0 || what >= kWhats) return false;
  if (what == kWhatRelief) c.mode = kRelief;
  else if (what == kWhatVideo) c.mode = kVideo;
  c.on = what != kWhatScreen;
  return true;
}
/* a video is what the desktop has: the one a screen saver means by «the wallpaper» */
inline bool videoOn(const Choice &c) { return c.on && c.mode == kVideo && !c.file.empty(); }

/* ---- what is kept, one line per monitor (its key, pantallas::keyOf): fields between tabs ---- */
inline std::string clean(std::string s) {
  for (char &c : s)
    if (c == '\t' || c == '\n' || c == '\r') c = ' ';
  return s;
}
inline std::string lineOf(const std::string &key, const Choice &c) {
  return clean(key) + "\t" + (c.on ? "1" : "0") + "\t" + clean(c.mode) + "\t" + clean(c.file) + "\t" + (c.loop ? "1" : "0") + "\t" + std::to_string(c.stereo) + "\t" + clean(c.before) +
         "\t" + (c.sound ? "1" : "0") + "\t" + std::to_string(std::clamp(c.volume, 0, 100));
}
inline std::map<std::string, Choice> parse(const std::string &text) {
  std::map<std::string, Choice> out;
  size_t from = 0;
  while (from < text.size()) {
    const size_t end = std::min(text.find('\n', from), text.size());
    std::vector<std::string> f(1);
    for (size_t i = from; i < end; i++) {
      if (text[i] == '\t') f.emplace_back();
      else f.back().push_back(text[i]);
    }
    from = end + 1;
    if (f.size() < 7 || f[0].empty()) continue;
    Choice c;
    c.on = f[1] == "1", c.mode = f[2], c.file = f[3], c.loop = f[4] != "0", c.before = f[6];
    c.stereo = f[5] == "1" ? 1 : f[5] == "2" ? 2 : 0;
    if (f.size() > 7) c.sound = f[7] == "1";
    if (f.size() > 8) c.volume = media_volume::parse(f[8]);
    if (c.mode != kVideo && c.mode != kRelief) c.mode = kVideo, c.on = false;
    out[f[0]] = c;
  }
  return out;
}

/* ---- the videos ---- */
inline std::string lower(std::string s) {
  for (char &c : s) c = (char)std::tolower((unsigned char)c);
  return s;
}
inline bool isVideo(const std::string &name) {
  static const char *kThose[] = {".mp4", ".mkv", ".webm", ".mov", ".m4v", ".avi", ".ogv"};
  const std::string n = lower(name);
  for (const char *k : kThose) {
    const std::string e = k;
    if (n.size() > e.size() && n.compare(n.size() - e.size(), e.size(), e) == 0 && n[0] != '.') return true;
  }
  return false;
}
/* two images side by side, by what its name says: the word on its own, not inside another one */
inline bool namedStereo(const std::string &name) {
  std::string n = " " + lower(name) + " ";
  for (char &c : n)
    if (!std::isalnum((unsigned char)c) && (unsigned char)c < 128) c = ' ';
  std::string one;   /* with a single space between words */
  for (char c : n)
    if (c != ' ' || one.empty() || one.back() != ' ') one.push_back(c);
  for (const char *k : {" sbs ", " hsbs ", " fsbs ", " h sbs ", " f sbs ", " 3dsbs ", " sbs3d ", " side by side ", " lado a lado ", " 3dh "})
    if (one.find(k) != std::string::npos) return true;
  return false;
}
/* (2.6.17) what a video is called in the lists: its file's name without the extension, and without the « [id]» that yt-dlp leaves at the end
   of the ones it downloads (downloadArgs: eleven letters, digits, hyphens or underscores between brackets) */
inline std::string title(const std::string &path) {
  const std::string file = path.substr(path.rfind('/') + 1);
  std::string t = file;
  if (const size_t dot = t.rfind('.'); dot != std::string::npos && dot > 0) t.resize(dot);
  if (t.size() > 14 && t.back() == ']' && t[t.size() - 13] == '[' && t[t.size() - 14] == ' ') {
    bool id = true;
    for (size_t i = t.size() - 12; i + 1 < t.size(); i++) id = id && (std::isalnum((unsigned char)t[i]) || t[i] == '-' || t[i] == '_');
    if (id) t.resize(t.size() - 14);
  }
  while (!t.empty() && t.back() == ' ') t.pop_back();
  return t.empty() ? file : t;
}
inline bool isStereo(const Choice &c) { return c.mode == kVideo && (c.stereo == 2 || (c.stereo == 0 && namedStereo(c.file.substr(c.file.rfind('/') + 1)))); }
/* (2.6.17) a file played on its own (a screen saver's): two images by its name */
inline bool fileStereo(const std::string &file) {
  Choice c;
  c.mode = kVideo, c.file = file;
  return isStereo(c);
}

/* ---- YouTube ---- */
/* the link, clean, if it is one of a YouTube video; empty if not. What it carries besides the video (a list, the second) is left out */
inline std::string youtube(std::string t) {
  while (!t.empty() && std::isspace((unsigned char)t.back())) t.pop_back();
  size_t from = 0;
  while (from < t.size() && std::isspace((unsigned char)t[from])) from++;
  t = t.substr(from);
  std::string rest;
  for (const char *p : {"https://", "http://"})
    if (t.rfind(p, 0) == 0) rest = t.substr(std::string(p).size());
  if (rest.empty()) return {};
  for (const char *p : {"www.", "m.", "music."})
    if (rest.rfind(p, 0) == 0) rest = rest.substr(std::string(p).size());
  std::string id;
  auto after = [&](const std::string &p) {
    if (rest.rfind(p, 0) != 0 || !id.empty()) return;
    for (size_t i = p.size(); i < rest.size() && (std::isalnum((unsigned char)rest[i]) || rest[i] == '-' || rest[i] == '_'); i++) id += rest[i];
  };
  after("youtu.be/"), after("youtube.com/shorts/"), after("youtube.com/live/"), after("youtube.com/embed/");
  if (id.empty() && rest.rfind("youtube.com/watch?", 0) == 0)
    for (const char *p : {"?v=", "&v="})
      if (const size_t at = rest.find(p); at != std::string::npos && id.empty())
        for (size_t i = at + 3; i < rest.size() && (std::isalnum((unsigned char)rest[i]) || rest[i] == '-' || rest[i] == '_'); i++) id += rest[i];
  return id.size() == 11 ? "https://www.youtube.com/watch?v=" + id : std::string();
}
// Keep the soundtrack when available so it can be enabled after downloading.
inline std::vector<std::string> downloadArgs(const std::string &link, const std::string &folder, bool canMerge = true) {
  const std::string format = canMerge ? "bv*[height<=2160]+ba/b[height<=2160]/bv[height<=2160]/b" : "b[height<=2160]/b/bv[height<=2160]";
  return {"yt-dlp", "--no-playlist", "--newline", "--no-mtime", "--no-overwrites", "-f", format, "-P", folder, "-o", "%(title).80B [%(id)s].%(ext)s", "--", link};
}
/* how far it is, by what yt-dlp says: 0..100, or -1; and whether it ended («done 0», which is added after it) */
struct Progress {
  int percent = -1;
  bool ended = false, good = false;
};
inline Progress progress(const std::string &log) {
  Progress p;
  size_t from = 0;
  while (from < log.size()) {
    const size_t end = std::min(log.find('\n', from), log.size());
    const std::string l = log.substr(from, end - from);
    from = end + 1;
    if (l.rfind("[download]", 0) == 0) {
      size_t i = 10;
      while (i < l.size() && l[i] == ' ') i++;
      int v = 0;
      bool digits = false;
      for (; i < l.size() && std::isdigit((unsigned char)l[i]); i++) v = v * 10 + (l[i] - '0'), digits = true;
      if (digits && l.find('%') != std::string::npos) p.percent = std::min(100, v);
    } else if (l.rfind("done ", 0) == 0) {
      p.ended = true, p.good = l == "done 0";
    }
  }
  return p;
}

/* ---- Plasma's script ---- */
inline std::string js(const std::string &s) {
  std::string o = "'";
  for (char c : s) {
    if (c == '\\' || c == '\'') o += '\\';
    if (c == '\n' || c == '\r') continue;
    o += c;
  }
  return o + "'";
}
// Record the active viewer and SBS handoff independently, even while the plugin is disabled.
inline std::string depthScript(int x, int y, bool full3d, bool hasStereoDecoder = true) {
  return "for (var d of desktops()) { if (d.screen < 0) continue; var g = screenGeometry(d.screen); if (g.x != " + std::to_string(x) + " || g.y != " + std::to_string(y) +
         ") continue; d.currentConfigGroup = ['Wallpaper', " + js(kPackage) + ", 'General']; d.writeConfig('Full3D', " +
         (full3d ? "true" : "false") + "); d.writeConfig('Depth', " + (full3d && hasStereoDecoder ? "true" : "false") +
         "); if (d.wallpaperPlugin == " + js(kPackage) + ") d.reloadConfig(); }";
}
/* what there is now on that screen (or what there was, if it is ours): the wallpaper and its picture */
inline std::string lookScript(int x, int y, const std::string &before) {
  return "for (var d of desktops()) { if (d.screen < 0) continue; var g = screenGeometry(d.screen); if (g.x != " + std::to_string(x) + " || g.y != " + std::to_string(y) +
         ") continue; var p = d.wallpaperPlugin == " + js(kPackage) + " ? " + js(before.empty() ? "org.kde.image" : before) +
         " : d.wallpaperPlugin; d.currentConfigGroup = ['Wallpaper', p, 'General']; print(p + ';' + d.readConfig('Image') + ';'); }";
}
inline std::string writeAudio(const Choice &c) {
  return std::string("d.writeConfig('Sound', ") + (c.sound ? "true" : "false") + "); d.writeConfig('Volume', " +
         std::to_string(std::clamp(c.volume, 0, 100)) + "); ";
}
inline std::string audioScript(int x, int y, const Choice &c) {
  return "for (var d of desktops()) { if (d.screen < 0) continue; var g = screenGeometry(d.screen); if (g.x != " +
         std::to_string(x) + " || g.y != " + std::to_string(y) + ") continue; d.currentConfigGroup = ['Wallpaper', " + js(kPackage) +
         ", 'General']; " + writeAudio(c) + "if (d.wallpaperPlugin == " + js(kPackage) + ") d.reloadConfig(); }";
}
inline std::string applyScript(int x, int y, const Choice &c) {
  const std::string at = std::to_string(x) + " || g.y != " + std::to_string(y);
  return "for (var d of desktops()) { if (d.screen < 0) continue; var g = screenGeometry(d.screen); if (g.x != " + at + ") continue; print(d.wallpaperPlugin + ';'); "
         "if (d.wallpaperPlugin != " + js(kPackage) + ") d.wallpaperPlugin = " + js(kPackage) + "; d.currentConfigGroup = ['Wallpaper', " + js(kPackage) + ", 'General']; d.writeConfig('File', " + js(c.file) + "); "
         "d.writeConfig('Loop', " + (c.loop ? "true" : "false") + "); d.writeConfig('Stereo', " + (isStereo(c) ? "true" : "false") +
         "); " + writeAudio(c) + "d.reloadConfig(); }";
}
/* the one there was, back; only if what there is now is ours */
inline std::string restoreScript(int x, int y, const std::string &before) {
  return "for (var d of desktops()) { if (d.screen < 0) continue; var g = screenGeometry(d.screen); if (g.x != " + std::to_string(x) + " || g.y != " + std::to_string(y) +
         ") continue; if (d.wallpaperPlugin == " + js(kPackage) + ") d.wallpaperPlugin = " + js(before.empty() ? "org.kde.image" : before) + "; }";
}

/* ---- what touches the system (src/linux/wallpaper.cpp) ---- */
bool possible();        /* Plasma is there to take it */
void refreshInstalledPackage();
bool canPlay();         /* and what its videos need (QtMultimedia) */
bool canDownload();     /* yt-dlp is there */
struct DisplayKeys {
  std::string exact;
  std::string alias;
};
/* Resolve the keys from the caller's display inventory. */
DisplayKeys keysFor(const std::string &connector, const std::vector<pantallas::Pantalla> &displays);
// Keep the keys up to date for a running viewer or screen saver without scanning DRM in its render loop.
class DisplayWatch {
public:
  explicit DisplayWatch(const std::string &connector, const std::string &drmRoot = "/sys/class/drm");
  ~DisplayWatch();
  bool update(DisplayKeys &keys) const;

private:
  struct Impl;
  std::unique_ptr<Impl> impl;
};
Choice of(const std::string &key);
/* An explicit off choice wins across the two IDs. Otherwise prefer the current ID. */
Choice of(const DisplayKeys &keys);
/* keeps it and, if it is on (or it was), puts it on the screen of that connector; false with why */
bool choose(const std::string &connector, const DisplayKeys &keys, Choice c, std::string *err);
/* (2.0) Full 3D mode came in on that screen, or left it. `hasStereoDecoder`: the viewer can play two-image videos itself
   (WallVideo::available(), libmpv loaded on demand since 2.8.5); without it the wallpaper keeps playing them flat. */
void depth(const std::string &connector, bool on, bool hasStereoDecoder = false);
/* where the choices are kept, to notice a change */
std::string keptFile();
std::string folder();   /* the desktop's videos folder, and Wallpapers in it */
std::vector<std::string> videos();   /* the paths of those in it, by name */
bool openFolder();
std::string copied();   /* what there is in the clipboard */
bool download(const std::string &link, std::string *err);
Progress downloading();
/* the picture of the system's wallpaper there, for the screen savers that go over it; empty if it has none */
std::string systemPicture(const std::string &connector, const DisplayKeys &keys);
/* (2.2) Rodolfo: «remove xscreensavers downloader». What 2.0 and 2.1 left of it for this user, taken away once: its recordings and its
   entries hidden in the menu and at login. The packages it put stay: they are the system's (pacman -R xscreensaver, or the distribution's) */
void forgetXScreenSaver();
/* every screen, its own wallpaper back; before uninstalling */
void restoreAll();
/* (1.98) «Fondos y salvapantallas» turned off: Plasma's own on each screen, keeping what was chosen; on again, what was chosen */
void showAll(bool on);

}  // namespace wallpaper
