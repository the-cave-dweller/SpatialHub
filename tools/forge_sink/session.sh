#!/usr/bin/env bash
# Inside the isolated KWin: one vkcube on the 4090 with Neural Forge's network on the 5080.
set -eu
cd "$QA_ROOT"
mode=$QA_MODE
log=$QA_ROOT/logs/$mode
rm -rf "$log"; mkdir -p "$log" "$QA_ROOT/ch-$mode"
chmod 700 "$QA_ROOT/ch-$mode"
export NEURAL_FORGE_SHM="$QA_ROOT/ch-$mode/shm.bin"
cli="$XDG_DATA_HOME/neural-forge/bin/neural-forge-cli"
present=0; enabled=1; layers=(); offload=(NEURAL_FORGE_OFFLOAD_GPU=10de:2c02@0000:03:00.0 NEURAL_FORGE_OFFLOAD_TRIAL=off)
case $mode in
  sink*) present=1; layers=(VK_ADD_LAYER_PATH="$QA_ROOT/layer" VK_INSTANCE_LAYERS=VK_LAYER_SPATIALHUB_forge_sink FORGE_SINK_GPU=10de:2c02 FORGE_SINK_LOG="$log/sink.log" FORGE_SINK_DUMP="$log" FORGE_SINK_DUMP_FRAME=600) ;;
  return*) present=0 ;;
  present*) present=1 ;;
esac
case $mode in *raw*) enabled=0 ;; esac
# the comparison: the sink layer also reads back what the game's GPU really presents
case $mode in *code*) [[ ${#layers[@]} -eq 0 ]] && layers=(VK_ADD_LAYER_PATH="$QA_ROOT/layer" VK_INSTANCE_LAYERS=VK_LAYER_SPATIALHUB_forge_sink FORGE_SINK_GPU=10de:2c02 FORGE_SINK_LOG="$log/sink.log" FORGE_SINK_DUMP="$log" FORGE_SINK_DUMP_FRAME=600); layers+=(FORGE_SINK_WATCH=1) ;; esac
exe=vkcube; cmd=(vkcube --wsi xcb --gpu_number 1 --width 1280 --height 720 --present_mode 2)
case $mode in *code*) exe=frame_code_producer; cmd=("$QA_ROOT/layer/frame_code_producer" 10de:2684 60 75 "$log/producer.log") ;; esac
case $mode in *export*) layers+=(FORGE_SINK_EXPORT=1 FORGE_SINK_SOCKET="$QA_ROOT/run/sink.sock") ;; esac
"$cli" shmctl set placement present > "$log/init.log" 2>&1
"$cli" shmctl set enabled $enabled >> "$log/init.log" 2>&1
sed -i "s/^set_second_gpu_present=.*/set_second_gpu_present=$present/" "$XDG_CONFIG_HOME/neural-forge/config.ini"
"$cli" shmctl set second_gpu_present $present >> "$log/init.log" 2>&1
rm -f "$XDG_STATE_HOME/neural-forge/layer.log"
consumer=
if [[ $mode == *export* ]]; then
  "$QA_ROOT/layer/forge_sink_consumer" "$QA_ROOT/run/sink.sock" 10de:2c02 > "$log/consumer.log" 2>&1 &
  consumer=$!
  sleep 1
fi
env "${offload[@]}" "${layers[@]}" VK_LOADER_DEBUG=layer DISABLE_MAKO=1 NEURAL_FORGE_ENABLE=1 NEURAL_FORGE_TARGET_EXE=$exe \
  LD_PRELOAD=/var/tmp/spatialhub-two-slot-bench.NdwJKgVl/present_trace.so SPATIALHUB_PRESENT_TRACE_FILE="$log/present.csv" \
  "${cmd[@]}" > "$log/cube.log" 2>&1 &
cube=$!
trap 'kill -TERM "$cube" 2>/dev/null || true; wait "$cube" 2>/dev/null || true; [[ -n $consumer ]] && kill -TERM "$consumer" 2>/dev/null; true' EXIT
for i in $(seq 1 78); do
  sleep 1
  kill -0 "$cube" 2>/dev/null || break
  "$cli" shmctl status > "$log/status-$i" 2>&1 || true
done
if [[ -f "$XDG_STATE_HOME/neural-forge/layer.log" ]]; then cp "$XDG_STATE_HOME/neural-forge/layer.log" "$log/layer.log"; fi
