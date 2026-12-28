/* panel_layout.h — (v1.79) how the framed panel shares its room: the tabs at the top and the options at the bottom, both as wide as the
   interface, which is widened or narrowed by its edges; how much the tabs show follows that width. Rodolfo: «que abarquen toda el área de la
   interfaz», «que se pueda hacer más ancha de forma dinámica y que los tamaños de las pestañas se adapten con ella», and of the options
   «que se puedan arrastrar estaría muy bien». All in points of the design (those of a 1280 x 720 canvas). Alone: tools/prueba_panel_layout.cpp */
#pragma once

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace panellayout {

constexpr float kWidth = 1160.0f;       /* the least it comes with on a screen where it fits */
constexpr float kOfScreen = 0.74f, kMostFirst = 1760.0f;   /* (v1.80) what it comes with: that part of the screen, up to there */
constexpr float kNarrowest = 760.0f;
constexpr float kMargin = 84.0f;        /* on each side: the strip of letters of Juegos and the button under it */
constexpr float kTabs = 52.0f, kOptions = 52.0f, kGap = 10.0f, kBetween = 2.0f;
constexpr float kNames = 178.0f;        /* a tab this wide carries its name beside the icon */
constexpr float kOpen = 2.4f;           /* with icons alone, the chosen tab and the one under the mouse, times the others */
constexpr float kTwoColumns = 1400.0f;  /* from here on the sections go in two columns */

/* the widest the interface may be on a canvas `canvas` wide: leaving its margins, but never less than the one it comes with */
inline float widest(float canvas) { return std::max(std::min(kWidth, canvas - 24.0f), canvas - 2.0f * kMargin); }
/* (v1.80) the one it comes with, by the screen (Rodolfo: «que se decida el ancho inicial en base al tamaño del monitor»): on a wide one it is
   worth more room, with the sections in two columns; on a small or a 4:3 one, the usual */
inline float initial(float canvas) { return std::min(widest(canvas), std::max(kWidth, std::min(kMostFirst, std::round(canvas * kOfScreen)))); }
/* the width that was chosen (0 = none), as it goes on that canvas */
inline float width(float chosen, float canvas) {
  const float most = widest(canvas);
  return std::min(most, std::max(std::min(kNarrowest, most), chosen > 0.0f ? chosen : initial(canvas)));
}
/* dragging an edge (-1 the left one, 1 the right one) `by` points: the interface stays centred, so the other edge moves as much */
inline float dragged(float from, int side, float by, float canvas) { return width(std::max(1.0f, from + 2.0f * (float)side * by), canvas); }

/* ---- (v1.89) a wide screen ---- Rodolfo: «que en un display ultrawide la pestaña de juegos vaya fija en una de las mitades». On the desktop, from
   twice as wide as tall on, Juegos is always in sight in one half and the other tabs go in the other one. The gap between the two has room for
   its strip of letters, and `total` is what both and the gap take */
constexpr float kUltrawide = 2.0f, kHalfGap = 64.0f, kHalfSide = 64.0f, kHalfLeast = 600.0f, kHalfMost = 1220.0f, kHalvesOf = 0.86f;
inline bool ultrawide(float w, float h) { return h > 0.0f && w / h >= kUltrawide; }
inline float half(float total) { return (total - kHalfGap) * 0.5f; }
inline float widestHalves(float canvas) { return std::max(2.0f * kHalfLeast + kHalfGap, canvas - 2.0f * kHalfSide); }
inline float halvesWidth(float chosen, float canvas) {
  const float most = widestHalves(canvas), least = 2.0f * kHalfLeast + kHalfGap;
  return std::min(most, std::max(least, chosen > 0.0f ? chosen : std::max(2.0f * kHalfMost + kHalfGap, std::round(canvas * kHalvesOf))));
}
/* the covers in a row of that half: smaller ones, or three would fill it (Rodolfo: «se verian muy grandes») */
inline int coversHalf(float w) { return std::max(3, (int)std::floor((w + 8.0f) / 184.0f)); }

enum class Tabs { Icons, Names };
inline float share(float w, int n) { return n < 1 ? w : (w - kBetween * (float)(n - 1)) / (float)n; }
inline Tabs tabs(float w, int n) { return share(w, n) >= kNames ? Tabs::Names : Tabs::Icons; }

struct Span {
  float x = 0.0f, w = 0.0f;
};
/* where each tab goes, from 0 to `w`. Equal ones, except with icons alone: there the chosen one and the one the mouse is on are wider */
inline std::vector<Span> spread(float w, int n, Tabs how, int chosen, int under) {
  std::vector<Span> out((size_t)std::max(0, n));
  float total = 0.0f;
  auto weight = [&](int k) { return how == Tabs::Icons && (k == chosen || k == under) ? kOpen : 1.0f; };
  for (int k = 0; k < n; k++) total += weight(k);
  float x = 0.0f;
  for (int k = 0; k < n; k++) {
    const float each = (w - kBetween * (float)(n - 1)) * weight(k) / std::max(0.001f, total);
    out[(size_t)k] = {x, each};
    x += each + kBetween;
  }
  return out;
}
/* the tab under the mouse at `x` (-1 = none). It is told by where they are with none open under it: the one that opens holds the mouse
   still, so nothing flickers between two of them */
inline int under(float x, float w, int n, Tabs how, int chosen) {
  if (x < 0.0f || x > w) return -1;
  const std::vector<Span> at = spread(w, n, how, chosen, -1);
  for (int k = 0; k < n; k++)
    if (x < at[(size_t)k].x + at[(size_t)k].w + kBetween) return k;
  return n - 1;
}

/* the place an option being dragged would take, with its middle at `x` */
inline int place(float x, float w, int n) {
  if (n < 1) return 0;
  return std::max(0, std::min(n - 1, (int)std::floor(x / (share(w, n) + kBetween))));
}
/* the covers in a row: five with the usual width */
inline int covers(float w) { return std::max(3, (int)std::floor((w + 8.0f) / 232.0f)); }

/* ---- the options' order ---- */
/* `ids` in the order of `kept`; those it does not know stay behind, in their own */
inline std::vector<std::string> ordered(const std::vector<std::string> &ids, const std::vector<std::string> &kept) {
  std::vector<std::string> out;
  for (const std::string &k : kept)
    if (std::find(ids.begin(), ids.end(), k) != ids.end() && std::find(out.begin(), out.end(), k) == out.end()) out.push_back(k);
  for (const std::string &i : ids)
    if (std::find(out.begin(), out.end(), i) == out.end()) out.push_back(i);
  return out;
}
/* the one seen at `from` goes to the place `to` of those seen: next to the one that had it, so that those not seen now (the 3D ones on a 2D
   screen) keep their order too */
inline std::vector<std::string> moved(const std::vector<std::string> &all, const std::vector<std::string> &seen, int from, int to) {
  const int n = (int)seen.size();
  if (from < 0 || to < 0 || from >= n || to >= n || from == to) return all;
  std::vector<std::string> out = all;
  for (const std::string &s : seen)
    if (std::find(out.begin(), out.end(), s) == out.end()) out.push_back(s);
  const std::string one = seen[(size_t)from];
  out.erase(std::find(out.begin(), out.end(), one));
  out.insert(std::find(out.begin(), out.end(), seen[(size_t)to]) + (to > from ? 1 : 0), one);
  return out;
}

/* ---- the tabs' order (v1.86) ---- */
/* Rodolfo: «tambien permite cambiar el orden de las pestañas». Each tab keeps its number, which is what the rest of the panel knows it by;
   the file keeps names, so that it can be read */
constexpr int kGamepadTab = 7;
// Independent of the legacy tab numbers and the user-pinned settings sections.
constexpr int kDesktopHome = 63;
constexpr int kTabsThereAre = 8;
inline const char *tabName(int i) {
  static const char *const n[kTabsThereAre] = {"3d", "juegos", "integraciones", "ajustes", "fg", "efectos", "fondos", "gamepad"};
  return i >= 0 && i < kTabsThereAre ? n[i] : "";
}
/* the numbers in the order of `kept`; by default, the one they have always had, with Fondos next to 3D (2.0, Rodolfo: «que la pestaña de fondos
   vaya junto a la de 3d») */
inline std::vector<int> tabOrder(const std::vector<std::string> &kept) {
  std::vector<std::string> names;
  for (int i : {0, 6, 1, 5, 2, 3, 4, kGamepadTab}) names.push_back(tabName(i));
  std::vector<int> out;
  for (const std::string &name : ordered(names, kept))
    for (int i = 0; i < kTabsThereAre; i++)
      if (name == tabName(i)) out.push_back(i);
  return out;
}

/* ---- two columns ---- */
/* sections of those heights, one after the other: how many go on the left, so that the taller column is the shortest possible */
inline int onTheLeft(const std::vector<float> &heights) {
  float total = 0.0f, left = 0.0f, best = 1e30f;
  int where = (int)heights.size();
  for (float h : heights) total += h;
  for (size_t k = 0; k < heights.size(); k++) {
    left += heights[k];
    const float taller = std::max(left, total - left);
    if (taller < best - 0.5f) best = taller, where = (int)k + 1;
  }
  return where;
}

/* ---- a grid of cards (3.0.34) ----
   Rodolfo: «abarca mucho espacio la sección de plugins, … dos plugins o más por ancho, dependiendo de la escala del monitor» and «todo el menú
   debería aprovechar esa parte de la escala cuando puede». A section of small cards instead of one row each. Three pure functions, so any
   tab can use them (Hud::ItemPanel::Tarjeta is the first one that does):

     cols = cardColumns(width, scale)             how many cards fit in a row of `width` points of the design
     cells = cardGrid(x, y, width, cols, heights, &total)   where each card goes; a row is as tall as its tallest card
     next = gridMove(count, cols, from, dx, dy)   the D-pad on that grid: which card the focus goes to (-1: out of the grid, the caller scrolls)

   `scale` is the monitor's (KDE's) scale, 1 when there is none: at a bigger one the cards are asked more room, so a screen that magnifies
   (1.5 on a 4K) shows fewer, bigger cards, as a smaller one does. Alone: tools/prueba_panel_layout.cpp */
constexpr float kCardLeast = 420.0f;   /* the narrowest a card may be, at scale 1 */
constexpr float kCardGap = 12.0f;
constexpr int kCardColumnsMost = 4;
/* (3.0.36) `least` and `most`: another kind of card on the same rule (Ajustes' section tiles, settings_sections.h) */
inline int cardColumns(float width, float scale = 1.0f, float least = kCardLeast, int most = kCardColumnsMost) {
  least *= std::max(1.0f, std::min(2.0f, scale));
  return std::max(1, std::min(most, (int)std::floor((width + kCardGap) / (least + kCardGap))));
}
struct Cell {
  float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
};
/* cards of `heights`, left to right and then down, `cols` per row in a space `width` wide that starts at (x, y). `total` (if given) is the
   height they take, gaps included. Every card of a row is as tall as the tallest of that row, so the rows stay aligned */
inline std::vector<Cell> cardGrid(float x, float y, float width, int cols, const std::vector<float> &heights, float *total = nullptr) {
  cols = std::max(1, cols);
  const float w = (width - kCardGap * (float)(cols - 1)) / (float)cols;
  std::vector<Cell> out(heights.size());
  float at = y;
  for (size_t row = 0; row < heights.size(); row += (size_t)cols) {
    float h = 0.0f;
    for (size_t k = row; k < std::min(heights.size(), row + (size_t)cols); k++) h = std::max(h, heights[k]);
    for (size_t k = row; k < std::min(heights.size(), row + (size_t)cols); k++) out[k] = {x + (float)(k - row) * (w + kCardGap), at, w, h};
    at += h + kCardGap;
  }
  if (total) *total = heights.empty() ? 0.0f : at - kCardGap - y;
  return out;
}
/* the D-pad on `count` cards in rows of `cols`: left and right along the row (not past its ends: -1), up and down along the column; down from
   a column the last, shorter row does not have goes to that row's last card. -1 when there is nowhere to go that way */
inline int gridMove(int count, int cols, int from, int dx, int dy) {
  if (count <= 0 || cols < 1 || from < 0 || from >= count) return -1;
  const int row = from / cols, col = from % cols;
  if (dx != 0) {
    const int c = col + (dx > 0 ? 1 : -1);
    return c < 0 || c >= cols || row * cols + c >= count ? -1 : row * cols + c;
  }
  if (dy == 0) return -1;
  const int r = row + (dy > 0 ? 1 : -1);
  if (r < 0 || r * cols >= count) return -1;
  return std::min(r * cols + col, count - 1);
}

}  // namespace panellayout
