/* entorno.cpp — (Windows, M8 of docs/PORT-WINDOWS.md) entorno.h: what is seen of this desktop. Windows has no Wayland compositor, no
   KWin protocols and no user bus, so everything entorno.h derives from them (Full 3D mode, video wallpapers, KDE's shortcuts) reads as
   not available, and the hub greys it out with its reason, as on a Linux desktop without KDE. */
#include "entorno.h"

namespace entorno {
Visto mira() {
  Visto v;
  v.escritorio = "Windows";
  return v;
}
}  // namespace entorno
