/* screensavers.h — (2.0) the screen savers, per monitor: what moves on the desktop after some minutes without using the computer. Rodolfo: «oh, its
   screensaver, my bad, change to that», «for the folder, also set a timer to start it», «bubbles and moving elements are not wallpapers, they are and must
   always be screensaver», «is a user places a video as wallpaper, they can set a screensaver separately or have the video cover the screen as
   screensaver». The same one is in 3D with Full 3D mode on, and flat without it.
   Their drawings are in screensavers/NAME.frag, compiled. «no descargues directamente todos los fondos al usuario, dales download y remove button, que se
   descarguen de git», «solo dale los basicos al usuario, los elegantes»: the elegant ones go inside the program; the others are downloaded.
   The part here does not touch the system (tools/prueba_screensavers.cpp); what does, in src/linux/screensavers.cpp */
#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace screensavers {

constexpr int kAbi = 1;   /* of what head.glsl gives them: the folder they are in */

struct One {
  const char *id;
  bool elegant;   /* it goes inside the program */
  bool covers;    /* it covers the screen with a ground of its own, unless something else is chosen; the others go about on the windows */
  int folk;       /* what the program moves for it: 0 nothing, 1 penguins, 2 rodents, 3 kittens, 4 only the ones that peek (penguins.h), 5 pipes (pipes.h), 6 toasters,
                     which are solids (toasters.h): they have a second file */
};
inline const std::vector<One> &all() {
  static const std::vector<One> v = {{"bubbles", true, true, 0}, {"snow", true, true, 0}, {"stars", true, true, 0}, {"lights", true, true, 0}, {"ball", true, true, 0},
                                     {"pipes", false, true, 5}, {"toast", false, false, 6}, {"retro", false, false, 0}, {"ships", false, true, 0}, {"gnomes", false, false, 0}, {"penguins", false, false, 1},
                                     {"rodents", false, false, 2}, {"cats", false, false, 3}, {"skeletons", false, false, 4}};
  return v;
}
inline const One *find(const std::string &id) {
  for (const One &o : all())
    if (id == o.id) return &o;
  return nullptr;
}
inline int elegant() { return (int)std::count_if(all().begin(), all().end(), [](const One &o) { return o.elegant; }); }
inline int folkOf(const std::string &id) {
  const One *o = find(id);
  return o ? o->folk : 0;
}

/* what is not one of them: the video the wallpaper has, a video of the folder, and one of XScreenSaver's, recorded */
constexpr const char *kWallpaper = "wallpaper", *kVideo = "video", *kX = "xsaver";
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
};
inline bool isVideo(const Choice &c) { return c.mode == kVideo || c.mode == kWallpaper; }
/* what is behind it, out of what was chosen. The pipes need the place of the picture for themselves */
inline int behindOf(const Choice &c) {
  const One *o = find(c.mode);
  if (c.behind > kAuto && c.behind < kBehinds) return c.behind == kSystem && o && o->folk == 5 ? (int)kOwn : c.behind;
  return o && o->covers ? kOwn : kWindows;
}

/* ---- what is kept, one line per monitor (its key, pantallas::keyOf): fields between tabs ---- */
inline std::string clean(std::string s) {
  for (char &c : s)
    if (c == '\t' || c == '\n' || c == '\r') c = ' ';
  return s;
}
inline std::string lineOf(const std::string &key, const Choice &c) {
  return clean(key) + "\t" + (c.on ? "1" : "0") + "\t" + std::to_string(c.after) + "\t" + clean(c.mode) + "\t" + clean(c.file) + "\t" + (c.loop ? "1" : "0") + "\t" + std::to_string(c.many) + "\t" +
         std::to_string(c.speed) + "\t" + std::to_string(c.behind);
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
    if (!find(c.mode) && c.mode != kVideo && c.mode != kWallpaper && c.mode != kX) c.mode = "bubbles";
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
/* screensavers/1/index: each one's name, its bytes and its SHA-256 (and what it was compiled from) */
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
    if (find(id) && e.bytes > 0 && e.bytes <= 512 * 1024) out.push_back(e);
  }
  return out;
}
/* is it a drawing? SPIR-V: its first word, and whole words. The rest of what it says is the driver's business */
inline bool isDrawing(const std::string &bytes) {
  return bytes.size() >= 20 && bytes.size() <= 512 * 1024 && bytes.size() % 4 == 0 && (unsigned char)bytes[0] == 0x03 && (unsigned char)bytes[1] == 0x02 && (unsigned char)bytes[2] == 0x23 &&
         (unsigned char)bytes[3] == 0x07;
}

/* ---- what touches the system (src/linux/screensavers.cpp) ---- */
Choice of(const std::string &key);
bool choose(const std::string &key, const Choice &c, std::string *err);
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
std::string base();   /* where they are downloaded from */

}  // namespace screensavers
