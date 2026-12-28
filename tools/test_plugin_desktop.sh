#!/usr/bin/env bash
# Usage: bash tools/test_plugin_desktop.sh build
set -euo pipefail
build=$(realpath "${1:-build}")
repo=$(cd "$(dirname "$0")/.." && pwd)
cd "$repo"
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
export HOME="$scratch" XDG_RUNTIME_DIR="$scratch/run" XDG_CONFIG_HOME="$scratch/config"
export XDG_DATA_HOME="$scratch/data" XDG_CACHE_HOME="$scratch/cache" XDG_STATE_HOME="$scratch/state"
export XDG_DATA_DIRS="$scratch/share" XDG_CONFIG_DIRS="$scratch/etc" SPATIALHUB_PLUGIN_PATH="$scratch/local"
export XDG_CURRENT_DESKTOP=sample-test WAYLAND_DISPLAY="$scratch/run/nonexistent"
export PATH=/usr/bin:/bin
unset SPATIALHUB_PLUGINS WAYLAND_SOCKET DBUS_SESSION_BUS_ADDRESS
mkdir -p "$XDG_RUNTIME_DIR" "$scratch/test-desktop"
cp examples/desktop-adapter/plugin.conf "$scratch/test-desktop/"
cc -std=c11 -fPIC -shared -Wall -Wextra -Werror -Iinclude examples/desktop-adapter/desktop.c -o "$scratch/test-desktop/desktop.so"
python3 -m zipfile -c "$scratch/desktop.zip" "$scratch/test-desktop"
python3 -m zipfile -c "$scratch/tools.zip" examples/kde-tools
program="$build/spatialhub"
"$program" plugin install "$scratch/desktop.zip"
! "$program" plugin desktop || exit 1
"$program" plugin enable test-desktop
"$program" plugin doctor test-desktop
"$program" plugin desktop | grep -F 'capture-window: unavailable'
! XDG_CURRENT_DESKTOP=other "$program" plugin desktop || exit 1
! SPATIALHUB_PLUGINS=0 "$program" plugin desktop || exit 1
XDG_CURRENT_DESKTOP=KDE "$program" plugin desktop | grep -F KWin
obj="$build/CMakeFiles/odysseyvk.dir"
c++ -std=c++17 -Isrc -Iinclude tools/test_plugin_desktop.cpp "$obj/src/linux/wm.cpp.o" \
  "$obj/proto/"{plasma-window-management,xdg-output-unstable-v1}-protocol.c.o \
  -lwayland-client -lsystemd -ldl -pthread -o "$scratch/test"
"$scratch/test"
"$program" plugin disable test-desktop
! "$program" plugin desktop || exit 1
"$program" plugin install "$scratch/tools.zip"
"$program" plugin enable kde-tools
if command -v kreadconfig6 >/dev/null && command -v kwriteconfig6 >/dev/null; then
  "$program" plugin doctor kde-tools
  "$program" plugin run kde-tools set 'Sample desktop'
  "$program" plugin run kde-tools show | grep -Fx 'Sample desktop'
  echo 'PASS standalone KConfig read and write in isolated profile'
fi
! PATH="$scratch/run" "$program" plugin doctor kde-tools || exit 1
! PATH="$scratch/run" "$program" plugin run kde-tools show || exit 1
echo 'PASS missing tool and disabled adapter fallback'
