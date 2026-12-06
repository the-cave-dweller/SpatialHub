#!/bin/sh
# test_plugin_cli.sh — `spatialhub plugin` with a throwaway HOME and a fake plugin (plugin.conf only) in SPATIALHUB_PLUGIN_PATH's
# folder and in the user's folder: list, enable, disable, remove. Usage: tools/test_plugin_cli.sh [path/to/spatialhub]
BIN=${1:-build/spatialhub}
T=$(mktemp -d /tmp/plgcli-XXXXXX) || exit 1
trap 'rm -rf "$T"' EXIT
mkdir -p "$T/home" "$T/config" "$T/data" "$T/state" "$T/extra/fakeext" "$T/data/spatialhub/plugins/fakeuser"
printf 'id = fakeext\nabi = 1\nname = Fake External\ncategory = tools\n' > "$T/extra/fakeext/plugin.conf"
printf 'id = fakeuser\nabi = 1\nname = Fake User\ncategory = tools\n' > "$T/data/spatialhub/plugins/fakeuser/plugin.conf"
run() { env -i PATH=/usr/bin:/bin HOME="$T/home" XDG_CONFIG_HOME="$T/config" XDG_DATA_HOME="$T/data" XDG_STATE_HOME="$T/state" \
  SPATIALHUB_PLUGIN_PATH="$T/extra" "$BIN" plugin "$@"; }
fail=0
check() { if ! eval "$2"; then echo "FAIL: $1"; fail=1; fi; }

out=$(run list)
check "list shows the external plugin" 'echo "$out" | grep -q "^id fakeext category tools state installed-system enabled yes "'
check "list shows the user plugin" 'echo "$out" | grep -q "^id fakeuser category tools state installed-user "'
check "list shows the catalogue" 'echo "$out" | grep -q "^id effects .*state integrated"'
run disable fakeext >/dev/null
check "disable is written" 'grep -q "enabled = 0" "$T/config/spatialhub/plugins.conf" || grep -rq "enabled = 0" "$T/config"'
check "list shows it disabled" 'run list | grep -q "^id fakeext .*enabled no "'
run enable fakeext >/dev/null
check "enable turns it on" 'run list | grep -q "^id fakeext .*enabled yes "'
run enable nope >/dev/null 2>&1; check "unknown id fails" '[ $? -ne 0 ]'
run remove fakeext >/dev/null; check "a plugin outside the user folder is not deleted" '[ $? -eq 1 ] && [ -d "$T/extra/fakeext" ]'
mkdir -p "$T/config/spatialhub/plugins"; echo "x = 1" > "$T/config/spatialhub/plugins/fakeuser.conf"
run remove fakeuser >/dev/null; check "remove deletes the folder" '[ $? -eq 0 ] && [ ! -d "$T/data/spatialhub/plugins/fakeuser" ]'
check "remove keeps its settings" '[ -f "$T/config/spatialhub/plugins/fakeuser.conf" ]'
mkdir -p "$T/data/spatialhub/plugins/fakeuser"; printf 'id = fakeuser\nabi = 1\n' > "$T/data/spatialhub/plugins/fakeuser/plugin.conf"
run remove fakeuser --settings >/dev/null; check "remove --settings deletes them too" '[ ! -f "$T/config/spatialhub/plugins/fakeuser.conf" ]'
check "essentials lists the depth network" 'run essentials | grep -q "^id depth"'
check "path lists the roots" 'run path | grep -q "^root $T/extra"'
[ $fail -eq 0 ] && echo "plugin cli: all passed"
exit $fail
