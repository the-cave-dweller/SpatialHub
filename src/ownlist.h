/* ownlist.h — (v1.86) what the user adds to the Steam line, all of it handled the same way. Rodolfo: «que como los parametros
   personalizados los comandos personalizados se puedan quitar y añadir, todo lo que sea de ese tipo debe gestionarse en esa forma».
   Four lists (the VARIABLE=value pieces, the commands in front of %command%, the game's options behind it and gamescope's own ones),
   each with a checkbox and a cross per piece and a field to add another. The list says which pieces there are; what is set goes where it
   always went (`otros`, `comando`, `opciones`, `gs_otros` in integraciones.conf), so the Steam line is written and read as before, and
   what a line brings that is not in the list comes out as a piece too.
   Nothing here touches Steam or the panel: tools/prueba_ownlist.cpp */
#pragma once

#include <algorithm>
#include <cctype>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

#include "game_command.h"
#include "paramspropios.h"

namespace ownlist {

enum Kind { kVariables = 0, kCommands, kOptions, kGamescope, kKinds };

struct About {
  const char *key;    /* the one of integraciones.conf where what is set goes */
  const char *file;   /* the list, in ~/.config/spatialhub */
};
inline const About &about(Kind k) {
  static const About a[kKinds] = {{"otros", "integraciones-propias"},
                                  {"comando", "integraciones-comandos"},
                                  {"opciones", "integraciones-opciones"},
                                  {"gs_otros", "integraciones-gamescope"}};
  return a[k];
}

/* the words of a text, as they are written (with their quotes). False = it cannot be read in pieces (see partir() in
   integraciones.cpp): a pipe, a ; or a redirection outside quotes, an open quote, a comment or $( ) */
inline bool split(const std::string &s, std::vector<std::string> &out) {
  out.clear();
  size_t i = 0;
  while (i < s.size()) {
    while (i < s.size() && std::isspace((unsigned char)s[i])) i++;
    if (i >= s.size()) break;
    if (s[i] == '#') return false;
    const size_t from = i;
    while (i < s.size() && !std::isspace((unsigned char)s[i])) {
      const char c = s[i];
      if (c == '\'') {
        const size_t q = s.find('\'', i + 1);
        if (q == std::string::npos) return false;
        i = q + 1;
      } else if (c == '"') {
        for (i++; i < s.size() && s[i] != '"'; i++) {
          if (s[i] == '\\' && i + 1 < s.size()) i++;
          else if (s[i] == '`' || (s[i] == '$' && i + 1 < s.size() && s[i + 1] == '(')) return false;
        }
        if (i >= s.size()) return false;
        i++;
      } else if (c == '\\') {
        if (i + 1 >= s.size()) return false;
        i += 2;
      } else if (std::strchr(";&|<>()`", c) || (c == '$' && i + 1 < s.size() && s[i + 1] == '(')) {
        return false;
      } else {
        i++;
      }
    }
    out.push_back(s.substr(from, i - from));
  }
  return true;
}
/* the same of what goes in a list: without %command%, which is the line's */
inline bool words(const std::string &s, std::vector<std::string> &out) { return split(s, out) && s.find("%command%") == std::string::npos; }

inline std::string joined(const std::vector<std::string> &w, size_t from, size_t to) {
  std::string t;
  for (size_t i = from; i < to && i < w.size(); i++) t += (t.empty() ? "" : " ") + w[i];
  return t;
}
/* a piece with its words one space apart ("" = it cannot be carried) */
inline std::string tidy(const std::string &piece) {
  std::vector<std::string> w;
  return words(piece, w) ? joined(w, 0, w.size()) : std::string();
}

inline std::string baseName(const std::string &path) {
  const size_t b = path.rfind('/');
  return b == std::string::npos ? path : path.substr(b + 1);
}
/* the programs that run a game inside themselves: each one starts a piece of its own in a command that comes whole from a line */
inline bool isWrapper(const std::string &word) {
  static const char *const k[] = {"gamemoderun", "game-performance", "mangohud", "prime-run", "obs-gamecapture", "obs-vkcapture", "obs-glcapture",
                                  "strangle", "taskset", "nice", "ionice", "chrt", "schedtool", "numactl", "env", "dlss-swapper", "zink-run", "nvidia-offload"};
  const std::string b = baseName(word);
  return std::any_of(std::begin(k), std::end(k), [&](const char *x) { return b == x; });
}
inline bool isFlag(const std::string &w, bool plus) {
  if (w.size() < 2 || (w[0] != '-' && !(plus && w[0] == '+'))) return false;
  return !(std::isdigit((unsigned char)w[1]) || w[1] == '.');   /* -1 is a value */
}
inline bool startsPiece(Kind k, const std::vector<std::string> &w, size_t i) {
  if (i == 0 || k == kVariables) return true;
  if (k == kCommands) return isWrapper(w[i]);
  return w[i] != "--" && isFlag(w[i], k == kOptions);
}

/* what is set, in pieces: those of the list as they are there, and the rest cut where each one seems to start */
struct Piece {
  std::string text;
  bool listed = false;
};
inline std::vector<Piece> pieces(Kind k, const std::string &value, const std::vector<std::string> &list) {
  std::vector<Piece> out;
  std::vector<std::string> w;
  if (!words(value, w)) {   /* it cannot be read: a single piece, so that nothing is lost */
    if (!value.empty()) out.push_back({value, false});
    return out;
  }
  std::vector<std::vector<std::string>> known;
  for (const std::string &l : list) {
    std::vector<std::string> x;
    if (words(l, x) && !x.empty()) known.push_back(x);
  }
  auto matches = [&](const std::vector<std::string> &x, size_t i) { return i + x.size() <= w.size() && std::equal(x.begin(), x.end(), w.begin() + (long)i); };
  auto boundary = [&](size_t i) {
    return i >= w.size() || startsPiece(k, w, i) || std::any_of(known.begin(), known.end(), [&](const std::vector<std::string> &x) { return matches(x, i); });
  };
  size_t i = 0;
  while (i < w.size()) {
    size_t best = 0;
    for (const std::vector<std::string> &x : known)
      if (x.size() > best && matches(x, i) && boundary(i + x.size())) best = x.size();
    if (best) {
      out.push_back({joined(w, i, i + best), true});
      i += best;
      continue;
    }
    size_t j = i + 1;
    while (!boundary(j)) j++;
    out.push_back({joined(w, i, j), false});
    i = j;
  }
  return out;
}
inline bool isSet(Kind k, const std::string &value, const std::vector<std::string> &list, const std::string &piece) {
  const std::string t = tidy(piece);
  const std::vector<Piece> v = pieces(k, value, list);
  return std::any_of(v.begin(), v.end(), [&](const Piece &p) { return p.text == t; });
}

/* two pieces that do not go together: the same variable, the same program twice, the same option with two values */
inline std::string headOf(const std::string &piece) {
  const std::string first = piece.substr(0, piece.find(' '));
  return first.substr(0, first.find('='));
}
inline bool clash(Kind k, const std::string &a, const std::string &b) {
  if (k == kVariables) return paramspropios::variableDe(a) == paramspropios::variableDe(b);
  if (k == kCommands) return baseName(headOf(a)) == baseName(headOf(b));
  if (k == kOptions && (a[0] != '-' || a == headOf(a) || b == headOf(b))) return false;
  return headOf(a) == headOf(b);
}

/* what is set with the piece on or off. On, it goes last (a command: the nearest to the game) and what clashes with it leaves */
inline std::string with(Kind k, const std::string &value, const std::vector<std::string> &list, const std::string &piece, bool on) {
  const std::string t = tidy(piece);
  if (t.empty()) return value;
  std::vector<std::string> all = list;
  all.push_back(t);
  std::string r;
  for (const Piece &p : pieces(k, value, all)) {
    if (p.text == t || (on && clash(k, p.text, t))) continue;
    r += (r.empty() ? "" : " ") + p.text;
  }
  if (on) r += (r.empty() ? "" : " ") + t;
  return r;
}

/* Remove the SpatialHub wrapper and variables from a launch line, including the legacy spelling. With `mako`, also remove MAKO's pieces.
   If the line cannot be parsed, remove only the wrapper.
   A gamescope that says no size goes at the monitor's because of the wrapper: without it, `size` («3840x2160») is written */
inline std::string withoutUs(const std::string &line, bool mako, const std::string &size = std::string()) {
  std::vector<std::string> w;
  if (!split(line, w)) {
    std::string t = line;
    for (const char *s : {"/usr/local/bin/spatialhub game ", "/usr/bin/spatialhub game ", "spatialhub game ",
                          "/usr/local/bin/spatialhub juego ", "/usr/bin/spatialhub juego ", "spatialhub juego ",
                          "/usr/local/bin/odysseyvk juego ", "/usr/bin/odysseyvk juego ", "odysseyvk juego "})
      for (size_t i = t.find(s); i != std::string::npos; i = t.find(s)) t.erase(i, std::strlen(s));
    return t;
  }
  std::string r;
  bool other = false, front = true;
  if (const size_t x = size.find('x'); x != std::string::npos && !w.empty() && baseName(w[0]) == "gamescope") {
    size_t end = 1;
    bool says = false;
    for (; end < w.size() && w[end] != "--" && w[end] != "%command%"; end++) {
      const std::string o = w[end].substr(0, w[end].find('='));
      for (const char *k : {"-w", "-h", "-W", "-H", "-S", "-U", "-Y", "--nested-width", "--nested-height", "--output-width", "--output-height", "--scaler"}) says = says || o == k;
      if (o == "-F" || o == "--filter") {
        const std::string f = o.size() < w[end].size() ? w[end].substr(o.size() + 1) : end + 1 < w.size() ? w[end + 1] : std::string();
        says = says || (f != "linear" && f != "nearest");
      }
    }
    bool wrapped = false;
    for (size_t i = end; i + 1 < w.size() && w[i] != "%command%"; i++) wrapped = wrapped || game_command::isWrapper(w[i], w[i + 1]);
    if (!says && wrapped && end < w.size() && w[end] == "--") w.insert(w.begin() + 1, {"-W", size.substr(0, x), "-H", size.substr(x + 1)});
  }
  for (size_t i = 0; i < w.size(); i++) {
    const std::string name = w[i].substr(0, w[i].find('='));
    const bool assigns = w[i].find('=') != std::string::npos && w[i][0] != '-';
    if (w[i] == "%command%") front = false;
    if (front && i + 1 < w.size() && game_command::isWrapper(w[i], w[i + 1])) {
      i++;
      continue;
    }
    if (front && assigns && (name.rfind("ODYSSEYVK", 0) == 0 || (name == "MAKO_FG_HOST" && w[i].find("/odysseyvk/mako-fg/") != std::string::npos))) continue;
    if (front && assigns && mako && (name == "ENABLE_MAKO" || name == "MAKO_FG_HOST" || name == "DISABLE_LSFGVK")) continue;
    other = other || w[i] != "%command%";
    r += (r.empty() ? "" : " ") + w[i];
  }
  return other ? r : std::string();
}

/* ---- adding one by hand ---- */
enum Why { kOk = 0, kCannotCarry, kNotVariable, kIsVariable, kNotCommand, kNotFlag, kHasRow };
inline Why check(Kind k, const std::string &piece) {
  std::vector<std::string> w;
  if (piece.size() > 200 || !words(piece, w) || w.empty()) return kCannotCarry;
  const size_t eq = w[0].find('=');
  bool variable = eq != std::string::npos && eq > 0 && !std::isdigit((unsigned char)w[0][0]);
  for (size_t i = 0; variable && i < eq; i++) variable = std::isalnum((unsigned char)w[0][i]) || w[0][i] == '_';
  auto among = [&](const std::string &x, std::initializer_list<const char *> l) { return std::any_of(l.begin(), l.end(), [&](const char *o) { return x == o; }); };
  if (k == kVariables) {
    if (!variable || w.size() != 1 || eq + 1 >= w[0].size()) return kNotVariable;
    if (among(w[0].substr(0, eq), {"ODYSSEYVK", "MANGOHUD", "ENABLE_VKDAEDALUS", "NEURAL_FORGE_ENABLE", "ENABLE_VKBASALT", "ENABLE_MAKO", "ODYSSEYVK_FPS", "ODYSSEYVK_FIFO"}))
      return kHasRow;
  } else if (k == kCommands) {
    if (variable) return kIsVariable;
    if (isFlag(w[0], true) || w[0] == "--") return kNotCommand;
    if (among(baseName(w[0]), {"gamescope", "vkdaedalus-run", "spatialhub", "odysseyvk"})) return kHasRow;
  } else if (k == kGamescope) {
    if (!isFlag(w[0], false)) return kNotFlag;
    for (const std::string &x : w) {
      if (x == "--") return kNotFlag;
      if (among(x.substr(0, x.find('=')), {"-w", "-h", "-W", "-H", "-S", "-F", "-f", "-U", "-Y", "--nested-width", "--nested-height", "--output-width", "--output-height",
                                          "--scaler", "--filter", "--fullscreen", "--force-grab-cursor", "--hdr-enabled", "--adaptive-sync", "--framerate-limit"}))
        return kHasRow;
    }
  }
  return kOk;
}
/* what was typed, in pieces (several can be written at once) */
inline std::vector<std::string> typed(Kind k, const std::string &text) {
  std::vector<std::string> v;
  for (const Piece &p : pieces(k, text, {}))
    if (std::find(v.begin(), v.end(), p.text) == v.end()) v.push_back(p.text);
  return v;
}

/* (v1.90) what a Steam line changed by hand carries that it did not before, in pieces that can go in the list. Rodolfo: «que se detecten
   modificaciones a la linea de lanzamiento de lado de steam y se ofrezca añadir el cambio como comando personalizado» */
inline std::vector<std::string> added(Kind k, const std::string &before, const std::string &now) {
  std::vector<std::string> v;
  const std::vector<Piece> old = pieces(k, before, {});
  for (const Piece &p : pieces(k, now, {}))
    if (check(k, p.text) == kOk && std::none_of(old.begin(), old.end(), [&](const Piece &o) { return o.text == p.text; }) && std::find(v.begin(), v.end(), p.text) == v.end()) v.push_back(p.text);
  return v;
}

inline std::optional<std::string> previousSteamPiece(Kind kind, const std::string &before, const std::string &current,
                                                    const std::string &piece) {
  const auto currentPieces = pieces(kind, current, {});
  std::string previous;
  for (const Piece &candidate : pieces(kind, before, {})) {
    if (!clash(kind, candidate.text, piece) ||
        std::any_of(currentPieces.begin(), currentPieces.end(), [&](const Piece &p) { return p.text == candidate.text; })) continue;
    if (!previous.empty() || check(kind, candidate.text) != kOk) return std::nullopt;
    previous = candidate.text;
  }
  return previous;
}

inline std::optional<std::string> restoreSteamPiece(Kind kind, const std::string &value, const std::string &piece,
                                                   const std::string &previous) {
  const auto set = pieces(kind, value, {});
  if (std::count_if(set.begin(), set.end(), [&](const Piece &p) { return p.text == piece; }) != 1) return std::nullopt;
  std::string restored;
  for (const Piece &p : set) {
    if (p.text != piece && !previous.empty() && clash(kind, p.text, previous)) return std::nullopt;
    const std::string &text = p.text == piece ? previous : p.text;
    if (!text.empty()) restored += (restored.empty() ? "" : " ") + text;
  }
  return restored;
}

/* ---- the list ---- */
inline std::vector<std::string> fromText(Kind k, const std::string &t) {
  std::vector<std::string> v;
  size_t i = 0;
  while (i <= t.size()) {
    const size_t f = std::min(t.find('\n', i), t.size());
    const std::string l = tidy(t.substr(i, f - i));   /* a comment does not pass either */
    if (!l.empty() && l.size() <= 200 && (k != kVariables || l.find('=') != std::string::npos) && std::find(v.begin(), v.end(), l) == v.end()) v.push_back(l);
    i = f + 1;
  }
  return v;
}
inline std::string toText(Kind k, const std::vector<std::string> &v) {
  static const char *const what[kKinds] = {"the parameters added in Integraciones (one VARIABLE=value piece per line)", "the commands added in Integraciones (one per line)",
                                           "the game options added in Integraciones (one per line)", "the gamescope options added in Integraciones (one per line)"};
  std::string t = std::string("# SpatialHub: ") + what[k] + "\n";
  for (const std::string &p : v) t += p + "\n";
  return t;
}

}  // namespace ownlist
