/* screensavers.h — (2.0) the screen savers, per monitor: what moves on the desktop after some minutes without using the computer. Rodolfo: «oh, its
   screensaver, my bad, change to that», «for the folder, also set a timer to start it», «bubbles and moving elements are not wallpapers, they are and must
   always be screensaver», «is a user places a video as wallpaper, they can set a screensaver separately or have the video cover the screen as
   screensaver». The same one is in 3D with Full 3D mode on, and flat without it.
   Their drawings are in screensavers/NAME.frag, compiled. «no descargues directamente todos los fondos al usuario, dales download y remove button, que se
   descarguen de git», «solo dale los basicos al usuario, los elegantes»: the elegant ones go inside the program; the others are downloaded.
   The part here does not touch the system (tools/prueba_screensavers.cpp); what does, in src/linux/screensavers.cpp */
#pragma once

#include "media_volume.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace screensavers {

/* the interface between the downloaded drawings and this program: what head.glsl gives them and what the program packs for them (penguins.h's
   codes). It is the folder they are in, here and on GitHub, and the first line of its index. (2.6.29) 2: 2.6.27 put the size of the skeletons
   that peek in their codes and took edgePeek out of skeletons.frag, but kept 1, and an older skeletons.spv with the new program drew a giant
   skeleton at the bottom of the screen. Those still in an older folder are not used (stale); they are brought again (keepUpToDate) */
constexpr int kAbi = 2;

struct One {
  const char *id;
  bool elegant;   /* it goes inside the program */
  bool covers;    /* it has a ground of its own that covers the screen («El suyo»); the others are drawn only over what is behind */
  int folk;       /* what the program moves for it: 0 nothing, 1 penguins, 2 rodents, 3 kittens, 4 only the ones that peek (penguins.h), 5 pipes (pipes.h), 6 toasters,
                     which are solids (toasters.h): they have a second file; 7 (2.2) other solids that fly, each with its style (solids.h) */
};
inline const std::vector<One> &all() {
  static const std::vector<One> v = {{"bubbles", true, true, 0}, {"snow", true, true, 0}, {"stars", true, true, 0}, {"lights", true, true, 0}, {"ball", true, true, 0},
                                     {"pipes", false, true, 5}, {"toast", false, false, 6}, {"retro", false, false, 0}, {"ships", false, true, 0}, {"gnomes", false, false, 0}, {"penguins", false, false, 1},
                                     {"rodents", false, false, 2}, {"cats", false, false, 3}, {"skeletons", false, false, 4},
                                     /* (2.2) after XScreenSaver's that look well in 3D: our own solids (solids.h) */
                                     {"gears", false, false, 7}, {"superquadrics", false, false, 7}, {"polyhedra", false, false, 7}, {"spikyballs", false, false, 7},
                                     {"knots", false, false, 7}};
  return v;
}
inline const One *find(const std::string &id);
/* solids: they have a second file (.mesh), and «Tus ventanas» get out of their way (dodge.h) */
inline bool isSolid(int folk) { return folk == 6 || folk == 7; }
inline const One *find(const std::string &id) {
  for (const One &o : all())
    if (id == o.id) return &o;
  return nullptr;
}
/* (2.2) what it takes to download, in KB (its drawing and its solids); 0 if it is not known */
inline int kbOf(const std::string &id) {
  static const std::map<std::string, int> k = {
#include "screensavers_size.inc"
  };
  const auto it = k.find(id);
  return it == k.end() ? 0 : it->second;
}
inline int elegant() { return (int)std::count_if(all().begin(), all().end(), [](const One &o) { return o.elegant; }); }
inline int folkOf(const std::string &id) {
  const One *o = find(id);
  return o ? o->folk : 0;
}

/* what is not one of them: the video the wallpaper has, a video of the folder, and one of XScreenSaver's, recorded */
constexpr const char *kWallpaper = "wallpaper", *kVideo = "video", *kX = "xsaver";   /* kX: (2.2) only the drawing that plays a video */
/* what is behind */
enum Behind { kAuto, kWindows, kOwn, kSystem, kBlack, kBehinds };

constexpr int kLeast = 20, kMost = 200;   /* percent */
inline const std::vector<int> &minutes() {
  static const std::vector<int> v = {1, 2, 5, 10, 15, 30, 60};
  return v;
}
struct Choice {
  bool on = false;
  int after = 5;                  /* minutes without using the computer */
  std::string mode = "bubbles";
  std::string file;               /* the video's, its whole path; or the name of XScreenSaver's */
  bool loop = true;
  int many = 100, speed = 100;    /* percent: how many there are, and how fast they go */
  int behind = kAuto;
  std::map<std::string, int> behinds;   /* (2.2) what was chosen by hand behind each scene (and kX): changing scene and coming back keeps it */
  std::set<std::string> around;         /* (2.2) the solid scenes whose solids go around «Tus ventanas», which stay; the rest, the windows get out of the way */
  bool sound = false;
  int volume = media_volume::initial;
};
inline bool isVideo(const Choice &c) { return c.mode == kVideo || c.mode == kWallpaper; }
/* what is behind it, out of what was chosen. The pipes need the place of the picture for themselves. (2.2) Unless one was chosen, your windows, for
   every one of them (Rodolfo: «make your window toggle the default for any screensaver unless changed»); before, those with a ground of their own
   covered the screen with it */
inline int behindOf(const Choice &c) {
  const One *o = find(c.mode);
  if (c.behind > kAuto && c.behind < kBehinds) return c.behind == kSystem && o && o->folk == 5 ? (int)kOwn : c.behind;
  return kWindows;
}
/* (2.2) with «Tus ventanas» behind, they stay where they are and what is drawn goes around them. The pipes, always: they are on the screen all
   the time, and something was in front of a big window 100 % of the time (measured), so the windows could not get out of their way. The
   solids, if chosen; if not, the windows get out of their way (dodge.h). Rodolfo: «que rodeen las ventanas, si se puede añadir esa opcion en las
   tostadoras tambien mejor, pero deja en esa esquivar, me gusta» */
inline bool goesAround(const Choice &c) {
  const int f = folkOf(c.mode);
  return f == 5 || (isSolid(f) && c.around.count(c.mode));
}
/* (2.2) the one chosen by hand for that scene before, or kAuto */
inline int behindKept(const Choice &c, const std::string &mode) {
  const auto it = c.behinds.find(mode);
  return it == c.behinds.end() ? (int)kAuto : it->second;
}

/* ---- what is kept, one line per monitor (its key, pantallas::keyOf): fields between tabs ---- */
inline std::string clean(std::string s) {
  for (char &c : s)
    if (c == '\t' || c == '\n' || c == '\r') c = ' ';
  return s;
}
/* (2.2) «bubbles=2,xsaver=4»: the tenth field; a version before 2.2 reads the first nine and leaves it */
inline std::string behindsText(const std::map<std::string, int> &m) {
  std::string t;
  for (const auto &[id, b] : m) t += (t.empty() ? "" : ",") + clean(id) + "=" + std::to_string(b);
  return t;
}
inline std::map<std::string, int> behindsOf(const std::string &t) {
  std::map<std::string, int> m;
  size_t from = 0;
  while (from < t.size()) {
    const size_t end = std::min(t.find(',', from), t.size()), eq = t.find('=', from);
    if (eq < end) {
      const std::string id = t.substr(from, eq - from);
      const int b = std::atoi(t.c_str() + eq + 1);
      if (find(id) && b > kAuto && b < kBehinds) m[id] = b;
    }
    from = end + 1;
  }
  return m;
}
/* (2.2) «toast,gears»: the eleventh field */
inline std::string aroundText(const std::set<std::string> &a) {
  std::string t;
  for (const std::string &id : a) t += (t.empty() ? "" : ",") + clean(id);
  return t;
}
inline std::set<std::string> aroundOf(const std::string &t) {
  std::set<std::string> a;
  size_t from = 0;
  while (from < t.size()) {
    const size_t end = std::min(t.find(',', from), t.size());
    const std::string id = t.substr(from, end - from);
    if (isSolid(folkOf(id))) a.insert(id);
    from = end + 1;
  }
  return a;
}
inline std::string lineOf(const std::string &key, const Choice &c) {
  return clean(key) + "\t" + (c.on ? "1" : "0") + "\t" + std::to_string(c.after) + "\t" + clean(c.mode) + "\t" + clean(c.file) + "\t" + (c.loop ? "1" : "0") + "\t" + std::to_string(c.many) + "\t" +
         std::to_string(c.speed) + "\t" + std::to_string(c.behind) + "\t" + behindsText(c.behinds) + "\t" + aroundText(c.around) +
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
    if (f.size() < 9 || f[0].empty()) continue;
    auto number = [](const std::string &s, int least, int most, int otherwise) {
      const int v = std::atoi(s.c_str());
      return s.empty() || v <= 0 ? otherwise : std::max(least, std::min(most, v));
    };
    Choice c;
    c.on = f[1] == "1", c.after = number(f[2], 1, 240, 5), c.mode = f[3], c.file = f[4], c.loop = f[5] != "0";
    c.many = number(f[6], kLeast, kMost, 100), c.speed = number(f[7], kLeast, kMost, 100);
    c.behind = std::max(0, std::min((int)kBehinds - 1, std::atoi(f[8].c_str())));
    if (f.size() > 9) c.behinds = behindsOf(f[9]);
    if (f.size() > 10) c.around = aroundOf(f[10]);
    if (f.size() > 11) c.sound = f[11] == "1";
    if (f.size() > 12) c.volume = media_volume::parse(f[12]);
    if (!find(c.mode) && c.mode != kVideo && c.mode != kWallpaper) c.mode = "bubbles";   /* (2.2) XScreenSaver's recorded originals are gone */
    out[f[0]] = c;
  }
  return out;
}

/* ---- when it comes out ---- */
struct Now {
  double idle = 0;         /* seconds without using the computer */
  bool session = false;    /* there is a 3D of a game or of a video */
  bool fullScreen = false; /* something is at full screen on that monitor */
};
inline bool starts(const Choice &c, const Now &n) { return c.on && n.idle >= 60.0 * c.after && !n.session && !n.fullScreen; }

/* ---- the downloaded ones ---- */
/* screensavers/2/index: `interface 2` (kAbi), and then each one's name, its bytes and its SHA-256 (and what it was compiled from) */
struct Entry {
  std::string name, sha;
  size_t bytes = 0;
};
inline std::vector<Entry> readIndex(const std::string &text) {
  std::vector<Entry> out;
  size_t from = 0;
  while (from < text.size()) {
    const size_t end = std::min(text.find('\n', from), text.size());
    std::vector<std::string> f;
    for (size_t i = from; i < end;) {
      while (i < end && text[i] == ' ') i++;
      size_t j = i;
      while (j < end && text[j] != ' ') j++;
      if (j > i) f.push_back(text.substr(i, j - i));
      i = j;
    }
    from = end + 1;
    if (f.size() < 3 || f[2].size() != 64 || !std::all_of(f[2].begin(), f[2].end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); })) continue;
    Entry e;
    e.name = f[0], e.bytes = (size_t)std::strtoul(f[1].c_str(), nullptr, 10), e.sha = f[2];
    const std::string id = e.name.size() > 5 && e.name.compare(e.name.size() - 5, 5, ".mesh") == 0 ? e.name.substr(0, e.name.size() - 5) : e.name;   /* «toast.mesh», its solids */
    if (find(id) && e.bytes > 0 && e.bytes <= 8000000) out.push_back(e);   /* (2.4) as curl takes them: a .mesh can reach some 7.8 MB (meshes.h); 512 KiB left out the knots */
  }
  return out;
}
/* (2.2) the downloaded ones that GitHub has changed since, so that the panel offers to update each one: by its list (`list`) and what each
   file here is (`shaHere`: its SHA-256, empty if it is not here). Rodolfo: «que el programa detecte cambios en los wallpapers para ofrecer
   actualizar cada uno asi solo subimos opciones al git y los editamos» */
inline std::set<std::string> changedOf(const std::vector<Entry> &list, const std::function<std::string(const std::string &)> &shaHere) {
  std::set<std::string> out;
  for (const Entry &e : list) {
    const bool mesh = e.name.size() > 5 && e.name.compare(e.name.size() - 5, 5, ".mesh") == 0;
    const std::string id = mesh ? e.name.substr(0, e.name.size() - 5) : e.name;
    const One *o = find(id);
    if (!o || o->elegant) continue;
    const std::string sha = shaHere(mesh ? e.name : e.name + ".spv");
    if (!sha.empty() && sha != e.sha) out.insert(id);
  }
  return out;
}
/* (2.6.29) the interface its index's first line says; 0 if it says none (the lists before 2.6.29) */
inline int interfaceOf(const std::string &index) {
  const size_t end = std::min(index.find('\n'), index.size());
  const std::string first = index.substr(0, end);
  return first.compare(0, 10, "interface ") == 0 ? std::atoi(first.c_str() + 10) : 0;
}
/* (2.6.29) after a new version of the program: of those downloaded (`downloaded`, here or in an older folder), the ones to bring again, because
   a file of theirs here is not GitHub's (`shaHere`, as in changedOf: empty if it is not here). Those not downloaded are not brought */
inline std::set<std::string> toRefresh(const std::vector<Entry> &list, const std::set<std::string> &downloaded,
                                       const std::function<std::string(const std::string &)> &shaHere) {
  std::set<std::string> out;
  for (const Entry &e : list) {
    const bool mesh = e.name.size() > 5 && e.name.compare(e.name.size() - 5, 5, ".mesh") == 0;
    const std::string id = mesh ? e.name.substr(0, e.name.size() - 5) : e.name;
    const One *o = find(id);
    if (!o || o->elegant || !downloaded.count(id)) continue;
    if (shaHere(mesh ? e.name : e.name + ".spv") != e.sha) out.insert(id);
  }
  return out;
}
/* is it a drawing? SPIR-V: its first word, and whole words. The rest of what it says is the driver's business */
inline bool isDrawing(const std::string &bytes) {
  return bytes.size() >= 20 && bytes.size() <= 512 * 1024 && bytes.size() % 4 == 0 && (unsigned char)bytes[0] == 0x03 && (unsigned char)bytes[1] == 0x02 && (unsigned char)bytes[2] == 0x23 &&
         (unsigned char)bytes[3] == 0x07;
}

/* ---- (2.0) KDE's lock and screen, connected to the screen savers. Rodolfo: «recuerda que eres un runtime, tu gestionas o corriges el bloqueo de kde
   en base a lo que necesites», «Sí, después» (KDE locks after the screen saver), «tambien añade opcion de tiempo de bloqueo que cambie la de kde, u
   opcion de no bloquearse» and «si mi usuario le indica a la herramienta que quiere que la pantalla se apague en 15 minutos y kde tiene que en 78,
   la herramienta debe ajustar kde a esos 15, deben conectar sus valores». As KDE comes, at 5 minutes without using the computer it locks and dims
   the screen, which is when the screen saver comes out (and at 10 it turns the screen off; on AC, measured in PowerDevil's library). The panel
   shows and changes KDE's own values (kscreenlockerrc's [Daemon]; powerdevilrc's [AC][Display]), the same number on both sides. What would come
   before the screen savers on is moved after the last of them, and given back when there is none: KDE goes on doing it by itself ---- */
struct KdeIdle {   /* in minutes without using the computer */
  bool lockOn = true, dimOn = true, offOn = true;
  double lock = 5.0, dim = 5.0, off = 10.0;
};
/* the keys of one group of an ini file of KDE ("[Daemon]", "[AC][Display]"); «Key[$i]» is «Key» */
inline std::map<std::string, std::string> iniGroup(const std::string &text, const std::string &group) {
  std::map<std::string, std::string> out;
  bool in = false;
  size_t from = 0;
  while (from <= text.size()) {
    size_t to = text.find('\n', from);
    if (to == std::string::npos) to = text.size();
    std::string l = text.substr(from, to - from);
    from = to + 1;
    while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
    if (!l.empty() && l[0] == '[') {
      in = l == group;
      continue;
    }
    const size_t eq = l.find('=');
    if (!in || eq == std::string::npos) continue;
    std::string key = l.substr(0, eq);
    if (const size_t b = key.find('['); b != std::string::npos) key.resize(b);
    out[key] = l.substr(eq + 1);
  }
  return out;
}
inline KdeIdle parseKdeIdle(const std::string &locker, const std::string &power, KdeIdle k) {
  auto number = [](const std::map<std::string, std::string> &g, const char *key, double &into, double scale) {
    const auto it = g.find(key);
    if (it == g.end()) return;
    char *end = nullptr;
    const double v = std::strtod(it->second.c_str(), &end);
    if (end != it->second.c_str() && v > 0.0) into = v / scale;
  };
  auto flag = [](const std::map<std::string, std::string> &g, const char *key, bool &into) {
    const auto it = g.find(key);
    if (it != g.end()) into = it->second != "false";
  };
  const auto daemon = iniGroup(locker, "[Daemon]"), display = iniGroup(power, "[AC][Display]");
  flag(daemon, "Autolock", k.lockOn), number(daemon, "Timeout", k.lock, 1.0);
  flag(display, "DimDisplayWhenIdle", k.dimOn), number(display, "DimDisplayIdleTimeoutSec", k.dim, 60.0);
  flag(display, "TurnOffDisplayWhenIdle", k.offOn), number(display, "TurnOffDisplayIdleTimeoutSec", k.off, 60.0);
  return k;
}
inline bool sameMinutes(double a, double b) { return std::fabs(a - b) < 0.01; }
inline const std::vector<int> &idleMinutes() {   /* the panel's */
  static const std::vector<int> v = {1, 2, 5, 10, 15, 30, 60, 120};
  return v;
}
/* the panel's minutes, with KDE's own if it is another one (78): it is shown as it is */
inline std::vector<int> idleChoices(double kde) {
  std::vector<int> v = idleMinutes();
  const int own = (int)std::lround(kde);
  if (own > 0 && std::find(v.begin(), v.end(), own) == v.end()) v.insert(std::upper_bound(v.begin(), v.end(), own), own);
  return v;
}
inline int nextAfter(int first) {
  for (int m : idleMinutes())
    if (m > first) return m;
  return first + 60;
}
inline int firstOn(const std::vector<Choice> &each) {
  int first = 0;
  for (const Choice &c : each)
    if (c.on && c.after > 0 && (first == 0 || c.after < first)) first = c.after;
  return first;
}
/* the last screen saver to come out, of those on: KDE's lock and screen off go after it, so that none of them is covered */
inline int lastOn(const std::vector<Choice> &each) {
  int last = 0;
  for (const Choice &c : each)
    if (c.on && c.after > last) last = c.after;
  return last;
}
/* how far a screen saver may start: before KDE locks and before it turns the screen off (Rodolfo: «que las flechas que se contrapongan en valor
   se bloqueen»); 0, no limit */
inline int saverLimit(const KdeIdle &k) {
  double m = 0.0;
  if (k.lockOn) m = k.lock;
  if (k.offOn && (m == 0.0 || k.off < m)) m = k.off;
  return (int)std::ceil(m - 0.01);
}
/* what has to move so that KDE neither locks, nor dims, nor turns the screen off before the screen savers on (`first`: the last of them to come
   out, in minutes; 0, none):
   each to the panel's next minutes after it; the dimming, a minute before the screen goes off */
struct IdleFix {
  std::string what;   /* "lock", "dim", "off" */
  double minutes;
};
inline std::vector<IdleFix> idleFixes(const KdeIdle &k, int first) {
  std::vector<IdleFix> f;
  if (first <= 0) return f;
  double off = k.off;
  if (k.lockOn && k.lock <= first) f.push_back({"lock", (double)nextAfter(first)});
  if (k.offOn && k.off <= first) f.push_back({"off", off = (double)nextAfter(first)});
  if (k.dimOn && k.dim <= first) f.push_back({"dim", k.offOn && off - 1.0 > first ? off - 1.0 : (double)nextAfter(first)});
  return f;
}
inline double idleValue(const KdeIdle &k, const std::string &what) { return what == "lock" ? k.lock : what == "dim" ? k.dim : k.off; }
/* (2.0) the panel's minutes, with an arrow on each side (Rodolfo: «que el usuario pueda escribir o dar click a flechitas de cada lado para los
   minutos, no tiene sentido usar tanto espacio»): the next one along `seq`, in the order of the arrows (0, never, at its end if it is there),
   going `dir` (-1 down, +1 up); -1 if there is none that way. One that is not in it goes to the nearest on that side */
inline int stepIn(const std::vector<int> &seq, int now, int dir) {
  const auto it = std::find(seq.begin(), seq.end(), now);
  if (it != seq.end()) {
    const long i = (long)(it - seq.begin()) + dir;
    return i < 0 || i >= (long)seq.size() ? -1 : seq[(size_t)i];
  }
  if (now <= 0) return -1;
  if (dir > 0) {
    for (int m : seq)
      if (m > now || m == 0) return m;
  } else {
    for (auto r = seq.rbegin(); r != seq.rend(); ++r)
      if (*r > 0 && *r < now) return *r;
  }
  return -1;
}
/* the lock's and the screen's: KDE's minutes after the last screen saver, and never */
inline std::vector<int> idleSteps(double kde, int first) {
  std::vector<int> seq;
  for (int m : idleChoices(kde))
    if (m > first) seq.push_back(m);
  seq.push_back(0);
  return seq;
}

/* ---- what touches the system (src/linux/screensavers.cpp) ---- */
std::map<std::string, Choice> savedChoices();
Choice of(const std::string &key);
bool choose(const std::string &key, const Choice &c, std::string *err);
/* (2.0) KDE's lock and screen (above): as KDE has them now */
KdeIdle kdeIdle();
bool syncKdeIdle(int first, std::string *err);                                  /* what would come before the screen savers (`first`: the last), moved after */
bool setKdeIdle(const std::string &what, int minutes, int first, std::string *err);   /* the panel's, "lock" or "off": in KDE as it is; 0, never */
void giveKdeIdleBack();                                                         /* when uninstalling: what was moved, back */
std::string keptFile();
bool here(const std::string &id);   /* inside the program, or downloaded */
bool drawing(const std::string &id, std::vector<uint32_t> &words, std::string *err);
std::string solids(const std::string &id);   /* its solids' file, whole; empty without it */
/* to ~/.local/share/odysseyvk/screensavers, in the background; `fetching`: the one on its way, and `failed`, why the last one did not come */
bool canFetch();
bool fetch(const std::string &id, std::string *err);
std::string fetching();
std::string failed();
bool remove(const std::string &id);
/* (2.2) looks, in the background and at most every six hours, whether GitHub has changed any of the downloaded ones; `changed`: that one is
   older than GitHub's, and fetch() brings it again */
void lookForNew();
bool changed(const std::string &id);
/* (2.6.29) downloaded for an older interface (in screensavers/1, say) and not yet for this one: it is not used until it is brought again */
bool stale(const std::string &id);
/* (2.6.29) when the program is another version than the one that last brought them (`program_version`, beside them), or some are stale: those
   downloaded that GitHub has newer, brought again in the background, without asking. If it cannot (offline), it tries again every half hour,
   and the old ones stay; the stale ones are not used meanwhile. Once per process; the service calls it at its start, and the panel too */
void keepUpToDate();
bool refreshNow();   /* one try of it, here and now: true when nothing is left to do */
std::string base();   /* where they are downloaded from */

}  // namespace screensavers
