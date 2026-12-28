#!/usr/bin/env bash
# The viewer's udmabuf import of a Guesthouse VM's memory slots (src/guesthouse_mirror_vk.h, MemoryBuffers) on a real card:
# compute and copies only, no window, no VM (tools/probe_guesthouse_udmabuf.cpp). Runs under the bench lock and gives up if
# another test holds it.
#   tools/probe_guesthouse_udmabuf.sh [/dev/dri/renderD129] [ROUNDS]
set -eu
cd "$(dirname "$0")/.."
scratch=$(mktemp -d /tmp/guesthouse-probe-XXXXXX)
trap 'rm -rf -- "$scratch"' EXIT
c++ -O2 -std=c++17 -Wall -Wextra -Wno-missing-field-initializers tools/probe_guesthouse_udmabuf.cpp src/json_mini.cpp \
  -lvulkan -o "$scratch/probe"
flock -n /var/tmp/spatialhub-bench.lock "$scratch/probe" "$@"
