// KWin exposes transient surfaces that are missing from the task window list.
// Listen to geometry only. Never request focus, input, titles or window pixels.
#pragma once
#include "desk_static_front.h"
#include "kwin_observer.h"

namespace desk3d {
class DesktopPopups {
  std::map<std::string, Window> visible_;
  std::map<std::string, Window> desktops_;
  std::map<std::string, DockState> docks_;
#ifdef HAVE_SDBUS
  KWinObserver observer_;
  bool changed_ = false;
  static int bounds(sd_bus_message *msg, void *data, sd_bus_error *) {
    auto *self = static_cast<DesktopPopups *>(data);
    if (!sd_bus_message_is_method_call(msg, "org.spatialhub.Overlays", "Bounds")) return 0;
    const char *id = nullptr, *box = nullptr;
    int x, y, w, h, kind = 0;
    if (self->observer_.accepts(msg) && sd_bus_message_read(msg, "ss", &id, &box) > 0 && *id &&
        std::sscanf(box, "%d %d %d %d %d", &x, &y, &w, &h, &kind) >= 4) {
      if (w <= 0 || h <= 0) {
        if (self->visible_.erase(id)) self->changed_ = true;
        if (self->docks_.erase(id)) self->changed_ = true;
        if (self->desktops_.erase(id)) self->changed_ = true;
      } else if (w <= 65536 && h <= 65536 && x >= -65536 && x <= 65536 && y >= -65536 && y <= 65536) {
        Window surface{id, x, y, w, h, false, true};
        if (kind == 4) {
          // An output reference is never an overlay or a depth owner.
          auto &was = self->desktops_[id];
          if (!(was == surface)) was = surface, self->changed_ = true;
        } else if (kind >= 1 && kind <= 3) {
          surface.flat = kind == 3;  // excluded from capture
          DockState state{surface, kind == 2};
          auto &was = self->docks_[id];
          if (!(was == state)) was = state, self->changed_ = true;
        } else {
          auto &was = self->visible_[id];
          if (!(was == surface)) was = surface, self->changed_ = true;
        }
      }
    }
    return sd_bus_reply_method_return(msg, "");
  }
#endif

public:
  void start() {
#ifdef HAVE_SDBUS
    observer_.start("popups", "/Overlays", bounds, this, R"JS(
const overlays = new Map();
let checkAt = 0;
function publish(id, value) {
    callDBus(host, '/Overlays', 'org.spatialhub.Overlays', 'Bounds', id, value);
    if (Date.now() > checkAt) {
        checkAt = Date.now() + 60000;
        callDBus('org.freedesktop.DBus', '/org/freedesktop/DBus', 'org.freedesktop.DBus', 'NameHasOwner', host,
                 function(alive) { if (!alive) callDBus('org.kde.KWin', '/Scripting', 'org.kde.kwin.Scripting', 'unloadScript', tag); });
    }
}
function watch(w) {
    if (!w || !(w.desktopWindow || w.dock || w.popupWindow || w.menu || w.dropdownMenu || w.popupMenu || w.tooltip || w.comboBox ||
                w.notification || w.criticalNotification || w.onScreenDisplay || w.appletPopup ||
                w.dndIcon || w.inputMethod || w.outline)) return;
    const id = String(w.internalId);
    if (overlays.has(id)) return;
    overlays.set(id, '');
    function update() {
        if (!overlays.has(id)) return;
        const g = w.frameGeometry;
        const hidden = w.hidden || w.minimized;
        const value = w.deleted ? '0 0 0 0' : w.desktopWindow ?
            [Math.round(g.x), Math.round(g.y), Math.round(g.width), Math.round(g.height), 4].join(' ') :
            w.dock ?
            [Math.round(g.x), Math.round(g.y), Math.round(g.x + g.width) - Math.round(g.x),
             Math.round(g.y + g.height) - Math.round(g.y),
             hidden ? 2 : w.excludeFromCapture ? 3 : 1].join(' ') :
            hidden || w.excludeFromCapture ? '0 0 0 0' :
            [Math.floor(g.x), Math.floor(g.y), Math.ceil(g.x + g.width) - Math.floor(g.x),
             Math.ceil(g.y + g.height) - Math.floor(g.y)].join(' ');
        if (value === overlays.get(id)) return;
        overlays.set(id, value);
        publish(id, value);
    }
    w.frameGeometryChanged.connect(update);
    if (w.hiddenChanged) w.hiddenChanged.connect(update);
    if (w.minimizedChanged) w.minimizedChanged.connect(update);
    if (w.excludeFromCaptureChanged) w.excludeFromCaptureChanged.connect(update);
    update();
}
workspace.windowAdded.connect(watch);
workspace.windowRemoved.connect(function(w) {
    const id = String(w.internalId);
    if (overlays.delete(id)) publish(id, '0 0 0 0');
});
// A disappearing popup must not prevent later docks from registering.
workspace.stackingOrder.forEach(function(w) { try { watch(w); } catch (e) {} });
)JS");
#endif
  }

  bool update() {
#ifdef HAVE_SDBUS
    observer_.dispatch();
    const bool changed = changed_;
    changed_ = false;
    return changed;
#else
    return false;
#endif
  }
  const std::map<std::string, DockState> &docks() const { return docks_; }
  std::string desktopOn(const Display &screen) const {
    for (const auto &[id, v] : desktops_)
      if (v.x == screen.x && v.y == screen.y && v.w == screen.w && v.h == screen.h) return id;
    return {};
  }
  const std::map<std::string, Window> &visible() const { return visible_; }
};
}  // namespace desk3d
