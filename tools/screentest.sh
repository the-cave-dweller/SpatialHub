#!/usr/bin/env bash
# The screen tests of the lens (docs/SCREEN-TEST.md): what each eye sees, measured with the eyes and one at a time. They turn the lens and the
# tracking on, as a video would. Run `spatialhub screentest` or use tools/screentest.sh from the repository.
#
#   spatialhub screentest bars               text and bars at five depths, at the top, the middle and the bottom: where is there a ghost?
#   spatialhub screentest zones left|right   thirteen columns with a phase each, in nine zones (A1 to C3): where is the dark centred?
#   spatialhub screentest phase left|right   the same thirteen columns, over the whole screen
#   spatialhub screentest colours left|right the same thirteen columns, red at the top, green in the middle and blue at the bottom
#   spatialhub screentest black left|right   that eye black and the other one in colours, by columns: what is left over, the panel's or the eyes'?
#   spatialhub screentest hdr                with the screen in HDR: in the dark row, is side 1 pinkish and side 2 not? (Settings asks it on its own)
#   spatialhub screentest letters            the left eye has to see an L in the nine places and the right one an R
#   spatialhub screentest eye                one eye white and the other black: the open one has to see a single tone
#
# Close one eye and keep your face visible to the tracker. The tests end after 45 s by default, 90 s for zones and 120 s for HDR.
# Values to try, with the words of serve.conf: fase=0.028 rampa_x=... rampa_y=0.00003 crosstalk_base=0.02 exp_anticipacion=35; and seconds=N.
# The names in Spanish are valid too: barras, zonas izq|der, fase, colores, negro izq|der, letras, ojo.
set -euo pipefail

here=$(cd "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")" && pwd)
pictures="$here"; [ -r "$pictures/bars.png" ] || pictures="$here/../assets/screentest"
bin="${ODYSSEYVK_BIN:-}"
if [ -z "$bin" ]; then
  for name in spatialhub odysseyvk; do
    for candidate in "$here/../build/$name" "$here/../../../bin/$name" "$(command -v "$name" || true)"; do
      if [ -x "$candidate" ]; then bin="$candidate"; break 2; fi
    done
  done
fi
[ -x "$bin" ] || { echo "SpatialHub executable not found. Build it or install it first." >&2; exit 1; }
conf="$HOME/.config/spatialhub/serve.conf"; [ -r "$conf" ] || conf="$HOME/.config/odysseyvk/serve.conf"
state="${XDG_STATE_HOME:-$HOME/.local/state}/odysseyvk"

what="" eye=left seconds="${SEGUNDOS:-}" output=""
declare -A set=()
for a in "$@"; do
  case "$a" in
    bars|barras) what=bars ;;
    zones|zonas) what=zones ;;
    phase|fase) what=phase ;;
    colours|colors|colores) what=colours ;;
    black|negro) what=black ;;
    hdr) what=hdr ;;
    output=*) output="${a#*=}" ;;
    letters|letras) what=letters ;;
    eye|ojo) what=eye ;;
    left|izq|izquierdo) eye=left ;;
    right|der|derecho) eye=right ;;
    seconds=*|segundos=*) seconds="${a#*=}" ;;
    fase=*|rampa_x=*|rampa_y=*|crosstalk_base=*|filtro=*|exp_anticipacion=*) set[${a%%=*}]=$(echo "${a#*=}" | tr , .) ;;
    *) what="" ; break ;;
  esac
done
if [ -z "$what" ]; then sed -n '5,16p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; exit 2; fi
[ -n "$seconds" ] || { [ "$what" = zones ] && seconds=90 || seconds=45; [ "$what" != hdr ] || seconds=120; }

dry="${ODYSSEYVK_SOLO_DECIR:-}"
if [ -r "$state/hub" ] && ! grep -q '^sesion = ninguna' "$state/hub"; then echo "a 3D session is open: close it first" >&2; exit 1; fi
# (v1.82) the two sides only say something with the screen in HDR; 3 = it is not (the panel tells it apart)
if [ "$what" = hdr ] && [ -z "$dry" ] && command -v kscreen-doctor >/dev/null; then
  kscreen-doctor -o 2>/dev/null | sed 's/\x1b\[[0-9;]*m//g' | awk -v want="$output" '/^Output:/ { name=$3 } /HDR: enabled/ && (want == "" || name == want) { on=1 } END { exit !on }' ||
    { echo "the screen is not in HDR: turn it on in the system's display settings first" >&2; exit 3; }
fi
# one at a time: two would take the camera from each other
other=$(for p in $(pgrep -x 'spatialhub|odysseyvk'); do tr '\0' ' ' < "/proc/$p/cmdline" 2>/dev/null | grep -q '^[^ ]* test ' && echo "$p"; done; true)
if [ -n "$other" ]; then echo "another test is open (PID $(echo $other)): close it first (if it was paused with Ctrl+Z: fg, then Ctrl+C)" >&2; exit 1; fi

# a key of serve.conf (the program's own comment and decimal rules); empty without it
key() { sed -n "s/^[[:space:]]*$1[[:space:]]*=[[:space:]]*//p" "$conf" 2>/dev/null | tail -1 | sed 's/[[:space:]]#.*//; s/[[:space:]]*$//; s/,/./g'; }
# and with the camera free: without the tracking the weave follows nobody and the test says nothing
if [ -z "$dry" ] && command -v fuser >/dev/null; then
  cam=$(sed -n 's/^[[:space:]]*camara[[:space:]]*=[[:space:]]*\([^[:space:]#]*\).*/\1/p' "$conf" 2>/dev/null | tail -1)
  for i in 1 2 3 4 5 6; do fuser -s "${cam:-/dev/video0}" 2>/dev/null || break; [ "$i" -lt 6 ] || { echo "the camera is taken by: $(fuser -v "${cam:-/dev/video0}" 2>&1 | tail -n +2)" >&2; exit 1; }; sleep 1; done
fi

envs=() args=(test --sbs --no-smoothing --track --seconds "$seconds")
to_env() { [ -z "$2" ] || envs+=("$1=$2"); }
to_arg() { [ -z "$2" ] || args+=("$1" "$2"); }
# the four that were tuned against the lens field's error before 1.63 count only once the service has retired the old ones
now() { if [ -n "${set[$1]:-}" ]; then echo "${set[$1]}"; elif [ -e "${conf%/*}/campo-lente-1.63" ] || [ -e "$state/campo-lente-1.63" ]; then key "$1"; fi; }
lead=${set[exp_anticipacion]:-$(key exp_anticipacion)}
to_env ODYSSEYVK_ANTICIPACION "${lead:-16}"   # never saved = the 16 ms default (src/desk3d.h kHeadLeadDefault); a saved 0 stays 0
to_env ODYSSEYVK_LENTE "$(key lente)"
if [ "$what" != hdr ] && [ -z "${ODYSSEYVK_HDR10:-}" ] && [ "$(key hdr_sin_mezcla)" = si ]; then envs+=(ODYSSEYVK_HDR10=1); fi
to_env ODYSSEYVK_RAMPA_X "$(now rampa_x)"
to_env ODYSSEYVK_RAMPA_Y "$(now rampa_y)"
to_arg --align "$(now fase)"
to_arg --filter "${set[filtro]:-$(key filtro)}"
to_arg --hz "$(key hz)"
to_arg --track-smoothing "$(key suavizado)"
to_arg --track-dev "$(key camara)"
to_arg --output "$output"
crosstalk=$(now crosstalk_base)
case "$what" in
  bars|letters) envs+=("ODYSSEYVK_FUENTE_PNG=$pictures/$what.png") ;;
  # without the crosstalk's subtraction, which would hide the light that leaks
  phase) envs+=("ODYSSEYVK_FUENTE_PNG=$pictures/phase-$eye.png" ODYSSEYVK_PRUEBA=18); crosstalk=${set[crosstalk_base]:-0} ;;
  colours) envs+=("ODYSSEYVK_FUENTE_PNG=$pictures/phase-$eye.png" ODYSSEYVK_PRUEBA=20); crosstalk=${set[crosstalk_base]:-0} ;;
  black) envs+=("ODYSSEYVK_FUENTE_PNG=$pictures/black-$eye.png"); crosstalk=${set[crosstalk_base]:-0} ;;
  hdr) envs+=(ODYSSEYVK_HDR10=4 "ODYSSEYVK_FUENTE_PNG=$pictures/hdr.png"); crosstalk=${set[crosstalk_base]:-0} ;;
  zones) envs+=("ODYSSEYVK_FUENTE_PNG=$pictures/zones-$eye.png" ODYSSEYVK_PRUEBA=19); crosstalk=${set[crosstalk_base]:-0} ;;
  eye) envs+=(ODYSSEYVK_UN_OJO=$([ "$eye" = right ] && echo 2 || echo 1)) ;;
esac
to_env ODYSSEYVK_CROSSTALK_BASE "$crosstalk"
case "$what" in zones|phase|colours|black) say="$what, with the $eye eye open and the other one closed" ;; *) say="$what" ;; esac
echo "$say · $("$bin" --version | tail -1) · ${envs[*]} ${args[*]}"
[ -z "$dry" ] || exit 0

log=$(mktemp "${TMPDIR:-/tmp}/spatialhub-screentest.XXXXXX"); trap 'rm -f "$log"' EXIT
echo "(it closes by itself in $seconds s; Ctrl+C in this terminal closes it, not Ctrl+Z)"
env "${envs[@]}" "$bin" "${args[@]}" > "$log" 2>&1 || echo "the viewer ended with status $?"
[ -z "${LARGO:-}" ] || cat "$log"
grep -aE '^\[(aviso|error|hdr10)\]|\[rastreo\] (no arranco|the camera)' "$log" || true
# what the tracking saw: without it the test says nothing
sed -nE 's/.*panel \( *([-0-9.]+), *([-0-9.]+), *([-0-9.]+)\) cm.*/\1 \2 \3/p' "$log" | awk '
  { x=$1; z=$3; if (NR==1) { a=b=x; c=d=z } if (x<a) a=x; if (x>b) b=x; if (z<c) c=z; if (z>d) d=z; sx+=x; sy+=$2; sz+=z }
  END { if (!NR) print "head: NOT TRACKED, this run does not count";
        else { printf "head: tracked %d s, on average %.1f cm to the side, %.1f up, %.1f away; it moved %.1f cm sideways and %.1f in distance\n", NR, sx/NR, sy/NR, sz/NR, b-a, d-c;
               if (b-a > 8 || d-c > 12) print "      that is a lot: somebody else or a change of place, do not count it" } }'
# how long the camera's picture takes to become a pose: when it is uneven, a head that moves is followed worse
sed -nE 's/.*de la imagen a la pose ([-0-9.]+) ms \(peor ([-0-9.]+)\).*/\1 \2/p' "$log" | awk '$1>0 { n++; s+=$1; if ($2>w) w=$2; if ($2>$1+10) late++ }
  END { if (n) printf "camera: %.1f ms from the picture to the pose, %.1f at most; %d seconds of %d with one more than 10 ms late\n", s/n, w, late, n }'
