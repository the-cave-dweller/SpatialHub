#!/usr/bin/env bash
# Render the desktop and controller UI with fictional titles and isolated settings.
# Usage: bash tools/render-release-gallery.sh build/spatialhub docs/img/readme/v4
set -eu
runtime=$(realpath "$1")
out=$(realpath -m "$2")
mkdir -p "$out"
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
home="$work/home"
apps="$home/.local/share/Steam/steamapps"
mkdir -p "$apps" "$home/.config/spatialhub" "$work/run"
chmod 700 "$work/run"
echo '"libraryfolders" {}' > "$apps/libraryfolders.vdf"
touch "$home/.config/spatialhub/primeros-pasos-oculto"
i=10000
for game in 'Far Meridian' 'Vector Drift' 'Sundown' 'Halo Pines' 'Opal' 'Red Coast' 'Midnight Run' 'Soft Landing' 'Afterlight' 'Paper Isles' 'Still Water' 'Cobalt'; do
  i=$((i+1))
  printf '"AppState"\n{\n"appid" "%s"\n"name" "%s"\n"StateFlags" "4"\n"LastPlayed" "%s"\n}\n' "$i" "$game" "$((1800000000-i))" > "$apps/appmanifest_$i.acf"
done
printf 'juegos_favoritos = 10001,10002,10003,10004,10005\n' > "$home/.config/spatialhub/serve.conf"
for lang in en es; do
  draw() {
    local scene=$1
    shift
    env -i PATH=/usr/bin:/bin HOME="$home" XDG_RUNTIME_DIR="$work/run" XDG_CONFIG_HOME="$home/.config" \
      XDG_DATA_HOME="$home/.local/share" XDG_CACHE_HOME="$work/cache" XDG_STATE_HOME="$work/state" \
      ODYSSEYVK_IDIOMA="$lang" ODYSSEYVK_STEAM_ABIERTO=0 SPATIALHUB_PLUGIN_PICKER=0 ODYSSEYVK_HUD_PASTILLA=0 \
      SPATIALHUB_HUD_SCALE=1 ODYSSEYVK_HUD_PNG="$out/$scene-$lang.png" "$@" "$runtime" ctl hud --w 1600 --h 900
  }
  draw console ODYSSEYVK_HUD_PAD_LAUNCHER=desktop SPATIALHUB_HUD_DASHBOARD=0,0 SPATIALHUB_HUD_CONSOLE=1
  draw games ODYSSEYVK_HUD_PAD_LAUNCHER=desktop SPATIALHUB_HUD_DASHBOARD=1,1 SPATIALHUB_HUD_CONSOLE=1
  draw desktop ODYSSEYVK_HUD_PANEL=1
  draw settings ODYSSEYVK_HUD_PANEL=3
done
