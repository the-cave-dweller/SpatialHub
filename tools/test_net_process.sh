#!/usr/bin/env bash
# (3.2.40) When the viewer's depth network opens in a process of its own, and the memory the two share (src/net_process.h,
# tools/test_net_process.cpp): the pure part, with no ONNX Runtime, Vulkan or card. The two processes for real:
# tools/test_net_worker.sh.
#   tools/test_net_process.sh
set -eu
cd "$(dirname "$0")/.."
scratch=$(mktemp -d /tmp/net-process-XXXXXX)
trap 'rm -rf -- "$scratch"' EXIT
c++ -O1 -std=c++17 -Wall -Wextra tools/test_net_process.cpp -o "$scratch/test"
"$scratch/test"
