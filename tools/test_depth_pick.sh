#!/usr/bin/env bash
# The DirectX hook's choice of the game's depth buffer (capa/depth_pick.h, tools/test_depth_pick.cpp). No DirectX, no game.
#   tools/test_depth_pick.sh
set -eu
cd "$(dirname "$0")/.."
scratch=$(mktemp -d /tmp/depth-pick-XXXXXX)
trap 'rm -rf -- "$scratch"' EXIT
c++ -O1 -std=c++17 -Wall -Wextra -Werror tools/test_depth_pick.cpp -o "$scratch/test"
"$scratch/test"
