/* settings_sections.h — (3.0.30) Ajustes as a home of tiles that open sections. Rodolfo: «siento muy atascados los ajustes, ¿conviene que
   metas todo en íconos que abran secciones? Algo más elegante», and of the width: «todo el menú debería aprovechar esa parte de la escala
   cuando puede».

   The sections, their keys (what prefs remembers and `SPATIALHUB_HUD_SETTINGS` asks for), their names and icons, and the rule that lays
   the tiles out: the columns come from the width the card has, in the hub's points (so a screen at a higher scale, with fewer points,
   gets fewer), and the tiles take the height there is, keeping about 1.9:1. Header-only and pure; tools/test_settings_sections.cpp */
#pragma once

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "panel_layout.h"   /* (3.0.36) the grid of cards: the same column rule and gap */

namespace settingssections {

enum Section { Display, Smoothness, Effects, Neural, Offload, Camera, Games, Plugins, Smoke, Interface, Program, kCount };

struct Info {
  const char *key;    /* what is remembered and asked for */
  const char *name;   /* the Spanish name, through idioma::tr */
  int tab;            /* -1: its own page inside Ajustes; else the hub's tab it opens (Efectos 5, Integraciones 2) */
};

inline const Info &info(int s) {
  static const Info k[kCount] = {
      {"display", "Pantalla y 3D", -1},
      {"smoothness", "Fluidez (FG)", -1},
      {"effects", "Efectos", 5},
      {"neural", "Renderizado neuronal", 5},
      {"offload", "Offload", -1},
      {"camera", "Cámara y seguimiento", -1},
      {"games", "Juegos e integraciones", 2},
      {"plugins", "Complementos", -1},
      {"smoke", "Smoke", -1},
      {"interface", "Interfaz", -1},
      {"program", "Programa", -1},
  };
  static const Info none{"", "", -1};
  return s >= 0 && s < kCount ? k[s] : none;
}

/* the section with that key; -1 none (the home) */
inline int byKey(const std::string &key) {
  for (int s = 0; s < kCount; s++)
    if (key == info(s).key) return s;
  return -1;
}

/* a page inside Ajustes (with its rows), not a tile that opens another tab */
inline bool ownPage(int s) { return s >= 0 && s < kCount && info(s).tab < 0; }

/* the next own page that way among `shown` (the sections in sight, in order), going round; LB and RB, and the strip's arrows */
template <class List> int step(const List &shown, int from, int dir) {
  std::vector<int> own;
  for (int s : shown)
    if (ownPage(s)) own.push_back(s);
  if (own.empty()) return -1;
  const auto at = std::find(own.begin(), own.end(), from);
  if (at == own.end()) return dir >= 0 ? own.front() : own.back();
  const long n = (long)own.size(), k = ((at - own.begin()) + (dir >= 0 ? 1 : -1) + n) % n;
  return own[(size_t)k];
}

}  // namespace settingssections

/* The tiles' grid, on the hub's grid of cards (panel_layout.h): the same rule for the columns (width and the monitor's scale) and the same
   gap, with smaller tiles; on top of it, the count whose tiles keep about kAspect and fill the room there is. All in the hub's points */
namespace settingsgrid {

constexpr float kGap = panellayout::kCardGap;   /* between tiles */
constexpr float kLeastWidth = 250.0f; /* a tile is never narrower: past it, one column less */
constexpr float kLeastHeight = 112.0f, kMostHeight = 210.0f;
constexpr float kAspect = 1.9f;       /* the shape it tries to keep */
constexpr int kMostColumns = 6;

struct Grid {
  int columns = 1, rows = 1;
  float w = 0.0f, h = 0.0f;   /* each tile */
  bool tall = false;          /* room for the icon above the name; otherwise the icon goes beside it */
};

/* how many columns of at least kLeastWidth (times the monitor's scale) fit in `width` */
inline int widest(float width, float scale = 1.0f) { return panellayout::cardColumns(width, scale, kLeastWidth, kMostColumns); }

/* `n` tiles in a box `width` wide with `height` free below them. Of the column counts that fit, the one whose tiles come nearest to
   kAspect while all the rows fit; with no count that fits them all, the widest (the list scrolls) */
inline Grid layout(float width, float height, int n, float scale = 1.0f) {
  Grid best;
  float bestScore = 1e30f;
  const int most = widest(width, scale);
  for (int c = std::min(2, most); c <= most; c++) {
    Grid g;
    g.columns = c;
    g.rows = (std::max(1, n) + c - 1) / c;
    g.w = (width - kGap * (float)(c - 1)) / (float)c;
    g.h = std::clamp((height - kGap * (float)(g.rows - 1)) / (float)g.rows, kLeastHeight, kMostHeight);
    const bool fits = (float)g.rows * g.h + kGap * (float)(g.rows - 1) <= height + 0.5f;
    const float score = std::fabs(g.w / g.h - kAspect) + (fits ? 0.0f : 100.0f + (float)g.rows);
    if (score < bestScore) bestScore = score, best = g;
  }
  best.tall = best.h >= 140.0f;
  return best;
}

}  // namespace settingsgrid

/* (3.0.5x) Ajustes is one list with every section after the other, and the strip outside its edge is its index, as Juegos' letters are
   (Rodolfo: «Esos botones no hacen mucho, ¿puedes implementarlos y con cambios más o menos como el scrollbar de los juegos?», «igual
   muévelos a un lado», «que como la scrollbar puedas deslizar el click»). Each section has an anchor, the scroll that shows it from the
   top; those near the end, which can never reach the top, share the last stretch of the scroll evenly, so each one still has its own
   place. Between two anchors the reader is part way from one section to the next: the strip's light slides with it, and dragging along
   the strip goes back the same way */
namespace settingsindex {

constexpr float kStep = 36.0f;   /* at most this far apart on the strip: icons, larger than letters */

/* each section's anchor, from where its heading starts (`starts`, growing) and the most the list scrolls (`most`) */
inline std::vector<float> anchors(const std::vector<float> &starts, float most) {
  std::vector<float> a(starts.size());
  most = std::max(0.0f, most);
  size_t m = 0;   /* the first that cannot come to the top */
  while (m < starts.size() && starts[m] < most) a[m] = std::max(0.0f, starts[m]), m++;
  const float from = m > 0 ? a[m - 1] : 0.0f;
  const size_t rest = starts.size() - m;
  for (size_t j = 0; j < rest; j++) a[m + j] = from + (most - from) * (float)(j + 1) / (float)rest;
  return a;
}

/* where the reader is, scrolled `scroll`: section k plus how far towards the next (0 before the first; -1 with no sections) */
inline float at(const std::vector<float> &starts, float scroll, float most) {
  const std::vector<float> a = anchors(starts, most);
  if (a.empty()) return -1.0f;
  if (scroll <= a[0]) return 0.0f;
  for (size_t k = 0; k + 1 < a.size(); k++)
    if (scroll < a[k + 1]) return (float)k + (a[k + 1] > a[k] ? (scroll - a[k]) / (a[k + 1] - a[k]) : 0.0f);
  return (float)(a.size() - 1);
}

/* the section the reader is in (at() rounded down, with a little slack so a jump to one never shows the one before) */
inline int here(float place) { return place < 0.0f ? -1 : (int)std::floor(place + 0.02f); }

/* the scroll for a place on the strip (k plus a part): the way back of at() */
inline float scrollFor(const std::vector<float> &starts, float place, float most) {
  const std::vector<float> a = anchors(starts, most);
  if (a.empty()) return 0.0f;
  place = std::max(0.0f, std::min((float)(a.size() - 1), place));
  const size_t k = (size_t)std::floor(place);
  if (k + 1 >= a.size()) return a.back();
  return a[k] + (a[k + 1] - a[k]) * (place - (float)k);
}

}  // namespace settingsindex
