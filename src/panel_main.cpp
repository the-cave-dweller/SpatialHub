/* panel_main.cpp — `odysseyvk-panel` (v1.16): the settings panel alone, without the viewer's libraries (onnxruntime,
   OpenCV, mpv, ffmpeg...), which the panel does not use and which took ~45 ms to load every time it was opened. It does
   the same as `odysseyvk ajustes`: the same arguments and the same start-up (the data under the old name, the language
   and the Wayland session). Whoever opens the panel prefers it if it sits next to `odysseyvk` (see rutaPanelLigero). */
#include "idioma.h"
#include "panel_ajustes.h"
#include "util.h"
#include "accounts.h"

#include <cstring>

int main(int argc, char **argv) {
  /* (1.98) the stores' refresh the panel starts in a process of its own (accounts.h): the library and the covers */
  if (argc >= 2 && std::strcmp(argv[1], "--stores-refresh") == 0) return accounts::refreshMain(argc >= 3 ? argv[2] : "");
  migrarDatosDeViejoNombre();
  idioma::cargar();
  ensureWaylandEnv();
  return cmdAjustes(argc - 1, argv + 1);
}
