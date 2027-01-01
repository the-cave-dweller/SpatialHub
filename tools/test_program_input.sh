#!/usr/bin/env bash
# Usage: bash tools/test_program_input.sh BUILD
# Two tile clicks in a single frame must not operate a row on the new page.
# The simulated updater records dispatch without downloading or installing.
set -euo pipefail
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
mkdir -p "$scratch"/{bin,home/.config/spatialhub,state/odysseyvk,share,cache,run}
chmod 700 "$scratch/run"
cp "$1/spatialhub-panel" "$scratch/bin/"
cd "$scratch"
printf '#!/bin/sh\nexit 0\n' > bin/spatialhub
cp bin/spatialhub bin/systemctl
cat > bin/systemd-run <<'EOF'
#!/bin/sh
case "$*" in *"/spatialhub update") echo update >> "$HOME/requests";; esac
EOF
cat > bin/gamescope <<'EOF'
#!/bin/sh
echo "$*" >> "$HOME/probes"
echo 'gamescope version 3.17'
EOF
chmod +x bin/*
touch home/.config/spatialhub/primeros-pasos-oculto
echo 'shown = 1' > home/.config/spatialhub/first-run
printf '%s\n' juegos ajustes:display integraciones ajustes > home/.config/spatialhub/pestanas-fijadas
echo '99.0' > remote
printf 'remota = 99.0\nhora = %s\n' "$(date +%s)" > state/odysseyvk/actualizacion
env -i PATH="$scratch/bin:/usr/bin:/bin" HOME="$scratch/home" LANG=C.UTF-8 XDG_CONFIG_HOME="$scratch/home/.config" \
  XDG_STATE_HOME="$scratch/state" XDG_CACHE_HOME="$scratch/cache" XDG_DATA_HOME="$scratch/share" \
  XDG_RUNTIME_DIR="$scratch/run" XDG_SESSION_TYPE=wayland \
  KWIN_COMPOSE=Q QT_QPA_PLATFORM=offscreen LIBGL_ALWAYS_SOFTWARE=1 GALLIUM_DRIVER=llvmpipe \
  ODYSSEYVK_FULL3D_AVISO=0 ODYSSEYVK_STEAM_ABIERTO=0 ODYSSEYVK_SERVICE=systemd ODYSSEYVK_URL_VERSION="file://$scratch/remote" \
  ODYSSEYVK_PANTALLAS_PRUEBA='DP-4|SAM|Odyssey G90XF|3840x2160' SPATIALHUB_OFFLINE=1 \
  SPATIALHUB_FILL_TRACE=1 SPATIALHUB_PLUGIN_PICKER=0 dbus-run-session -- bash -eu <<'EOF'
kwin_wayland --virtual --width 1920 --height 1080 --no-global-shortcuts --socket=wayland-test > kwin.log 2>&1 &
pid=$!
trap 'kill "$pid" 2>/dev/null || true; wait "$pid" || true' EXIT
export WAYLAND_DISPLAY=wayland-test
for i in {1..100}; do [[ -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" ]] && break; sleep .05; done
run() {
  ODYSSEYVK_PANEL_GUION="0.3 pestana 3;$2;3.8 fin" timeout 12 bin/spatialhub-panel --games > "$1.log" 2>&1 ||
    { tail -15 "$1.log"; exit 1; }
}
run program '0.7 golpe ajustes:abrir:program;0.7 golpe ajustes:abrir:program;1.3 golpe actualizar'
grep -qF '[ajustes] ajustes:abrir:program' program.log
if grep -E '^\[ajustes\] (plegar:|actualizar_auto |actualizaciones |desinstalar|archive:)|there is no row|plugins: start' program.log; then exit 1; fi
test "$(wc -l < "$HOME/requests")" = 1
run notice '0.7 golpe ajustes:avisos 100'
test "$(wc -l < "$HOME/requests")" = 2
test ! -s "$HOME/probes"
run plugins '0.7 golpe ajustes:abrir:plugins;1.5 fin'
grep -q 'plugins: start' plugins.log
grep -Fxq -- '--version' "$HOME/probes"
echo 'Program, update notice, queued clicks and on-demand tool detection passed.'
EOF
