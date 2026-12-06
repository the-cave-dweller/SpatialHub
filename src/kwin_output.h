/* kwin_output.h — (2.7.7) the screen KWin calls active (where the pointer is, or the focused window, as KWin's own settings
   say): its connector («DP-4»), asked once on the user's bus. For a shortcut that acts on the screen where it is pressed
   (Meta+Shift+N, shortcut_toggles.h). Empty without the bus or KWin. */
#pragma once

#include <string>

#include "sdbus.h"

namespace kwinout {

inline std::string activeOutput() {
#ifdef HAVE_SDBUS
  sd_bus *bus = nullptr;
  if (sd_bus_open_user(&bus) < 0) return {};
  sd_bus_error error = SD_BUS_ERROR_NULL;
  sd_bus_message *reply = nullptr;
  std::string out;
  if (sd_bus_call_method(bus, "org.kde.KWin", "/KWin", "org.kde.KWin", "activeOutputName", &error, &reply, "") >= 0) {
    const char *name = nullptr;
    if (sd_bus_message_read(reply, "s", &name) > 0 && name) out = name;
  }
  sd_bus_error_free(&error);
  sd_bus_message_unref(reply);
  sd_bus_flush_close_unref(bus);
  return out;
#else
  return {};
#endif
}

}  // namespace kwinout
