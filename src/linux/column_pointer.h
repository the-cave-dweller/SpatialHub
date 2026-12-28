// Observe which side of an output the cursor is on while a floating panel is open.
// The transparent desktop outside the panel keeps its original Wayland input region.
#pragma once

#include "kwin_observer.h"

#ifdef HAVE_SDBUS
class ColumnPointer {
  KWinObserver observer_;
  bool requested_ = false;
  std::string output_;
  int position_ = -1;

  static int position(sd_bus_message *msg, void *data, sd_bus_error *) {
    auto *self = static_cast<ColumnPointer *>(data);
    if (!sd_bus_message_is_method_call(msg, "org.spatialhub.Column", "Position")) return 0;
    const char *name = nullptr;
    int x = -1;
    if (self->observer_.accepts(msg) && sd_bus_message_read(msg, "si", &name, &x) > 0 && x >= 0 && x <= 100) {
      self->output_ = name;
      self->position_ = x;
    }
    return sd_bus_reply_method_return(msg, "");
  }

  void open() {
    observer_.start("column", "/Column", position, this, R"JS(
let lastOutput = '', lastSide = -2, checkAt = 0;
function moved() {
    const p = workspace.cursorPos, out = workspace.screenAt(p);
    if (!out || out.geometry.width < 1) return;
    const x = (p.x - out.geometry.x) / out.geometry.width;
    const side = x < 0.42 ? 0 : x > 0.58 ? 1 : -1;
    if (side === lastSide && out.name === lastOutput) return;
    lastSide = side; lastOutput = out.name;
    if (side < 0) return;
    callDBus(host, '/Column', 'org.spatialhub.Column', 'Position', out.name, side === 0 ? Math.floor(x * 100) : Math.ceil(x * 100));
    if (Date.now() > checkAt) {
        checkAt = Date.now() + 60000;
        callDBus('org.freedesktop.DBus', '/org/freedesktop/DBus', 'org.freedesktop.DBus', 'NameHasOwner', host,
                 function(alive) { if (!alive) callDBus('org.kde.KWin', '/Scripting', 'org.kde.kwin.Scripting', 'unloadScript', tag); });
    }
}
workspace.cursorPosChanged.connect(moved);
moved();
)JS");
  }

public:
  void enable(bool on) {
    if (on == requested_) return;
    requested_ = on;
    if (on) open(); else { observer_.close(); output_.clear(); position_ = -1; }
  }
  int read(const std::string &output) {
    observer_.dispatch();
    const int x = position_;
    position_ = -1;
    return output == output_ ? x : -1;
  }
};
#endif
