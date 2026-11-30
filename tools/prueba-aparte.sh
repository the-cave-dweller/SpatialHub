#!/usr/bin/env bash
# Runs `odysseyvk test` inside a SEPARATE compositor without output (gamescope in headless mode), with its own state
# folder. It opens no window on the desktop, takes the focus from nothing and does not touch an open 3D session: it serves
# to test the viewer (the weave, the pill, the live changes with ODYSSEY_GOLPE, the dump) while Rodolfo is watching a video.
#
#   tools/prueba-aparte.sh [-t SECONDS] [-e STATE_FOLDER] [VAR=value ...] -- ARGUMENTS
#
#   tools/prueba-aparte.sh ODYSSEYVK_FUENTE_PNG=/path/frame.png ODYSSEYVK_FUENTE_VIVA=1 \
#       ODYSSEYVK_VOLCADO_CUADRO=80 -- --sbs --sin-interfaz --dump /path/output
#
# The ARGUMENTS are those of `odysseyvk test`; --windowed --no-panel --no-lens --no-scaler are always added here (without
# panel, lens or scaler: there is no monitor in there). The canvas comes out at 3840x2160. To send orders to the test viewer
# (`ctl ...`) the same state folder has to be used:  XDG_STATE_HOME=FOLDER build/odysseyvk ctl ...
set -euo pipefail

here=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
bin="$here/build/odysseyvk"
tope=60
estado=""
while [ $# -gt 0 ]; do
  case "$1" in
    -t) tope="$2"; shift 2 ;;
    -e) estado="$2"; shift 2 ;;
    *) break ;;
  esac
done
ambiente=()
while [ $# -gt 0 ] && [ "$1" != "--" ]; do ambiente+=("$1"); shift; done
[ "${1:-}" = "--" ] && shift
command -v gamescope >/dev/null || { echo "falta gamescope (es el compositor aparte)" >&2; exit 1; }
[ -x "$bin" ] || { echo "no esta compilado: $bin" >&2; exit 1; }
[ -n "$estado" ] || estado=$(mktemp -d "${TMPDIR:-/tmp}/odysseyvk-aparte.XXXXXX")
mkdir -p "$estado"

# (v1.16) At the end (because of the limit, Ctrl+C or a signal) nothing is left alive: everything this test starts carries
# the mark ODYSSEYVK_APARTE in its environment and everything marked that is still there is killed (SIGTERM, and SIGKILL
# after 3 s). Before, `timeout` only killed gamescope: seen on 27 Nov, two test viewers alive for almost 10 h (606 + 738 MiB
# of VRAM), orphaned under systemd --user with their gamescopereaper, and no longer heeding SIGTERM or SIGINT
marca="$$-$RANDOM$RANDOM"
barrer() {
  local i p vivos
  for i in 1 2 3 4 5 6; do
    vivos=()
    for p in /proc/[0-9]*; do
      p=${p#/proc/}
      [ "$p" = "$$" ] && continue
      grep -qxzF "ODYSSEYVK_APARTE=$marca" "/proc/$p/environ" 2>/dev/null && vivos+=("$p")
    done
    [ ${#vivos[@]} -eq 0 ] && return 0
    if [ "$i" -eq 1 ]; then
      kill -TERM "${vivos[@]}" 2>/dev/null || true
    elif [ "$i" -ge 4 ]; then
      echo "prueba-aparte: ${vivos[*]} siguen vivos despues de SIGTERM: SIGKILL" >&2
      kill -KILL "${vivos[@]}" 2>/dev/null || true
    fi
    sleep 1
  done
}
trap barrer EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
trap 'exit 129' HUP

# The guard inside: if for whatever reason the viewer were not going to connect to the separate compositor (and it were to
# the real desktop), it is not launched.
ODYSSEYVK_APARTE="$marca" timeout -k 3 "$tope" gamescope --backend headless -W 3840 -H 2160 --expose-wayland -- \
  env XDG_STATE_HOME="$estado" "${ambiente[@]}" \
  sh -c 'case "$WAYLAND_DISPLAY" in gamescope-*) ;; *) echo "esto NO es el compositor aparte: no se lanza nada" >&2; exit 9 ;; esac; exec "$0" "$@"' \
  "$bin" test --windowed --no-panel --no-lens --no-scaler "$@" &
rc=0
wait "$!" || rc=$?
exit "$rc"
