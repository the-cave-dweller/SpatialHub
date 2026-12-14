/* panel_main.cpp — `spatialhub-panel` (v1.16): the settings panel alone, without the viewer's libraries (onnxruntime,
   OpenCV, mpv, ffmpeg...), which the panel does not use and which took ~45 ms to load every time it was opened. It does
   the same as `spatialhub settings`: the same arguments and the same start-up (the data under the old name, the language
   and the Wayland session). Whoever opens the panel prefers it if it sits next to `odysseyvk` (see rutaPanelLigero). */
#include "idioma.h"
#include "panel_ajustes.h"
#include "util.h"
#include "accounts.h"

#include <cstring>
#ifdef _WIN32
#include "ajuste.h"
#include "plataforma.h"
#include "vm_role.h"
#endif

int main(int argc, char **argv) {
#ifdef _WIN32
  /* (M8) Windows: the folders first (plataforma.h); the log to the state folder when nothing reads the output (started from the hub,
     the Start menu or the tray); then the role: inside a virtual machine whose screen a Linux SpatialHub shows (provider), or with
     role = off, there is no interface here (src/vm_role.h). `spatialhub-panel role` says which and why */
  plat::prepareEnvironment();
  plat::logWhenDetached(rutaEstadoOdyssey("panel.log"));
  if (argc >= 2 && (std::strcmp(argv[1], "--version") == 0 || std::strcmp(argv[1], "version") == 0)) {
    std::printf("spatialhub-panel %s\n", ODYSSEYVK_VERSION);
    return 0;
  }
  {
    const vmrole::Decision role = vmrole::here(ajuste::leerServeConf()["role"]);
    if (argc >= 2 && std::strcmp(argv[1], "role") == 0) {
      std::printf("%s\n", vmrole::describe(role).c_str());
      return 0;
    }
    if (role.role != vmrole::Role::Viewer) {
      std::printf("[role] %s: no interface on this machine\n", vmrole::describe(role).c_str());
      return 0;
    }
  }
#endif
  /* (1.98) the stores' refresh the panel starts in a process of its own (accounts.h): the library and the covers */
  if (argc >= 2 && std::strcmp(argv[1], "--stores-refresh") == 0) return accounts::refreshMain(argc >= 3 ? argv[2] : "");
  /* (1.98) an install or an uninstall of a game of an account, in a process of its own */
  if (argc >= 4 && (std::strcmp(argv[1], "--stores-install") == 0 || std::strcmp(argv[1], "--stores-uninstall") == 0))
    return accounts::installMain(argv[2], argv[3], argc >= 5 ? argv[4] : argv[3], std::strcmp(argv[1], "--stores-uninstall") == 0);
  migrarDatosDeViejoNombre();
  idioma::cargar();
  ensureWaylandEnv();
  return cmdAjustes(argc - 1, argv + 1);
}
