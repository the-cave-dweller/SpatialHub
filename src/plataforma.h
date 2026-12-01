/* plataforma.h — (v1.18) what is asked of the operating system, behind an interface.
   Rodolfo: «ve la viabilidad de portar a windows», «Sí, prepáralo». It is the first step: that the common code stops
   calling the system on its own. Here go the loose primitives (processes, addresses, the executable itself); the big
   pieces already had their interface in src/ (wm.h, capture.h, overlay.h, atajos.h, notify.h, bandeja.h, mpris.h, camera.h,
   lens.h, scaler.h, ircam.h) and their Linux implementation is in src/linux. This one's: src/linux/plataforma.cpp and, for
   what is POSIX and also serves macOS (lanzarSuelto), src/posix/plataforma.cpp.
   What still calls the system from the common code is listed in docs/PORT-WINDOWS.md (and macOS's, in docs/PORT-MAC.md):
   it will be moved through here. */
#pragma once

#include <string>
#include <vector>

namespace plat {

/* the path of the running executable (empty if unknown) */
std::string rutaEjecutable();

/* Launches a program that lives on its own: it is not our child (no need to reap it), it outlives whoever launched it and
   inherits neither input nor output. `argv[0]` is looked up in PATH. Returns whether the intermediary could be launched
   (not whether the program exists) */
bool lanzarSuelto(const std::vector<std::string> &argv);

/* Opens an address (or a file) with whatever the user has set: the browser, the file manager */
bool abrirDireccion(const std::string &url);

/* That process is still alive and its name starts with `prefijo` (empty: any name) */
bool procesoVivo(long pid, const std::string &prefijo = std::string());

}  // namespace plat
