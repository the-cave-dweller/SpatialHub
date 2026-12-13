// Observe which side of an output the cursor is on while a floating panel is open.
// The transparent desktop outside the panel keeps its original Wayland input region.
#pragma once

#include "bususuario.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unistd.h>

#ifdef HAVE_SDBUS
class ColumnPointer {
  sd_bus *bus_ = nullptr;
  bool requested_ = false;
  std::string tag_, file_, sender_, output_;
  int position_ = -1;

  static int position(sd_bus_message *msg, void *data, sd_bus_error *) {
    auto *self = static_cast<ColumnPointer *>(data);
    if (!sd_bus_message_is_method_call(msg, "org.spatialhub.Column", "Position")) return 0;
    const char *name = nullptr, *sender = sd_bus_message_get_sender(msg);
    int x = -1;
    if (sender && self->sender_ == sender && sd_bus_message_read(msg, "si", &name, &x) > 0 && x >= 0 && x <= 100) {
      self->output_ = name;
      self->position_ = x;
    }
    return sd_bus_reply_method_return(msg, "");
  }

  void open() {
    const char *runtime = std::getenv("XDG_RUNTIME_DIR"), *unique = nullptr;
    if (!runtime || abrirBusUsuario(&bus_) < 0) return;
    sd_bus_set_method_call_timeout(bus_, 200000);
    if (sd_bus_get_unique_name(bus_, &unique) < 0 ||
        sd_bus_add_object(bus_, nullptr, "/Column", position, this) < 0) return;
    sd_bus_message *reply = nullptr;
    const char *owner = nullptr;
    if (sd_bus_call_method(bus_, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                           "GetNameOwner", nullptr, &reply, "s", "org.kde.KWin") >= 0 &&
        sd_bus_message_read(reply, "s", &owner) > 0) sender_ = owner;
    sd_bus_message_unref(reply);
    if (sender_.empty()) return;

    file_ = std::string(runtime) + "/spatialhub-column-XXXXXX";
    int fd = ::mkstemp(file_.data());
    if (fd < 0) { file_.clear(); return; }
    tag_ = file_.substr(file_.rfind('/') + 1);
    FILE *script = ::fdopen(fd, "w");
    if (!script) { ::close(fd); return; }
    int written = std::fprintf(script, R"JS(
const host = '%s', tag = '%s';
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
)JS", unique, tag_.c_str());
    if (std::fclose(script) != 0 || written < 0) return;
    reply = nullptr;
    int id = -1;
    if (sd_bus_call_method(bus_, "org.kde.KWin", "/Scripting", "org.kde.kwin.Scripting", "loadScript",
                           nullptr, &reply, "ss", file_.c_str(), tag_.c_str()) >= 0) sd_bus_message_read(reply, "i", &id);
    sd_bus_message_unref(reply);
    if (id >= 0) {
      const std::string path = "/Scripting/Script" + std::to_string(id);
      sd_bus_call_method(bus_, "org.kde.KWin", path.c_str(), "org.kde.kwin.Script", "run", nullptr, nullptr, "");
    }
  }

  void close() {
    if (bus_ && !tag_.empty())
      sd_bus_call_method(bus_, "org.kde.KWin", "/Scripting", "org.kde.kwin.Scripting", "unloadScript", nullptr, nullptr, "s", tag_.c_str());
    if (!file_.empty()) ::unlink(file_.c_str());
    bus_ = sd_bus_flush_close_unref(bus_);
    tag_.clear(); file_.clear(); sender_.clear(); output_.clear(); position_ = -1;
  }

public:
  ~ColumnPointer() { close(); }
  void enable(bool on) {
    if (on == requested_) return;
    requested_ = on;
    if (on) open(); else close();
  }
  int read(const std::string &output) {
    if (!bus_) return -1;
    while (sd_bus_process(bus_, nullptr) > 0) {}
    const int x = position_;
    position_ = -1;
    return output == output_ ? x : -1;
  }
};
#endif
