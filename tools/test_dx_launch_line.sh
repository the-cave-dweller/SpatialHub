#!/usr/bin/env bash
# The DirectX hook's launcher in a Windows Steam line (src/dx_launch_line.h, tools/test_dx_launch_line.cpp).
#   tools/test_dx_launch_line.sh
set -eu
cd "$(dirname "$0")/.."
scratch=$(mktemp -d /tmp/dx-launch-line-XXXXXX)
trap 'rm -rf -- "$scratch"' EXIT
c++ -O1 -std=c++17 -Wall -Wextra -Werror tools/test_dx_launch_line.cpp -o "$scratch/test"
"$scratch/test"
