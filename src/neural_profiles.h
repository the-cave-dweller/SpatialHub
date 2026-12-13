/* neural_profiles.h — (2.7.0) named profiles of Efectos › Renderizado neuronal, per game and for all games.

   Rodolfo: «debe mostrarse una parte para editar en vivo y guardar perfiles por juego, cuando esté implementado, o si se
   puede de Neural Forge igual, mejor». The section already edits live (Neural Forge through its command line, ours through
   the settings file the layer reads once a second); this is the other half: what a page shows, kept under a name and put
   back later. The same for both places the model runs in:

       ~/.config/spatialhub/plugins/neural/profiles/<backend>/<owner>/<name>.conf

   `backend`: «spatialhub» (our own renderer's settings, neural_plugin_ctl.h) or «neural-forge» (a snapshot of the settings of
   Neural Forge's that the section edits, put back through its command line, one change per value that differs: its own
   `profile` command keeps one list for the running game only, not one per game). `owner`: a game's id, or «default» for
   the profiles every game can load. A file is lines of `key = value`.

   A profile is a look, not a switch: it does not carry whether the model is on, nor where it runs. No process is started
   here: applying a Neural Forge profile is the caller's (nfctl::change), which this header only tells what to send.

   (2.7.5) THE PLUGIN'S OWN. SpatialHub's plugin comes with looks of its own, in its folder beside its module (neuralown::profilesDir):

       <plugin folder>/profiles/<name>.conf       lines of `key = value`, and `order = N` to sort them by (it is not a value)

   They are listed after the user's general profiles of our renderer, on every page of ours, with «builtin» (kBuiltin) as their owner
   in a row's id. They belong to the plugin: nothing here writes in that folder, so the panel can neither delete nor overwrite them. A
   general profile of the user's with the same name hides the plugin's; saving one under that name is allowed, being the user's own
   file. */
#pragma once

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <sys/stat.h>
#include <unistd.h>

#include "neural_viewer_host.h"

namespace neuralprofiles {

using Values = std::vector<std::pair<std::string, std::string>>;

constexpr const char *kOurs = "spatialhub";
constexpr const char *kForge = "neural-forge";
/* (2.7.5) the viewer's own pass (neural_viewer_host.h): the desktop's and the videos' profiles are theirs alone, never a game's.
   Its owners: «desktop», «video», «default» for every game through the viewer, or a game's id */
constexpr const char *kViewer = "viewer";
constexpr const char *kEveryone = "default";
constexpr const char *kBuiltin = "builtin";   /* (2.7.5) the owner in a row's id for the profiles the plugin comes with */

inline std::string trimmed(const std::string &s) {
  const size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return {};
  return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}
/* the name as it is kept, or empty if it will not do: up to 40 bytes, no path or list separators, no dots, nothing unseen */
inline std::string cleanName(const std::string &typed) {
  const std::string n = trimmed(typed);
  if (n.empty() || n.size() > 40) return {};
  for (unsigned char c : n)
    if (c < 0x20 || c == 0x7f || c == '/' || c == '\\' || c == ':' || c == '.' || c == '|') return {};
  return n;
}
/* a game's id or «default»: digits, letters, - and _ (another store's ids carry them) */
inline bool validOwner(const std::string &owner) {
  if (owner.empty() || owner.size() > 96) return false;
  for (unsigned char c : owner)
    if (!(std::isalnum(c) || c == '-' || c == '_')) return false;
  return true;
}

/* the owner of a page's profiles: the game's id made safe for a folder's name, or «default» for the page of all games */
inline std::string ownerOf(const std::string &game) {
  if (game.empty()) return kEveryone;
  std::string o;
  for (unsigned char c : game) o += std::isalnum(c) || c == '-' || c == '_' ? (char)c : '_';
  return o.substr(0, 96);
}

inline std::string root() {
  const char *x = std::getenv("XDG_CONFIG_HOME");
  const char *h = std::getenv("HOME");
  return (x && x[0] == '/' ? std::string(x) : std::string(h ? h : "") + "/.config") + "/spatialhub/plugins/neural/profiles";
}
inline std::string dir(const std::string &backend, const std::string &owner) { return root() + "/" + backend + "/" + owner; }
inline std::string path(const std::string &backend, const std::string &owner, const std::string &name) { return dir(backend, owner) + "/" + name + ".conf"; }

inline Values parse(const std::string &text) {
  Values out;
  std::istringstream f(text);
  std::string line;
  while (std::getline(f, line)) {
    line = trimmed(line);
    const size_t eq = line.find('=');
    if (line.empty() || line[0] == '#' || eq == std::string::npos) continue;
    const std::string k = trimmed(line.substr(0, eq));
    if (!k.empty()) out.push_back({k, trimmed(line.substr(eq + 1))});
  }
  return out;
}
inline std::string text(const Values &values) {
  std::string out;
  for (const auto &[k, v] : values) out += k + " = " + v + "\n";
  return out;
}

/* the saved names, in alphabetical order */
inline std::vector<std::string> list(const std::string &backend, const std::string &owner) {
  std::vector<std::string> names;
  if (!validOwner(owner)) return names;
  if (DIR *d = ::opendir(dir(backend, owner).c_str())) {
    while (const dirent *e = ::readdir(d)) {
      const std::string f = e->d_name;
      if (f.size() > 5 && f.compare(f.size() - 5, 5, ".conf") == 0 && cleanName(f.substr(0, f.size() - 5)) == f.substr(0, f.size() - 5))
        names.push_back(f.substr(0, f.size() - 5));
    }
    ::closedir(d);
  }
  std::sort(names.begin(), names.end());
  return names;
}
inline bool save(const std::string &backend, const std::string &owner, const std::string &name, const Values &values, std::string *err = nullptr) {
  if (!validOwner(owner) || cleanName(name) != name) {
    if (err) *err = "name";
    return false;
  }
  const std::string folder = dir(backend, owner), file = path(backend, owner, name), tmp = file + ".tmp";
  for (size_t i = 1; i <= folder.size(); i++)
    if (i == folder.size() || folder[i] == '/') ::mkdir(folder.substr(0, i).c_str(), 0755);
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    f << text(values);
    if (!f) {
      if (err) *err = tmp;
      return false;
    }
  }
  if (std::rename(tmp.c_str(), file.c_str()) != 0) {
    if (err) *err = file;
    return false;
  }
  return true;
}
inline bool load(const std::string &backend, const std::string &owner, const std::string &name, Values *out) {
  if (!validOwner(owner) || cleanName(name) != name) return false;
  std::ifstream f(path(backend, owner, name), std::ios::binary);
  if (!f) return false;
  std::ostringstream ss;
  ss << f.rdbuf();
  *out = parse(ss.str());
  return true;
}
inline bool remove(const std::string &backend, const std::string &owner, const std::string &name) {
  return validOwner(owner) && cleanName(name) == name && ::unlink(path(backend, owner, name).c_str()) == 0;
}
/* false if `to` is taken, or will not do */
inline bool rename(const std::string &backend, const std::string &owner, const std::string &from, const std::string &to) {
  if (!validOwner(owner) || cleanName(from) != from || cleanName(to) != to || from == to) return false;
  if (::access(path(backend, owner, to).c_str(), F_OK) == 0) return false;
  return std::rename(path(backend, owner, from).c_str(), path(backend, owner, to).c_str()) == 0;
}

/* (2.7.5) the profiles the plugin comes with, read from its folder (the header says where): every `<name>.conf` whose name will do as
   it is, sorted by its `order` (100 without one) and then by name. An empty or missing folder has none */
struct Builtin {
  std::string name;
  int order = 100;
  Values values;   /* without `order` */
};
inline std::vector<Builtin> builtins(const std::string &folder) {
  std::vector<Builtin> out;
  if (folder.empty()) return out;
  DIR *d = ::opendir(folder.c_str());
  if (!d) return out;
  while (const dirent *e = ::readdir(d)) {
    const std::string f = e->d_name;
    if (f.size() <= 5 || f.compare(f.size() - 5, 5, ".conf") != 0) continue;
    const std::string name = f.substr(0, f.size() - 5), file = folder + "/" + f;
    struct stat sb {};
    if (cleanName(name) != name || ::stat(file.c_str(), &sb) != 0 || !S_ISREG(sb.st_mode)) continue;
    std::ifstream in(file, std::ios::binary);
    if (!in) continue;
    std::ostringstream ss;
    ss << in.rdbuf();
    Builtin b;
    b.name = name;
    for (auto &kv : parse(ss.str())) {
      if (kv.first != "order") {
        b.values.push_back(std::move(kv));
        continue;
      }
      char *end = nullptr;
      const long n = std::strtol(kv.second.c_str(), &end, 10);
      if (end != kv.second.c_str() && *end == '\0' && n > -100000 && n < 100000) b.order = (int)n;   /* a number, or it stays 100 */
    }
    out.push_back(std::move(b));
  }
  ::closedir(d);
  std::sort(out.begin(), out.end(), [](const Builtin &a, const Builtin &b) { return a.order != b.order ? a.order < b.order : a.name < b.name; });
  return out;
}

/* (3.2) SpatialHub's own looks among those in the plugin's folder (docs/DESIGN.md 15 in the plugin). Any other file there came from
   somewhere else (downloaded, copied in by hand): the page keeps those folded apart («Perfiles descargados») */
inline bool original(const std::string &name) {
  static const char *const kOriginals[] = {"SpatialHub", "Fiel", "Luz cálida", "Intenso", "Rendimiento"};
  for (const char *o : kOriginals)
    if (name == o) return true;
  return false;
}

/* Neural Forge: the settings a profile carries, which are the ones the section edits (the model's switch is not one) */
inline const std::vector<std::string> &forgeKeys() {
  static const std::vector<std::string> k = {"placement",        "network",       "intensity",     "local_tone",   "local_structure", "skin_structure",
                                             "style",            "preupscale_scale", "working_scale", "passes", "pass_feedback",    "model_interval",  "auto_mask",
                                             "mask_sky",         "mask_dark",     "mask_motion",   "hud_detect",   "ghost_guard",     "hold_frame",
                                             "sharpen_cas",      "clarity_strength", "compare_mode", "compare_split", "compare_swap"};
  return k;
}
/* what a page shows now, as a profile: `now` gives a setting's value in effect (empty: Neural Forge has none saved) */
inline Values forgeSnapshot(const std::function<std::string(const std::string &)> &now) {
  Values out;
  for (const std::string &k : forgeKeys())
    if (const std::string v = now(k); !v.empty()) out.push_back({k, v});
  return out;
}
/* two values of a setting are the same: as text, or as numbers («1» and «1.0» are the same setting) */
inline bool sameValue(const std::string &a, const std::string &b) {
  if (a == b) return true;
  char *ea = nullptr, *eb = nullptr;
  const double x = std::strtod(a.c_str(), &ea), y = std::strtod(b.c_str(), &eb);
  return ea != a.c_str() && eb != b.c_str() && *ea == '\0' && *eb == '\0' && x == y;
}
/* what to send to put a profile back: its values that differ from what is in effect, in the profile's order. Numbers are
   compared as numbers («1» and «1.0» are the same setting) */
inline Values forgeChanges(const Values &profile, const std::function<std::string(const std::string &)> &now) {
  Values out;
  const auto same = sameValue;
  for (const auto &[k, v] : profile) {
    if (v.empty() || std::find(forgeKeys().begin(), forgeKeys().end(), k) == forgeKeys().end()) continue;   /* a file edited by hand */
    if (!same(v, now(k))) out.push_back({k, v});
  }
  return out;
}

/* (3.1.2) THE PICKER. Rodolfo: «que deje hacer presets la sección de neural rendering». The page's own profiles and, on a game's
   page, the ones for all games, one list in a drop-down at the top of the page (the plugin's own looks are under «Más»). A row of
   it is an owner and a name */
struct Pick {
  std::string owner, name;
  bool operator==(const Pick &o) const { return owner == o.owner && name == o.name; }
};
/* `owner`'s own first, then `general`'s (empty: none, as on the page of all games, where they are the same) */
inline std::vector<Pick> picks(const std::string &backend, const std::string &owner, const std::string &general = std::string()) {
  std::vector<Pick> out;
  for (const std::string &n : list(backend, owner)) out.push_back({owner, n});
  if (!general.empty() && general != owner)
    for (const std::string &n : list(backend, general)) out.push_back({general, n});
  return out;
}
/* a profile is what a page shows now when every value it keeps is the page's (a value the page does not have does not count); an
   empty profile, or one that shares nothing with the page, is not */
inline bool matches(const Values &profile, const Values &now) {
  size_t shared = 0;
  for (const auto &[k, v] : profile) {
    const auto it = std::find_if(now.begin(), now.end(), [&](const std::pair<std::string, std::string> &kv) { return kv.first == k; });
    if (it == now.end()) continue;
    if (k == "foveated_follow" || k == "foveated_near") {
      if (neuralfovea::sectionFollow(profile, neuralfovea::Depth) != neuralfovea::sectionFollow(now, neuralfovea::Depth)) return false;
    } else if (k != "foveated_faces" && !sameValue(v, it->second)) return false;
    shared++;
  }
  return shared > 0;
}
/* the first of `all` that the page shows now, or -1 */
inline int shownNow(const std::string &backend, const std::vector<Pick> &all, const Values &now) {
  for (size_t k = 0; k < all.size(); k++) {
    Values v;
    if (!load(backend, all[k].owner, all[k].name, &v)) continue;
    if (backend == kViewer) {
      /* Match old looks the same way the viewer wears them. */
      v.erase(std::remove_if(v.begin(), v.end(), [](const auto &kv) { return neuralviewer::moduleIntervalKey(kv.first); }), v.end());
      const auto reuseKey = [](const auto &kv) { return kv.first == neuralviewer::kReuseEditsKey; };
      const auto currentReuse = std::find_if(now.begin(), now.end(), reuseKey);
      if (currentReuse != now.end() && currentReuse->second == "1" && std::none_of(v.begin(), v.end(), reuseKey)) continue;
    }
    if (matches(v, now)) return (int)k;
  }
  return -1;
}

}  // namespace neuralprofiles
