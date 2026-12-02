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

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace wallpaper {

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
};

/* ---- what is kept, one line per monitor (its key, pantallas::keyOf): fields between tabs ---- */
inline std::string clean(std::string s) {
  for (char &c : s)
    if (c == '\t' || c == '\n' || c == '\r') c = ' ';
  return s;
}
inline std::string lineOf(const std::string &key, const Choice &c) {
  return clean(key) + "\t" + (c.on ? "1" : "0") + "\t" + clean(c.mode) + "\t" + clean(c.file) + "\t" + (c.loop ? "1" : "0") + "\t" + std::to_string(c.stereo) + "\t" + clean(c.before);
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
inline bool isStereo(const Choice &c) { return c.mode == kVideo && (c.stereo == 2 || (c.stereo == 0 && namedStereo(c.file.substr(c.file.rfind('/') + 1)))); }

/* ---- XScreenSaver, for the screen savers ---- they are X11 programs, which have no place on a Wayland desktop: one is run in an X server without a
   screen (Xvfb), recorded (ffmpeg) and, from then on, it is a video in a loop. Rodolfo, of the originals: «its the one you found, the toast one», «Sí, los
   originales» */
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

/* ---- (2.0) XScreenSaver, downloaded and removed from the panel with the distribution's packages. Rodolfo: «recuerda igual ofrecer descargar y
   quitar xscreensaver y los extras», «asegurate de solo descargar lo que necesites y que el xscreensaver real no arruine o rompa nada», «que
   solo sirva para meter los fondos como me habias mostrado esquivando ventanas». Its programs with their extras (Debian, Fedora and openSUSE
   split them; Debian's daemon is not one of them), and Xvfb and ffmpeg to record them: only what is missing, without what is only recommended.
   They are only run in an X server of their own to be recorded; its own screen saver is not started, and its entries in the menu and at login
   are hidden for this user (xHideIn). Removing takes away the recordings, those entries and only the packages that SpatialHub put ---- */
inline std::vector<std::string> xPackages(const std::string &manager) {
  if (manager == "pacman") return {"xscreensaver", "xorg-server-xvfb", "ffmpeg"};
  if (manager == "apt") return {"xscreensaver-data", "xscreensaver-data-extra", "xscreensaver-gl", "xscreensaver-gl-extra", "xvfb", "ffmpeg"};
  if (manager == "dnf") return {"xscreensaver-extras", "xscreensaver-gl-extras", "xorg-x11-server-Xvfb", "ffmpeg"};
  if (manager == "zypper") return {"xscreensaver", "xscreensaver-data", "xscreensaver-data-extra", "xorg-x11-server-Xvfb", "ffmpeg-7"};
  return {};   /* an unknown manager, or a system that cannot be written (Bazzite, SteamOS) */
}
/* the order that puts them (`put`) or takes them away, as root through pkexec, which asks for the password in a window */
inline std::vector<std::string> xPackageOrder(const std::string &manager, bool put, const std::vector<std::string> &pkgs) {
  std::vector<std::string> o;
  if (manager == "pacman") o = put ? std::vector<std::string>{"pkexec", "pacman", "-S", "--needed", "--noconfirm"} : std::vector<std::string>{"pkexec", "pacman", "-Rs", "--noconfirm"};
  else if (manager == "apt") o = put ? std::vector<std::string>{"pkexec", "apt-get", "install", "-y", "--no-install-recommends"} : std::vector<std::string>{"pkexec", "apt-get", "remove", "-y"};
  else if (manager == "dnf") o = put ? std::vector<std::string>{"pkexec", "dnf", "install", "-y", "--skip-unavailable", "--setopt=install_weak_deps=False"} : std::vector<std::string>{"pkexec", "dnf", "remove", "-y"};
  else if (manager == "zypper") o = put ? std::vector<std::string>{"pkexec", "zypper", "--non-interactive", "install", "--no-recommends"} : std::vector<std::string>{"pkexec", "zypper", "--non-interactive", "remove", "--clean-deps"};
  else return {};
  o.insert(o.end(), pkgs.begin(), pkgs.end());
  return o;
}
/* XScreenSaver's own entries (`xscreensaver*.desktop`) of the folder `from` (the system's menu, or what starts at login), hidden in `to` (the
   user's): a file of the same name with Hidden=true, which the desktop takes instead. One the user already has there is not touched. It gives
   back the files it wrote, to take them away when removing */
inline const char *kXHidden = "[Desktop Entry]\nType=Application\nName=XScreenSaver\nHidden=true\nNoDisplay=true\n"
                              "# SpatialHub: XScreenSaver is only used to record its screen savers; `odysseyvk xscreensaver remove` takes this away\n";
inline std::vector<std::string> xHideIn(const std::string &from, const std::string &to) {
  namespace fs = std::filesystem;
  std::vector<std::string> wrote;
  std::error_code ec;
  for (auto it = fs::directory_iterator(from, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
    const std::string n = it->path().filename().string();
    if (n.rfind("xscreensaver", 0) != 0 || it->path().extension() != ".desktop") continue;
    const fs::path mine = fs::path(to) / n;
    if (fs::exists(mine, ec)) continue;
    fs::create_directories(to, ec);
    std::ofstream f(mine);
    if (f << kXHidden) wrote.push_back(mine.string());
  }
  std::sort(wrote.begin(), wrote.end());
  return wrote;
}
/* what is being done, in its file: «install PID SECONDS» or «remove PID SECONDS», and «done» or «failed» at its end */
struct XJob {
  std::string what;
  long pid = 0;
  bool ended = false, good = false;
};
inline XJob parseXJob(const std::string &text) {
  XJob j;
  size_t at = 0;
  std::vector<std::string> w;
  while (at < text.size()) {
    while (at < text.size() && std::isspace((unsigned char)text[at])) at++;
    const size_t from = at;
    while (at < text.size() && !std::isspace((unsigned char)text[at])) at++;
    if (at > from) w.push_back(text.substr(from, at - from));
  }
  if (w.size() < 2 || (w[0] != "install" && w[0] != "remove")) return {};
  j.what = w[0], j.pid = std::atol(w[1].c_str());
  if (w.size() > 3) j.ended = true, j.good = w[3] == "done";
  return j;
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
/* for the screen that starts at x, y: says the wallpaper there is and puts ours as `c` says. `depth`: Full 3D mode is on there, so the videos of two
   images are drawn by it, in 3D. Rodolfo: «que los fondos se alternen de 2d a 3d dependiendo de si full 3d esta activo» */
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
inline std::string applyScript(int x, int y, const Choice &c, bool depth = false) {
  const std::string at = std::to_string(x) + " || g.y != " + std::to_string(y);
  return "for (var d of desktops()) { if (d.screen < 0) continue; var g = screenGeometry(d.screen); if (g.x != " + at + ") continue; print(d.wallpaperPlugin + ';'); "
         "d.wallpaperPlugin = " + js(kPackage) + "; d.currentConfigGroup = ['Wallpaper', " + js(kPackage) + ", 'General']; d.writeConfig('File', " + js(c.file) + "); "
         "d.writeConfig('Loop', " + (c.loop ? "true" : "false") + "); d.writeConfig('Stereo', " + (isStereo(c) ? "true" : "false") + "); d.writeConfig('Depth', " + (depth ? "true" : "false") + "); d.reloadConfig(); }";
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
/* the picture of the system's wallpaper there, for the screen savers that go over it; empty if it has none */
std::string systemPicture(const std::string &connector, const std::string &key);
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
/* (2.0) XScreenSaver from the panel: this system's package manager ("pacman", "apt", "dnf", "zypper"; empty if unknown or read-only) */
std::string packageManager();
XJob xJob();                        /* the last install or remove; one whose process died without its end is a failure */
std::vector<std::string> xOurs();   /* the packages SpatialHub put */
std::vector<std::string> xMissing();   /* of xPackages, those its repositories have and are not installed: what installing puts */
int xRecordings();                  /* how many are recorded */
bool xLaunch(const std::string &what, std::string *err);   /* `odysseyvk xscreensaver WHAT`, apart: the panel does not wait */
/* `odysseyvk xscreensaver install|remove`: they wait for pkexec; what happened in `said` */
bool xInstall(std::string *said);
bool xRemove(std::string *said);
/* every screen, its own wallpaper back; before uninstalling */
void restoreAll();
/* (1.98) «Fondos y salvapantallas» turned off: Plasma's own on each screen, keeping what was chosen; on again, what was chosen */
void showAll(bool on);

}  // namespace wallpaper
