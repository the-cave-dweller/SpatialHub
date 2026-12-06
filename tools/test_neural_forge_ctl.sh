#!/usr/bin/env bash
# The Efectos menu's side of Neural Forge, against a stand-in command line in a temporary home.
set -eu
cd "$(dirname "$0")/.."
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
export HOME="$scratch" XDG_CONFIG_HOME="$scratch/.config" ODYSSEYVK_NEURAL_FORGE_CLI="$scratch/fake cli" NFCTL_FIXTURE="$scratch/asked"
mkdir -p "$XDG_CONFIG_HOME/neural-forge"
cat > "$ODYSSEYVK_NEURAL_FORGE_CLI" <<'CLI'
#!/bin/sh
dir="$XDG_CONFIG_HOME/neural-forge"
if [ "$1 $2" = "shmctl status" ]; then
  # a game is running: its frame counter moves between two looks
  looks=$(($(cat "$dir/looks" 2>/dev/null || echo 0) + 1))
  echo "$looks" > "$dir/looks"
  printf '# live status\nlayer_frames=%s\npreupscale_state=2 (holding before the upscaler)\n# settings (x)\nplacement=1\n' "$((looks * 120))"
  exit 0
fi
echo "$*" >> "$NFCTL_FIXTURE"
if [ "$1 $2" = "shmctl set" ]; then
  [ "$4" = nonsense ] && { echo "shmctl set: $3 takes one of auto, before, upscaled, present, got \"$4\""; exit 1; }
  [ "$4" = before ] && value=1 || value=$4
  echo "set_$3=$value" >> "$dir/config.ini"
  exit 0
fi
[ "$1 $2" = "game-settings set" ] && { printf '[%s]\nset_%s=%s\n' "$3" "$4" "$5" >> "$dir/games.ini"; exit 0; }
exit 2
CLI
chmod +x "$ODYSSEYVK_NEURAL_FORGE_CLI"
"${CXX:-c++}" -std=c++17 -O1 -Wall -Wextra -Isrc -ffunction-sections -fdata-sections \
  tools/test_neural_forge_ctl.cpp src/util.cpp -Wl,--gc-sections -o "$scratch/test"
"$scratch/test"
