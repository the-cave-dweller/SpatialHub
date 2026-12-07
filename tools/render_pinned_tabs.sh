#!/bin/sh
# render_pinned_tabs.sh — (3.0.58) the tab row chosen by the user (pinned_tabs.h), painted on the CPU (`spatialhub ctl hud`) in a
# throwaway HOME: the factory row (a column on the left), seven pinned tabs (an Ajustes section among them, open), the same at 1366x768,
# the row at the bottom, the pointer on a tab, and Ajustes' «Categorías» (dragged onto the row: tools/render_panel_window.sh).
#   tools/render_pinned_tabs.sh BUILD OUT_DIR
set -eu
bin=$(cd "$1" && pwd)/spatialhub
out=$2
mkdir -p "$out"
paint() {   # paint NAME PINS BOTTOM W H [VAR=VALUE...]
  name=$1 pins=$2 bottom=$3 w=$4 h=$5; shift 5
  T=$(mktemp -d /tmp/pinnedtabs-XXXXXX)
  mkdir -p "$T/home/.config/spatialhub" "$T/run"
  chmod 700 "$T/run"
  [ -n "$pins" ] && printf '%s\n' $pins > "$T/home/.config/spatialhub/pestanas-fijadas"
  [ "$bottom" = 1 ] && echo abajo > "$T/home/.config/spatialhub/pestanas-sitio"
  env -i PATH=/usr/bin:/bin HOME="$T/home" XDG_CONFIG_HOME="$T/home/.config" XDG_DATA_HOME="$T/data" XDG_STATE_HOME="$T/state" \
    XDG_CACHE_HOME="$T/cache" XDG_RUNTIME_DIR="$T/run" ODYSSEYVK_IDIOMA="${ODYSSEYVK_IDIOMA:-es}" ODYSSEYVK_STEAM_ABIERTO=0 \
    SPATIALHUB_PLUGIN_PICKER=0 ODYSSEYVK_HUD_PNG="$out/$name.png" "$@" "$bin" ctl hud --w "$w" --h "$h" >/dev/null 2>&1 || true
  rm -rf -- "$T"
  [ -s "$out/$name.png" ] && echo "$out/$name.png" || { echo "not painted: $name" >&2; exit 1; }
}
seven="3d juegos integraciones efectos ajustes:smoothness ajustes:offload ajustes"
paint default "" 0 1920 1080 ODYSSEYVK_HUD_PANEL=0 ODYSSEYVK_HUD_RATON=900,700
paint categorias "" 0 1920 1080 ODYSSEYVK_HUD_PANEL=3 ODYSSEYVK_HUD_RATON=900,700
paint seven "$seven" 0 1920 1080 ODYSSEYVK_HUD_PANEL=68 ODYSSEYVK_HUD_RATON=900,700
paint seven-1366 "$seven" 0 1366 768 ODYSSEYVK_HUD_PANEL=68 ODYSSEYVK_HUD_RATON=700,500
paint bottom "" 1 1920 1080 ODYSSEYVK_HUD_PANEL=0 ODYSSEYVK_HUD_RATON=900,400
paint hover "$seven" 0 1920 1080 ODYSSEYVK_HUD_PANEL=0 ODYSSEYVK_HUD_RATON=1180,114
