// The desktop's own windows (wallpaper and icons), which the window list leaves out: KWin gives their ids to a script, and
// takes them for a capture as any other's.
#pragma once
#include "desk3d.h"
#include "kwin_observer.h"

namespace desk3d {
class DesktopWindows {
  std::map<std::string, Window> known_;
#ifdef HAVE_SDBUS
  KWinObserver observer_;
  static int bounds(sd_bus_message *msg, void *data, sd_bus_error *) {
    auto *self = static_cast<DesktopWindows *>(data);
    if (!sd_bus_message_is_method_call(msg, "org.spatialhub.DesktopWindows", "Bounds")) return 0;
    const char *id = nullptr, *box = nullptr;
    int x, y, w, h;
    if (self->observer_.accepts(msg) && sd_bus_message_read(msg, "ss", &id, &box) > 0 && *id &&
        std::sscanf(box, "%d %d %d %d", &x, &y, &w, &h) == 4) {
      if (w <= 0 || h <= 0) self->known_.erase(id);
      else self->known_[id] = Window{id, x, y, w, h};
    }
    return sd_bus_reply_method_return(msg, "");
  }
#endif

public:
  void start() {
#ifdef HAVE_SDBUS
    observer_.close();
    known_.clear();
    observer_.start("desktop", "/DesktopWindows", bounds, this, R"JS(
const desktops = new Map();
let checkAt = 0;
function publish(id, value) {
    callDBus(host, '/DesktopWindows', 'org.spatialhub.DesktopWindows', 'Bounds', id, value);
    if (Date.now() > checkAt) {
        checkAt = Date.now() + 60000;
        callDBus('org.freedesktop.DBus', '/org/freedesktop/DBus', 'org.freedesktop.DBus', 'NameHasOwner', host,
                 function(alive) { if (!alive) callDBus('org.kde.KWin', '/Scripting', 'org.kde.kwin.Scripting', 'unloadScript', tag); });
    }
}
function watch(w) {
    if (!w || !w.desktopWindow) return;
    const id = String(w.internalId);
    if (desktops.has(id)) return;
    desktops.set(id, '');
    function update() {
        if (!desktops.has(id)) return;
        const g = w.frameGeometry;
        const value = [Math.round(g.x), Math.round(g.y), Math.round(g.width), Math.round(g.height)].join(' ');
        if (value === desktops.get(id)) return;
        desktops.set(id, value);
        publish(id, value);
    }
    w.frameGeometryChanged.connect(update);
    update();
}
workspace.windowAdded.connect(watch);
workspace.windowRemoved.connect(function(w) {
    const id = String(w.internalId);
    if (desktops.delete(id)) publish(id, '0 0 0 0');
});
// A stale KWin surface must not abort discovery of the desktop on another display.
workspace.stackingOrder.forEach(function(w) { try { watch(w); } catch (e) {} });
)JS");
#endif
  }
  void dispatch() {
#ifdef HAVE_SDBUS
    observer_.dispatch();
#endif
  }
  /* the one that covers that screen; empty if there is none */
  std::string on(const Display &screen) const {
    for (const auto &w : known_)
      if (w.second.x == screen.x && w.second.y == screen.y && w.second.w == screen.w && w.second.h == screen.h) return w.first;
    return {};
  }
};
}  // namespace desk3d
