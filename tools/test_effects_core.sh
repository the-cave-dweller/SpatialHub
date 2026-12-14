#!/usr/bin/env bash
# The effects' platform-neutral part shared by the viewer and the Windows hook's in-game runtime
# (tools/test_effects_core.cpp), with reshadefx's SPIR-V and HLSL generators. No card.
#   tools/test_effects_core.sh
set -eu
cd "$(dirname "$0")/.."
scratch=$(mktemp -d /tmp/effects-core-XXXXXX)
trap 'rm -rf -- "$scratch"' EXIT
spirv=$(dirname "$(find /usr/include -name spirv.hpp -path '*unified1*' 2>/dev/null | head -1)")
objs=()
for f in third_party/reshadefx/effect_*.cpp; do
  o="$scratch/$(basename "$f" .cpp).o"
  c++ -O1 -std=c++20 -w -Ithird_party/reshadefx -I"$spirv" -c "$f" -o "$o" &
  objs+=("$o")
done
wait
c++ -O1 -std=c++20 -Wall -Wextra -Werror -Isrc -Ithird_party/reshadefx tools/test_effects_core.cpp "${objs[@]}" -o "$scratch/test"
"$scratch/test"
