#!/bin/sh
# test_plugin_cli.sh — `spatialhub plugin` with a throwaway HOME and a fake plugin (plugin.conf only) in SPATIALHUB_PLUGIN_PATH's
# folder and in the user's folder: list, enable, disable, remove. (3.0.2) And plugin updates against a file:// copy of GitHub's API:
# `updates`, «Preguntar», `update`, the notice, in use (deferred), `rollback`, and the waiting one installed when a game starts. Usage: tools/test_plugin_cli.sh [path/to/spatialhub]
BIN=${1:-build/spatialhub}
T=$(mktemp -d /tmp/plgcli-XXXXXX) || exit 1
trap 'rm -rf "$T"' EXIT
mkdir -p "$T/home" "$T/config" "$T/data" "$T/state" "$T/extra/fakeext" "$T/data/spatialhub/plugins/fakeuser"
printf 'id = fakeext\nabi = 1\nname = Fake External\ncategory = tools\n' > "$T/extra/fakeext/plugin.conf"
printf 'id = fakeuser\nabi = 1\nname = Fake User\ncategory = tools\n' > "$T/data/spatialhub/plugins/fakeuser/plugin.conf"
mkdir -p "$T/bin" "$T/cache"
printf '#!/bin/sh\nprintf "%%s|" "$@" >> "%s/notices"; echo >> "%s/notices"\n' "$T" "$T" > "$T/bin/notify-send"; chmod +x "$T/bin/notify-send"
run() { env -i PATH="$T/bin:/usr/bin:/bin" HOME="$T/home" XDG_CONFIG_HOME="$T/config" XDG_DATA_HOME="$T/data" XDG_STATE_HOME="$T/state" \
  XDG_CACHE_HOME="$T/cache" SPATIALHUB_PLUGIN_RELEASES="file://$T/api" ODYSSEYVK_IDIOMA=es \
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

# ---- (3.0.2) updates: the neural plugin 0.5.1 installed, 0.5.2 published
N="$T/data/spatialhub/plugins/neural"
mkdir -p "$N/models/mine"
printf 'id = neural\nname = SpatialHub Neural\nversion = 0.5.1\nabi = 1\nlayer = layer.so\n' > "$N/plugin.conf"
echo "old layer" > "$N/layer.so"; echo "my model" > "$N/models/mine/m.json"
publish() {   # publish VERSION [MIN_SPATIALHUB]
  P="$T/rel/spatialhub-neural-$1"; mkdir -p "$P/plugin"
  printf 'id = neural\nname = SpatialHub Neural\nversion = %s\nabi = 1\nlayer = layer.so\n%s' "$1" "${2:+min_spatialhub = $2
}" > "$P/plugin/plugin.conf"
  echo "new layer $1" > "$P/plugin/layer.so"; printf '#!/bin/sh\nmin_host=2.7.5\n' > "$P/install.sh"
  tar --zstd -C "$T/rel" -cf "$T/rel/spatialhub-neural-$1-x86_64.tar.zst" "spatialhub-neural-$1"
  (cd "$T/rel" && sha256sum "spatialhub-neural-$1-x86_64.tar.zst" > "spatialhub-neural-$1-x86_64.tar.zst.sha256")
  mkdir -p "$T/api/the-cave-dweller/spatialhub-neural/releases"
  u="file://$T/rel/spatialhub-neural-$1-x86_64.tar.zst"
  printf '{"tag_name": "v%s", "assets": [{"name": "spatialhub-neural-%s-x86_64.tar.zst", "browser_download_url": "%s"}, {"name": "spatialhub-neural-%s-x86_64.tar.zst.sha256", "browser_download_url": "%s.sha256"}]}' \
    "$1" "$1" "$u" "$1" "$u" > "$T/api/the-cave-dweller/spatialhub-neural/releases/latest"
}
publish 0.5.2 99.0
out=$(run updates)
check "a release that needs a newer SpatialHub is not offered" 'echo "$out" | grep -q "^id neural mode auto installed 0.5.1 latest 0.5.2 status needs-host needs 99.0"'
publish 0.5.2
rm -f "$T/state/spatialhub/plugins/neural/update.conf"
run disable neural >/dev/null; mkdir -p "$T/config/spatialhub"
printf '\n[updates]\nmode = ask\n' >> "$T/config/spatialhub/plugins.conf"
out=$(run updates --auto)
check "«Preguntar» lists it as available" 'echo "$out" | grep -q "^id neural mode ask installed 0.5.1 latest 0.5.2 status available"'
check "«Preguntar» does not install it" 'grep -q "old layer" "$N/layer.so"'
check "the plugin's own switch is kept" 'grep -q "enabled = 0" "$T/config/spatialhub/plugins.conf" && grep -q "mode = ask" "$T/config/spatialhub/plugins.conf"'
python3 -c 'import mmap,sys,time; f=open(sys.argv[1],"rb"); m=mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ); time.sleep(20)' "$N/layer.so" &
holder=$!; sleep 0.5
run update neural >/dev/null; rc=$?
check "in use: deferred (exit 3), nothing touched" '[ $rc -eq 3 ] && grep -q "old layer" "$N/layer.so" && grep -q "^status = deferred" "$T/state/spatialhub/plugins/neural/update.conf"'
check "in use: it says by what" 'grep -q "^in_use = python3" "$T/state/spatialhub/plugins/neural/update.conf"'
kill $holder; wait $holder 2>/dev/null
out=$(run updates --auto --quiet)
check "free: the pending update goes in with the next look" 'grep -q "new layer 0.5.2" "$N/layer.so" && echo "$out" | grep -q "neural updated from 0.5.1 to 0.5.2"'
check "the user's models are kept" 'grep -q "my model" "$N/models/mine/m.json"'
# the notice goes to the service's card when a service runs (here its request file, in this HOME), else to notify-send
check "one notice says it" 'cat "$T/notices" "$T/state/odysseyvk/aviso" 2>/dev/null | grep -c "Complemento neural actualizado a 0.5.2" | grep -qx 1'
check "the previous one is kept" 'grep -q "old layer" "$T/data/spatialhub/plugin-previous/neural/layer.so"'
run rollback neural >/dev/null
check "rollback brings 0.5.1 back" 'grep -q "old layer" "$N/layer.so" && grep -q "my model" "$N/models/mine/m.json" && grep -q "^skip = 0.5.2" "$T/state/spatialhub/plugins/neural/update.conf"'
printf '[updates]\nmode = auto\n' > "$T/config/spatialhub/plugins.conf"
run updates --auto --force --quiet >/dev/null
check "a version gone back from is not installed alone again" 'grep -q "old layer" "$N/layer.so"'
publish 0.5.3
run updates --auto --force --quiet >/dev/null
check "«Aplicar solas» installs a newer one" 'grep -q "new layer 0.5.3" "$N/layer.so"'
# (3.0.2) left waiting by the viewer (here a process mapping the layer): `spatialhub game` installs it before the game, offline
publish 0.5.4
python3 -c 'import mmap,sys,time; f=open(sys.argv[1],"rb"); m=mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ); time.sleep(20)' "$N/layer.so" &
holder=$!; sleep 0.5
run updates --auto --force --quiet >/dev/null
check "in use by the viewer: «Aplicar solas» waits" 'grep -q "new layer 0.5.3" "$N/layer.so" && grep -q "^status = deferred" "$T/state/spatialhub/plugins/neural/update.conf"'
kill $holder; wait $holder 2>/dev/null
out=$(env -i PATH="$T/bin:/usr/bin:/bin" HOME="$T/home" XDG_CONFIG_HOME="$T/config" XDG_DATA_HOME="$T/data" XDG_STATE_HOME="$T/state" \
  XDG_CACHE_HOME="$T/cache" SPATIALHUB_PLUGIN_RELEASES="file://$T/nowhere" ODYSSEYVK_IDIOMA=es SPATIALHUB_PLUGIN_PATH="$T/extra" \
  "$BIN" game true 2>&1)
check "a game starting installs the waiting update first, without GitHub" 'grep -q "new layer 0.5.4" "$N/layer.so" && echo "$out" | grep -q "neural updated from 0.5.3 to 0.5.4 before the game"'
out=$(run update effects 2>&1); rc=$?
check "update of a plugin SpatialHub does not install says so" '[ $rc -eq 1 ] && echo "$out" | grep -q "not installed by SpatialHub"'
[ $fail -eq 0 ] && echo "plugin cli: all passed"
exit $fail
