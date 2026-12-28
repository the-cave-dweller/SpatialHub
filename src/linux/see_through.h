/* see_through.h — the captures behind desk_see_through.h: the desktop's own window, the alpha of the windows that let it be
   seen and, now and then, the screen, to check that what is seen through them is the desktop as it is.

   In a thread of its own, at a low rate. An exposed edge also needs the desktop's picture for
   disocclusion. Only translucent windows need checks against the screen. */
#pragma once

#include "desk_see_through.h"

#include <condition_variable>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

namespace desk3d {

struct SeeScene {
  std::vector<Window> stack;    /* from the bottom to the top; `flat` = never looked through (a virtual machine's window) */
  std::vector<Window> blocked;  /* the panels and the menus */
  Display screen;
  int pixelsW = 0, pixelsH = 0;
  std::shared_ptr<const std::vector<uint8_t>> ground;   /* the wallpaper's relief, or none */
  int groundW = 0, groundH = 0;
  size_t firstDock = size_t(-1);
  std::map<std::string, bool> guestApps{};  // integrated Windows apps, value enables detached title gap
  std::map<std::string, double> levels{}; // stable depth targets, keyed by window
  std::string desktopId{}; // same output and KWin snapshot as the panels
  // Translate only a rigid, focused window. Coordinates are half-open physical pixels,
  // rounded independently like seeOwners, including negative/offscreen origins.
  bool translationTo(const SeeScene &to, std::array<float, 8> &rects) const {
    if (desktopId != to.desktopId || levels != to.levels || firstDock != to.firstDock || guestApps != to.guestApps || stack.size() != to.stack.size() || blocked != to.blocked || screen.connector != to.screen.connector ||
        screen.x != to.screen.x || screen.y != to.screen.y || screen.w != to.screen.w || screen.h != to.screen.h ||
        pixelsW != to.pixelsW || pixelsH != to.pixelsH || screen.w <= 0 || screen.h <= 0 || pixelsW <= 0 || pixelsH <= 0) return false;
    size_t which = stack.size();
    for (size_t i = 0; i < stack.size(); ++i) {
      const auto &a = stack[i], &b = to.stack[i];
      if (a == b) continue;
      if (which != stack.size() || i >= 254 || a.uuid != b.uuid || !a.active || !b.active ||
          a.flat || b.flat || a.above || b.above || a.dodges || b.dodges || a.w <= 0 || a.h <= 0 ||
          std::abs(a.w - b.w) > 1 || std::abs(a.h - b.h) > 1) return false;
      which = i;
    }
    if (which == stack.size()) return false;
    const auto fill = [&](const Window &v, int n) {
      const auto origin = seeOrigin(v, screen, pixelsW, pixelsH);
      rects[n] = (float)origin[0], rects[n+1] = (float)origin[1];
      rects[n+2] = (float)std::lround((double)(v.x + v.w - screen.x) * pixelsW / screen.w);
      rects[n+3] = (float)std::lround((double)(v.y + v.h - screen.y) * pixelsH / screen.h);
    };
    fill(stack[which], 0);
    fill(to.stack[which], 4);
    return true;
  }
  bool samePlaces(const SeeScene &o) const;
  bool operator==(const SeeScene &o) const;
};

class SeeThrough {
public:
  ~SeeThrough() { stop(); }
  void start(const std::string &connector, std::function<void()> changed);
  void stop();
  /* None: nothing is corrected (the frame goes at once, and the captures after a while) */
  void scene(std::shared_ptr<const SeeScene> wanted, bool suspend = false, bool dragging = false);
  std::shared_ptr<const SeeThroughFrame> frame(const SeeScene *displayed, std::array<float, 8> &rects) const;
  /* SPATIALHUB_SEE_THROUGH=0 leaves it out */
  static bool allowed();

private:
  void run();
  std::string connector_;
  std::function<void()> changed_;
  std::thread thread_;
  mutable std::mutex lock_;
  std::condition_variable wake_;
  std::shared_ptr<const SeeScene> scene_, readyScene_;
  bool dragging_ = false;
  uint64_t revision_ = 0;
  bool quit_ = false, suspended_ = false;
  std::shared_ptr<const SeeThroughFrame> ready_;
};

}  // namespace desk3d
