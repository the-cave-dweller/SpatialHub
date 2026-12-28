#!/usr/bin/env bash
# (3.5.6) The live switch on Neural Forge's two-GPU route (src/neural_switch.h): the order of what Neural Forge is told and of the
# switch file's `frames` line, against a stand-in command line, a stand-in game process and a stand-in plugin status, in a
# temporary home. Nothing of Neural Forge, of the game or of this machine's settings is used.
#   tools/test_neural_switch_sink.sh
set -eu
cd "$(dirname "$0")/.."
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
export HOME="$scratch" XDG_CONFIG_HOME="$scratch/.config" XDG_RUNTIME_DIR="$scratch/run" ODYSSEYVK_NEURAL_FORGE_CLI="$scratch/fake cli"
export NFCTL_FIXTURE="$scratch/asked" NFCTL_CHANNEL="$scratch/channel" NFCTL_SCOPE="$scratch/scope" NFCTL_USER_CONFIG="$XDG_CONFIG_HOME"
export SPATIALHUB_NEURAL_STATE="$scratch/state" SPATIALHUB_NEURAL_GAME_PROC="$scratch/proc" SPATIALHUB_FORGE_SINK_SOCKET="$scratch/sink/viewer.sock"
mkdir -p "$XDG_CONFIG_HOME/neural-forge" "$XDG_RUNTIME_DIR" "$SPATIALHUB_NEURAL_STATE" "$SPATIALHUB_NEURAL_GAME_PROC"
chmod 700 "$XDG_RUNTIME_DIR"
echo 1091500 > "$NFCTL_SCOPE"
printf 'enabled=0\n' > "$NFCTL_CHANNEL"
cat > "$ODYSSEYVK_NEURAL_FORGE_CLI" <<'CLI'
#!/bin/sh
# Stands in for neural-forge-cli: the channel ($NFCTL_CHANNEL) is what the running game uses, a game's own setting goes live
# when the channel holds that game ($NFCTL_SCOPE), and its status says it holds before the upscaler only while its model is on.
# Every order goes to $NFCTL_FIXTURE with the switch file's `frames` line as it was at that moment.
number() { case "$1=$2" in placement=auto) echo 0 ;; placement=before) echo 1 ;; placement=upscaled) echo 2 ;; placement=present) echo 3 ;; *) echo "$2" ;; esac; }
put() { { grep -v "^$2=" "$1" 2>/dev/null || true; echo "$2=$3"; } > "$1.new"; mv "$1.new" "$1"; }
if [ "$1 $2" = "shmctl status" ]; then
  looks=$(($(cat "$NFCTL_CHANNEL.looks" 2>/dev/null || echo 0) + 1))
  echo "$looks" > "$NFCTL_CHANNEL.looks"
  printf '# live status\nlayer_frames=%s\n' "$((looks * 120))"
  if grep -q '^enabled=1' "$NFCTL_CHANNEL"; then echo 'preupscale_state=2 (holding before the upscaler)'; echo native_running=1
  else echo 'preupscale_state=0 (not holding)'; echo native_running=0; fi
  echo '# settings (x)'
  cat "$NFCTL_CHANNEL"
  exit 0
fi
frames=$(sed -n 's/^frames = //p' "$SPATIALHUB_NEURAL_STATE/neural-switch" 2>/dev/null)
echo "$* [frames=${frames:-none}]" >> "$NFCTL_FIXTURE"
if [ "$1 $2" = "game-settings set" ]; then
  echo "Steam app $3 ($3): $4=$5"
  if [ "$(cat "$NFCTL_SCOPE" 2>/dev/null)" = "$3" ]; then
    put "$NFCTL_CHANNEL" "$4" "$(number "$4" "$5")"
    echo "applied to the live channel"
  fi
  exit 0
fi
if [ "$1 $2" = "shmctl set" ]; then
  put "$NFCTL_CHANNEL" "$3" "$(number "$3" "$4")"
  echo "$3=$4"
  exit 0
fi
exit 2
CLI
chmod +x "$ODYSSEYVK_NEURAL_FORGE_CLI"
"${CXX:-c++}" -std=c++17 -O1 -Wall -Wextra -Isrc -ffunction-sections -fdata-sections \
  tools/test_neural_switch_sink.cpp src/util.cpp -Wl,--gc-sections -o "$scratch/test"
"$scratch/test"
