// The controller's X shortcut opens the same per-game integrations as the gear on a cover.
#pragma once

#include "pad_panel.h"

namespace padcover {

inline bool canOpen(const Hud::State &s) {
  return s.panel && s.pad && !s.padPointer && s.pestana == 1 && s.onDesktop && !s.halves &&
         s.pestanas.size() > 2 && !s.pestanas[2].empty() &&
         (s.pestanaGris.size() <= 1 || !s.pestanaGris[1]) && (s.pestanaGris.size() <= 2 || !s.pestanaGris[2]) &&
         !padpanel::menu(s) && !padpanel::modal(s) && !s.headCal.on && !s.gamepadTesting;
}

inline bool available(const Hud::State &s, int row) {
  if (!canOpen(s) || row < 0 || (size_t)row >= s.items.size()) return false;
  const auto &item = s.items[(size_t)row];
  return item.tipo == Hud::ItemPanel::Juego && !item.gris && !item.ayudas.empty() && !item.ayudas[0].empty();
}

// Carousel order is independent of the grid's store filter. Never use the row behind a carousel.
inline std::string target(const Hud::State &s, const std::vector<std::string> &ids, int row, const std::string &front) {
  if (s.padCarousel) return canOpen(s) && !front.empty() ? "juego:" + front : std::string();
  if (!available(s, row) || (size_t)row >= ids.size()) return {};
  const auto &id = ids[(size_t)row];
  return id.size() > 6 && id.rfind("juego:", 0) == 0 ? id : std::string();
}

// Favorites, recently played and the alphabetical list may all contain the same game.
inline int returnRow(const std::vector<std::string> &ids, int original, const std::string &id) {
  if (original >= 0 && (size_t)original < ids.size() && ids[(size_t)original] == id) return original;
  const auto it = std::find(ids.begin(), ids.end(), id);
  return it == ids.end() ? -1 : (int)(it - ids.begin());
}

}  // namespace padcover
