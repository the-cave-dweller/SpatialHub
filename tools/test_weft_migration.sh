#!/usr/bin/env bash
# (3.0.12) every game to Weft once, and the frame generation defaults (tools/test_weft_migration.cpp), in a throwaway home. BUILD is a
# CMake build folder of this tree with spatialhub-panel built. A stand-in `mako-cli` takes every file as valid.
#   tools/test_weft_migration.sh BUILD
set -eu
build=$(cd "$1" && pwd)
cd "$(dirname "$0")/.."
repo=$PWD
scratch=$(mktemp -d /tmp/weft-migration-XXXXXX)
trap 'rm -rf -- "$scratch"' EXIT
compile=$(ninja -C "$build" -t commands CMakeFiles/odysseyvk-panel.dir/src/preferencias.cpp.o | tail -1 | sed 's/ -MD .*//')
(cd "$build" && eval "$compile -c '$repo/tools/test_weft_migration.cpp' -o '$scratch/test.o'")
objects=$(ninja -C "$build" -t commands spatialhub-panel | tail -1 | tr ' ' '\n' | grep '\.o$' | grep -v 'panel_main\.cpp\.o$' | tr '\n' ' ')
libs=$(ninja -C "$build" -t commands spatialhub-panel | tail -1 | sed 's/.* -o spatialhub-panel //; s/ && :$//')
(cd "$build" && c++ -O1 -o "$scratch/test" "$scratch/test.o" $objects $libs)
mkdir -p "$scratch/bin"
printf '#!/bin/sh\necho "configuration validated: success"\n' > "$scratch/bin/mako-cli"
chmod +x "$scratch/bin/mako-cli"
export PATH="$scratch/bin:$PATH" HOME="$scratch/home" XDG_CONFIG_HOME="$scratch/home/.config" XDG_STATE_HOME="$scratch/home/.local/state"
export XDG_DATA_HOME="$scratch/home/.local/share" XDG_RUNTIME_DIR="$scratch/run" ODYSSEYVK_IDIOMA=es ODYSSEYVK_STEAM_ABIERTO=0
unset MAKO_CONFIG
mkdir -p "$XDG_CONFIG_HOME" "$XDG_STATE_HOME" "$XDG_DATA_HOME" "$XDG_RUNTIME_DIR"
chmod 700 "$XDG_RUNTIME_DIR"
"$scratch/test"
