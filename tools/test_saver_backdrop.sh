#!/bin/sh
# (2.6.27) A scene with the wallpaper's video behind it, as each eye sees it in Full 3D mode: tools/test_saver_backdrop.cpp, on the card and
# without a window or a screen. It compiles the probe drawing after screensavers/head.glsl, as tools/screensavers.py does with the real ones.
#
#   tools/test_saver_backdrop.sh BUILD_DIR [PICTURES_DIR]
#
# BUILD_DIR is a CMake build of this tree (`ninja test_saver_backdrop` is run in it). With PICTURES_DIR it also leaves there what each eye
# sees of the bubbles over a picture with relief. Not to be run while a game or a 3D session is using the card.
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
# (2.8.2) the scenes' head.glsl is in the plugins repository (tools/scenes_dir.py)
scenes=${SPATIALHUB_SCENES_DIR:-$(cd "$here/tools" && python3 -c 'from scenes_dir import scenes_dir; print(scenes_dir())')}
build=${1:?usage: tools/test_saver_backdrop.sh BUILD_DIR [PICTURES_DIR]}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cat "$scenes/head.glsl" "$here/tools/saver_backdrop_probe.frag" > "$work/probe.frag"
glslangValidator -V -Os -g0 "$work/probe.frag" -o "$work/probe.spv" > /dev/null
cmake --build "$build" --target test_saver_backdrop > /dev/null
if [ $# -ge 2 ]; then
  mkdir -p "$2"
  "$build/test_saver_backdrop" "$work/probe.spv" "$here/assets/scenes/bubbles.spv" "$2"
else
  "$build/test_saver_backdrop" "$work/probe.spv"
fi
