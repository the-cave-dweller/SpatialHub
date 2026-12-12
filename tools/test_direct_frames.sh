#!/usr/bin/env bash
# (3.2.34) The direct frames' protocol, the viewer's reader and when the launcher arms it (tools/test_direct_frames.cpp): no
# Vulkan, no game, no desktop. Takes about three seconds (the reader looks for a region twice a second).
#   tools/test_direct_frames.sh
set -eu
cd "$(dirname "$0")/.."
scratch=$(mktemp -d /tmp/direct-frames-XXXXXX)
trap 'rm -rf -- "$scratch"' EXIT
c++ -O1 -std=c++17 -Wall -Wextra tools/test_direct_frames.cpp -o "$scratch/test" -lrt
"$scratch/test"
