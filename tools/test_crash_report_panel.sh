#!/usr/bin/env bash
# (3.0.5x) Smoke's crash rows on the report's page, on the CPU (tools/test_crash_report_panel.cpp). BUILD is a CMake build
# folder of this tree with spatialhub-panel built (Ninja); OUT, a folder for the pages painted.
#   tools/test_crash_report_panel.sh BUILD [OUT]
set -eu
build=$(cd "$1" && pwd)
out=${2:-}
cd "$(dirname "$0")/.."
repo=$PWD
scratch=$(mktemp -d /tmp/crash-panel-XXXXXX)
trap 'rm -rf -- "$scratch"' EXIT
compile=$(ninja -C "$build" -t commands CMakeFiles/odysseyvk-panel.dir/src/preferencias.cpp.o | tail -1 | sed 's/ -MD .*//')
(cd "$build" && eval "$compile -c '$repo/tools/test_crash_report_panel.cpp' -o '$scratch/test.o'")
objects=$(ninja -C "$build" -t commands spatialhub-panel | tail -1 | tr ' ' '\n' | grep '\.o$' | grep -v 'panel_main\.cpp\.o$' | tr '\n' ' ')
libs=$(ninja -C "$build" -t commands spatialhub-panel | tail -1 | sed 's/.* -o spatialhub-panel //; s/ && :$//')
(cd "$build" && c++ -O1 -o "$scratch/test" "$scratch/test.o" $objects $libs)
export HOME="$scratch/home" XDG_CONFIG_HOME="$scratch/home/.config" XDG_STATE_HOME="$scratch/home/.local/state" XDG_DATA_HOME="$scratch/home/.local/share"
export XDG_RUNTIME_DIR="$scratch/run" ODYSSEYVK_IDIOMA="${ODYSSEYVK_IDIOMA:-es}"
export SPATIALHUB_NEURAL_STATE="$scratch/neural-state" ODYSSEYVK_NEURAL_FORGE_POLL=0 ODYSSEYVK_NEURAL_FORGE_LAYER=-
export ODYSSEYVK_PROFUNDIDAD_SHM="/spatialhub-test-no-game-$$" ODYSSEYVK_STEAM_ABIERTO=0
export ODYSSEYVK_ENTORNO_PRUEBA="KDE|org_kde_plasma_window_management@20,zwlr_layer_shell_v1,zkde_screencast_unstable_v1||"   # Full 3D can be done
export SPATIALHUB_NEURAL_PLUGIN="$scratch/plugin-stand-in.so"   # any readable file stands in for the plugin's library
export ODYSSEYVK_PRUEBA_SIN_NAVEGADOR=1   # the report page opens no browser, editor or clipboard
mkdir -p "$XDG_CONFIG_HOME" "$XDG_STATE_HOME" "$XDG_DATA_HOME" "$XDG_RUNTIME_DIR" "$SPATIALHUB_NEURAL_STATE"
chmod 700 "$XDG_RUNTIME_DIR"
: > "$SPATIALHUB_NEURAL_PLUGIN"
if [ -n "$out" ]; then mkdir -p "$out"; CRASH_PANEL_RENDER=$(cd "$out" && pwd) "$scratch/test"; else "$scratch/test"; fi
