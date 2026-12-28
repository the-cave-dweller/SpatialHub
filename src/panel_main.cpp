/* panel_main.cpp — `spatialhub-panel` (v1.16): the settings panel alone, without the viewer's libraries (onnxruntime,
   OpenCV, mpv, ffmpeg...), which the panel does not use and which took ~45 ms to load every time it was opened. It does
   the same as `spatialhub settings`: the same arguments and the same start-up (the data under the old name, the language
   and the Wayland session). Whoever opens the panel prefers it if it sits next to `spatialhub` (see rutaPanelLigero). */
#include "idioma.h"
#include "panel_ajustes.h"
#include "util.h"
#include "accounts.h"

#include <cstring>

int main(int argc, char **argv) {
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
