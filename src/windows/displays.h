/* displays.h — (Windows, M8 of docs/PORT-WINDOWS.md) the monitors attached to the desktop, as Windows' display configuration
   gives them (QueryDisplayConfig): each one's GDI name, which the program uses as its connector («DISPLAY1», where Linux says
   «DP-4»), its friendly name, its place and size on the desktop in pixels, its refresh rate, its DPI and its EDID (from the
   monitor's device key in the registry). pantallas::lista() reads its EDIDs from here on Windows; the hub's overlay picks its
   monitor from here. */
#pragma once

#include <string>
#include <vector>

namespace windisplays {

struct Display {
  std::string connector;   /* «DISPLAY1»: the GDI device name without «\\.\» */
  std::string gdiName;     /* «\\.\DISPLAY1» */
  std::string name;        /* «Odyssey G90XF», Windows' friendly name; empty when it has none */
  std::string edid;        /* the whole EDID, or empty */
  int x = 0, y = 0, w = 0, h = 0;   /* on the desktop, physical pixels */
  double refreshHz = 0.0;
  unsigned dpi = 96;
  bool primary = false;
};

/* the active ones, the primary first */
std::vector<Display> list();

}  // namespace windisplays
