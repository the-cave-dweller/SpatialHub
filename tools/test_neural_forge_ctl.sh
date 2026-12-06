#!/usr/bin/env bash
# The Efectos menu's side of Neural Forge, against a stand-in command line in a temporary home.
set -eu
cd "$(dirname "$0")/.."
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
export HOME="$scratch" XDG_CONFIG_HOME="$scratch/.config" XDG_RUNTIME_DIR="$scratch/run" ODYSSEYVK_NEURAL_FORGE_CLI="$scratch/fake cli" NFCTL_FIXTURE="$scratch/asked"
export NFCTL_CHANNEL="$scratch/channel" NFCTL_SCOPE="$scratch/scope" NFCTL_USER_CONFIG="$XDG_CONFIG_HOME"
mkdir -p "$XDG_CONFIG_HOME/neural-forge" "$XDG_RUNTIME_DIR"
chmod 700 "$XDG_RUNTIME_DIR"
cat > "$ODYSSEYVK_NEURAL_FORGE_CLI" <<'CLI'
#!/bin/sh
# Stands in for neural-forge-cli, as its 4.7.0 was measured to behave (tools/test_neural_forge_real.sh runs the real one):
#   - the channel ($NFCTL_CHANNEL, name=value lines) is what the game that runs uses;
#   - `shmctl set` changes one value of it and saves the WHOLE channel as the settings of the folder it was started with;
#   - `game-settings set` writes the game's own setting (a value equal to everybody's removes it) and only touches the
#     channel, saying «applied to the live channel», when the channel holds that game's settings ($NFCTL_SCOPE names it).
# What it is asked goes to $NFCTL_FIXTURE, with «alone:» in front when its settings folder is not the user's.
dir="$XDG_CONFIG_HOME/neural-forge"
mkdir -p "$dir"
number() { case "$1=$2" in placement=auto) echo 0 ;; placement=before) echo 1 ;; placement=upscaled) echo 2 ;; placement=present) echo 3 ;; *) echo "$2" ;; esac; }
put() { { grep -v "^$2=" "$1" 2>/dev/null || true; echo "$2=$3"; } > "$1.new"; mv "$1.new" "$1"; }
if [ "$1 $2" = "shmctl status" ]; then
  # a game is running: its frame counter moves between two looks
  looks=$(($(cat "$NFCTL_CHANNEL.looks" 2>/dev/null || echo 0) + 1))
  echo "$looks" > "$NFCTL_CHANNEL.looks"
  printf '# live status\nlayer_frames=%s\npreupscale_state=2 (holding before the upscaler)\n# settings (x)\n' "$((looks * 120))"
  grep -q '^placement=' "$NFCTL_CHANNEL" 2>/dev/null || echo placement=1
  cat "$NFCTL_CHANNEL" 2>/dev/null
  exit 0
fi
[ "$XDG_CONFIG_HOME" = "$NFCTL_USER_CONFIG" ] && whose= || whose='alone: '
echo "$whose$*" >> "$NFCTL_FIXTURE"
if [ "$1 $2" = "shmctl set" ]; then
  [ "$4" = nonsense ] && { echo "shmctl set: $3 takes one of auto, before, upscaled, present, got \"$4\""; exit 1; }
  put "$NFCTL_CHANNEL" "$3" "$(number "$3" "$4")"
  sed 's/^/set_/' "$NFCTL_CHANNEL" > "$dir/config.ini"
  echo "$3=$4"
  exit 0
fi
if [ "$1 $2" = "game-settings set" ]; then
  value=$(number "$4" "$5")
  everybody=$(sed -n "s/^set_$4=//p" "$dir/config.ini" 2>/dev/null | tail -1)
  mkdir -p "$dir/own/$3"
  [ "$4" = enabled ] && default=1 || default=0   # what a new channel has
  if [ "$value" = "${everybody:-$default}" ]; then rm -f "$dir/own/$3/$4"; else echo "$value" > "$dir/own/$3/$4"; fi
  : > "$dir/games.ini"
  for game in "$dir"/own/*; do
    [ -n "$(ls "$game")" ] || continue
    echo "[${game##*/}]" >> "$dir/games.ini"
    for setting in "$game"/*; do echo "set_${setting##*/}=$(cat "$setting")" >> "$dir/games.ini"; done
  done
  echo "Steam app $3 ($3): $4=$5"
  if [ "$(cat "$NFCTL_SCOPE" 2>/dev/null)" = "$3" ]; then
    put "$NFCTL_CHANNEL" "$4" "$value"
    echo "applied to the live channel"
  fi
  exit 0
fi
exit 2
CLI
chmod +x "$ODYSSEYVK_NEURAL_FORGE_CLI"
"${CXX:-c++}" -std=c++17 -O1 -Wall -Wextra -Isrc -ffunction-sections -fdata-sections \
  tools/test_neural_forge_ctl.cpp src/util.cpp -Wl,--gc-sections -o "$scratch/test"
"$scratch/test"
