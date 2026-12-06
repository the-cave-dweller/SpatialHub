#!/usr/bin/env bash
# src/neural_forge_ctl.h against Neural Forge's own command line, where it is installed: what the menu sends is taken, what
# it writes is read back, and its status has the fields the menu reads. Everything of it goes to a temporary home and to a
# channel of the test's own, so the user's settings and a game that is running are not touched. Without Neural Forge it
# says so and passes.
#   tools/test_neural_forge_real.sh          NEURAL_FORGE_CLI and NEURAL_FORGE_LAYER name another install
set -eu
cd "$(dirname "$0")/.."
real=${NEURAL_FORGE_CLI:-$HOME/.local/share/neural-forge/bin/neural-forge-cli}
layer=${NEURAL_FORGE_LAYER:-$HOME/.local/share/neural-forge/lib/neural-forge/libneural_forge_layer.so}
if [ ! -x "$real" ]; then
  echo "SKIP neural forge control, against the real command line: $real is not there"
  exit 0
fi
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
"${CXX:-c++}" -std=c++17 -O1 -Wall -Wextra -Isrc -ffunction-sections -fdata-sections \
  tools/test_neural_forge_ctl.cpp src/util.cpp -Wl,--gc-sections -o "$scratch/test"
# Neural Forge only opens a channel in a folder that is the user's alone
mkdir -p "$scratch/home" "$scratch/channel"
chmod 700 "$scratch/channel"
[ -r "$layer" ] && with_layer="NFCTL_REAL_LAYER=$layer" || with_layer="NFCTL_NO_LAYER=1"
env -i PATH=/usr/bin:/bin HOME="$scratch/home" XDG_CONFIG_HOME="$scratch/home/.config" XDG_DATA_HOME="$scratch/home/.local/share" \
  XDG_STATE_HOME="$scratch/home/.local/state" XDG_CACHE_HOME="$scratch/home/.cache" XDG_RUNTIME_DIR="$scratch/channel" \
  NEURAL_FORGE_SHM="$scratch/channel/shm.bin" ODYSSEYVK_NEURAL_FORGE_CLI="$real" NFCTL_REAL=1 "$with_layer" "$scratch/test"
