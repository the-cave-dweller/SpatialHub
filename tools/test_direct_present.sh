#!/usr/bin/env bash
# (3.2.34) The direct frames with a real card and real windows, without a game and without touching the desktop: vkcube with
# the layer armed (capa/direct_present.h) inside a KWin of its own (virtual, with its Xwayland), and tools/direct_probe.cpp in
# the viewer's place. BUILD is a CMake build folder of this tree with the layer built.
#   tools/test_direct_present.sh BUILD [GPU]
# GPU is vkcube's --gpu_number (default 0). Needs kwin_wayland, vkcube and dbus-run-session. Takes the bench lock
# (/var/tmp/spatialhub-bench.lock) and about forty seconds.
# (4.0) With SPATIALHUB_LAYER_BRIDGE=1 in the environment the layer is loaded for the frames alone, as the launcher loads it
# into a game whose own switch has it off, and every case has to say so:
#   SPATIALHUB_LAYER_BRIDGE=1 tools/test_direct_present.sh BUILD [GPU]
#
# What it checks, for an X11 window (through Xwayland) and for a Wayland one:
#   - the game is asked for a new swapchain when the reader starts asking, and its frames then arrive whole (no torn copy);
#   - with vsync the game is held to the refresh the reader says (165 here), and without it nothing holds it;
#   - when the reader stops asking, the game goes back to its window within seconds;
#   - the last frame is a picture of vkcube (a grey corner, a brighter cube), not a blank or a scrambled one.
# The frames a second it prints are of this computer; it fails only on what must hold anywhere.
set -eu
build=$(cd "$1" && pwd)
gpu=${2:-0}
bridge=${SPATIALHUB_LAYER_BRIDGE:-0}
cd "$(dirname "$0")/.."
repo=$PWD
for need in kwin_wayland vkcube dbus-run-session; do
  command -v "$need" >/dev/null || { echo "SKIP: $need is not installed"; exit 0; }
done
[ -f "$build/capa/VkLayer_odysseyvk_capa.so" ] || { echo "the layer is not built in $build"; exit 2; }
scratch=$(mktemp -d /tmp/direct-present-XXXXXX)
trap 'rm -rf -- "$scratch"' EXIT
mkdir -p "$scratch/home" "$scratch/config"
c++ -O2 -std=c++17 tools/direct_probe.cpp -o "$scratch/probe" -lrt

cat > "$scratch/inner.sh" <<EOF
#!/bin/bash
cd "$scratch"   # not from the repository: the layer looks through the working folder for an anticheat and would stand aside
sleep 1.5
run() {   # run WSI W H MODE SECONDS [probe args]
  local wsi=\$1 w=\$2 h=\$3 mode=\$4 secs=\$5; shift 5
  env ODYSSEYVK=1 SPATIALHUB_DIRECT_FRAMES=1 SPATIALHUB_LAYER_BRIDGE=$bridge VK_IMPLICIT_LAYER_PATH="$build/capa" DISABLE_MAKO=1 vkcube --gpu_number $gpu --wsi \$wsi --present_mode \$mode --width \$w --height \$h >/dev/null 2>>"$scratch/vkcube.err" &
  local pid=\$!
  echo "CASE \$wsi \${w}x\${h} mode \$mode \$*"
  "$scratch/probe" \$pid --seconds \$secs --refresh 165 --quiet "\$@"
  kill \$pid 2>/dev/null; wait \$pid 2>/dev/null
  grep -F -e '[direct]' -e '[bridge]' /tmp/odysseyvk-capa-\$(id -u)/capa-\$pid.log 2>/dev/null | sed 's/^/  layer: /' | cut -c1-200
  rm -f /tmp/odysseyvk-capa-\$(id -u)/capa-\$pid.log
}
{
run xcb 1920 1080 0 4
run xcb 1280 720 2 4
run xcb 1280 720 2 5 --stop-asking-after 2
run wayland 1920 1080 1 4
run wayland 1280 720 2 4
run wayland 1280 720 2 5 --stop-asking-after 2
} > "$scratch/out.txt" 2>&1
EOF
chmod +x "$scratch/inner.sh"
flock /var/tmp/spatialhub-bench.lock env -u WAYLAND_DISPLAY -u DISPLAY HOME="$scratch/home" XDG_CONFIG_HOME="$scratch/config" \
  KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 timeout 120 dbus-run-session -- kwin_wayland --virtual --width 3840 --height 2160 --xwayland \
  --no-lockscreen --no-global-shortcuts --socket "wl-direct-test-$$" --exit-with-session "$scratch/inner.sh" >"$scratch/kwin.log" 2>&1 || true
cat "$scratch/out.txt"
if ! grep -q '^RESULT taken=' "$scratch/out.txt"; then   # nothing ran: say why
  echo "--- vkcube said:"; sort "$scratch/vkcube.err" 2>/dev/null | uniq -c | head -8
  echo "--- the separate KWin said:"; tail -8 "$scratch/kwin.log"
fi

python3 - "$scratch/out.txt" "$bridge" <<'EOF'
import re, sys
cases, cur = [], None
for line in open(sys.argv[1], encoding='utf-8', errors='replace'):
    if line.startswith('CASE '):
        cur = {'name': line[5:].strip(), 'layer': []}
        cases.append(cur)
    elif line.startswith('RESULT ') and cur is not None:
        cur.update(dict(re.findall(r'(\w+)=("[^"]*"|\S+)', line)))
    elif line.startswith('  layer: ') and cur is not None:
        cur['layer'].append(line)
bad = []
def need(c, cond, what):
    if not cond:
        bad.append(f"{c['name']}: {what}")
if len(cases) != 6:
    bad.append(f"{len(cases)} cases ran, of 6")
for c in cases:
    if 'taken' not in c:
        bad.append(f"{c['name']}: no result (the region never appeared?)")
        continue
    taken, torn, fps = int(c['taken']), int(c['torn']), float(c['fps'])
    wayland = c['name'].startswith('wayland')
    need(c, taken > 0, 'no frame arrived')
    need(c, float(c['on_after']) > 0 and float(c['on_after']) < 2.5, f"direct only after {c['on_after']} s")
    need(c, c['surface'] == ('Wayland' if wayland else 'X11'), f"window kind {c['surface']}")
    need(c, torn * 50 <= taken, f"{torn} torn copies of {taken}")
    need(c, any('the window has its first frame' in l for l in c['layer']), 'the window never got its first frame')
    # (4.0) loaded for the frames alone when asked to be, and whole when not
    alone = any('[bridge] the layer is off for this game and was loaded for its frames alone' in l for l in c['layer'])
    need(c, alone == (sys.argv[2] == '1'), 'the layer was loaded for the frames alone' if alone else 'the layer was not loaded for the frames alone')
    # the picture itself: vkcube's background is an even dark grey and its cube is brighter. A blank frame has no spread; swapped
    # or scrambled channels do not leave a grey corner
    r, g, b = (int(x) for x in c.get('corner', '0,0,0').split(','))
    need(c, max(r, g, b) - min(r, g, b) <= 6 and 20 <= g <= 140, f"the corner is {r},{g},{b}, not vkcube's grey background")
    need(c, int(c.get('spread', '0')) >= 20, f"a flat picture (spread {c.get('spread')}): the cube is not in it")
    if ' mode 2' in c['name']:
        need(c, 150.0 <= fps <= 172.0, f"with vsync {fps} frames a second, not the 165 asked for")
    else:
        need(c, fps > 172.0, f"without vsync only {fps} frames a second")
    if 'stop-asking' in c['name']:
        need(c, c['back_to_window'] == '1' and c['state'] == 'window', 'did not go back to its window')
    else:
        need(c, c['state'] == 'direct', f"ended on its {c['state']}")
for b in bad:
    print('FAIL', b)
print('FAILED' if bad else 'PASS', f"direct present: {len(cases)} cases")
sys.exit(1 if bad else 0)
EOF
