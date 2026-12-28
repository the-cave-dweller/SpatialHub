// Temporary read-only KWin observers. Each callback accepts messages only
// from the compositor that loaded this instance of the script.
#pragma once

#include "bususuario.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unistd.h>

#ifdef HAVE_SDBUS
class KWinObserver {
  sd_bus *bus_ = nullptr;
  std::string tag_, file_, sender_;

public:
  KWinObserver() = default;
  KWinObserver(const KWinObserver &) = delete;
  KWinObserver &operator=(const KWinObserver &) = delete;
  ~KWinObserver() { close(); }
  bool accepts(sd_bus_message *message) const {
    const char *sender = sd_bus_message_get_sender(message);
    return sender && sender_ == sender;
  }
  void dispatch() {
    if (bus_) while (sd_bus_process(bus_, nullptr) > 0) {}
  }

  void start(const char *name, const char *path, sd_bus_message_handler_t handler, void *data, const char *program) {
    const char *runtime = std::getenv("XDG_RUNTIME_DIR"), *unique = nullptr;
    if (!runtime || abrirBusUsuario(&bus_) < 0) return;
    sd_bus_set_method_call_timeout(bus_, 200000);
    if (sd_bus_get_unique_name(bus_, &unique) < 0 ||
        sd_bus_add_object(bus_, nullptr, path, handler, data) < 0) return;
    sd_bus_message *reply = nullptr;
    const char *owner = nullptr;
    if (sd_bus_call_method(bus_, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                           "GetNameOwner", nullptr, &reply, "s", "org.kde.KWin") >= 0 &&
        sd_bus_message_read(reply, "s", &owner) > 0) sender_ = owner;
    sd_bus_message_unref(reply);
    if (sender_.empty()) return;

    file_ = std::string(runtime) + "/spatialhub-" + name + "-XXXXXX";
    int fd = ::mkstemp(file_.data());
    if (fd < 0) { file_.clear(); return; }
    tag_ = file_.substr(file_.rfind('/') + 1);
    FILE *script = ::fdopen(fd, "w");
    if (!script) { ::close(fd); return; }
    int written = std::fprintf(script, "const host = '%s', tag = '%s';\n%s", unique, tag_.c_str(), program);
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
    tag_.clear(); file_.clear(); sender_.clear();
  }

};
#endif
