#!/usr/bin/env bash
# (3.2.40) The depth network in a process of its own (src/net_process.h, DepthNet in src/depth.cpp), with the program and a
# card: the same picture through the network in the tool's own process and in a worker gives the same map; a
# file that is no network is refused by the worker and the tool goes on to say so; and no worker outlives the tool.
#   tools/test_net_worker.sh BUILD [CARD] [MODEL.onnx]
# CARD is the engine's number (CUDA or HIP), 0 by default. Skipped (exit 0) with no network installed or no card to run it on.
# It opens no window and touches nothing of the user's: its HOME is a folder of its own.
set -u
build=$(cd "${1:?usage: tools/test_net_worker.sh BUILD [CARD] [MODEL.onnx]}" && pwd)
card=${2:-0}
repo=$(cd "$(dirname "$0")/.." && pwd)
model=${3:-}
if [ -z "$model" ]; then
  for m in "$HOME/.local/share/odysseyvk/models/depth_anything_v2_small_fp16.onnx" "$HOME/.local/share/odysseyvk/models/depth_anything_v2_small.onnx"; do
    [ -f "$m" ] && model=$m && break
  done
fi
[ -n "$model" ] && [ -f "$model" ] || { echo "SKIP: no depth network installed (spatialhub ctl net download)"; exit 0; }
scratch=$(mktemp -d /tmp/net-worker-XXXXXX)
trap 'rm -rf -- "$scratch"' EXIT
failed=0
run() {   # run MODE FOLDER MODEL: the tool with the network in its own process (1) or in a worker's (0)
  mkdir -p "$2" && cp "$repo/calib/3DStackCorrection_A.png" "$2/picture.png" &&
    (cd "$2" && env HOME="$2" XDG_CONFIG_HOME="$2/config" XDG_STATE_HOME="$2/state" XDG_DATA_HOME="$2/data" SPATIALHUB_NET_PROCESS="$1" \
      "$build/spatialhub" depthmap picture.png --model "$3" --net-gpu "$card" > "$2/log" 2>&1)
}
workers() { pgrep -f "[n]et-worker --ctl .* --model $1" | wc -l; }

run 0 "$scratch/inside" "$model"; rcInside=$?
if ! grep -q -E 'con (NVIDIA|AMD)' "$scratch/inside/log"; then
  echo "SKIP: the network does not open on card $card here (it would run on the CPU)"; exit 0
fi
run 1 "$scratch/own" "$model"; rcOwn=$?
if [ $rcInside -ne 0 ] || [ $rcOwn -ne 0 ]; then echo "FAIL: the tool ended with $rcInside in its own process and $rcOwn with a worker"; failed=1; fi
if grep -q 'the network runs in a process of its own' "$scratch/own/log"; then echo "ok: the network ran in a process of its own"
else echo "FAIL: no worker was used"; cat "$scratch/own/log"; failed=1; fi
if grep -q 'the network runs in a process of its own' "$scratch/inside/log"; then echo "FAIL: a worker was used with SPATIALHUB_NET_PROCESS=0"; failed=1; fi
# MEASURED (12 Dec 2026, RTX 5080, the FP16 network): two runs in ONE process already differ by 1 level of 255 in a sixth of the
# map, and a worker's from the tool's own by up to 2; mde_large.onnx came out the same byte for byte. Up to 3 levels is the same map
worst=$(python3 - "$scratch/inside/picture-mapa.pgm" "$scratch/own/picture-mapa.pgm" <<'PY'
import sys
a, b = (open(p, 'rb').read() for p in sys.argv[1:3])
print(max((abs(x - y) for x, y in zip(a, b)), default=0) if len(a) == len(b) and len(a) > 1000 else 999)
PY
)
if [ "${worst:-999}" -le 3 ]; then echo "ok: the same map either way (the largest difference: $worst of 255)"
else echo "FAIL: the maps differ by up to ${worst:-?} of 255"; failed=1; fi

# a file that is no network: the worker says so, the tool reports it and ends
printf 'this is not a network\n' > "$scratch/not-a-network.onnx"
run 1 "$scratch/refused" "$scratch/not-a-network.onnx"; rcRefused=$?
if [ $rcRefused -ne 0 ] && grep -q 'Could not open the depth model' "$scratch/refused/log"; then echo "ok: a file that is no network is refused, and said"
else echo "FAIL: a file that is no network ended with $rcRefused"; cat "$scratch/refused/log"; failed=1; fi

# the worker is the viewer's: by hand it does nothing
"$build/spatialhub" net-worker > "$scratch/by-hand.log" 2>&1; rcHand=$?
[ $rcHand -eq 2 ] && echo "ok: net-worker by hand ends at once" || { echo "FAIL: net-worker by hand ended with $rcHand"; failed=1; }

sleep 0.3
left=$(( $(workers "$model") + $(workers "$scratch/not-a-network.onnx") ))
[ "$left" -eq 0 ] && echo "ok: no worker is left" || { echo "FAIL: $left worker(s) left"; failed=1; }
[ $failed -eq 0 ] && echo "PASS" || echo "FAILED"
exit $failed
