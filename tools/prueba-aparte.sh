#!/usr/bin/env bash
# Runs `spatialhub test` inside a SEPARATE compositor without output (gamescope in headless mode), with its own state
# folder and its own copy of the settings. It opens no window on the desktop, takes the focus from nothing and does not touch
# an open 3D session: it serves to test the viewer (the weave, the pill, the live changes with ODYSSEY_GOLPE, the dump) while
# Rodolfo is watching a video.
#
#   tools/prueba-aparte.sh [-t SECONDS] [-e STATE_FOLDER] [VAR=value ...] -- ARGUMENTS
#
#   tools/prueba-aparte.sh ODYSSEYVK_FUENTE_PNG=/path/frame.png ODYSSEYVK_FUENTE_VIVA=1 \
#       ODYSSEYVK_VOLCADO_CUADRO=80 -- --sbs --sin-interfaz --dump /path/output
#
# The ARGUMENTS are those of `spatialhub test`; --windowed --no-panel --no-lens --no-scaler are always added here (without
# panel, lens or scaler: there is no monitor in there). The canvas comes out at 3840x2160.
#
# The settings: STATE_FOLDER/home is a home where everything is a link to the real one (the networks, the caches, the fonts)
# except ~/.config/spatialhub and MAKO's ~/.config/mako-render, which are copies: what the test viewer chooses, remembers or
# moves there does not reach the real ones. What it writes in any other folder does. With -e the folder and its copy are kept
# and used again (delete FOLDER/home for a new copy); without it the copy is deleted at the end. With HOME=... among the VAR the
# home is the one given, as it is. To send orders to the test viewer (`ctl ...`), with both:
#   HOME=FOLDER/home XDG_CONFIG_HOME=FOLDER/home/.config XDG_STATE_HOME=FOLDER build/spatialhub ctl ...
set -euo pipefail

here=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
bin="$here/build/spatialhub"
if [ ! -x "$bin" ] && [ -x "$here/build/odysseyvk" ]; then bin="$here/build/odysseyvk"; fi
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
command -v gamescope >/dev/null || { echo "Gamescope is required for the separate compositor." >&2; exit 1; }
[ -x "$bin" ] || { echo "Build the SpatialHub executable first: $bin" >&2; exit 1; }
borrar=""
[ -n "$estado" ] || { estado=$(mktemp -d "${TMPDIR:-/tmp}/odysseyvk-aparte.XXXXXX"); borrar=si; }
mkdir -p "$estado"
estado=$(cd "$estado" && pwd)

# the home with the copy of the settings. Only links and copies are made: nothing is written through them
link_all() {   # FROM TO EXCEPT...: each entry of a folder, hidden ones too, as a link
  local from=$1 to=$2 e n
  shift 2
  mkdir -p "$to"
  for e in "$from"/* "$from"/.[!.]* "$from"/..?*; do
    n=${e##*/}
    [ -e "$e" ] || [ -L "$e" ] || continue
    case " $* " in *" $n "*) continue ;; esac
    ln -s "$e" "$to/$n"
  done
}
aislado=(XDG_STATE_HOME="$estado")
dada=""
for v in "${ambiente[@]}"; do case "$v" in HOME=*) dada=si ;; esac; done
if [ -z "$dada" ]; then
  casa="$estado/home"
  if [ ! -d "$casa" ]; then
    de="${XDG_CONFIG_HOME:-$HOME/.config}"
    nueva="$casa.$$"   # whole or not at all: one cut half way is not taken for the copy the next time
    link_all "$HOME" "$nueva" .config .local
    link_all "$de" "$nueva/.config" spatialhub odysseyvk mako-render
    link_all "$HOME/.local" "$nueva/.local" state
    mkdir -p "$nueva/.config/spatialhub"
    suya="$HOME/.config/spatialhub"; [ -d "$suya" ] || suya="$HOME/.config/odysseyvk"   # (v1.87) with the old name until the new version starts
    [ ! -d "$suya" ] || cp -a --reflink=auto "$suya/." "$nueva/.config/spatialhub/"
    [ ! -d "$de/mako-render" ] || cp -a --reflink=auto "$de/mako-render" "$nueva/.config/"
    mv "$nueva" "$casa"
  fi
  aislado+=(HOME="$casa" XDG_CONFIG_HOME="$casa/.config")
fi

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
acabar() {
  barrer
  # the copy of the settings; rm does not follow the links. What the state says (its logs) stays
  [ -z "$borrar" ] || [ -n "$dada" ] || rm -rf -- "$estado/home" "$estado/home.$$"
}
trap acabar EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
trap 'exit 129' HUP

# The guard inside: if for whatever reason the viewer were not going to connect to the separate compositor (and it were to
# the real desktop), it is not launched.
ODYSSEYVK_APARTE="$marca" timeout -k 3 "$tope" gamescope --backend headless -W 3840 -H 2160 --expose-wayland -- \
  env "${aislado[@]}" "${ambiente[@]}" \
  sh -c 'case "$WAYLAND_DISPLAY" in gamescope-*) ;; *) echo "esto NO es el compositor aparte: no se lanza nada" >&2; exit 9 ;; esac; exec "$0" "$@"' \
  "$bin" test --windowed --no-panel --no-lens --no-scaler "$@" &
rc=0
wait "$!" || rc=$?
exit "$rc"
