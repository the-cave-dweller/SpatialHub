#!/usr/bin/env bash
# The viewer's frame sources without a card (src/frame_source.h, tools/test_frame_source.cpp).
#   tools/test_frame_source.sh
set -eu
cd "$(dirname "$0")/.."
scratch=$(mktemp -d /tmp/frame-source-XXXXXX)
trap 'rm -rf -- "$scratch"' EXIT
c++ -O1 -std=c++17 -Wall -Wextra -Werror tools/test_frame_source.cpp -o "$scratch/test"
"$scratch/test"
