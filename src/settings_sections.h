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
