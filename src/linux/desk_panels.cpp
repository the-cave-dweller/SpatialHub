/* desk_panels.cpp — see desk_panels.h */
#include "desk_panels.h"

#include "bususuario.h"

#include <cstdio>
#include <cstring>
#include <string>

namespace desk3d {

/* Plasma's panels are not in the window list (they are layers): where they are is asked of plasmashell. Those that are always in sight stay on
   the plane with what has the focus. (2.0) And those that «dodge windows», which is how Rodolfo's are: «make panels also be in the front
   position as the windows»; MEASURED on 1 Dec, his three (bottom 40, top 32 twice) are `dodgewindows` and none was counted, so they took the
   wallpaper's depth. They go on the plane while no window overlaps them (then Plasma hides them). Those that hide by themselves (autohide),
   not: most of the time they are not there */
std::vector<Window> panelsOn(const Display &screen) {
  std::vector<Window> out;
#ifdef HAVE_SDBUS
  sd_bus *bus = nullptr;
  if (abrirBusUsuario(&bus) < 0) return out;
  static const char *kScript =
      "for (var p of panels()) { var g = screenGeometry(p.screen); print(p.location + ' ' + p.hiding + ' ' + p.height + ' ' + (p.floating ? 1 : 0) + ' ' + "
      "g.x + ' ' + g.y + ' ' + g.width + ' ' + g.height + ';'); }";
  sd_bus_message *call = nullptr, *reply = nullptr;
  if (sd_bus_message_new_method_call(bus, &call, "org.kde.plasmashell", "/PlasmaShell", "org.kde.PlasmaShell", "evaluateScript") >= 0 &&
      sd_bus_message_set_auto_start(call, 0) >= 0 && sd_bus_message_append(call, "s", kScript) >= 0 && sd_bus_call(bus, call, 300000, nullptr, &reply) >= 0) {
    const char *text = nullptr;
    if (sd_bus_message_read(reply, "s", &text) >= 0 && text) {
      std::string all = text;
      size_t from = 0;
      for (size_t end = all.find(';'); end != std::string::npos; from = end + 1, end = all.find(';', from)) {
        char where[16] = "", hiding[24] = "";
        int thick = 0, floating = 0, x = 0, y = 0, w = 0, h = 0;
        if (std::sscanf(all.c_str() + from, " %15s %23s %d %d %d %d %d %d", where, hiding, &thick, &floating, &x, &y, &w, &h) != 8) continue;
        const bool dodges = !std::strcmp(hiding, "dodgewindows");
        if ((std::strcmp(hiding, "none") && std::strcmp(hiding, "windowsgobelow") && !dodges) || x != screen.x || y != screen.y || thick <= 0) continue;
        thick += floating ? 16 : 0;   /* what it leaves around when it floats */
        Window p{std::string("panel ") + where, x, y, w, h, false, true, dodges};
        if (!std::strcmp(where, "top")) p.h = thick;
        else if (!std::strcmp(where, "bottom")) p.y = y + h - thick, p.h = thick;
        else if (!std::strcmp(where, "left")) p.w = thick;
        else if (!std::strcmp(where, "right")) p.x = x + w - thick, p.w = thick;
        else continue;
        out.push_back(p);
      }
    }
  }
  sd_bus_message_unref(reply);
  sd_bus_message_unref(call);
  sd_bus_flush_close_unref(bus);
#else
  (void)screen;
#endif
  return out;
}

}  // namespace desk3d
