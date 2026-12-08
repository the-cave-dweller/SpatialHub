#!/bin/sh
# render_panel_window.sh — (3.1) the hub in its window and its tab row, painted on the CPU (`spatialhub ctl hud`) in a throwaway HOME:
# the window small and large, its edges' cursors (listed), over a game with the mouse, the controller (always the full card, no pill),
# the row on each edge (the factory column on the left), Ajustes' list with its index in the card's gutter, and drags in progress (a tab
# leaving the row, a tile onto it, the row to another edge). (3.1.2) And Fondos and Efectos opened from their chips, docked to the row's
# edge: full screen and in the window, the row at the bottom, the top, the left and the right.
#   tools/render_panel_window.sh BUILD OUT_DIR
set -eu
bin=$(cd "$1" && pwd)/spatialhub
out=$2
mkdir -p "$out"
paint() {   # paint NAME SIDE [VAR=VALUE...]
  name=$1 side=$2; shift 2
  T=$(mktemp -d /tmp/panelwindow-XXXXXX)
  mkdir -p "$T/home/.config/spatialhub" "$T/run"
  chmod 700 "$T/run"
  [ -n "$side" ] && echo "$side" > "$T/home/.config/spatialhub/pestanas-sitio"
  env -i PATH=/usr/bin:/bin HOME="$T/home" XDG_CONFIG_HOME="$T/home/.config" XDG_DATA_HOME="$T/data" XDG_STATE_HOME="$T/state" \
    XDG_CACHE_HOME="$T/cache" XDG_RUNTIME_DIR="$T/run" ODYSSEYVK_IDIOMA="${ODYSSEYVK_IDIOMA:-es}" ODYSSEYVK_STEAM_ABIERTO=0 \
    SPATIALHUB_PLUGIN_PICKER=0 ODYSSEYVK_HUD_PNG="$out/$name.png" ODYSSEYVK_HUD_PANEL=3 "$@" "$bin" ctl hud --w 1920 --h 1080 > "$out/$name.log" 2>&1 || true
  rm -rf -- "$T"
  [ -s "$out/$name.png" ] && echo "$out/$name.png" || { echo "not painted: $name" >&2; exit 1; }
  grep -h "in the hand\|: .*-resize\|no edge" "$out/$name.log" || true
}
paint window-small "" ODYSSEYVK_PANEL_VENTANA=1 ODYSSEYVK_HUD_VENTANA=640,460
paint window-medium "" ODYSSEYVK_PANEL_VENTANA=1 ODYSSEYVK_HUD_VENTANA=900,620
paint window-large "" ODYSSEYVK_PANEL_VENTANA=1 ODYSSEYVK_HUD_VENTANA=1240,860
# the default window (62 % x 78 % of 1280 x 720 virtual points, centred: 243..1037 x 79..641) and its edges, in the window's pixels
paint window-edges "" ODYSSEYVK_PANEL_VENTANA=1 ODYSSEYVK_HUD_RESIZE=368,500 ODYSSEYVK_HUD_RESIZE=1552,500
for at in 368,500 1552,500 900,122 900,958 368,122 1552,958 368,958 1552,122 900,500; do
  paint "edge-$at" "" ODYSSEYVK_PANEL_VENTANA=1 ODYSSEYVK_HUD_RESIZE=$at ODYSSEYVK_HUD_RATON=$at >/dev/null
  grep -h -- "-resize\|no edge" "$out/edge-$at.log"
  rm -f "$out/edge-$at.png" "$out/edge-$at.log"
done
paint window-over-game "" ODYSSEYVK_PANEL_VENTANA=1 ODYSSEYVK_HUD_JUEGO_PANEL=1 ODYSSEYVK_HUD_PANEL=1
paint controller "" ODYSSEYVK_PANEL_VENTANA=1 ODYSSEYVK_HUD_MANDO=-
paint side-left-full ""
paint side-right-list derecha SPATIALHUB_HUD_SETTINGS=display
paint side-top arriba
paint side-bottom-window abajo ODYSSEYVK_PANEL_VENTANA=1
paint list-window-gutter "" ODYSSEYVK_PANEL_VENTANA=1 SPATIALHUB_HUD_SETTINGS=display
paint drag-tab-out "" ODYSSEYVK_HUD_TOMA=tab:1 ODYSSEYVK_HUD_RATON=900,500
paint drag-tab-reorder "" ODYSSEYVK_HUD_TOMA=tab:1 ODYSSEYVK_HUD_RATON=360,330
paint drag-tile-onto-column "" ODYSSEYVK_HUD_TOMA=tile:11 ODYSSEYVK_HUD_RATON=360,330
paint drag-tab-to-right "" ODYSSEYVK_HUD_TOMA=tab:1 ODYSSEYVK_HUD_RATON=1880,520
paint drag-row-to-top "" ODYSSEYVK_HUD_TOMA=row ODYSSEYVK_HUD_RATON=900,40
# (3.1.2) the pages opened from their chips (SPATIALHUB_HUD_CHIP=1): 6 Fondos, 5 Efectos; on a KDE desktop, where Fondos applies
kde='KDE|org_kde_plasma_window_management@20,zwlr_layer_shell_v1,zkde_screencast_unstable_v1||'
paint chip-fondos-bottom abajo ODYSSEYVK_ENTORNO_PRUEBA="$kde" ODYSSEYVK_WALLPAPER_TEST=1 ODYSSEYVK_HUD_PANEL=6 SPATIALHUB_HUD_CHIP=1
paint chip-efectos-bottom abajo ODYSSEYVK_ENTORNO_PRUEBA="$kde" ODYSSEYVK_WALLPAPER_TEST=1 ODYSSEYVK_HUD_PANEL=5 SPATIALHUB_HUD_CHIP=1
paint chip-fondos-bottom-window abajo ODYSSEYVK_ENTORNO_PRUEBA="$kde" ODYSSEYVK_WALLPAPER_TEST=1 ODYSSEYVK_HUD_PANEL=6 SPATIALHUB_HUD_CHIP=1 ODYSSEYVK_PANEL_VENTANA=1
paint chip-efectos-bottom-window abajo ODYSSEYVK_ENTORNO_PRUEBA="$kde" ODYSSEYVK_WALLPAPER_TEST=1 ODYSSEYVK_HUD_PANEL=5 SPATIALHUB_HUD_CHIP=1 ODYSSEYVK_PANEL_VENTANA=1
paint chip-fondos-top arriba ODYSSEYVK_ENTORNO_PRUEBA="$kde" ODYSSEYVK_WALLPAPER_TEST=1 ODYSSEYVK_HUD_PANEL=6 SPATIALHUB_HUD_CHIP=1
paint chip-efectos-top-window arriba ODYSSEYVK_ENTORNO_PRUEBA="$kde" ODYSSEYVK_WALLPAPER_TEST=1 ODYSSEYVK_HUD_PANEL=5 SPATIALHUB_HUD_CHIP=1 ODYSSEYVK_PANEL_VENTANA=1
paint chip-efectos-left "" ODYSSEYVK_ENTORNO_PRUEBA="$kde" ODYSSEYVK_WALLPAPER_TEST=1 ODYSSEYVK_HUD_PANEL=5 SPATIALHUB_HUD_CHIP=1
paint chip-fondos-left-window "" ODYSSEYVK_ENTORNO_PRUEBA="$kde" ODYSSEYVK_WALLPAPER_TEST=1 ODYSSEYVK_HUD_PANEL=6 SPATIALHUB_HUD_CHIP=1 ODYSSEYVK_PANEL_VENTANA=1
paint chip-fondos-right derecha ODYSSEYVK_ENTORNO_PRUEBA="$kde" ODYSSEYVK_WALLPAPER_TEST=1 ODYSSEYVK_HUD_PANEL=6 SPATIALHUB_HUD_CHIP=1
paint chip-efectos-right derecha ODYSSEYVK_ENTORNO_PRUEBA="$kde" ODYSSEYVK_WALLPAPER_TEST=1 ODYSSEYVK_HUD_PANEL=5 SPATIALHUB_HUD_CHIP=1
paint chip-efectos-right-window derecha ODYSSEYVK_ENTORNO_PRUEBA="$kde" ODYSSEYVK_WALLPAPER_TEST=1 ODYSSEYVK_HUD_PANEL=5 SPATIALHUB_HUD_CHIP=1 ODYSSEYVK_PANEL_VENTANA=1
paint chip-fondos-left "" ODYSSEYVK_ENTORNO_PRUEBA="$kde" ODYSSEYVK_WALLPAPER_TEST=1 ODYSSEYVK_HUD_PANEL=6 SPATIALHUB_HUD_CHIP=1
paint chip-fondos-bottom-no-chip abajo ODYSSEYVK_ENTORNO_PRUEBA="$kde" ODYSSEYVK_WALLPAPER_TEST=1 ODYSSEYVK_HUD_PANEL=6
