#!/usr/bin/env bash
# (3.2.36) On which card the viewer's depth network may open (src/net_card.h, tools/test_net_card.cpp): the pure rule, with no
# Vulkan, CUDA or game.
#   tools/test_net_card.sh
set -eu
cd "$(dirname "$0")/.."
scratch=$(mktemp -d /tmp/net-card-XXXXXX)
trap 'rm -rf -- "$scratch"' EXIT
c++ -O1 -std=c++17 -Wall -Wextra tools/test_net_card.cpp -o "$scratch/test"
"$scratch/test"
