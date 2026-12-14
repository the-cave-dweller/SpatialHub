#!/usr/bin/env bash
# The DirectX hook's channels without DirectX (tools/test_dx_share.cpp): capa/dx_share.h's paths and slots, a writer and a
# reader racing, and capa/host_slots.h read back by the viewer's own readers.
#   tools/test_dx_share.sh
set -eu
cd "$(dirname "$0")/.."
scratch=$(mktemp -d /tmp/dx-share-XXXXXX)
trap 'rm -rf -- "$scratch"' EXIT
c++ -O2 -std=c++17 -Wall -Wextra -Werror -pthread tools/test_dx_share.cpp -o "$scratch/test" -lrt
"$scratch/test"
