/* settings_sections.h — (3.0.30) Ajustes as a home of tiles that open sections. Rodolfo: «siento muy atascados los ajustes, ¿conviene que
   metas todo en íconos que abran secciones? Algo más elegante», and of the width: «todo el menú debería aprovechar esa parte de la escala
   cuando puede».

   The sections, their keys (what prefs remembers and `SPATIALHUB_HUD_SETTINGS` asks for), their names and icons, and the rule that lays
   the tiles out: the columns come from the width the card has, in the hub's points (so a screen at a higher scale, with fewer points,
   gets fewer), and the tiles share the available height. Header-only and pure; tools/test_settings_sections.cpp */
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
      {"offload", "Distribuidor de carga entre tarjetas", -1},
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
   gap, with short horizontal tiles. All in the hub's points */
namespace settingsgrid {

constexpr float kGap = panellayout::kCardGap;   /* between tiles */
constexpr float kLeastWidth = 270.0f; /* a tile is never narrower: past it, one column less (3.2.10: from 250) */
/* (3.2.4) Rodolfo: «los mosaicos desperdician espacio vertical y el ícono es muy grande»: a horizontal card, the icon on the left and
   the name with its state to the right. (3.2.10) «vuelve otra vez más llamativo el de ajustes, con animaciones básicas al pasar el cursor
   y espacios bien aprovechados»: the rows take the height there is, between kLeastHeight and kMostHeight, so the tiles fill the card
   without stretching into empty boxes; kTileHeight is the least */
constexpr float kLeastHeight = 100.0f, kMostHeight = 156.0f;   /* (3.2.10) «más vistoso y grande»: from 84-136 */
constexpr float kTileHeight = kLeastHeight;
constexpr int kMostColumns = 6;

struct Grid {
  int columns = 1, rows = 1;
  float w = 0.0f, h = 0.0f;   /* each tile */
  bool tall = false;          /* kept for callers: tiles are always compact now */
};

/* how many columns of at least kLeastWidth (times the monitor's scale) fit in `width` */
inline int widest(float width, float scale = 1.0f) { return panellayout::cardColumns(width, scale, kLeastWidth, kMostColumns); }

/* `n` tiles in a box `width` wide with `height` free below their top: as many columns as fit (never more than there are tiles), and the
   rows share that height, each between kLeastHeight and kMostHeight (the list scrolls if even the least does not fit) */
inline Grid layout(float width, float height, int n, float scale = 1.0f) {
  Grid g;
  g.columns = std::max(1, std::min(widest(width, scale), std::max(1, n)));
  g.rows = (std::max(1, n) + g.columns - 1) / g.columns;
  g.w = (width - kGap * (float)(g.columns - 1)) / (float)g.columns;
  g.h = std::floor(std::clamp((height - kGap * (float)(g.rows - 1)) / (float)g.rows, kLeastHeight, kMostHeight));
  return g;
}

/* (3.2.4) «Páginas propias» in a slim column on the side opposite the tab bar, when the card is wide enough: tabs on the right → the column
   on the left, and the reverse. `tabsSide` as pinnedtabs::Side (Top 0, Bottom 1, Left 2, Right 3); with a row of tabs, or too narrow
   a body, -1 (the group stays under the categories). Returns 0 for the column at the body's left, 1 at its right */
constexpr float kOwnColumnWidth = 264.0f, kOwnLeastBody = 780.0f;   /* (3.2.10) from 244, its tiles taller */
inline int ownColumnSide(int tabsSide, float bodyWidth, float scale = 1.0f) {
  if (tabsSide != 2 && tabsSide != 3) return -1;
  if (bodyWidth < kOwnLeastBody * std::max(1.0f, std::min(2.0f, scale))) return -1;
  return tabsSide == 3 ? 0 : 1;
}

/* A heading between two groups is not a focusable cell. Convert item offsets to grid offsets and back. */
inline int move(int count, int columns, int at, int dx, int dy, int heading) {
  if (heading >= 0 && at == heading) return -1;
  const int to = panellayout::gridMove(count, columns, at - (heading >= 0 && at > heading), dx, dy);
  return to + (heading >= 0 && to >= heading);
}

/* Uniform tiles need only the first cell and the two strides. Drawing and hit testing share the same coordinates. */
struct Home {
  Grid main, pages;
  panellayout::Cell heading;
  float mainX = 0, pageX = 0, pageY = 0, height = 0, rowGap = kGap;
  bool joined = false;

  panellayout::Cell category(int i) const {
    return {mainX + (float)(i % main.columns) * (main.w + kGap), (float)(i / main.columns) * (main.h + rowGap), main.w, main.h};
  }
  panellayout::Cell page(int i) const {
    return {pageX + (float)(i % pages.columns) * (pages.w + kGap), pageY + (float)(i / pages.columns) * (pages.h + kGap), pages.w, pages.h};
  }
};

constexpr float kShortHeight = 72.0f;   /* two lines of title, live state and padding */
inline Home home(float width, float height, int count, int links, float scale, int tabsSide, float labelWidth) {
  constexpr float title = 36.0f, slim = 54.0f;
  Home p;
  Grid &g = p.main;
  g = layout(width, height, count, scale);
  // Allow a full last row with the page group in its free cells. Keep wide names legible
  // by using one fewer column when the complete grid fits at normal height.
  if (links > 0) {
    const int total = count + links;
    for (int cols = g.columns; cols >= std::max(2, g.columns - 1); --cols) {
      if (links >= cols || total % cols != 0) continue;
      const int rows = total / cols;
      const float least = cols == g.columns ? title + slim : kLeastHeight;
      if (height < (float)rows * (least + kGap) - kGap) continue;
      g.columns = cols;
      g.rows = rows;
      g.w = (width + kGap) / (float)cols - kGap;
      p.joined = true;
      break;
    }
  }
  int side = -1;
  if (links > 1 && !p.joined && ownColumnSide(tabsSide, width, scale) >= 0) {
    const Grid narrower = layout(width - kOwnColumnWidth - kGap, height, count, scale);
    if (narrower.rows == g.rows) {
      side = ownColumnSide(tabsSide, width, scale);
      g = narrower;
      if (side == 0) p.mainX = kOwnColumnWidth + kGap;
    }
  }
  const bool below = links && !p.joined && side < 0;
  // A compact shortcut still leaves 144 points for the text beside its icon and arrow.
  const bool inlineLabel = below && width >= labelWidth + (float)links * (254.0f + kGap);
  p.pages = layout(side >= 0 ? kOwnColumnWidth : width, 0, links, scale);
  if (inlineLabel) {
    p.pages.columns = links;
    p.pages.rows = 1;
    p.pages.w = (width - labelWidth) / (float)links - kGap;
  }
  // Spend spare height on the shortcut's state first, then grow the main tiles up to a landscape aspect ratio.
  const float headingSpace = inlineLabel ? 0 : title;
  const float mainMinimum = (float)g.rows * (kLeastHeight + kGap) - kGap;
  p.pages.h = below && height >= mainMinimum + headingSpace + (float)p.pages.rows * (kLeastHeight + kGap) ? kLeastHeight : slim;
  const float reserved = below ? headingSpace + (float)p.pages.rows * (p.pages.h + kGap) : 0;
  if (height - reserved < mainMinimum) p.rowGap = 10;
  const float most = std::clamp(g.w / 1.9f, kMostHeight, 192.0f);
  g.h = std::floor(std::clamp((height - reserved + p.rowGap) / (float)g.rows - p.rowGap, kShortHeight, most));
  p.height = (float)g.rows * (g.h + p.rowGap) - p.rowGap;
  if (!links) return p;
  if (p.joined) {
    const auto slot = p.category(count);
    p.pageX = slot.x;
    p.pageY = slot.y + title;
    p.pages = {links, 1, g.w, g.h >= title + kShortHeight ? g.h - title : slim};
    p.heading = {slot.x, slot.y, width - slot.x, title};
  } else if (inlineLabel) {
    p.pageX = labelWidth + kGap;
    p.pageY = p.height + kGap;
    p.heading = {0, p.pageY + (p.pages.h - title) * 0.5f - 3.0f, labelWidth, title};
  } else {
    p.pageX = side == 1 ? width - kOwnColumnWidth : 0;
    p.pageY = (below ? p.height + kGap : 0) + title;
    p.heading = {p.pageX, p.pageY - title, below ? width : kOwnColumnWidth, title};
  }
  p.height = std::max(p.height, p.page(links - 1).y + p.pages.h);
  return p;
}

}  // namespace settingsgrid

/* (3.0.56) Ajustes is one list with every section after the other, and the strip outside its edge is its index, as Juegos' letters are
   (Rodolfo: «Esos botones no hacen mucho, ¿puedes implementarlos y con cambios más o menos como el scrollbar de los juegos?», «igual
   muévelos a un lado», «que como la scrollbar puedas deslizar el click»). Each section has an anchor, the scroll that shows it from the
   top; those near the end, which can never reach the top, share the last stretch of the scroll evenly, so each one still has its own
   place. Dragging along the strip goes between two anchors as the pointer goes between their icons (scrollFor); the icon in the accent, the title and
   the fading follow focus(), which crosses over only near the next anchor */
namespace settingsindex {

constexpr float kStep = 36.0f;   /* at most this far apart on the strip: icons, larger than letters */

/* each section's anchor, from where its heading starts (`starts`, growing) and the most the list scrolls (`most`). (3.1) With the view's
   height (`view`) and where the list ends (`end`): the scroll that centres the section in the view (Rodolfo: «que la categoría al scrollear
   quede centrada, no que se vaya al tope o fondo»); one taller than the view, its heading a little under the top. Those that cannot get
   there share what is left evenly, so each one still has its own place */
constexpr float kTallMargin = 28.0f;   /* above the heading of a section taller than the view */
inline std::vector<float> anchors(const std::vector<float> &starts, float most, float view = 0.0f, float end = 0.0f) {
  std::vector<float> want(starts.size());
  most = std::max(0.0f, most);
  for (size_t k = 0; k < starts.size(); k++) {
    if (view <= 0.0f) {
      want[k] = starts[k];
      continue;
    }
    const float h = (k + 1 < starts.size() ? starts[k + 1] : std::max(end, starts[k])) - starts[k];
    want[k] = h > view * 0.9f ? starts[k] - kTallMargin : starts[k] + 0.5f * h - 0.5f * view;
  }
  std::vector<float> a(starts.size());
  size_t m = 0;   /* the first that cannot get where it wants */
  float last = -1.0f;
  while (m < want.size() && want[m] < most && std::max(0.0f, want[m]) > last) a[m] = last = std::max(0.0f, want[m]), m++;
  const float from = m > 0 ? a[m - 1] : 0.0f;
  const size_t rest = want.size() - m;
  for (size_t j = 0; j < rest; j++) a[m + j] = from + (most - from) * (float)(j + 1) / (float)rest;
  return a;
}
/* whether section k fits in the view, so centring it hides nothing (the gentle snap once the list stops) */
inline bool fits(const std::vector<float> &starts, int k, float view, float end) {
  if (k < 0 || (size_t)k >= starts.size() || view <= 0.0f) return false;
  const float h = ((size_t)k + 1 < starts.size() ? starts[(size_t)k + 1] : std::max(end, starts[(size_t)k])) - starts[(size_t)k];
  return h <= view * 0.9f;
}

/* the section the reader is in: the nearer one (focus() crosses over only near the next heading, so the title changes half way through
   the fading, as the next section becomes the clearer one) */
inline int here(float place) { return place < 0.0f ? -1 : (int)std::lround(place); }

/* (3.0.56) the section in focus, for the fading and the index's icon: k around its anchor, and k plus a part over kFade points of scroll
   half way to the next one's (the section nearest the view's middle, with centred anchors). Rodolfo: «que los elementos de la sección no
   enfocada se pierdan casi por completo a la vista, que se pongan transparentes» */
constexpr float kFade = 140.0f;
constexpr float kFaint = 0.12f, kFaintNotice = 0.30f;   /* how much is seen of a section out of focus, and of its notices */
inline float focus(const std::vector<float> &starts, float scroll, float most, float view = 0.0f, float end = 0.0f) {
  const std::vector<float> a = anchors(starts, most, view, end);
  if (a.empty()) return -1.0f;
  size_t cur = 0;
  for (size_t k = 0; k < a.size(); k++)
    if (a[k] <= scroll) cur = k;
  if (cur + 1 >= a.size()) return (float)cur;
  const float gap = a[cur + 1] - a[cur], span = std::min(kFade, gap);
  const float mid = view > 0.0f ? a[cur] + 0.5f * gap : a[cur + 1] - 0.5f * span;   /* without a view, as in 3.0.56: just before the next */
  const float t = span > 0.0f ? std::clamp((scroll - (mid - 0.5f * span)) / span, 0.0f, 1.0f) : 0.0f;
  return (float)cur + t;
}
/* how much of section k is in focus at `place` (focus()): 1 in it, 0 two sections away, crossing over between two */
inline float weight(float place, int k) { return place < 0.0f ? 1.0f : std::clamp(1.0f - std::fabs(place - (float)k), 0.0f, 1.0f); }
/* how opaque its rows are drawn; `notice`, a warning's badge, a bit more */
inline float seen(float place, int k, bool notice = false) {
  const float faint = notice ? kFaintNotice : kFaint;
  return faint + (1.0f - faint) * weight(place, k);
}

/* the scroll for a place on the strip (k plus a part): the way back of at() */
inline float scrollFor(const std::vector<float> &starts, float place, float most, float view = 0.0f, float end = 0.0f) {
  const std::vector<float> a = anchors(starts, most, view, end);
  if (a.empty()) return 0.0f;
  place = std::max(0.0f, std::min((float)(a.size() - 1), place));
  const size_t k = (size_t)std::floor(place);
  if (k + 1 >= a.size()) return a.back();
  return a[k] + (a[k + 1] - a[k]) * (place - (float)k);
}

}  // namespace settingsindex
