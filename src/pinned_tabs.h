/* pinned_tabs.h — (3.1) the tab row, chosen by each user. Rodolfo: pinned tabs managed as independent menus, and with that no element
   repeated across menus: a pinned section is the same section, not a copy.

   A tab is a key: the hub's own pages ("juegos", "integraciones", "efectos", "fondos", "gamepad"), Ajustes ("ajustes", always there and never
   taken out) and each of Ajustes' own sections ("ajustes:display", "ajustes:smoothness"…). The list is the row, in its order. Factory:
   Games, 3D (lens displays), Smoothness, Integrations and Settings, in the order the user had left the old tabs in. Saved per user in
   ~/.config/spatialhub/pestanas-fijadas (util.cpp). Header-only and pure; tools/test_pinned_tabs.cpp */
#pragma once

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

#include "settings_sections.h"

namespace pinnedtabs {

constexpr int kMost = 9;              /* never more in the row: past it, a tile brought to the row says why */
constexpr int kSectionTab = 64;       /* an Ajustes section's tab number: kSectionTab + its settingssections::Section */
constexpr const char *kSettings = "ajustes";

/* (3.1) the 3D page is Ajustes' «Pantalla y 3D» now (Rodolfo: «integra 3D a la de Pantalla y 3D»): its old key, saved in rows from
   before, is that section's */
inline constexpr const char *kDisplayKey = "ajustes:display";
inline std::string current(const std::string &key) { return key == "3d" ? std::string(kDisplayKey) : key; }

// Keep the old IDs readable for shortcuts and saved layouts. Preview pages live only on the quick rail.
inline constexpr int kNeuralPage = kSectionTab + settingssections::Neural;
inline constexpr int kQuickPages[] = {5, 6, kNeuralPage};
inline bool quickPage(int tab) { return tab == 5 || tab == 6 || tab == kNeuralPage; }
inline bool alwaysInSight(const std::string &key) { return key == "efectos" || key == "fondos" || key == "ajustes:neural"; }
inline bool pinnable(const std::string &key) { return !alwaysInSight(key); }
inline bool sectionTab(int s) { return settingssections::ownPage(s) || s == settingssections::Neural; }

/* the hub's tab number for a key; -1 unknown */
inline int tabOf(const std::string &keyAsSaved) {
  static const char *const own[] = {"", "juegos", "integraciones", "ajustes", "", "efectos", "fondos", "gamepad"};
  const std::string key = current(keyAsSaved);
  for (int i = 0; i <= panellayout::kGamepadTab; i++)
    if (*own[i] && key == own[i]) return i;
  if (key.rfind("ajustes:", 0) == 0) {
    const int s = settingssections::byKey(key.substr(8));
    if (sectionTab(s)) return kSectionTab + s;
  }
  return -1;
}
/* and back */
inline std::string keyOf(int tab) {
  static const char *const own[] = {kDisplayKey, "juegos", "integraciones", "ajustes", "", "efectos", "fondos", "gamepad"};   /* 0, the old 3D page */
  if (tab >= 0 && tab <= panellayout::kGamepadTab) return own[tab];
  if (tab >= kSectionTab && tab < kSectionTab + settingssections::kCount && sectionTab(tab - kSectionTab))
    return std::string("ajustes:") + settingssections::info(tab - kSectionTab).key;
  return {};
}

/* a list as it may be: known keys, each once, Ajustes in it */
inline std::vector<std::string> normal(const std::vector<std::string> &v) {
  std::vector<std::string> out;
  for (const std::string &saved : v) {
    const std::string k = current(saved);
    if (tabOf(k) >= 0 && pinnable(k) && std::find(out.begin(), out.end(), k) == out.end() && (int)out.size() < kMost) out.push_back(k);
  }
  if (std::find(out.begin(), out.end(), kSettings) == out.end()) {
    if ((int)out.size() >= kMost) out.pop_back();
    out.push_back(kSettings);
  }
  return out;
}

// Factory tabs follow the saved order, with Settings last.
inline std::vector<std::string> defaults(bool lens, const std::vector<std::string> &oldOrder = {}) {
  std::vector<std::string> base{"juegos"};
  if (lens) base.push_back(kDisplayKey);   /* (3.1) «3D»: Ajustes' «Pantalla y 3D», pinned */
  base.push_back("ajustes:smoothness");
  base.push_back("integraciones");
  std::vector<std::string> out;
  for (const std::string &saved : oldOrder) {
    const std::string k = current(saved);
    if (std::find(base.begin(), base.end(), k) != base.end() && std::find(out.begin(), out.end(), k) == out.end()) out.push_back(k);
  }
  for (const std::string &k : base)
    if (std::find(out.begin(), out.end(), k) == out.end()) out.push_back(k);
  out.push_back(kSettings);
  return out;
}
// A removed settings shortcut must not open as an invisible startup tab.
// This applies only to the saved preference. Explicit page requests bypass it.
inline int startupTab(int saved, const std::vector<std::string> &pins) {
  if (saved < 0 || saved == panellayout::kDesktopHome || quickPage(saved)) return 1;
  if (saved == 0) saved = tabOf(kDisplayKey);
  if (saved == 4) saved = tabOf("ajustes:smoothness");
  if (saved == 1 || saved == 3 || saved == panellayout::kGamepadTab) return saved;
  // Plugin pages are registered later and are checked against the actual page list.
  if (saved > panellayout::kGamepadTab && saved < panellayout::kDesktopHome) return saved;
  const auto row = pins.empty() ? defaults(true) : normal(pins);
  return std::any_of(row.begin(), row.end(), [&](const auto &key) { return tabOf(key) == saved; }) ? saved : 1;
}

inline bool pinned(const std::vector<std::string> &v, const std::string &key) { return std::find(v.begin(), v.end(), key) != v.end(); }
inline bool full(const std::vector<std::string> &v) { return (int)v.size() >= kMost; }

/* pins it at the end (before Ajustes when that is the last), or takes it out; false when nothing changes (Ajustes, an unknown key, or the row full) */
inline bool toggle(std::vector<std::string> &v, const std::string &key) {
  if (key == kSettings || tabOf(key) < 0 || !pinnable(key)) return false;
  const auto at = std::find(v.begin(), v.end(), key);
  if (at != v.end()) {
    v.erase(at);
    return true;
  }
  if (full(v)) return false;
  v.insert(!v.empty() && v.back() == kSettings ? v.end() - 1 : v.end(), key);   /* (3.1) Ajustes stays the last */
  return true;
}

/* the one at `from` to `to` (places in the list) */
inline void move(std::vector<std::string> &v, int from, int to) {
  if (from < 0 || from >= (int)v.size() || to < 0 || to >= (int)v.size() || from == to) return;
  const std::string k = v[(size_t)from];
  v.erase(v.begin() + from);
  v.insert(v.begin() + to, k);
}

/* the key pinned at place `at` of the row (0 = first; past the end, the last place) */
inline bool pinAt(std::vector<std::string> &v, const std::string &key, int at) {
  if (key == kSettings || tabOf(key) < 0 || !pinnable(key) || pinned(v, key) || full(v)) return false;
  const int last = !v.empty() && v.back() == kSettings ? (int)v.size() - 1 : (int)v.size();   /* Ajustes stays the last */
  v.insert(v.begin() + std::clamp(at, 0, last), key);
  return true;
}

/* ---- (3.1) the row managed by dragging alone ----
   Rodolfo: «que para las pestañas sea todo de arrastrar, no de un botón, igual para ponerlas abajo», and then: the row goes to any of the
   panel's four edges, a column on the left or the right. What a drag would do if it were let go where the
   pointer is, all in the frame's points. A tab dragged along its row moves in it; pulled away into the content it leaves the row; a
   category's tile brought onto the row is pinned where it falls; a tab or the row's empty ground taken to another edge of the frame carries
   the whole row there */
enum class Side { Top = 0, Bottom = 1, Left = 2, Right = 3 };
constexpr Side kFactorySide = Side::Top;
// Left and split columns in landscape share one icon width. The factory
// right column keeps labels when its localized names fit the available space.
inline bool columnLabels(bool landscape, bool left, bool right, float widest, float budget) {
  return (left || right) && !(landscape && left) && widest <= budget;
}

// Size the shortcuts together, independently of the number of pinned tabs. A narrow icon rail
// grows only as far as needed for one row of 28-point targets with the usual gaps.
struct QuickRow {
  float width, side;
};
inline QuickRow quickRow(float width, float preferred, float gap, float scale, int count) {
  if (count <= 0) return {width, 0.0f};
  const float gaps = (float)(count - 1) * gap;
  const float share = std::floor((width - gaps) / (float)count);
  const float side = std::min(preferred, std::max(28.0f * scale, share));
  return {std::max(width, (float)count * side + gaps), side};
}

inline bool upright(Side s) { return s == Side::Left || s == Side::Right; }
enum class Drag { Tab, Tile, Row };
enum class Drop { None, Reorder, Unpin, Pin, Full, ToTop, ToBottom, ToLeft, ToRight, KeepSettings, TabToTop, TabToBottom, TabToSide };
struct DragPlace {
  float x = 0.0f, y = 0.0f;                                    /* the pointer */
  float rowX = 0.0f, rowY = 0.0f, rowW = 0.0f, rowH = 0.0f;    /* the row (or column) as it is */
  float left = 0.0f, top = 0.0f, right = 0.0f, bottom = 0.0f;  /* the frame's edges */
  Side side = kFactorySide;
};
constexpr float kEdgeBand = 72.0f;   /* this near another edge of the frame the row goes there */
constexpr float kRowReach = 0.9f;    /* times the row's thickness around it: still on the row */
inline bool onRow(const DragPlace &p) {
  const float reach = kRowReach * (upright(p.side) ? p.rowW : p.rowH);
  return p.x >= p.rowX - reach && p.x <= p.rowX + p.rowW + reach && p.y >= p.rowY - reach && p.y <= p.rowY + p.rowH + reach;
}
/* the edge of the frame the pointer is near, other than the row's own; -1 none. With two near (a corner) the nearer one */
inline int edgeNear(const DragPlace &p) {
  const float d[4] = {p.y - p.top, p.bottom - p.y, p.x - p.left, p.right - p.x};
  int best = -1;
  for (int k = 0; k < 4; k++)
    if (k != (int)p.side && d[k] <= kEdgeBand && (best < 0 || d[k] < d[best])) best = k;
  return best;
}
inline Drop toEdge(int k) { return k == 0 ? Drop::ToTop : k == 1 ? Drop::ToBottom : k == 2 ? Drop::ToLeft : Drop::ToRight; }
inline Drop drop(Drag what, const DragPlace &p, const std::string &key, const std::vector<std::string> &row) {
  if (what != Drag::Tile && !onRow(p))
    if (const int e = edgeNear(p); e >= 0) return toEdge(e);
  if (what == Drag::Row) return Drop::None;
  if (what == Drag::Tile) {
    if (!onRow(p) || key.empty() || tabOf(key) < 0 || !pinnable(key) || pinned(row, key)) return Drop::None;
    return full(row) ? Drop::Full : Drop::Pin;
  }
  if (onRow(p)) return Drop::Reorder;
  return key == kSettings ? Drop::KeepSettings : Drop::Unpin;
}
inline Side sideOf(Drop d, Side was) {
  return d == Drop::ToTop ? Side::Top : d == Drop::ToBottom ? Side::Bottom : d == Drop::ToLeft ? Side::Left : d == Drop::ToRight ? Side::Right : was;
}
/* the saved word for a side, and back (~/.config/spatialhub/pestanas-sitio; nothing saved = the factory one) */
inline const char *sideWord(Side s) { return s == Side::Top ? "arriba" : s == Side::Bottom ? "abajo" : s == Side::Right ? "derecha" : "izquierda"; }
inline Side sideNamed(const std::string &w) {
  return w == "arriba" ? Side::Top : w == "abajo" ? Side::Bottom : w == "derecha" ? Side::Right : w == "izquierda" ? Side::Left : kFactorySide;
}

/* Only an individually moved tab gets an explicit edge. A single sequence orders entries that share a physical edge,
   including primary and explicit tabs when the primary row is horizontal. */
enum class Band { Primary, Top, Bottom, Left };
inline Side edgeOf(Band band, Side primary) {
  if (band == Band::Top) return Side::Top;
  if (band == Band::Bottom) return Side::Bottom;
  if (band == Band::Left) return Side::Left;
  return primary;
}
inline Band bandAt(Side side) { return side == Side::Top ? Band::Top : side == Side::Bottom ? Band::Bottom : side == Side::Left ? Band::Left : Band::Primary; }
inline bool acceptsSide(int side, Side primary) {
  return side == int(Side::Top) || side == int(Side::Bottom) || side == int(Side::Left) || side == int(primary);
}
struct Tab {
  int id;
  std::string key;
};
struct Placement {
  std::string key;
  Band band = Band::Primary;
};
inline std::string keyFor(const std::vector<Tab> &tabs, int id) {
  for (const Tab &tab : tabs)
    if (tab.id == id) return tab.key;
  return {};
}
struct Layout {
  std::vector<std::string> pins;  /* the original single row's pin membership/order; empty uses the current screen's defaults */
  std::vector<Placement> order;   /* empty until the first horizontal tab drop */

  bool split() const { return !order.empty(); }
  auto find(const std::string &key) const {
    return std::find_if(order.begin(), order.end(), [&](const Placement &entry) { return entry.key == key; });
  }
  Band bandOf(const std::string &key) const {
    const auto at = find(key);
    return at == order.end() ? Band::Primary : at->band;
  }
  void include(const std::vector<Tab> &tabs) {
    for (const Tab &tab : tabs)
      if (find(tab.key) == order.end()) order.push_back({tab.key, Band::Primary});
  }
  void remove(const std::string &key) {
    const auto at = find(key);
    if (at != order.end()) order.erase(at);
  }
  void place(const std::string &key, Band band, const std::string &before, Side primary) {
    const auto at = find(key);
    if (key == before && at != order.end() && edgeOf(at->band, primary) == edgeOf(band, primary)) {
      order[size_t(at - order.begin())].band = band;
      return;
    }
    remove(key);
    const auto anchor = find(before);
    order.insert(anchor != order.end() && edgeOf(anchor->band, primary) == edgeOf(band, primary) ? anchor : order.end(), {key, band});
  }
  bool moveTab(const std::vector<Tab> &tabs, int id, int side, int before, Side primary) {
    if (!acceptsSide(side, primary) || (!split() && upright(primary) && side == int(primary))) return false;
    const std::string key = keyFor(tabs, id);
    if (key.empty()) return false;
    include(tabs);
    place(key, bandAt(Side(side)), keyFor(tabs, before), primary);
    return true;
  }

  /* Filter for this screen without editing the saved sequence. New pages inherit the primary edge.
     Explicit and inherited tabs on the same horizontal edge keep their interleaved order. */
  void project(const std::vector<Tab> &available, Side primary, std::vector<int> &all,
               std::vector<int> &top, std::vector<int> &bottom, std::vector<int> &left) const {
    all.clear();
    top.clear();
    bottom.clear();
    left.clear();
    if (!split()) {
      for (const Tab &tab : available) all.push_back(tab.id);
      return;
    }
    std::vector<int> lateral, lower;
    auto add = [&](int id, Band band) {
      if (band == Band::Left) left.push_back(id);
      if (band == Band::Top) top.push_back(id);
      if (band == Band::Bottom) bottom.push_back(id);
      const Side edge = edgeOf(band, primary);
      auto &row = edge == Side::Top ? all : edge == Side::Bottom ? lower : lateral;
      row.push_back(id);
    };
    for (const Placement &entry : order) {
      const auto at = std::find_if(available.begin(), available.end(), [&](const Tab &tab) { return tab.key == entry.key; });
      if (at != available.end()) add(at->id, entry.band);
    }
    for (const Tab &tab : available)
      if (find(tab.key) == order.end()) add(tab.id, Band::Primary);
    all.insert(all.end(), lateral.begin(), lateral.end());
    all.insert(all.end(), lower.begin(), lower.end());
  }
};

/* The unquoted pin list at the front is still readable by older panels. With factory membership it is a snapshot
   for those readers; this panel keeps deriving the defaults from the available displays and the old tab order. */
inline std::string formatLayout(const Layout &layout, const std::vector<std::string> &factoryPins) {
  std::ostringstream out;
  const bool factory = layout.pins.empty();
  if (!factory || layout.split())
    for (const std::string &key : factory ? factoryPins : layout.pins) out << key << '\n';
  if (layout.split()) {
    out << "[tab-bands] " << (factory ? "factory" : "pinned") << '\n';
    for (const Placement &p : layout.order)
      out << (p.band == Band::Top ? "top" : p.band == Band::Bottom ? "bottom" : p.band == Band::Left ? "left" : "primary") << ' ' << std::quoted(p.key) << '\n';
  }
  return out.str();
}
inline Layout parseLayout(const std::string &text) {
  Layout layout;
  std::istringstream in(text);
  std::string key, membership;
  while (in >> key && key != "[tab-bands]") layout.pins.push_back(key);
  if (!(in >> membership) || (membership != "factory" && membership != "pinned")) return layout;
  std::string band;
  while (in >> band >> std::quoted(key)) {
    if (band != "primary" && band != "top" && band != "bottom" && band != "left") continue;
    key = current(key);
    if (!key.empty() && pinnable(key) && layout.find(key) == layout.order.end())
      layout.order.push_back({key, band == "top" ? Band::Top : band == "bottom" ? Band::Bottom : band == "left" ? Band::Left : Band::Primary});
  }
  if (layout.split() && membership == "factory") layout.pins.clear();
  return layout;
}
/* LB / RB: the tab after (dir > 0) or before `current` among those seen, in the row's order, skipping those that do not open (grey); round
   past the ends. One press is always one tab: from a page not in the row, the first (RB) or the last (LB). -1 with none that opens */
inline int cycle(const std::vector<int> &seen, const std::vector<bool> &opens, int current, int dir) {
  std::vector<int> open;
  for (size_t k = 0; k < seen.size(); k++)
    if (!quickPage(seen[k]) && (k >= opens.size() || opens[k])) open.push_back(seen[k]);
  if (open.empty()) return -1;
  const auto at = std::find(open.begin(), open.end(), current);
  if (at == open.end()) return dir > 0 ? open.front() : open.back();
  const long n = (long)open.size(), k = ((at - open.begin()) + (dir > 0 ? 1 : -1) + n) % n;
  return open[(size_t)k];
}

/* where something let go at `x` falls among tabs whose middles are `middles` along the row (left to right, or top to bottom in a column): the
   number of them before it */
inline int slotAt(float x, const std::vector<float> &middles) {
  int n = 0;
  for (float m : middles) n += x > m ? 1 : 0;
  return n;
}

}  // namespace pinnedtabs
