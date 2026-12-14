#!/usr/bin/env bash
# The DXGI presenter's arithmetic without Windows or a card (src/present_pacing.h, tools/test_present_pacing.cpp).
#   tools/test_present_pacing.sh
set -eu
cd "$(dirname "$0")/.."
scratch=$(mktemp -d /tmp/present-pacing-XXXXXX)
trap 'rm -rf -- "$scratch"' EXIT
c++ -O1 -std=c++17 -Wall -Wextra -Werror tools/test_present_pacing.cpp -o "$scratch/test"
"$scratch/test"
