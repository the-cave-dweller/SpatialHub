/* kde_shortcuts.h — (3.0.42) one of KDE's global shortcuts, run as if its keys had been pressed: KWin's Overview, Spectacle's screenshot of
   the current monitor, the media keys. Through kglobalaccel's own D-Bus call (org.kde.kglobalaccel.Component.invokeShortcut), so it does what
   the user's KDE does with it and needs no key of ours. False when there is no session bus or no such component (not KDE). */
#pragma once

#include <string>

#ifdef HAVE_SDBUS
#include <systemd/sd-bus.h>
#endif

namespace kdeshortcut {

/* `component` as kglobalaccel names it under /component (kwin, mediacontrol, org_kde_spectacle_desktop), `name` one of its shortcuts */
inline bool invoke(const std::string &component, const std::string &name, std::string *err = nullptr) {
#ifdef HAVE_SDBUS
  sd_bus *bus = nullptr;
  if (sd_bus_open_user(&bus) < 0) {
    if (err) *err = "no session bus";
    return false;
  }
  sd_bus_error error = SD_BUS_ERROR_NULL;
  const std::string path = "/component/" + component;
  const int r = sd_bus_call_method(bus, "org.kde.kglobalaccel", path.c_str(), "org.kde.kglobalaccel.Component", "invokeShortcut", &error, nullptr,
                                   "s", name.c_str());
  if (r < 0 && err) *err = error.message ? error.message : "invokeShortcut failed";
  sd_bus_error_free(&error);
  sd_bus_flush_close_unref(bus);
  return r >= 0;
#else
  (void)component, (void)name;
  if (err) *err = "built without D-Bus";
  return false;
#endif
}

}  // namespace kdeshortcut
