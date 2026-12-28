#!/usr/bin/env bash
# Exercise the migration without touching a real desktop, package manager or service.
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'if [[ -n ${child:-} ]]; then kill "$child" 2>/dev/null || :; fi; rm -rf -- "$work"' EXIT
export HOME="$work/home" XDG_CONFIG_HOME="$work/config" XDG_DATA_HOME="$work/data" XDG_STATE_HOME="$work/state"
export XDG_RUNTIME_DIR="$work/run" XDG_DATA_DIRS="$work/old/share:$work/usr/share"
unset DISPLAY WAYLAND_DISPLAY DBUS_SESSION_BUS_ADDRESS
apps=$XDG_DATA_HOME/applications
state=$XDG_STATE_HOME/odysseyvk
unit=$XDG_CONFIG_HOME/systemd/user/odysseyvk-serve.service
pin="$HOME/.config/spatialhub/panel-pestana"
prefix="$work/staged prefix"
helper="$prefix/lib/odysseyvk/desktop-migration.sh"
mkdir -p "$apps" "$state" "${unit%/*}" "${pin%/*}" "$XDG_RUNTIME_DIR" "$prefix"/{bin,lib/odysseyvk,share/odysseyvk/launchers} "$work/old/bin"
cp "$repo/tools/desktop-migration.sh" "$helper"
cp "$repo"/{spatialhub,odysseyvk,odysseyvk-play}.desktop "$prefix/share/odysseyvk/launchers/"
# The running-service check compares /proc/$pid/exe with this exact file.
# A renamed sleep fails on systems that dispatch coreutils by executable name.
cc -x c -o "$prefix/bin/spatialhub" - <<'EOF'
#include <unistd.h>
int main(void) { sleep(90); return 0; }
EOF
printf '#!/bin/sh\nexit 0\n' > "$work/panel"
printf '#!/bin/sh\nexit 1\n' > "$work/old/bin/spatialhub-panel"
chmod +x "$work/panel" "$work/old/bin/spatialhub-panel"
cp "$work/panel" "$prefix/bin/spatialhub-panel"
printf '#!/bin/sh\necho "%s"\n' '$TEST_PID' > "$work/old/bin/systemctl"
chmod +x "$work/old/bin/systemctl"
export PATH="$work/old/bin:$PATH"
(cd "$prefix/bin" && sha256sum spatialhub spatialhub-panel) > "$prefix/lib/odysseyvk/desktop.sha256"
expect_failure() {
  if "$@" >"$work/deny.log" 2>&1; then echo "Unexpected success: $*"; exit 1; fi
}
bash "$helper" --stage-native
bash "$helper" --verify-package
echo altered >> "$prefix/share/applications/odysseyvk-play.desktop"
expect_failure bash "$helper" --verify-package
bash "$helper" --stage-native
grep -Fx 'Exec="/usr/bin/spatialhub-panel"' "$prefix/share/applications/spatialhub.desktop"
grep -Fx 'TryExec=/usr/bin/spatialhub-panel' "$prefix/share/applications/spatialhub.desktop"
for name in spatialhub odysseyvk odysseyvk-play; do
  cp "$repo/$name.desktop" "$apps/$name.desktop"
  if [[ "$name" == odysseyvk-play ]]; then
    # Version 2.5 used the joint name and the original executable.
    sed -i -e 's/^Name=SpatialHub$/Name=SpatialHub · ShaderHub/' -e 's/=spatialhub play/=odysseyvk play/' "$apps/$name.desktop"
  fi
  cp "$apps/$name.desktop" "$work/$name.original"
done
echo 1 > "$pin"
expect_failure bash "$helper" --verify
bash "$helper" --prepare
bash "$helper" --verify
test "$(cat "$pin")" = 1
test -f "$state/home-v1.pending"
grep -Fx "Exec=\"$prefix/bin/spatialhub-panel\" --games" "$apps/odysseyvk.desktop"
grep -Fx "Exec=\"$prefix/bin/spatialhub-panel\" --console" "$apps/spatialhub.desktop"
grep -Fx "Exec=\"$prefix/bin/spatialhub\" play %f" "$apps/odysseyvk-play.desktop"
for file in "$apps"/*.desktop; do
  if command -v desktop-file-validate >/dev/null; then desktop-file-validate "$file"; fi
done
mv "$state"/home-v1.{pending,seen}
bash "$helper" --prepare
test ! -e "$state/home-v1.pending"
printf '%s\n' 'ExecStart=/usr/local/bin/spatialhub serve' > "$unit"
expect_failure bash "$helper" --verify
rm "$unit"
mkdir -p "$XDG_CONFIG_HOME/autostart"
echo 'Exec="/usr/local/bin/spatialhub" service run' > "$XDG_CONFIG_HOME/autostart/odysseyvk-serve.desktop"
expect_failure bash "$helper" --prepare
rm "$XDG_CONFIG_HOME/autostart/odysseyvk-serve.desktop"
echo "$$" > "$state/panel.pid"
expect_failure bash "$helper" --verify
rm "$state/panel.pid"
export TEST_PID=$$
expect_failure bash "$helper" --running
"$prefix/bin/spatialhub" &
child=$!
export TEST_PID=$child
bash "$helper" --running
echo "runtime_viewer_pid = $$" > "$state/hub"
expect_failure bash "$helper" --running
rm "$state/hub"
echo stale >> "$prefix/bin/spatialhub-panel"
expect_failure bash "$helper" --verify
cp "$work/panel" "$prefix/bin/spatialhub-panel"
bash "$helper" --restore
for name in spatialhub odysseyvk odysseyvk-play; do cmp "$work/$name.original" "$apps/$name.desktop"; done
echo 3 > "$pin"
rm "$state/home-v1.seen"
sed -i 's|^Exec=spatialhub-panel$|Exec=custom-wrapper|' "$apps/odysseyvk.desktop"
expect_failure bash "$helper" --prepare
cmp "$work/spatialhub.original" "$apps/spatialhub.desktop"
mv "$work/odysseyvk.original" "$apps/odysseyvk.desktop"
bash "$helper" --prepare
test "$(cat "$pin")" = 3
test ! -e "$state/home-v1.pending"
echo 'Desktop migration and rollback tests passed.'
