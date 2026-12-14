#!/usr/bin/env bash
# The Windows Graphics Capture source's slot ring and stamp statistics without Windows (src/windows/capture_slots.h,
# tools/test_capture_slots.cpp).
#   tools/test_capture_slots.sh
set -eu
cd "$(dirname "$0")/.."
scratch=$(mktemp -d /tmp/capture-slots-XXXXXX)
trap 'rm -rf -- "$scratch"' EXIT
c++ -O1 -std=c++17 -Wall -Wextra -Werror tools/test_capture_slots.cpp -o "$scratch/test"
"$scratch/test"
