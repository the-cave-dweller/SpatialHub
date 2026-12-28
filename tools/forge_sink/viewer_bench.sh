#!/usr/bin/env bash
# (3.5.6) The viewer as Neural Forge's finished-frame consumer on a real card, without a game and without touching the desktop:
# tools/forge_sink/v1_producer.cpp, with an X11 window of its own so the viewer shows it as the game (only the shown game's pid
# may connect), and the viewer from BUILD, inside a KWin of their own: virtual 1920x1080, its own Xwayland, dbus session,
# PipeWire (default config: no devices, no session manager), HOME and XDG_RUNTIME_DIR, started with env -i. The virtual KWin
# composes on the first DRM card; both processes run on VENDOR:DEVICE.
#   tools/forge_sink/viewer_bench.sh BUILD [VENDOR:DEVICE]
# Default card 10de:2c02 (the RTX 5080). Needs kwin_wayland, Xwayland, pipewire, dbus-run-session and the Vulkan validation
# layer. Takes the bench lock (/var/tmp/spatialhub-bench.lock) and about a minute and a half; every process it starts is
# stopped by its PID.
#
#   A  with the validation layer on the viewer: handshake, import, copies, a resize 1280x720 -> 1920x1080 after frame 900
#      (RETIRE, then CONFIG G+1 while the old pool may still wait for a copy) and the producer killed without END after frame
#      1800 (EOF).
#   B  without it, the numbers at 1920x1080 and 60 frames a second, then `ready` never signalled from frame 1300 on (the
#      viewer's 5 s ERROR 4).
# It prints the [forge-sink] lines, what the producer saw, the viewer's CPU time and the validation messages, and fails when
# an expected line is missing or the validation layer complains while Neural Forge's frames are taken.
set -u
build=$(cd "$1" && pwd)
gpu=${2:-10de:2c02}
cd "$(dirname "$0")/../.."
repo=$PWD
for need in kwin_wayland Xwayland pipewire dbus-run-session; do
  command -v "$need" >/dev/null || { echo "SKIP: $need is not installed"; exit 0; }
done
[ -x "$build/spatialhub" ] || { echo "the viewer is not built in $build"; exit 2; }
scratch=$(mktemp -d /tmp/forge-sink-bench-XXXXXX)
trap 'rm -rf -- "$scratch"' EXIT
mkdir -p "$scratch/home/.config" "$scratch/home/.local/state" "$scratch/home/.local/share" "$scratch/home/.cache" "$scratch/rt" \
  "$scratch/logs" "$scratch/work"
chmod 700 "$scratch/rt"
c++ -std=c++17 -O2 -I"$repo/src" "$repo/tools/forge_sink/v1_producer.cpp" "$repo/src/forge_sink_wire.cpp" "$repo/src/forge_sink_socket.cpp" \
  "$repo/src/json_mini.cpp" -lvulkan -lX11 -o "$scratch/producer" || exit 2

cat > "$scratch/inner.sh" <<EOF
#!/bin/bash
set -u
L=$scratch/logs
SOCK=\$XDG_RUNTIME_DIR/fs/viewer.sock
cd "$scratch/work"   # not the repository
sleep 2
pipewire > "\$L/pipewire.log" 2>&1 &
PW=\$!
sleep 1
stop() {
  kill -0 "\$1" 2>/dev/null || return 0
  kill -TERM "\$1" 2>/dev/null
  for _ in \$(seq 1 50); do kill -0 "\$1" 2>/dev/null || return 0; sleep 0.1; done
  echo "\$2 (\$1) needed SIGKILL" >> "\$L/inner.log"
  kill -KILL "\$1" 2>/dev/null
}
run_case() {   # NAME VALIDATION MAXSECONDS producer-args...
  local name=\$1 val=\$2 secs=\$3
  shift 3
  env NEURAL_FORGE_ENABLE=1 NEURAL_FORGE_SECOND_GPU_SINK="\$SOCK" "$scratch/producer" "\$SOCK" $gpu --window --present-map "\$@" \
    > "\$L/\$name.producer.log" 2>&1 &
  local ppid=\$! uuid=
  for _ in \$(seq 1 60); do
    uuid=\$("$build/spatialhub" ctl windows 2>/dev/null | awk -v p="\$ppid" '\$NF == p { print \$1 }' | head -1)
    [ -n "\$uuid" ] && break
    sleep 0.25
  done
  if [ -z "\$uuid" ]; then
    echo "case \$name: the producer's window never showed" >> "\$L/inner.log"
    stop "\$ppid" producer
    return
  fi
  local extra=(SPATIALHUB_FORGE_SINK_SOCKET="\$SOCK")
  [ "\$val" = 1 ] && extra+=(VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation VK_LAYER_DUPLICATE_MESSAGE_LIMIT=200)
  env "\${extra[@]}" MESA_VK_DEVICE_SELECT='$gpu!' ODYSSEYVK_JUEGO=1 DISABLE_MAKO=1 \
    "$build/spatialhub" capture3d --uuid "\$uuid" --no-panel --no-lens --no-scaler --output Virtual-0 > "\$L/\$name.viewer.log" 2>&1 &
  local vpid=\$! t=0 c0=
  while [ \$t -lt "\$secs" ] && kill -0 "\$ppid" 2>/dev/null; do
    sleep 1; t=\$((t + 1))
    [ \$t -eq 8 ] && c0=\$(awk '{print \$14+\$15}' /proc/\$vpid/stat 2>/dev/null)
    if [ \$t -eq 18 ] && [ -n "\$c0" ]; then
      echo "case \$name: the viewer used \$(( \$(awk '{print \$14+\$15}' /proc/\$vpid/stat) - c0 )) CPU ticks (\$(getconf CLK_TCK) a second) in 10 s" >> "\$L/inner.log"
    fi
  done
  stop "\$ppid" producer   # its window closes: the viewer ends its session by itself
  sleep 4
  stop "\$vpid" viewer
  rm -f "/dev/shm/spatialhub-present-\$ppid"   # a producer stopped by a signal leaves its present map
}
run_case A 1 70 --frames 100000 --size 1280x720 --fps 60 --resize-at 900 1920x1080 --kill-at 1800
run_case B 0 50 --frames 100000 --size 1920x1080 --fps 60 --stall-at 1300
stop "\$PW" pipewire
EOF
chmod +x "$scratch/inner.sh"
flock -n /var/tmp/spatialhub-bench.lock env -i PATH=/usr/local/bin:/usr/bin:/bin HOME="$scratch/home" XDG_CONFIG_HOME="$scratch/home/.config" \
  XDG_STATE_HOME="$scratch/home/.local/state" XDG_DATA_HOME="$scratch/home/.local/share" XDG_CACHE_HOME="$scratch/home/.cache" \
  XDG_RUNTIME_DIR="$scratch/rt" LANG=C.UTF-8 KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 \
  timeout 180 dbus-run-session -- kwin_wayland --virtual --width 1920 --height 1080 --xwayland --no-lockscreen \
  --no-global-shortcuts --socket "wl-forge-bench-$$" --exit-with-session "$scratch/inner.sh" > "$scratch/logs/kwin.log" 2>&1
lock=$?
[ $lock -eq 1 ] && ! [ -s "$scratch/logs/kwin.log" ] && { echo "SKIP: the bench lock is held"; exit 0; }

for c in A B; do
  echo "=== case $c"
  grep -h '^producer: ' "$scratch/logs/$c.producer.log" 2>/dev/null | grep -v 'no viewer' | sed 's/^/  /'
  grep -h '^\[forge-sink\]' "$scratch/logs/$c.viewer.log" 2>/dev/null | sed 's/^/  /'
  grep -h "case $c:" "$scratch/logs/inner.log" 2>/dev/null | sed 's/^/  /'
  grep -h -o 'VUID-[A-Za-z0-9_-]*' "$scratch/logs/$c.viewer.log" 2>/dev/null | sort | uniq -c | sed 's/^/  validation: /'
done
python3 - "$scratch/logs" <<'PY'
import sys
logs = sys.argv[1]
def read(name):
    try:
        return open(f"{logs}/{name}", encoding="utf-8", errors="replace").read()
    except OSError:
        return ""
bad = []
a, ap = read("A.viewer.log"), read("A.producer.log")
for line in ("generation 2 imported", "generation 3 imported", "generation 2 retired after sequence 900", "frames a second taken",
             "Neural Forge closed the connection"):
    if line not in a:
        bad.append(f"A: no '{line}' from the viewer")
if "RETIRED generation 2 after 900" not in ap:
    bad.append("A: the producer never got RETIRED(2, 900)")
# the validation layer while Neural Forge's frames are taken (the leak report at vkDestroyDevice comes after, and is older)
taking = a.split("Neural Forge closed the connection")[0]
if "Validation Error" in taking:
    bad.append("A: the validation layer complained while the frames were taken")
b, bp = read("B.viewer.log"), read("B.producer.log")
if "frames a second taken" not in b:
    bad.append("B: no 10 s line")
if "sent error 4: ready timeline did not advance" not in b or "ERROR 4" not in bp:
    bad.append("B: no ERROR 4 for the stalled ready")
for x in bad:
    print("FAIL", x)
print("FAILED" if bad else "PASS", "forge sink viewer bench")
sys.exit(1 if bad else 0)
PY
