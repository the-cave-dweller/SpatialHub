/* pinned_tabs.h — (3.0.58) the tab row, chosen by each user. Rodolfo: pinned tabs managed as independent menus, and with that no element
   repeated across menus: a pinned section is the same section, not a copy.

   A tab is a key: the hub's own pages ("3d", "juegos", "integraciones", "efectos", "fondos"), Ajustes ("ajustes", always there and never
   taken out) and each of Ajustes' own sections ("ajustes:display", "ajustes:smoothness"…). The list is the row, in its order. Factory:
   3D (only with a lens monitor), Juegos, Integraciones and Ajustes, in the order the user had left the old tabs in. Saved per user in
   ~/.config/spatialhub/pestanas-fijadas (util.cpp). Header-only and pure; tools/test_pinned_tabs.cpp */
#pragma once

#include <algorithm>
#include <string>
#include <vector>

#include "settings_sections.h"

namespace pinnedtabs {

constexpr int kMost = 9;              /* never more in the row: past it, the ↑ is grey and says why */
constexpr int kSectionTab = 64;       /* an Ajustes section's tab number: kSectionTab + its settingssections::Section */
constexpr const char *kSettings = "ajustes";

/* the hub's tab number for a key; -1 unknown */
inline int tabOf(const std::string &key) {
  static const char *const own[] = {"3d", "juegos", "integraciones", "ajustes", "", "efectos", "fondos"};
  for (int i = 0; i < 7; i++)
    if (*own[i] && key == own[i]) return i;
  if (key.rfind("ajustes:", 0) == 0) {
    const int s = settingssections::byKey(key.substr(8));
    if (settingssections::ownPage(s)) return kSectionTab + s;
  }
  return -1;
}
/* and back */
inline std::string keyOf(int tab) {
  static const char *const own[] = {"3d", "juegos", "integraciones", "ajustes", "", "efectos", "fondos"};
  if (tab >= 0 && tab < 7) return own[tab];
  if (tab >= kSectionTab && tab < kSectionTab + settingssections::kCount && settingssections::ownPage(tab - kSectionTab))
    return std::string("ajustes:") + settingssections::info(tab - kSectionTab).key;
  return {};
}

/* a list as it may be: known keys, each once, Ajustes in it */
inline std::vector<std::string> normal(const std::vector<std::string> &v) {
  std::vector<std::string> out;
  for (const std::string &k : v)
    if (tabOf(k) >= 0 && std::find(out.begin(), out.end(), k) == out.end() && (int)out.size() < kMost) out.push_back(k);
  if (std::find(out.begin(), out.end(), kSettings) == out.end()) {
    if ((int)out.size() >= kMost) out.pop_back();
    out.push_back(kSettings);
  }
  return out;
}

/* the factory row: 3D with a lens monitor, Juegos, Integraciones, Ajustes, in the order of `oldOrder` (the old tabs' names, util.cpp's
   panel-pestanas) where it has them */
inline std::vector<std::string> defaults(bool lens, const std::vector<std::string> &oldOrder = {}) {
  std::vector<std::string> base;
  if (lens) base.push_back("3d");
  for (const char *k : {"juegos", "integraciones", kSettings}) base.push_back(k);
  std::vector<std::string> out;
  for (const std::string &k : oldOrder)
    if (std::find(base.begin(), base.end(), k) != base.end() && std::find(out.begin(), out.end(), k) == out.end()) out.push_back(k);
  for (const std::string &k : base)
    if (std::find(out.begin(), out.end(), k) == out.end()) out.push_back(k);
  return out;
}

inline bool pinned(const std::vector<std::string> &v, const std::string &key) { return std::find(v.begin(), v.end(), key) != v.end(); }
inline bool full(const std::vector<std::string> &v) { return (int)v.size() >= kMost; }

/* pins it at the end, or takes it out; false when nothing changes (Ajustes, an unknown key, or the row full) */
inline bool toggle(std::vector<std::string> &v, const std::string &key) {
  if (key == kSettings || tabOf(key) < 0) return false;
  const auto at = std::find(v.begin(), v.end(), key);
  if (at != v.end()) {
    v.erase(at);
    return true;
  }
  if (full(v)) return false;
  v.push_back(key);
  return true;
}

/* the one at `from` to `to` (places in the list) */
inline void move(std::vector<std::string> &v, int from, int to) {
  if (from < 0 || from >= (int)v.size() || to < 0 || to >= (int)v.size() || from == to) return;
  const std::string k = v[(size_t)from];
  v.erase(v.begin() + from);
  v.insert(v.begin() + to, k);
}

}  // namespace pinnedtabs
