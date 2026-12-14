#!/usr/bin/env bash
# One run in an isolated KWin drawn by the 5080 (renderD129), with the bench lock; nothing of the user's session is touched.
set -euo pipefail
d=${FORGE_SINK_BENCH:-/var/tmp/spatialhub-forge-sink}
flock -w 240 /var/tmp/spatialhub-bench.lock env -i PATH=/usr/bin:/bin HOME="$d/home" XDG_RUNTIME_DIR="$d/run" XDG_CONFIG_HOME="$d/cfg" XDG_DATA_HOME="$d/data" XDG_STATE_HOME="$d/state" XDG_CACHE_HOME="$d/cache" QA_ROOT="$d" QA_MODE="$1" KWIN_RENDER_NODES=/dev/dri/renderD129 KWIN_COMPOSE=O2 KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 VK_DRIVER_FILES=/usr/share/vulkan/icd.d/nvidia_icd.json timeout 100s dbus-run-session -- kwin_wayland --xwayland --virtual --width 1920 --height 1080 --no-lockscreen --no-global-shortcuts --socket forge-sink --exit-with-session "$d/session.sh" > "$d/logs/kwin-$1.log" 2>&1
