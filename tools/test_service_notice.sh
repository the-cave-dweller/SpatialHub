#!/usr/bin/env bash
# (3.6.28) The notice of a service that stopped at its start limit (tools/service-notice.sh, the unit's OnFailure=), with
# stand-ins for systemctl, the program and the notifiers: nothing is shown on the desktop and no unit is touched.
# It speaks only when the unit's result is start-limit-hit; the program says it itself when it runs; when the program cannot
# be loaded the script says it with the loader's words, through notify-send, or busctl when that one is not there.
# With BUILD, a CMake build folder with spatialhub built, the program's own `service notice` is run too (in a throwaway
# home, with the stand-in notify-send), and so is what it does to the unit of an earlier install (`service migrate`): an
# update from inside the program brings no unit files, so the program adds the start limit and writes the notice unit.
# Both unit templates are verified by systemd-analyze.
#   tools/test_service_notice.sh [BUILD]
set -eu
build=${1:-}
cd "$(dirname "$0")/.."
repo=$PWD
script=$repo/tools/service-notice.sh
scratch=$(mktemp -d "${TMPDIR:-/tmp}/service-notice-XXXXXX")
trap 'rm -rf -- "$scratch"' EXIT
failures=0
check() { if eval "$2"; then echo "ok     $1"; else echo "FAIL   $1"; failures=$((failures + 1)); fi; }

# stand-ins: each one writes what it was asked into $scratch/said
mkdir -p "$scratch/all" "$scratch/busctl-only" "$scratch/none"
cat > "$scratch/systemctl" <<EOF
#!/bin/sh
echo "\$*" >> "$scratch/systemctl-asked"
echo "\${SPATIALHUB_TEST_RESULT:-exit-code}"
EOF
cat > "$scratch/notify-send" <<EOF
#!/bin/sh
printf 'notify-send' >> "$scratch/said"; for a in "\$@"; do printf ' [%s]' "\$a" >> "$scratch/said"; done; echo >> "$scratch/said"
EOF
cat > "$scratch/busctl" <<EOF
#!/bin/sh
printf 'busctl' >> "$scratch/said"; for a in "\$@"; do printf ' [%s]' "\$a" >> "$scratch/said"; done; echo >> "$scratch/said"
EOF
# a program the loader refuses, one that runs and tells, and one that runs and cannot tell
cat > "$scratch/unloadable" <<'EOF'
#!/bin/sh
echo "$0: error while loading shared libraries: libgone.so.5: cannot open shared object file: No such file or directory" >&2
exit 127
EOF
cat > "$scratch/telling" <<EOF
#!/bin/sh
[ "\$1 \$2" = "service notice" ] && { echo "program told" >> "$scratch/said"; exit 0; }
echo "spatialhub 0"
EOF
cat > "$scratch/mute" <<'EOF'
#!/bin/sh
[ "$1 $2" = "service notice" ] && exit 1
echo "spatialhub 0"
EOF
chmod +x "$scratch"/systemctl "$scratch"/notify-send "$scratch"/busctl "$scratch"/unloadable "$scratch"/telling "$scratch"/mute
for tool in sh head cut; do ln -s "$(command -v $tool)" "$scratch/all/$tool"; ln -s "$(command -v $tool)" "$scratch/busctl-only/$tool"; ln -s "$(command -v $tool)" "$scratch/none/$tool"; done
ln -s "$scratch/systemctl" "$scratch/all/systemctl"; ln -s "$scratch/systemctl" "$scratch/busctl-only/systemctl"; ln -s "$scratch/systemctl" "$scratch/none/systemctl"
ln -s "$scratch/notify-send" "$scratch/all/notify-send"; ln -s "$scratch/busctl" "$scratch/all/busctl"
ln -s "$scratch/busctl" "$scratch/busctl-only/busctl"

run() {   # run PATH-FOLDER RESULT PROGRAM (a stand-in's name, or a whole path)
  local program=$3
  case "$program" in /*) ;; *) program=$scratch/$program ;; esac
  : > "$scratch/said"
  set +e
  PATH="$scratch/$1" SPATIALHUB_TEST_RESULT=$2 sh "$script" "$program" > "$scratch/out" 2> "$scratch/err"
  rc=$?
  set -e
}

run all exit-code unloadable
check "a failed start that will be tried again: nothing is said" '[ "$rc" = 0 ] && [ ! -s "$scratch/said" ]'
run all start-limit-hit telling
check "at the limit, a program that runs says it itself and nothing else does" '[ "$rc" = 0 ] && [ "$(cat "$scratch/said")" = "program told" ]'
run all start-limit-hit unloadable
check "a program that cannot be loaded: a notification, kept on screen, under SpatialHub's name" \
  '[ "$rc" = 0 ] && [ "$(wc -l < "$scratch/said")" = 1 ] && grep -q "^notify-send \[-a\] \[SpatialHub\] \[-i\] \[spatialhub\] \[-u\] \[critical\] \[SpatialHub could not start\]" "$scratch/said"'
check "with the loader's own words, where to read more and how to start it again" \
  'grep -q "libgone.so.5: cannot open shared object file" "$scratch/said" && grep -q "journalctl --user -u odysseyvk-serve -n 20" "$scratch/said" && grep -q "spatialhub service start" "$scratch/said"'
run all start-limit-hit mute
check "a program that runs and cannot show it: the script does, without inventing a reason" \
  '[ "$rc" = 0 ] && grep -q "^notify-send .*\[Its service stopped after too many failed starts in a row. More:" "$scratch/said"'
run busctl-only start-limit-hit unloadable
check "without notify-send: the desktop's notification service over the bus, with its seven arguments" \
  '[ "$rc" = 0 ] && grep -q "^busctl \[--user\] \[call\] \[org.freedesktop.Notifications\] \[/org/freedesktop/Notifications\] \[org.freedesktop.Notifications\] \[Notify\] \[susssasa{sv}i\] \[SpatialHub\] \[0\] \[spatialhub\] \[SpatialHub could not start\] \[.*libgone.so.5.*\] \[0\] \[0\] \[0\]$" "$scratch/said"'
run none start-limit-hit unloadable
check "with no way to show it: said in the unit's own journal, and still 0" \
  '[ "$rc" = 0 ] && [ ! -s "$scratch/said" ] && grep -q "^SpatialHub could not start\. .*libgone.so.5" "$scratch/err"'

# the units: the service names the notice unit, and the notice unit runs the installed script with the installed program
check "the service's unit names the notice unit" 'grep -q "^OnFailure=odysseyvk-serve-notice.service$" "$repo/systemd/odysseyvk-serve.service"'
check "the notice unit runs the script beside the installation's libraries, with its program" \
  'grep -q "^ExecStart=/bin/sh @BINDIR@/../lib/odysseyvk/service-notice.sh @BINDIR@/spatialhub$" "$repo/systemd/odysseyvk-serve-notice.service"'
check "and the build installs that script there" 'grep -q "tools/service-notice.sh DESTINATION lib/odysseyvk" "$repo/CMakeLists.txt"'
if command -v systemd-analyze > /dev/null; then
  # as installed under a prefix of its own, with something executable where the units point
  mkdir -p "$scratch/units" "$scratch/prefix/bin" "$scratch/prefix/lib/odysseyvk"
  cp "$scratch/telling" "$scratch/prefix/bin/spatialhub"
  cp "$script" "$scratch/prefix/lib/odysseyvk/service-notice.sh"
  for unit in odysseyvk-serve.service odysseyvk-serve-notice.service; do sed "s|@BINDIR@|$scratch/prefix/bin|g" "$repo/systemd/$unit" > "$scratch/units/$unit"; done
  systemd-analyze --user verify "$scratch/units/odysseyvk-serve.service" "$scratch/units/odysseyvk-serve-notice.service" > "$scratch/verify" 2>&1 || true
  check "systemd finds nothing wrong in either unit" '[ ! -s "$scratch/verify" ]'
else
  echo "skip   no systemd-analyze: the units are not verified"
fi

# the program's own notice, in a throwaway home, through the stand-in notify-send
if [ -n "$build" ]; then
  program=$(cd "$build" && pwd)/spatialhub
  export HOME="$scratch/home" XDG_CONFIG_HOME="$scratch/home/.config" XDG_STATE_HOME="$scratch/home/.local/state"
  export XDG_DATA_HOME="$scratch/home/.local/share" XDG_RUNTIME_DIR="$scratch/run"
  unset WAYLAND_DISPLAY DISPLAY
  mkdir -p "$XDG_CONFIG_HOME" "$XDG_STATE_HOME" "$XDG_DATA_HOME" "$XDG_RUNTIME_DIR"
  chmod 700 "$XDG_RUNTIME_DIR"
  : > "$scratch/said"
  set +e
  PATH="$scratch/all" ODYSSEYVK_IDIOMA=es "$program" service notice > /dev/null 2>&1; told=$?
  set -e
  check "the program's own notice: title, the limit's numbers and what to run, in the interface's language" \
    '[ "$told" = 0 ] && grep -q "^notify-send .*\[S[a-z]*Hub no pudo arrancar\] \[El servicio se detuvo tras 20 arranques fallidos en 5 minutos\. «s[a-z]*hub doctor» muestra el motivo y «s[a-z]*hub service start» lo vuelve a intentar\.\]$" "$scratch/said"'
  set +e
  PATH="$scratch/none" "$program" service notice > /dev/null 2>&1; untold=$?
  set -e
  check "and 1 when it has no way to show it, so that the script takes over" '[ "$untold" = 1 ]'
  run all start-limit-hit "$program"
  check "the script with the real program: the program tells, once" '[ "$rc" = 0 ] && [ "$(grep -c "^notify-send" "$scratch/said")" = 1 ] && grep -q "no pudo arrancar\|could not start" "$scratch/said" && ! grep -q "critical" "$scratch/said"'

  # the unit of an earlier install, as 3.6.26 wrote it, for a program in another folder than this build
  units=$XDG_CONFIG_HOME/systemd/user
  mkdir -p "$units"
  printf '%s\n' '[Unit]' 'Description=SpatialHub full-screen window watcher' 'After=graphical-session.target' '' '[Service]' 'Type=simple' \
    'ExecStart=/opt/earlier/bin/spatialhub serve' 'Restart=on-failure' 'RestartSec=4' 'RestartPreventExitStatus=3' '' '[Install]' \
    'WantedBy=graphical-session.target' > "$units/odysseyvk-serve.service"
  cp "$units/odysseyvk-serve.service" "$scratch/earlier.service"
  : > "$scratch/systemctl-asked"
  PATH="$scratch/all" ODYSSEYVK_SERVICE=systemd "$program" service migrate > "$scratch/migrate.out" 2>&1 || true
  check "an earlier install's unit gets the start limit and the notice, once each, at the top of [Unit]" \
    '[ "$(sed -n 2,4p "$units/odysseyvk-serve.service" | tr "\n" " ")" = "StartLimitIntervalSec=300 StartLimitBurst=20 OnFailure=odysseyvk-serve-notice.service " ] && [ "$(grep -c -E "^(StartLimit|OnFailure)" "$units/odysseyvk-serve.service")" = 3 ]'
  check "and nothing else in it changes" '[ "$(sed 2,4d "$units/odysseyvk-serve.service")" = "$(cat "$scratch/earlier.service")" ]'
  check "the notice unit is written beside it, for the program that unit starts and not for this build" \
    'grep -q "^ExecStart=/bin/sh /opt/earlier/bin/../lib/odysseyvk/service-notice.sh /opt/earlier/bin/spatialhub$" "$units/odysseyvk-serve-notice.service" && ! grep -q "@BINDIR@" "$units/odysseyvk-serve-notice.service"'
  check "it says both, and systemd is told to read the units again" \
    'grep -q "^\[migrate\] added the start limit and its notice to .*/odysseyvk-serve.service$" "$scratch/migrate.out" && grep -q "^\[migrate\] wrote .*/odysseyvk-serve-notice.service$" "$scratch/migrate.out" && [ "$(cat "$scratch/systemctl-asked")" = "--user daemon-reload" ]'
  cp "$units/odysseyvk-serve.service" "$scratch/migrated.service"
  : > "$scratch/systemctl-asked"
  PATH="$scratch/all" ODYSSEYVK_SERVICE=systemd "$program" service migrate > "$scratch/migrate2.out" 2>&1 || true
  check "a second time nothing is written, said or reloaded" \
    'cmp -s "$units/odysseyvk-serve.service" "$scratch/migrated.service" && [ ! -s "$scratch/migrate2.out" ] && [ ! -s "$scratch/systemctl-asked" ]'
  # a native package has its units in the system's folder: none of ours here, and none is made
  mv "$units" "$scratch/units-kept"
  PATH="$scratch/all" ODYSSEYVK_SERVICE=systemd "$program" service migrate > "$scratch/migrate3.out" 2>&1 || true
  check "with no unit of this user's, as with a native package, none is written" '[ ! -e "$units/odysseyvk-serve.service" ] && [ ! -e "$units/odysseyvk-serve-notice.service" ] && [ ! -s "$scratch/migrate3.out" ]'
fi

[ "$failures" -eq 0 ] && echo "all passed" || { echo "$failures failed"; exit 1; }
