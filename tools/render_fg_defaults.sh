#!/bin/sh
# render_fg_defaults.sh — (3.0.12) the frame generation defaults painted on the CPU (`spatialhub ctl hud`) in a throwaway HOME: Ajustes › FG
# with «Juegos (por defecto)» and «Vídeos (por defecto)»; the right edge's menu over a game with its own Weft line at x4 «Adaptativo»
# (scope row, «Volver al por defecto», the generated share), the same menu on «Juegos (por defecto)», and over a video.
#   tools/render_fg_defaults.sh BUILD OUT_DIR
set -eu
bin=$(cd "$1" && pwd)/spatialhub
out=$2
mkdir -p "$out"
T=$(mktemp -d /tmp/fgdefrender-XXXXXX)
trap 'rm -rf -- "$T"' EXIT
mkdir -p "$T/home/.config/spatialhub" "$T/run" "$T/state" "$T/data"
chmod 700 "$T/run"
paint() {   # paint NAME [VAR=VALUE...]
  name=$1; shift
  env -i PATH=/usr/bin:/bin HOME="$T/home" XDG_CONFIG_HOME="$T/home/.config" XDG_DATA_HOME="$T/data" XDG_STATE_HOME="$T/state" \
    XDG_CACHE_HOME="$T/cache" XDG_RUNTIME_DIR="$T/run" ODYSSEYVK_IDIOMA="${ODYSSEYVK_IDIOMA:-es}" ODYSSEYVK_STEAM_ABIERTO=0 \
    SPATIALHUB_PLUGIN_PICKER=0 ODYSSEYVK_HUD_PNG="$out/$name.png" "$@" "$bin" ctl hud --w 1920 --h 1080 >/dev/null 2>&1 || true
  [ -s "$out/$name.png" ] && echo "$out/$name.png" || { echo "not painted: $name" >&2; exit 1; }
}
paint ajustes-fg-defaults ODYSSEYVK_HUD_PANEL=4
paint menu-game-own-adaptive ODYSSEYVK_HUD_MENU_FG=19 ODYSSEYVK_HUD_FPS=2
paint menu-games-default ODYSSEYVK_HUD_MENU_FG=20
paint menu-video-default ODYSSEYVK_HUD_MENU_FG=21
ODYSSEYVK_IDIOMA=en paint menu-game-own-adaptive-en ODYSSEYVK_HUD_MENU_FG=19 ODYSSEYVK_HUD_FPS=2
