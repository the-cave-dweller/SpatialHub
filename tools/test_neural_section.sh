#!/usr/bin/env bash
# Efectos → «Renderizado neuronal» (its own tab since 2.7.0) on the CPU: the rows, what each click sends to Neural Forge and, with a path as the second
# argument, the painted column. BUILD is a CMake build folder of this tree with spatialhub-panel already built.
#   tools/test_neural_section.sh BUILD [COLUMN.png]
set -eu
build=$(cd "$1" && pwd)
render=${2:-}
cd "$(dirname "$0")/.."
repo=$PWD
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
compile=$(ninja -C "$build" -t commands CMakeFiles/odysseyvk-panel.dir/src/preferencias.cpp.o | tail -1 | sed 's/ -MD .*//')
(cd "$build" && eval "$compile -c '$repo/tools/test_neural_section.cpp' -o '$scratch/test.o'")
objects=$(ninja -C "$build" -t commands spatialhub-panel | tail -1 | tr ' ' '\n' | grep '\.o$' | grep -v 'panel_main\.cpp\.o$' | tr '\n' ' ')
libs=$(ninja -C "$build" -t commands spatialhub-panel | tail -1 | sed 's/.* -o spatialhub-panel //; s/ && :$//')
(cd "$build" && c++ -O1 -o "$scratch/test" "$scratch/test.o" $objects $libs)
export HOME="$scratch/home" XDG_CONFIG_HOME="$scratch/home/.config" XDG_STATE_HOME="$scratch/home/.local/state" XDG_DATA_HOME="$scratch/home/.local/share"
export XDG_RUNTIME_DIR="$scratch/run" ODYSSEYVK_NEURAL_FORGE_CLI="$scratch/fake cli" NFCTL_FIXTURE="$scratch/asked" ODYSSEYVK_IDIOMA="${ODYSSEYVK_IDIOMA:-es}"
export NFCTL_USER_CONFIG="$XDG_CONFIG_HOME"
export SPATIALHUB_NEURAL_LINE="$scratch/neural-line"   # the preview line's file: not the one a running game looks at
export SPATIALHUB_NEURAL_STATE="$scratch/neural-state"   # (2.7.3) where the plugin of a running game says what it does, and the switch file: not this machine's
export ODYSSEYVK_NEURAL_FORGE_POLL=0 ODYSSEYVK_NEURAL_FORGE_LAYER=-   # each fill looks at Neural Forge again; no layer of this machine's
export ODYSSEYVK_PROFUNDIDAD_SHM="/spatialhub-test-no-game-$$"   # (2.7.1) no game of this machine is the game under the panel (neural_in_game.h)
mkdir -p "$XDG_CONFIG_HOME/neural-forge" "$XDG_STATE_HOME" "$XDG_DATA_HOME" "$XDG_RUNTIME_DIR"
chmod 700 "$XDG_RUNTIME_DIR"
printf 'set_placement=1\nset_intensity=1.3\nset_local_tone=1.25\nset_local_structure=1.45\nset_skin_structure=1.2\n' > "$XDG_CONFIG_HOME/neural-forge/config.ini"
: > "$NFCTL_FIXTURE"
cat > "$ODYSSEYVK_NEURAL_FORGE_CLI" <<'CLI'
#!/bin/sh
# Stands in for neural-forge-cli: `shmctl set` rewrites config.ini as the real one does, and `shmctl status` shows a game that
# runs with what is saved: its frame counter moves at each look, it holds where its Placement says (Auto before DLSS), and
# its settings are the channel's. The test bends it: NFCTL_STILL=1 a game that closed (its values stay, the counter stands
# still), NFCTL_STATE its state whatever was set, NFCTL_GAME_PLACEMENT a game with a Placement of its own, NFCTL_REASON
# Neural Forge's own sentence.
# (2.6.31) NFCTL_LIVE_FAILS=1: it refuses a change that comes with a settings folder other than the user's (the live-only one).
# (2.7.3) NFCTL_LIVE_FOLLOW=1: what is put in its channel alone (`enabled`) is what the status says next, with `native_running` and
# its state following the model's switch, as Neural Forge's own status does: the hand-over to SpatialHub's renderer waits for that.
ini="$XDG_CONFIG_HOME/neural-forge/config.ini"
mkdir -p "$XDG_CONFIG_HOME/neural-forge"
[ "$XDG_CONFIG_HOME" = "$NFCTL_USER_CONFIG" ] && whose= || whose='alone: '
if [ "$1 $2" = "shmctl status" ]; then
  looks=$(cat "$XDG_RUNTIME_DIR/nf-looks" 2>/dev/null || echo 10)
  [ "${NFCTL_STILL:-0}" = 1 ] || looks=$((looks + 1))
  echo "$looks" > "$XDG_RUNTIME_DIR/nf-looks"
  saved=$(sed -n 's/^set_placement=//p' "$ini" | tail -1)
  enabled=$(sed -n 's/^set_enabled=//p' "$ini" | tail -1)
  placement=${NFCTL_GAME_PLACEMENT:-${saved:-0}}
  case "$placement" in 2) state='3 (holding after DLSS)' ;; 3) state='0 (off)' ;; *) state='2 (holding before the upscaler)' ;; esac
  running=
  if [ "${NFCTL_LIVE_FOLLOW:-0}" = 1 ]; then
    [ -f "$XDG_RUNTIME_DIR/nf-live-enabled" ] && enabled=$(cat "$XDG_RUNTIME_DIR/nf-live-enabled")
    if [ "${enabled:-1}" = 0 ]; then state='0 (off)'; running='native_running=0'; else running='native_running=1'; fi
  fi
  printf '# live status\nlayer_frames=%s\npreupscale_state=%s\npreupscale_reason=%s\nlayer_reason=\nsecond_gpu_present_line=\n%s\n# settings (x)\nenabled=%s\nplacement=%s\n' \
    "$((looks * 120))" "${NFCTL_STATE:-$state}" "${NFCTL_REASON:-}" "$running" "${enabled:-1}" "$placement"
  exit 0
fi
[ "${NFCTL_REFUSE:-0}" = 1 ] && { echo "shmctl set: no"; exit 1; }
[ -n "$whose" ] && [ "${NFCTL_LIVE_FAILS:-0}" = 1 ] && { echo "shmctl set: no channel"; exit 1; }
echo "$whose$*" >> "$NFCTL_FIXTURE"
if [ "$1 $2" = "game-settings set" ]; then
  case "$4=$5" in placement=auto) v=0 ;; placement=before) v=1 ;; placement=upscaled) v=2 ;; placement=present) v=3 ;; *) v=$5 ;; esac
  printf '[%s]\nset_%s=%s\n' "$3" "$4" "$v" >> "$XDG_CONFIG_HOME/neural-forge/games.ini"
  exit 0
fi
[ "$1 $2" = "shmctl set" ] || exit 2
[ -n "$whose" ] && [ "${NFCTL_LIVE_FOLLOW:-0}" = 1 ] && [ "$3" = enabled ] && echo "$4" > "$XDG_RUNTIME_DIR/nf-live-enabled"
case "$3=$4" in placement=auto) v=0 ;; placement=before) v=1 ;; placement=upscaled) v=2 ;; placement=present) v=3 ;; *) v=$4 ;; esac
grep -v "^set_$3=" "$ini" > "$ini.new" || true
echo "set_$3=$v" >> "$ini.new"
mv "$ini.new" "$ini"
CLI
chmod +x "$ODYSSEYVK_NEURAL_FORGE_CLI"
if [ -n "$render" ]; then NEURAL_SECTION_RENDER="$render" "$scratch/test"; else "$scratch/test"; fi
