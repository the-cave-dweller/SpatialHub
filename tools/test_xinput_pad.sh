#!/usr/bin/env bash
# An XInput controller's state as the hub's buttons (src/xinput_pad.h, tools/test_xinput_pad.cpp).
#   tools/test_xinput_pad.sh
set -eu
cd "$(dirname "$0")/.."
scratch=$(mktemp -d /tmp/xinput-pad-XXXXXX)
trap 'rm -rf -- "$scratch"' EXIT
c++ -O1 -std=c++17 -Wall -Wextra -Werror tools/test_xinput_pad.cpp -o "$scratch/test"
"$scratch/test"
