#!/usr/bin/env bash
# (3.5.12) the game's CPU cores row in the hub, on the CPU (tools/test_cpu_placement_panel.cpp). BUILD is a CMake build folder of
# this tree with spatialhub-panel built; OUT, a folder for the painted page.
#   tools/test_cpu_placement_panel.sh BUILD [OUT]
set -eu
build=$(cd "$1" && pwd)
out=${2:-}
cd "$(dirname "$0")/.."
repo=$PWD
scratch=$(mktemp -d "${TMPDIR:-/tmp}/cpu-placement-panel-XXXXXX")
trap 'rm -rf -- "$scratch"' EXIT
compile=$(ninja -C "$build" -t commands CMakeFiles/odysseyvk-panel.dir/src/preferencias.cpp.o | tail -1 | sed 's/ -MD .*//')
(cd "$build" && eval "$compile -c '$repo/tools/test_cpu_placement_panel.cpp' -o '$scratch/test.o'")
objects=$(ninja -C "$build" -t commands spatialhub-panel | tail -1 | tr ' ' '\n' | grep '\.o$' | grep -v 'panel_main\.cpp\.o$' | tr '\n' ' ')
libs=$(ninja -C "$build" -t commands spatialhub-panel | tail -1 | sed 's/.* -o spatialhub-panel //; s/ && :$//')
(cd "$build" && c++ -O1 -o "$scratch/test" "$scratch/test.o" $objects $libs)
export HOME="$scratch/home" XDG_CONFIG_HOME="$scratch/home/.config" XDG_STATE_HOME="$scratch/home/.local/state" XDG_DATA_HOME="$scratch/home/.local/share"
export XDG_RUNTIME_DIR="$scratch/run" ODYSSEYVK_IDIOMA="${ODYSSEYVK_IDIOMA:-es}"
export SPATIALHUB_NEURAL_STATE="$scratch/neural-state" ODYSSEYVK_NEURAL_FORGE_POLL=0 ODYSSEYVK_NEURAL_FORGE_LAYER=-
export ODYSSEYVK_PROFUNDIDAD_SHM="/spatialhub-test-no-game-$$" ODYSSEYVK_STEAM_ABIERTO=0
export ODYSSEYVK_ENTORNO_PRUEBA="KDE|org_kde_plasma_window_management@20,zwlr_layer_shell_v1,zkde_screencast_unstable_v1||"
mkdir -p "$XDG_CONFIG_HOME" "$XDG_STATE_HOME" "$XDG_DATA_HOME" "$XDG_RUNTIME_DIR" "$SPATIALHUB_NEURAL_STATE"
chmod 700 "$XDG_RUNTIME_DIR"
if [ -n "$out" ]; then mkdir -p "$out"; CPU_PLACEMENT_RENDER=$(cd "$out" && pwd) "$scratch/test"; else "$scratch/test"; fi
