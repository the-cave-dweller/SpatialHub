/* wallpaper.h — (v1.96) the desktop's wallpaper, per monitor: a video or a simple scene. Rodolfo: «que tambien se ofrezca poner videos en loop o sin
   loop de wallpaper, para que puedan poner de los sbs 3d si quieren, indicar que deben ir en la carpeta de videos y Wallpapers, pon un boton para
   bajarlos de youtube si se quiere», «que Shaderhub tambien tenga fondos de video, solo no 3d, para su pantalla», «y que haya wallpaper basicos no 3d
   tambien ahi», «que el wallpaper sea opcional», «recuerda que en shaderhub no van a ocupar sbs»: a video in 3D is of the 3D monitor, so here nothing is
   asked about it; if one by its name is put on a screen without 3D, its left image is seen.

   It is a wallpaper of Plasma (plasma/org.spatialhub.wallpaper), so the icons, the widgets and the panels stay on top of it as always. Plasma keeps
   what each of its wallpapers had, so turning ours off is giving it back the one there was. Off is how it comes.
   The part here does not touch the system (tools/prueba_wallpaper.cpp); what does, in src/linux/wallpaper.cpp */
#pragma once

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace wallpaper {

constexpr const char *kPackage = "org.spatialhub.wallpaper";
constexpr const char *kVideo = "video";
/* (2.0) Plasma's own one, in relief: only Full 3D mode gives it, so without it there is nothing of ours on the desktop */
constexpr const char *kRelief = "relief";
/* one of XScreenSaver's, with its own art and without its black: the ones that are installed. Rodolfo, of the originals: «its the one you found, the
   toast one», «Sí, los originales». They are X11 programs, which have no place on a Wayland desktop: one is run in an X server without a
   screen (Xvfb), recorded (ffmpeg) and, from then on, it is a video in a loop. `file` is its name */
constexpr const char *kSaver = "xsaver";
/* the scenes, by the name the package knows them */
inline const std::vector<std::string> &scenes() {
  static const std::vector<std::string> s = {"bubbles", "snow", "stars", "lights", "ball", "gnomes", "penguins", "rodents", "cats", "skeletons", "ships", "toast"};
  return s;
}
/* the first ones are the elegant ones, which go in sight; the rest, in a list apart («Otros»), over the wallpaper there was. Rodolfo: «añade uno de
   gnomos caminando por el escritorio, variados, y uno de naves espaciales (…) y el de pan tostado volador», «pon esos separados en el pill como others, y
   un listado», «que el pill tenga los elegantes», «si puedes quitar los fondos negros a los wallpapers viejos mejor» */
constexpr int kElegant = 5;
inline int sceneOf(const std::string &mode) {
  const auto it = std::find(scenes().begin(), scenes().end(), mode);
  return it == scenes().end() ? -1 : (int)(it - scenes().begin());
}

constexpr int kLeastOf = 20, kMostOf = 200;   /* percent */
struct Choice {
  bool on = false;
  std::string mode = "bubbles";   /* one of the scenes, or kVideo */
  std::string file;               /* the video's, its whole path */
  bool loop = true;
  int many = 100, speed = 100;    /* of a scene, in percent: how many there are, and how fast they go */
  int stereo = 0;                 /* two images side by side: 0 = by its name, 1 = no, 2 = yes */
  std::string before;             /* Plasma's wallpaper there was: what is given back */
};

/* ---- what is kept, one line per monitor (its key, pantallas::keyOf): fields between tabs ---- */
inline std::string clean(std::string s) {
  for (char &c : s)
    if (c == '\t' || c == '\n' || c == '\r') c = ' ';
  return s;
}
inline std::string lineOf(const std::string &key, const Choice &c) {
  return clean(key) + "\t" + (c.on ? "1" : "0") + "\t" + clean(c.mode) + "\t" + clean(c.file) + "\t" + (c.loop ? "1" : "0") + "\t" + std::to_string(c.stereo) + "\t" + clean(c.before) + "\t" + std::to_string(c.many) + "\t" +
         std::to_string(c.speed);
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
    auto percent = [](const std::string &s, int least) {
      const int v = std::atoi(s.c_str());
      return s.empty() || v <= 0 ? 100 : std::max(least, std::min(kMostOf, v));
    };
    if (f.size() > 8) c.many = percent(f[7], kLeastOf), c.speed = percent(f[8], kLeastOf);
    if (c.mode != kVideo && c.mode != kRelief && c.mode != kSaver && std::find(scenes().begin(), scenes().end(), c.mode) == scenes().end()) c.mode = "bubbles";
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
inline bool isStereo(const Choice &c) { return c.mode == kVideo && (c.stereo == 2 || (c.stereo == 0 && namedStereo(c.file.substr(c.file.rfind('/') + 1)))); }

/* ---- XScreenSaver ---- */
/* those that are not for this: they go out to the network, take pictures of the screen or of the folders, or are not a drawing */
inline bool saverLeftOut(const std::string &name) {
  static const char *kOut[] = {"webcollage", "sonar", "vidwhacker", "carousel", "glslideshow", "photopile", "slidescreen", "slidescreen", "decayscreen", "distort", "zoom", "twang", "rotzoomer", "spotlight",
                               "blitspin", "bumps", "flipscreen3d", "gleidescope", "jigsaw", "ripples", "tessellimage", "shadebobs", "memscroller", "glitchpeg", "filmleader", "xscreensaver-getimage", "mirrorblob",
                               "binaryring", "bsod", "ljlatest", "lockward", "testx11"};
  for (const char *k : kOut)
    if (name == k) return true;
  return name.rfind("xscreensaver", 0) == 0 || name.find('-') != std::string::npos;
}
/* its name as people know it, of its description: <screensaver name="flyingtoasters" _label="FlyingToasters"> */
inline std::string saverLabel(const std::string &xml, const std::string &name) {
  const size_t at = xml.find("<screensaver"), end = at == std::string::npos ? at : xml.find('>', at), l = at == std::string::npos ? at : xml.find("_label=\"", at);
  if (l == std::string::npos || l > end) return name;
  const size_t from = l + 8, to = xml.find('"', from);
  return to == std::string::npos ? name : xml.substr(from, to - from);
}
/* a name that can go in an order and in a file */
inline bool saverName(const std::string &n) {
  return !n.empty() && n.size() < 60 && std::all_of(n.begin(), n.end(), [](char c) { return std::isalnum((unsigned char)c) || c == '_'; });
}
constexpr int kSaverSeconds = 40, kSaverBlend = 2;   /* what is recorded, and how much of its end is blended with its beginning so that the loop is not seen */
/* what is recorded, blended into a loop: from the x11 screen to the file */
inline std::vector<std::string> saverRecordArgs(int display, const std::string &to) {
  const std::string total = std::to_string(kSaverSeconds + kSaverBlend), b = std::to_string(kSaverBlend), s = std::to_string(kSaverSeconds);
  return {"ffmpeg", "-y", "-loglevel", "error", "-f", "x11grab", "-framerate", "30", "-video_size", "1920x1080", "-draw_mouse", "0", "-i", ":" + std::to_string(display), "-t", total,
          "-filter_complex", "[0]split[a][b];[a]trim=0:" + b + ",setpts=PTS-STARTPTS[h];[b]trim=" + b + ",setpts=PTS-STARTPTS[t];[t][h]xfade=transition=fade:duration=" + b + ":offset=" +
                                 std::to_string(kSaverSeconds - kSaverBlend) + ",format=yuv420p[v]",
          "-map", "[v]", "-c:v", "libx264", "-preset", "medium", "-crf", "13", "-movflags", "+faststart", to};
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
/* the order: the picture alone, up to 4K, in the folder and with its title */
inline std::vector<std::string> downloadArgs(const std::string &link, const std::string &folder) {
  return {"yt-dlp", "--no-playlist", "--newline", "--no-mtime", "--no-overwrites", "-f", "bv*[height<=2160]/bv*/b", "-P", folder, "-o", "%(title).80B [%(id)s].%(ext)s", "--", link};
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
/* for the screen that starts at x, y: says the wallpaper there is and puts ours as `c` says. `depth`: Full 3D mode is on there, so what floats and
   the videos of two images are drawn by it, in 3D. Rodolfo: «que los fondos se alternen de 2d a 3d dependiendo de si full 3d esta activo» */
inline std::string depthScript(int x, int y, bool depth) {
  return "for (var d of desktops()) { if (d.screen < 0) continue; var g = screenGeometry(d.screen); if (g.x != " + std::to_string(x) + " || g.y != " + std::to_string(y) +
         ") continue; if (d.wallpaperPlugin == " + js(kPackage) + ") { d.currentConfigGroup = ['Wallpaper', " + js(kPackage) + ", 'General']; d.writeConfig('Depth', " +
         (depth ? "true" : "false") + "); d.reloadConfig(); } }";
}
/* what there is now on that screen (or what there was, if it is ours): the wallpaper and its picture */
inline std::string lookScript(int x, int y, const std::string &before) {
  return "for (var d of desktops()) { if (d.screen < 0) continue; var g = screenGeometry(d.screen); if (g.x != " + std::to_string(x) + " || g.y != " + std::to_string(y) +
         ") continue; var p = d.wallpaperPlugin == " + js(kPackage) + " ? " + js(before.empty() ? "org.kde.image" : before) +
         " : d.wallpaperPlugin; d.currentConfigGroup = ['Wallpaper', p, 'General']; print(p + ';' + d.readConfig('Image') + ';'); }";
}
inline std::string applyScript(int x, int y, const Choice &c, bool depth = false, const std::string &behind = std::string()) {
  const std::string at = std::to_string(x) + " || g.y != " + std::to_string(y);
  return "for (var d of desktops()) { if (d.screen < 0) continue; var g = screenGeometry(d.screen); if (g.x != " + at + ") continue; print(d.wallpaperPlugin + ';'); "
         "d.wallpaperPlugin = " + js(kPackage) + "; d.currentConfigGroup = ['Wallpaper', " + js(kPackage) + ", 'General']; "
         "d.writeConfig('Mode', " + js(c.mode == kSaver ? kVideo : c.mode) + "); d.writeConfig('File', " + js(c.mode == kVideo || c.mode == kSaver ? c.file : std::string()) +
         "); d.writeConfig('Key', " + (c.mode == kSaver ? "true" : "false") + "); "
         "d.writeConfig('Loop', " + (c.loop ? "true" : "false") + "); d.writeConfig('Stereo', " + (isStereo(c) ? "true" : "false") + "); d.writeConfig('Many', " + std::to_string(c.many) + "); d.writeConfig('Speed', " + std::to_string(c.speed) + "); d.writeConfig('Behind', " + js(behind) + "); d.writeConfig('Depth', " + (depth ? "true" : "false") + "); d.reloadConfig(); }";
}
/* the one there was, back; only if what there is now is ours */
inline std::string restoreScript(int x, int y, const std::string &before) {
  return "for (var d of desktops()) { if (d.screen < 0) continue; var g = screenGeometry(d.screen); if (g.x != " + std::to_string(x) + " || g.y != " + std::to_string(y) +
         ") continue; if (d.wallpaperPlugin == " + js(kPackage) + ") d.wallpaperPlugin = " + js(before.empty() ? "org.kde.image" : before) + "; }";
}

/* ---- what touches the system (src/linux/wallpaper.cpp) ---- */
bool possible();        /* Plasma is there to take it */
bool canPlay();         /* and what its videos need (QtMultimedia) */
bool canDownload();     /* yt-dlp is there */
Choice of(const std::string &key);
/* keeps it and, if it is on (or it was), puts it on the screen of that connector; false with why */
bool choose(const std::string &connector, const std::string &key, Choice c, std::string *err, bool depth = false);
/* (2.0) Full 3D mode came in on that screen, or left it */
void depth(const std::string &connector, bool on);
/* where the choices are kept, to notice a change */
std::string keptFile();
std::string folder();   /* the desktop's videos folder, and Wallpapers in it */
std::vector<std::string> videos();   /* the paths of those in it, by name */
bool openFolder();
std::string copied();   /* what there is in the clipboard */
bool download(const std::string &link, std::string *err);
Progress downloading();
/* ---- XScreenSaver, in this machine ---- */
struct Saver {
  std::string name, label;
  bool recorded = false;
};
std::vector<Saver> savers();   /* those that are installed; empty without it */
bool canRecord();              /* Xvfb and ffmpeg are there */
std::string recorded(const std::string &name);   /* its video, if it has been recorded */
bool record(const std::string &name, std::string *err);   /* in the background: some 45 seconds */
struct Recording {
  std::string name;   /* the one that is being recorded, or the last one */
  int percent = -1;
  bool ended = false, good = false;
};
Recording recording();
/* every screen, its own wallpaper back; before uninstalling */
void restoreAll();

}  // namespace wallpaper
