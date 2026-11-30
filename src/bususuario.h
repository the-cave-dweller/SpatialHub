/* bususuario.h — opens the user's session bus even when the program runs in "secure mode".
   (experimental branch, 26 Nov) With `setcap cap_sys_nice+ep` on the binary (for the viewer's high queue priority on the
   card), glibc starts the process in secure mode (AT_SECURE) and sd_bus_open_user reads DBUS_SESSION_BUS_ADDRESS and
   XDG_RUNTIME_DIR with secure_getenv: they come back empty and it fails. MEASURED: the viewer said «sin atajos globales
   (no hay bus del usuario)». Here, if it fails, it is opened by hand with the usual address: the bus is ours, of the same
   user. */
#pragma once

#ifdef HAVE_SDBUS
#include <cstdlib>
#include <string>
#include <systemd/sd-bus.h>

inline int abrirBusUsuario(sd_bus **bus) {
  int r = sd_bus_open_user(bus);
  if (r >= 0) return r;
  std::string dir;
  if (const char *a = std::getenv("DBUS_SESSION_BUS_ADDRESS"); a && *a) dir = a;
  else if (const char *x = std::getenv("XDG_RUNTIME_DIR"); x && *x) dir = std::string("unix:path=") + x + "/bus";
  if (dir.empty()) return r;
  sd_bus *b = nullptr;
  if (sd_bus_new(&b) < 0) return r;
  if (sd_bus_set_address(b, dir.c_str()) < 0 || sd_bus_set_bus_client(b, 1) < 0 || sd_bus_start(b) < 0) {
    sd_bus_unref(b);
    return r;
  }
  *bus = b;
  return 0;
}
#endif
