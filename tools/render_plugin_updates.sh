#!/bin/sh
# render_plugin_updates.sh — (3.0.2) Ajustes › Complementos and the notices of plugin updates painted on the CPU (`spatialhub ctl hud`)
# in a throwaway HOME, from update.conf files as `spatialhub plugin updates` leaves them: «Preguntar» with a newer neural plugin
# (the line at the top of Ajustes, the badge and «Actualizar», gamescope's newer version from the distribution), «Aplicar solas»
# after it installed one («Volver a la anterior»), one that needs a newer SpatialHub, the first-run picker's badge and the card.
# (3.0.8) And every state of «Actualizar»: held by the viewer, «Actualizando…», held by a game, failed with «Reintentar», and the tools
# from a distribution package (repositories behind, «Actualizar» through pkexec, password not given, the AUR), and the 3D screen's notice.
#   tools/render_plugin_updates.sh BUILD OUT_DIR
set -eu
bin=$(cd "$1" && pwd)/spatialhub
out=$2
mkdir -p "$out"
T=$(mktemp -d /tmp/plgrender-XXXXXX)
trap 'rm -rf -- "$T"' EXIT
N=$T/data/spatialhub/plugins/neural
st=$T/state/spatialhub/plugins
mkdir -p "$N" "$T/config/spatialhub" "$T/run" "$st/neural" "$st/gamescope" "$T/home"
chmod 700 "$T/run"
mkdir -p "$T/home/.config/spatialhub"
echo complementos > "$T/home/.config/spatialhub/panel-secciones"   # rutaAjusteOdyssey goes by HOME
installed() { : > "$N/layer.so"; : > "$N/viewer.so"; printf 'id = neural\nname = SpatialHub Neural\nversion = %s\nabi = 1\nlayer = layer.so\nviewer = viewer.so\n' "$1" > "$N/plugin.conf"; }
mode() { printf '[updates]\nmode = %s\n' "$1" > "$T/config/spatialhub/plugins.conf"; }
now=$(date +%s)
paint() {   # paint NAME [VAR=VALUE...]
  name=$1; shift
  env -i PATH=/usr/bin:/bin HOME="$T/home" XDG_CONFIG_HOME="$T/config" XDG_DATA_HOME="$T/data" XDG_STATE_HOME="$T/state" \
    XDG_CACHE_HOME="$T/cache" XDG_RUNTIME_DIR="$T/run" ODYSSEYVK_IDIOMA="${ODYSSEYVK_IDIOMA:-es}" ODYSSEYVK_STEAM_ABIERTO=0 \
    SPATIALHUB_PLUGIN_PICKER=0 SPATIALHUB_TEST_STANDINS="$T/standins" SPATIALHUB_AUR_HELPER="$T/standins/yay" ODYSSEYVK_HUD_PNG="$out/$name.png" "$@" "$bin" ctl hud --w 1920 --h 1080 >/dev/null 2>&1 || true
  [ -s "$out/$name.png" ] && echo "$out/$name.png" || { echo "not painted: $name" >&2; exit 1; }
}

# «Preguntar»: 0.5.2 fetched and checked; gamescope 3.17.1 published, 3.17.0 from the distribution
installed 0.5.1; mode ask
printf 'checked = %s\ninstalled = 0.5.1\nlatest = 0.5.2\nstatus = available\nstaged = /nonexistent\n' "$now" > "$st/neural/update.conf"
printf 'checked = %s\ninstalled = 3.17.0\nlatest = 3.17.1\nstatus = newer\nvia = package:gamescope\n' "$now" > "$st/gamescope/update.conf"
paint ask-ajustes-top ODYSSEYVK_HUD_PANEL=3
paint ask-complementos ODYSSEYVK_HUD_PANEL=3 ODYSSEYVK_HUD_CORRIDA=${CORRIDA:-840}
paint ask-picker ODYSSEYVK_HUD_PANEL=0 ODYSSEYVK_HUD_PICKER=choose ODYSSEYVK_HUD_PICKER_SCROLL=330

# «Aplicar solas», after it installed 0.5.2: «Actualizado a 0.5.2» and «Volver a la anterior (0.5.1)»
installed 0.5.2; mode auto
mkdir -p "$T/data/spatialhub/plugin-previous/neural"
printf 'id = neural\nversion = 0.5.1\nabi = 1\n' > "$T/data/spatialhub/plugin-previous/neural/plugin.conf"
printf 'checked = %s\ninstalled = 0.5.2\nlatest = 0.5.2\nstatus = applied\napplied = 0.5.2\napplied_from = 0.5.1\napplied_at = %s\n' "$now" "$now" > "$st/neural/update.conf"
paint auto-applied-complementos ODYSSEYVK_HUD_PANEL=3 ODYSSEYVK_HUD_CORRIDA=${CORRIDA:-840}

# a release that needs a newer SpatialHub, and one waiting because the viewer uses the plugin
printf 'checked = %s\ninstalled = 0.5.2\nlatest = 0.6.0\nstatus = needs-host\nneeds = 3.1\n' "$now" > "$st/neural/update.conf"
paint needs-host-complementos ODYSSEYVK_HUD_PANEL=3 ODYSSEYVK_HUD_CORRIDA=${CORRIDA:-840}
printf 'checked = %s\ninstalled = 0.5.2\nlatest = 0.5.3\nstatus = deferred\nin_use = spatialhub (4242)\nstaged = /nonexistent\n' "$now" > "$st/neural/update.conf"
paint deferred-complementos ODYSSEYVK_HUD_PANEL=3 ODYSSEYVK_HUD_CORRIDA=${CORRIDA:-840}

# the card once one is installed
paint notice-card ODYSSEYVK_HUD_AVISO=plugin

# (3.0.8) «Actualizar» never dead: who holds it, the service relaunching the viewer, a failure with its reason
installed 0.5.2; mode auto
printf 'checked = %s\ninstalled = 0.5.2\nlatest = 0.5.3\nstatus = deferred\nin_use = spatialhub (4242)\nin_use_kind = viewer\nstaged = /nonexistent\n' "$now" > "$st/neural/update.conf"
paint held-by-viewer-complementos ODYSSEYVK_HUD_PANEL=3 ODYSSEYVK_HUD_CORRIDA=${CORRIDA:-840}
printf 'checked = %s\ninstalled = 0.5.2\nlatest = 0.5.3\nstatus = deferred\nin_use = spatialhub (4242)\nin_use_kind = viewer\nstaged = /nonexistent\napplying_at = %s\n' "$now" "$now" > "$st/neural/update.conf"
paint updating-complementos ODYSSEYVK_HUD_PANEL=3 ODYSSEYVK_HUD_CORRIDA=${CORRIDA:-840}
printf 'checked = %s\ninstalled = 0.5.2\nlatest = 0.5.3\nstatus = deferred\nin_use = Cyberpunk2077.exe (777)\nin_use_kind = game\npending = 1\nstaged = /nonexistent\n' "$now" > "$st/neural/update.conf"
paint held-by-game-complementos ODYSSEYVK_HUD_PANEL=3 ODYSSEYVK_HUD_CORRIDA=${CORRIDA:-840}
printf 'checked = %s\ninstalled = 0.5.2\nlatest = 0.5.3\nstatus = bad-checksum\n' "$now" > "$st/neural/update.conf"
paint failed-complementos ODYSSEYVK_HUD_PANEL=3 ODYSSEYVK_HUD_CORRIDA=${CORRIDA:-840}
paint updating-notice ODYSSEYVK_HUD_AVISO=plugin-updating
rm -f "$st/neural/update.conf"
# the tools from a distribution package (this machine's gamescope and MAKO, if any; their rows come from these files)
mkdir -p "$st/mako"
pk() { printf 'checked = %s\ninstalled = 3.17.0\nlatest = 3.17.1\nstatus = newer\nvia = package:gamescope\n%b' "$now" "$1" > "$st/gamescope/update.conf"; }
printf 'checked = %s\ninstalled = 5.0.0\nlatest = 5.5.0\nstatus = newer\nvia = package:mako-render\npkg_source = foreign\n' "$now" > "$st/mako/update.conf"
pk 'pkg_source = repo\nrepo_version = 3.17.0\n'
paint package-repo-behind-complementos ODYSSEYVK_HUD_PANEL=3 ODYSSEYVK_HUD_CORRIDA=${PKG_CORRIDA:-1800}
pk 'pkg_source = repo\nrepo_version = 3.17.1\n'
paint package-update-complementos ODYSSEYVK_HUD_PANEL=3 ODYSSEYVK_HUD_CORRIDA=${PKG_CORRIDA:-1800}
pk "pkg_source = repo\nrepo_version = 3.17.1\nresult = cancelled\nresult_at = $now\n"
paint package-cancelled-complementos ODYSSEYVK_HUD_PANEL=3 ODYSSEYVK_HUD_CORRIDA=${PKG_CORRIDA:-1800}
printf 'checked = %s\ninstalled = 3.17.1\nlatest = 3.17.1\nstatus = applied\napplied = 3.17.1\napplied_from = 3.17.0\napplied_at = %s\nvia = package:gamescope\nresult = ok\nresult_at = %s\n' "$now" "$now" "$now" > "$st/gamescope/update.conf"
paint package-updated-complementos ODYSSEYVK_HUD_PANEL=3 ODYSSEYVK_HUD_CORRIDA=${PKG_CORRIDA:-1800}

# (3.0.20) MAKO Renderer's «Actualizar», each way it can be installed (this machine's MAKO is detected; its rows come from these
# files), and the line at the top of Ajustes. A job running is a live process of this script's (a sleep), as `plugin update` is
rm -f "$st/gamescope/update.conf"
mkdir -p "$T/standins"; printf '#!/bin/sh\nexit 1\n' > "$T/standins/yay"; chmod +x "$T/standins/yay"   # shown, never run
sleep 120 & job=$!
mk() { printf 'checked = %s\ninstalled = 5.0.0\nlatest = 5.5.0\nstatus = newer\n%b' "$now" "$1" > "$st/mako/update.conf"; }
mk 'via = package:mako-render\npkg_source = foreign\n'
paint mako-aur-ajustes-top ODYSSEYVK_HUD_PANEL=3
paint mako-aur-complementos ODYSSEYVK_HUD_PANEL=3 ODYSSEYVK_HUD_CORRIDA=${MAKO_CORRIDA:-2010}
mk "via = package:mako-render\npkg_source = foreign\njob_pid = $job\njob_step = terminal\n"
paint mako-aur-terminal-complementos ODYSSEYVK_HUD_PANEL=3 ODYSSEYVK_HUD_CORRIDA=${MAKO_CORRIDA:-2010}
mk "via = package:mako-render\npkg_source = foreign\nresult = cancelled\nresult_at = $now\n"
paint mako-aur-cancelled-complementos ODYSSEYVK_HUD_PANEL=3 ODYSSEYVK_HUD_CORRIDA=${MAKO_CORRIDA:-2010}
mk "via = package:mako-render\npkg_source = foreign\njob_pid = $job\njob_step = waiting-game\nin_use = GameThread (777)\nin_use_kind = game\npending = 1\n"
paint mako-waiting-game-complementos ODYSSEYVK_HUD_PANEL=3 ODYSSEYVK_HUD_CORRIDA=${MAKO_CORRIDA:-2010}
mk 'via = package:mako-renderer-bin\npkg_source = foreign\n'
paint mako-official-pkg-complementos ODYSSEYVK_HUD_PANEL=3 ODYSSEYVK_HUD_CORRIDA=${MAKO_CORRIDA:-2010}
mk 'via = mako:standalone\n'
paint mako-standalone-complementos ODYSSEYVK_HUD_PANEL=3 ODYSSEYVK_HUD_CORRIDA=${MAKO_CORRIDA:-2010}
mk "via = mako:standalone\njob_pid = $job\njob_step = download\n"
paint mako-standalone-downloading-complementos ODYSSEYVK_HUD_PANEL=3 ODYSSEYVK_HUD_CORRIDA=${MAKO_CORRIDA:-2010}
mk 'via = mako:decky\n'
paint mako-decky-complementos ODYSSEYVK_HUD_PANEL=3 ODYSSEYVK_HUD_CORRIDA=${MAKO_CORRIDA:-2010}
printf 'checked = %s\ninstalled = 5.5.0\nlatest = 5.5.0\nstatus = applied\napplied = 5.5.0\napplied_from = 5.0.0\napplied_at = %s\nvia = mako:standalone\nresult = ok\nresult_at = %s\n' "$now" "$now" "$now" > "$st/mako/update.conf"
mkdir -p "$T/data/spatialhub/plugin-previous/mako"
printf 'version = 5.0.0\nkind = standalone\nready = unpacked\n' > "$T/data/spatialhub/plugin-previous/mako/kept.conf"
paint mako-applied-complementos ODYSSEYVK_HUD_PANEL=3 ODYSSEYVK_HUD_CORRIDA=${MAKO_CORRIDA:-2010}
kill $job 2>/dev/null; wait $job 2>/dev/null || true
