#!/usr/bin/env bash
# Test native module boundaries, real CLI actions and local release fixtures.
set -euo pipefail
build=$(realpath "${1:-build}")
repo=$(cd "$(dirname "$0")/.." && pwd)
cd "$repo"
program="$build/spatialhub"
test -x "$program" || { echo "Build spatialhub first." >&2; exit 1; }
temp=$(mktemp -d)
trap 'rm -rf -- "$temp"' EXIT
export HOME="$temp/home" XDG_CONFIG_HOME="$temp/config" XDG_DATA_HOME="$temp/data" XDG_STATE_HOME="$temp/state"
export XDG_CACHE_HOME="$temp/cache" XDG_RUNTIME_DIR="$temp/run" SPATIALHUB_PLUGIN_PATH="$temp/extracted"
export XDG_CONFIG_DIRS="$temp/etc" XDG_DATA_DIRS="$temp/share" SPATIALHUB_PLUGIN_RELEASES="file://$temp/api"
unset SPATIALHUB_PLUGINS DBUS_SESSION_BUS_ADDRESS DISPLAY WAYLAND_DISPLAY WAYLAND_SOCKET SPATIALHUB_OFFLINE
mkdir -p "$HOME" "$SPATIALHUB_PLUGIN_PATH" "$XDG_RUNTIME_DIR"
target="hello-1.0.0-$(uname -m).zip"
python3 -IB examples/hello/pack.py "$temp/build"
python3 -IB examples/hello/pack.py "$temp/repeat"
cmp "$temp/repeat/$target" "$temp/build/$target"
(cd "$temp/build" && sha256sum --check "$target.sha256")
unzip -q "$temp/build/$target" -d "$SPATIALHUB_PLUGIN_PATH"
plugin="$SPATIALHUB_PLUGIN_PATH/hello"
cmp examples/hello/LICENSE "$plugin/LICENSE"
cmp examples/hello/LICENSES/MIT-origins.txt "$plugin/LICENSES/MIT-origins.txt"
cc -Wall -Wextra -Werror -std=c11 -Iinclude tools/test_plugin_panel_api.c -o "$temp/host" -ldl
touch "$temp/blocked"
"$temp/host" "$plugin/panel.so" "$XDG_CONFIG_HOME/spatialhub/plugins/hello.conf" "$temp/blocked/hello.conf"
grep -qx 'on = 0' "$XDG_CONFIG_HOME/spatialhub/plugins/hello.conf"
"$program" plugin doctor hello
"$program" plugin disable hello
"$program" plugin list | grep '^id hello .*enabled no '
"$program" plugin enable hello
"$program" plugin list | grep '^id hello .*enabled yes '
unset SPATIALHUB_PLUGIN_PATH
for group in plugin_catalog viewer_stages plugin_updates provider_input; do
  extra=()
  if [[ "$group" == plugin_updates ]]; then extra=(src/json_mini.cpp); fi
  c++ -std=c++17 -O1 -Isrc "tools/test_$group.cpp" "${extra[@]}" -ldl -pthread -o "$temp/$group"
  "$temp/$group"
done
python3 -IB tools/test_plugin_zip.py "$temp/build/$target"
python3 -IB tools/test_zip_releases.py "$program"
python3 -IB tools/test_plugin_depth.py
bash tools/test_plugin_desktop.sh "$build"
echo 'PASS Linux plugin API suite'
