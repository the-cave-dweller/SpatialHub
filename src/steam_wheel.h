#pragma once

#include "util.h"
#include "wm.h"

#include <algorithm>

namespace steamwheel {

enum class Focus { Missing, Unassigned, Game, Viewer, Other };

inline Focus focus(const std::vector<WindowInfo> &windows, const WindowInfo &game, uint32_t viewerPid) {
  const auto usable = [](const WindowInfo &w) { return w.mapped && !w.minimized(); };
  const auto target = std::find_if(windows.begin(), windows.end(), [&](const WindowInfo &w) {
    return !game.uuid.empty() && w.uuid == game.uuid && w.pid == game.pid && usable(w);
  });
  if (target == windows.end()) return Focus::Missing;
  Focus active = target->active() ? Focus::Game : Focus::Unassigned;
  for (const auto &w : windows) {
    if (&w == &*target || !usable(w) || !w.active()) continue;
    if (active != Focus::Unassigned || viewerPid == 0 || w.pid != viewerPid ||
        !hubidentity::isViewerWindow(w.appId, w.title)) return Focus::Other;
    active = Focus::Viewer;
  }
  return active;
}

template <typename GameActive, typename StillActive, typename Wait, typename Shift, typename Tab>
bool sendChord(GameActive active, StillActive stillActive, Wait wait, Shift shift, Tab tab) {
  if (!active()) return false;
  shift(true);
  wait(20);
  const bool sent = stillActive();
  if (sent) {
    tab(true);
    wait(50);
    tab(false);
  }
  // Releases must reach the virtual device even if the game no longer has focus.
  shift(false);
  return sent;
}

}  // namespace steamwheel
