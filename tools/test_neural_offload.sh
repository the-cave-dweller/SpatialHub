#!/usr/bin/env bash
# (3.0) «Renderizado neuronal: tarjeta» on the CPU (tools/test_neural_offload.cpp). BUILD is a CMake build folder of this tree
# with spatialhub-panel built; PLUGIN, the plugin's layer.so (the row shows only where it is installed); PNG paints Ajustes.
#   tools/test_neural_offload.sh BUILD PLUGIN [PNG]
set -eu
build=$(cd "$1" && pwd)
plugin=$2
render=${3:-}
cd "$(dirname "$0")/.."
repo=$PWD
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
compile=$(ninja -C "$build" -t commands CMakeFiles/odysseyvk-panel.dir/src/preferencias.cpp.o | tail -1 | sed 's/ -MD .*//')
(cd "$build" && eval "$compile -c '$repo/tools/test_neural_offload.cpp' -o '$scratch/test.o'")
objects=$(ninja -C "$build" -t commands spatialhub-panel | tail -1 | tr ' ' '\n' | grep '\.o$' | grep -v 'panel_main\.cpp\.o$' | tr '\n' ' ')
libs=$(ninja -C "$build" -t commands spatialhub-panel | tail -1 | sed 's/.* -o spatialhub-panel //; s/ && :$//')
(cd "$build" && c++ -O1 -o "$scratch/test" "$scratch/test.o" $objects $libs)
export HOME="$scratch/home" XDG_CONFIG_HOME="$scratch/home/.config" XDG_STATE_HOME="$scratch/home/.local/state" XDG_DATA_HOME="$scratch/home/.local/share"
export XDG_RUNTIME_DIR="$scratch/run" ODYSSEYVK_IDIOMA="${ODYSSEYVK_IDIOMA:-es}" SPATIALHUB_NEURAL_PLUGIN="$plugin"
export SPATIALHUB_NEURAL_STATE="$scratch/neural-state" ODYSSEYVK_NEURAL_FORGE_POLL=0 ODYSSEYVK_NEURAL_FORGE_LAYER=-
export ODYSSEYVK_PROFUNDIDAD_SHM="/spatialhub-test-no-game-$$"
mkdir -p "$XDG_CONFIG_HOME" "$XDG_STATE_HOME" "$XDG_DATA_HOME" "$XDG_RUNTIME_DIR" "$SPATIALHUB_NEURAL_STATE"
chmod 700 "$XDG_RUNTIME_DIR"
if [ -n "$render" ]; then NEURAL_OFFLOAD_RENDER="$render" "$scratch/test"; else "$scratch/test"; fi
