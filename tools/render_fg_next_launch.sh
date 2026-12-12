#!/bin/sh
# render_fg_next_launch.sh — (3.2.18) the right edge's frame generation menu with a generator waiting for the game's next launch, painted
# on the CPU (`spatialhub ctl hud`) in a throwaway HOME: MAKO FG chosen in a game launched with gamescope's HDR (the reason, the HDR held
# off, Weft going on meanwhile, «Cerrar y aplicar»), the same after the first press, in a game launched without MAKO, and a 32-bit game
# where MAKO's 64-bit layer cannot go («En el juego» in grey).
#   tools/render_fg_next_launch.sh BUILD OUT_DIR
set -eu
bin=$(cd "$1" && pwd)/spatialhub
out=$2
mkdir -p "$out"
T=$(mktemp -d /tmp/fgnextrender-XXXXXX)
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
paint menu-mako-waits-hdr ODYSSEYVK_HUD_MENU_FG=22 ODYSSEYVK_HUD_FPS=2
paint menu-mako-waits-close-armed ODYSSEYVK_HUD_MENU_FG=23 ODYSSEYVK_HUD_FPS=2
paint menu-mako-never-32bit ODYSSEYVK_HUD_MENU_FG=24 ODYSSEYVK_HUD_FPS=2
paint menu-mako-waits-not-loaded ODYSSEYVK_HUD_MENU_FG=25 ODYSSEYVK_HUD_FPS=2
ODYSSEYVK_IDIOMA=en paint menu-mako-waits-hdr-en ODYSSEYVK_HUD_MENU_FG=22 ODYSSEYVK_HUD_FPS=2
