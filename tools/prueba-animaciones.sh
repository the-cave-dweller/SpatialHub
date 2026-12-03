#!/usr/bin/env bash
# prueba-animaciones.sh — (v1.18) the interface's animations (vkui.h), without a screen and without touching the real HOME.
# Runs `spatialhub ctl hud` with ODYSSEYVK_HUD_ANIMA in a fake home: it moves the mouse over the Ajustes tab and the pill,
# clicks a checkbox, changes tab and scrolls the list, frame by frame and with a hand-set clock. It checks that:
#   - repainting only the area that changed (Hud::zonaCambiada, what the Wayland layer does) gives the same as painting
#     the whole frame;
#   - the animations end (nothing stays «on its way» for ever, which would be repainting without stopping);
#   - with the animations removed there is no frame with something on its way.
#
#   tools/prueba-animaciones.sh [BINARY]      (by default build/spatialhub)
set -euo pipefail
here=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
bin=${1:-$here/build/spatialhub}
if [ $# -eq 0 ] && [ ! -x "$bin" ] && [ -x "$here/build/odysseyvk" ]; then bin="$here/build/odysseyvk"; fi
[ -x "$bin" ] || { echo "Build the SpatialHub executable first: $bin" >&2; exit 1; }
casa=$(mktemp -d "${TMPDIR:-/tmp}/odysseyvk-anima.XXXXXX")
limpia() { rm -rf -- "$casa"; }
trap limpia EXIT
mal=0
corre() {   # NAME [VAR=value ...]
  local nombre=$1; shift
  local sal
  sal=$(env HOME="$casa" XDG_CONFIG_HOME="$casa/.config" XDG_STATE_HOME="$casa/.local/state" XDG_DATA_HOME="$casa/.local/share" \
        XDG_RUNTIME_DIR="$casa" ODYSSEYVK_IDIOMA=es ODYSSEYVK_STEAM_ABIERTO=0 ODYSSEYVK_HUD_ANCHO=1160 "$@" "$bin" ctl hud --w 1920 --h 1080 2>&1 | grep "anima:" || true)
  if ! grep -q "(iguales)" <<<"$sal"; then echo "MAL  $nombre: la zona repintada no sale igual que el cuadro entero"; mal=1
  elif grep -q "NO PARO" <<<"$sal"; then echo "MAL  $nombre: algo se queda animandose para siempre"; mal=1
  else echo "bien $nombre: $(grep -o '[0-9]* cuadros ([0-9]* con algo en camino' <<<"$sal" | head -1)) · $(grep -o 'de media el [0-9.]* % de la ventana' <<<"$sal")"; fi
  if [ "${SIN:-}" = 1 ] && ! grep -q "(0 con algo en camino" <<<"$sal"; then echo "MAL  $nombre: sin animaciones, algo se anima"; mal=1; fi
}
guion="200 411,497; 250 pica; 250 1392,593; 250 pica; 300 pestana 1; 300 pestana 3; 300 rueda 240; 200 900,500"
corre "el panel (Ajustes)" ODYSSEYVK_HUD_PANEL=3 ODYSSEYVK_HUD_RATON=600,560 "ODYSSEYVK_HUD_ANIMA=$guion"
# (v1.79) narrow, the tabs open under the mouse; the options at the bottom, and an edge
corre "el panel estrecho" ODYSSEYVK_HUD_PANEL=3 ODYSSEYVK_HUD_ANCHO=800 ODYSSEYVK_HUD_RATON=600,560 "ODYSSEYVK_HUD_ANIMA=300 600,110; 700 1340,112; 300 1340,1036; 600 620,1036; 300 1362,600; 200 900,500"
corre "la pastilla del 3D" ODYSSEYVK_HUD_ASK=0 ODYSSEYVK_HUD_RATON=1000,300 "ODYSSEYVK_HUD_ANIMA=200 1100,30; 700 1915,30; 200 1500,300"
corre "la pastilla de ShaderHub" ODYSSEYVK_HUD_ASK=0 ODYSSEYVK_HUD_PASTILLA2D=1,2 ODYSSEYVK_HUD_RATON=1000,300 "ODYSSEYVK_HUD_ANIMA=200 1100,30; 700 1915,30; 200 1500,300"
SIN=1 corre "el panel, sin animaciones" ODYSSEYVK_HUD_PANEL=3 ODYSSEYVK_HUD_RATON=600,560 ODYSSEYVK_HUD_ANIMA_SIN=1 "ODYSSEYVK_HUD_ANIMA=$guion"
[ $mal -eq 0 ] && echo "todo bien" || { echo "hay fallos"; exit 1; }
