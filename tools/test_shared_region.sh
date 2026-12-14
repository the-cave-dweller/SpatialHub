#!/usr/bin/env bash
# capa/shared_region.h on Linux (tools/test_shared_region.cpp): shared memory between two sides and two processes.
#   tools/test_shared_region.sh
set -eu
cd "$(dirname "$0")/.."
scratch=$(mktemp -d /tmp/shared-region-XXXXXX)
trap 'rm -rf -- "$scratch"' EXIT
c++ -O1 -std=c++17 -Wall -Wextra -Werror tools/test_shared_region.cpp -o "$scratch/test" -lrt
"$scratch/test"
