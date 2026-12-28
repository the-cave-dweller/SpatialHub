#pragma once
#include "desk3d.h"

namespace desk3d {
// A hidden dock is still present in KWin. Its geometry identifies the Plasma
// estimate that must be removed, including when it was hidden at startup.
struct DockState {
  Window box;
  bool hidden = false;
  bool operator==(const DockState &o) const { return box == o.box && hidden == o.hidden; }
};

struct PanelLayout {
  std::vector<Window> fallback;
  std::map<std::string, Window> visible;
  size_t hidden = 0;

  static PanelLayout match(const std::vector<Window> &configured, const std::map<std::string, DockState> &docks,
                           const Display &screen) {
    PanelLayout out;
    std::vector<std::string> used;
    for (const auto &p : configured) {
      const DockState *best = nullptr;
      double score = 0.0;
      for (const auto &item : docks) {
        const auto &d = item.second;
        const auto &b = d.box;
        if (areaOn(b, screen) <= 0 || std::find(used.begin(), used.end(), b.uuid) != used.end()) continue;
        // Floating themes add padding. Match by overlap, not side or caption:
        // two panels may share the top edge and the same synthetic name.
        const int dx = std::min(p.x+p.w, b.x+b.w) - std::max(p.x, b.x);
        const int dy = std::min(p.y+p.h, b.y+b.h) - std::max(p.y, b.y);
        if (dx <= 0 || dy <= 0 || std::abs(p.h-b.h) > std::max(24, p.h/3) ||
            std::abs(p.w-b.w) > std::max(24, p.w/3)) continue;
        const double overlap = double(dx)*dy;
        const double a = double(p.w)*p.h, c = double(b.w)*b.h;
        if (overlap < 0.6*std::min(a,c)) continue;
        const double ratio = overlap / (a+c-overlap);
        if (ratio > score) best = &d, score = ratio;
      }
      if (!best) {
        out.fallback.push_back(p);
        continue;
      }
      used.push_back(best->box.uuid);
      if (best->hidden) ++out.hidden;
      else out.visible.emplace(best->box.uuid, best->box);
    }
    return out;
  }
};

// Only the capture scene is gated. Keep the depth of actual controls pinned
// immediately, even during Plasma's show/hide animation.
struct StaticFronts {
  struct Entry { Window box; double ready; };
  std::map<std::string, Entry> previous;
  double wake = -1;
  bool due(double t) const { return wake >= 0 && t >= wake; }

  size_t prepare(std::vector<Window> &stack, const PanelLayout &layout, double t, bool dragging) {
    stack.erase(std::remove_if(stack.begin(), stack.end(), [&](const Window &v) {
      return v.uuid.compare(0, 6, "panel ") == 0 || layout.visible.count(v.uuid);
    }), stack.end());
    const size_t first = stack.size();
    for (const auto &dock : layout.visible) stack.push_back(dock.second);
    std::map<std::string, Entry> current;
    wake = -1;
    for (auto &v : stack) {
      if (!v.above || v.flat || v.dodges) continue;
      // A dock gets a fresh capture on each show or geometry change.
      // Request it now, even during a drag, without a second 350 ms gate.
      if (layout.visible.count(v.uuid)) {
        current.emplace(v.uuid, Entry{v,0});
        continue;
      }
      const auto it = previous.find(v.uuid);
      const double ready = it != previous.end() && it->second.box == v ? it->second.ready : t + 0.350;
      current.emplace(v.uuid, Entry{v, ready});
      if (t < ready || (dragging && ready > 0)) {
        v.flat = true;
        if (wake < 0 || ready < wake) wake = ready;
      } else current.at(v.uuid).ready = 0;
    }
    previous.swap(current);
    return first;
  }
};
}  // namespace desk3d
