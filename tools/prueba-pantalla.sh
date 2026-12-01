#!/usr/bin/env bash
# The screen tests that found the lens field's error (1.63), on the real panel: it turns the lens and the tracking on, as a video would.
# With no 3D open. Each one ends by itself after 45 s (SEGUNDOS=N for another time), or with Ctrl+C in this terminal: not Ctrl+Z, which
# leaves the camera and the lens taken.
#
#   tools/prueba-pantalla.sh barras           text and bars at five depths, at the top, the middle and the bottom
#   tools/prueba-pantalla.sh barras antes     the same with the INSTALLED program and serve.conf's ramps, to compare
#   tools/prueba-pantalla.sh letras [antes]   cover one eye: the left one has to see an L in the nine places, the right one an R.
#                                             The other way round, the eyes are swapped: half a cycle of `fase`
#   tools/prueba-pantalla.sh fase izq|der     thirteen columns with a phase each, for the left or the right eye: cover the other one and
#                                             say which columns are the darkest in each row (7 = the phase as it is)
#   tools/prueba-pantalla.sh ojo              one eye white and the other black; the pose stays still 6 s after the face is seen:
#                                             cover one eye, the open one has to see a single tone all over the screen
set -euo pipefail

here=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
bin="$here/build/odysseyvk"
[ -x "$bin" ] || bin="$here/../build/odysseyvk"
conf="$HOME/.config/odysseyvk/serve.conf"
hub="${XDG_STATE_HOME:-$HOME/.local/state}/odysseyvk/hub"
what="${1:-barras}" when="${2:-ahora}"
if [ -r "$hub" ] && ! grep -q '^sesion = ninguna' "$hub"; then echo "a 3D session is open: close it first" >&2; exit 1; fi

# one at a time: two would take the camera from each other
other=$(pgrep -f 'odysseyvk test ' || true)
if [ -n "$other" ]; then echo "another test is open (PID $(echo $other)): close it first (if it was paused with Ctrl+Z: fg, then Ctrl+C)" >&2; exit 1; fi

# and with the camera free: without the tracking the weave follows nobody and the test says nothing
if [ -z "${ODYSSEYVK_SOLO_DECIR:-}" ] && command -v fuser >/dev/null; then
  cam=$(sed -n 's/^[[:space:]]*camara[[:space:]]*=[[:space:]]*\([^[:space:]#]*\).*/\1/p' "$HOME/.config/odysseyvk/serve.conf" 2>/dev/null | tail -1)
  for i in 1 2 3 4 5 6; do fuser -s "${cam:-/dev/video0}" 2>/dev/null || break; [ "$i" -lt 6 ] || { echo "the camera is taken by: $(fuser -v "${cam:-/dev/video0}" 2>&1 | tail -n +2)" >&2; exit 1; }; sleep 1; done
fi

# a key of serve.conf (the program's own comment and decimal rules); empty without it
valor() { sed -n "s/^[[:space:]]*$1[[:space:]]*=[[:space:]]*//p" "${2:-$conf}" 2>/dev/null | tail -1 | sed 's/[[:space:]]#.*//; s/[[:space:]]*$//; s/,/./g'; }
envs=() args=(test --sbs --sin-suavizado --track --segundos "${SEGUNDOS:-45}")
[ "$what" != letras ] && [ "$what" != fase ] || envs+=(ODYSSEYVK_CONGELA=8)   # the pose stays still 8 s after the face is seen
pon() { local v; v=$(valor "$1" "${3:-$conf}"); [ -z "$v" ] || envs+=("$2=$v"); }
pasa() { local v; v=$(valor "$1" "${3:-$conf}"); [ -z "$v" ] || args+=("$2" "$v"); }
pon exp_anticipacion ODYSSEYVK_ANTICIPACION
pasa hz --hz
pasa suavizado --track-suavizado
pasa camara --track-dev
pasa filtro --filtro
if [ "$when" = antes ]; then
  bin=$(command -v odysseyvk)
  old="$conf"; [ ! -r "$conf.antes-1.63" ] || old="$conf.antes-1.63"
  pon rampa_x ODYSSEYVK_RAMPA_X "$old"; pon rampa_y ODYSSEYVK_RAMPA_Y "$old"; pon crosstalk_base ODYSSEYVK_CROSSTALK_BASE "$old"
  pasa fase --align "$old"
else
  pon lente ODYSSEYVK_LENTE   # the ramps, the phase and the even crosstalk are left out on purpose: the service retires them
fi
case "$what" in
  barras|letras|fase)
    png=$(mktemp --suffix=.png "${TMPDIR:-/tmp}/odysseyvk-pantalla.XXXXXX"); trap 'rm -f "$png"' EXIT
    python3 "$here/tools/screen_pattern.py" "$png" $(case "$what-$when" in letras*) echo letters ;; fase-der) echo phase-right ;; fase*) echo phase-left ;; esac)
    envs+=("ODYSSEYVK_FUENTE_PNG=$png")
    # without the crosstalk's subtraction, which would hide the light that leaks
    [ "$what" != fase ] || envs+=("ODYSSEYVK_PRUEBA=18" "ODYSSEYVK_CROSSTALK_BASE=0") ;;
  ojo)
    [ "$when" != antes ] || { echo "«ojo» needs 1.63" >&2; exit 1; }
    envs+=("ODYSSEYVK_UN_OJO=1" "ODYSSEYVK_CONGELA=6") ;;
  *) sed -n '2,15p' "${BASH_SOURCE[0]}"; exit 2 ;;
esac
echo "$("$bin" --version | tail -1): ${envs[*]} ${args[*]}"
[ -z "${ODYSSEYVK_SOLO_DECIR:-}" ] || exit 0
env "${envs[@]}" "$bin" "${args[@]}"
