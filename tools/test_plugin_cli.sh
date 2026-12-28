#!/bin/sh
# test_plugin_cli.sh — `spatialhub plugin` with a throwaway HOME and a fake plugin (plugin.conf only) in SPATIALHUB_PLUGIN_PATH's
# folder and in the user's folder: list, enable, disable, remove. (3.0.2) And plugin updates against a file:// copy of GitHub's API:
# `updates`, «Preguntar», `update`, the notice, in use (deferred), `rollback`, and the waiting one installed when a game starts.
# (3.0.8) «Actualizar» while only the viewer holds it (a stand-in service relaunches it), while a game holds it, and with no service;
# and a tool's distribution package through stand-in pkexec and pacman (repositories behind, password not given, updated, AUR).
# Usage: tools/test_plugin_cli.sh [path/to/spatialhub]
BIN=${1:-build/spatialhub}
T=$(mktemp -d /tmp/plgcli-XXXXXX) || exit 1
trap 'rm -rf "$T"' EXIT
mkdir -p "$T/home" "$T/config" "$T/data" "$T/state" "$T/extra/fakeext" "$T/data/spatialhub/plugins/fakeuser"
printf 'id = fakeext\nabi = 1\nname = Fake External\ncategory = tools\n' > "$T/extra/fakeext/plugin.conf"
printf 'id = fakeuser\nabi = 1\nname = Fake User\ncategory = tools\n' > "$T/data/spatialhub/plugins/fakeuser/plugin.conf"
mkdir -p "$T/bin" "$T/cache"
printf '#!/bin/sh\nprintf "%%s|" "$@" >> "%s/notices"; echo >> "%s/notices"\n' "$T" "$T" > "$T/bin/notify-send"; chmod +x "$T/bin/notify-send"
run() { env -i PATH="$T/bin:/usr/bin:/bin" HOME="$T/home" XDG_CONFIG_HOME="$T/config" XDG_DATA_HOME="$T/data" XDG_STATE_HOME="$T/state" \
  XDG_CACHE_HOME="$T/cache" $STANDINS SPATIALHUB_PLUGIN_RELEASES="file://$T/api" ODYSSEYVK_IDIOMA=es \
  SPATIALHUB_PLUGIN_PATH="$T/extra" ${PCI:+SPATIALHUB_PCI_SYSFS="$PCI"} "$BIN" plugin "$@"; }
fail=0
# (3.0.20) only the stand-ins in $T/bin may be run for an update: the terminal and the AUR helper are named, and the guard refuses
# any real yay, paru, Konsole or pkexec found on PATH (a run of this test once opened the real Konsole with the real yay)
STANDINS="SPATIALHUB_TEST_STANDINS=$T/bin SPATIALHUB_TERMINAL=$T/bin/fake-term SPATIALHUB_AUR_HELPER=$T/bin/yay"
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
# (3.0.12) the neural models and the DLSS recommendation only with an NVIDIA RTX 40 or newer (a fake /sys/bus/pci/devices)
card() { mkdir -p "$T/pci-$1/0000:0$2:00.0"; printf '%s\n' "$3" > "$T/pci-$1/0000:0$2:00.0/vendor"; printf '%s\n' "$4" > "$T/pci-$1/0000:0$2:00.0/device"
  printf '0x030000\n' > "$T/pci-$1/0000:0$2:00.0/class"; }
card amd 3 0x1002 0x744c; card mixed 3 0x1002 0x164e; card mixed 4 0x10de 0x2684
PCI="$T/pci-amd"; check "AMD only: no neural model in essentials" '! run essentials | grep -q "^id neural"'
check "AMD only: the neural plugin needs an RTX 40" 'run list | grep -q "^id neural .*applies no:gpu:rtx40"'
PCI="$T/pci-mixed"; check "a Ryzen iGPU beside an RTX 4090: the official DLSS model first, the Re-Detailer recommended" \
  'run essentials | grep -A4 "^id neural-re-detailer" | grep -q "^recommended yes" && [ "$(run essentials | grep "^id neural" | head -1)" = "id neural-official" ]'
check "and the neural plugin applies" '! run list | grep -q "^id neural .*applies no"'
PCI=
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
  XDG_CACHE_HOME="$T/cache" $STANDINS SPATIALHUB_PLUGIN_RELEASES="file://$T/nowhere" ODYSSEYVK_IDIOMA=es SPATIALHUB_PLUGIN_PATH="$T/extra" \
  "$BIN" game true 2>&1)
check "a game starting installs the waiting update first, without GitHub" 'grep -q "new layer 0.5.4" "$N/layer.so" && echo "$out" | grep -q "neural updated from 0.5.3 to 0.5.4 before the game"'
# ---- (3.0.8) «Actualizar» with the plugin in use: a holder named like the viewer, or like a game
hold() {   # hold NAME: a process called NAME mapping the layer, as the viewer maps viewer.so; its pid in $holder
  python3 -c 'import ctypes,mmap,sys,time; ctypes.CDLL(None).prctl(15, sys.argv[2].encode(), 0, 0, 0); f=open(sys.argv[1],"rb"); m=mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ); time.sleep(60)' "$N/layer.so" "$1" &
  holder=$!; sleep 0.5
}
publish 0.5.5
run updates --force --quiet >/dev/null
hold GameThread
start=$(date +%s); out=$(run update neural); rc=$?
check "held by a game: it waits (exit 3) without asking the service, and says so" '[ $rc -eq 3 ] && [ $(( $(date +%s) - start )) -lt 5 ] && echo "$out" | grep -q "in use by a game: it is installed when the game closes"'
check "held by a game: the state says so" 'grep -q "^in_use_kind = game" "$T/state/spatialhub/plugins/neural/update.conf" && grep -q "^pending = 1" "$T/state/spatialhub/plugins/neural/update.conf" && grep -q "new layer 0.5.4" "$N/layer.so"'
kill $holder; wait $holder 2>/dev/null
hold spatialhub
out=$(run update neural); rc=$?
check "held by the viewer with no service: the request is not taken, it waits" '[ $rc -eq 3 ] && echo "$out" | grep -q "no service took the request" && [ ! -e "$T/state/spatialhub/plugins/relaunch-viewer" ]'
check "held by the viewer: the state says so" 'grep -q "^in_use_kind = viewer" "$T/state/spatialhub/plugins/neural/update.conf"'
# a stand-in for the service: it takes the request, closes the «viewer», installs what is due (as before spawnViewer: `game true`)
# and starts the «viewer» again
( for i in $(seq 1 100); do
    if [ -e "$T/state/spatialhub/plugins/relaunch-viewer" ]; then
      rm -f "$T/state/spatialhub/plugins/relaunch-viewer"; kill $holder; sleep 0.3
      env -i PATH="$T/bin:/usr/bin:/bin" HOME="$T/home" XDG_CONFIG_HOME="$T/config" XDG_DATA_HOME="$T/data" XDG_STATE_HOME="$T/state"         XDG_CACHE_HOME="$T/cache" $STANDINS SPATIALHUB_PLUGIN_RELEASES="file://$T/nowhere" ODYSSEYVK_IDIOMA=es SPATIALHUB_PLUGIN_PATH="$T/extra"         "$BIN" game true > "$T/service.out" 2>&1
      python3 -c 'import ctypes,mmap,sys,time; ctypes.CDLL(None).prctl(15, b"spatialhub", 0, 0, 0); f=open(sys.argv[1],"rb"); m=mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ); open(sys.argv[2],"w").write(open("/proc/self/maps").read()); time.sleep(3)' "$N/layer.so" "$T/relaunched.maps"
      exit 0
    fi
    sleep 0.1
  done ) &
service=$!
out=$(run update neural); rc=$?
wait $service 2>/dev/null
check "held by the viewer: the service relaunches it and it is installed (exit 0)" '[ $rc -eq 0 ] && echo "$out" | grep -q "the service relaunches the viewer" && echo "$out" | grep -q "neural updated from 0.5.4 to 0.5.5 (the viewer was relaunched)"'
check "the relaunched viewer maps the new version" 'grep -q "new layer 0.5.5" "$N/layer.so" && grep -q "$N/layer.so" "$T/relaunched.maps" && grep -q "^status = applied" "$T/state/spatialhub/plugins/neural/update.conf"'
check "the update notice goes once" 'cat "$T/notices" "$T/state/odysseyvk/aviso" 2>/dev/null | grep -c "Complemento neural actualizado a 0.5.5" | grep -qx 1'
kill $holder 2>/dev/null

# ---- (3.0.8) a tool from a distribution package: gamescope from the repositories, MAKO's mako-render from the AUR
mkdir -p "$T/pkg" "$T/config/vulkan/implicit_layer.d" "$T/api/ValveSoftware/gamescope" "$T/api/eugeniosegala/MAKO"
echo 3.17.0 > "$T/pkg/gamescope"; echo 3.17.0 > "$T/pkg/repo"; echo 5.0.0 > "$T/pkg/mako"
printf '{"name": "mako", "layer": {"enable_environment": {"ENABLE_MAKO": "1"}}}\n' > "$T/config/vulkan/implicit_layer.d/mako.json"
printf '#!/bin/sh\necho "gamescope version $(cat %s/pkg/gamescope) (gcc)"\n' "$T" > "$T/bin/gamescope"
cat > "$T/bin/pacman" <<EOF2
#!/bin/sh
case "\$1" in
  -Qo) case "\$3" in *mako*) echo "\$3 is owned by mako-render \$(cat $T/pkg/mako)-1";; *) echo "\$3 is owned by gamescope \$(cat $T/pkg/gamescope)-1";; esac ;;
  -Si) [ "\$3" = gamescope ] || exit 1; echo "Repository      : extra"; echo "Version         : \$(cat $T/pkg/repo)-1" ;;
  -Qq) [ "\$3" = mako-render ] ;;
  -S) echo "pacman \$*" >> $T/pkg/calls; cp $T/pkg/repo $T/pkg/gamescope ;;
  *) exit 1 ;;
esac
EOF2
printf '#!/bin/sh\n[ -e %s/pkg/cancel ] && exit 126\necho "pkexec $*" >> %s/pkg/calls\nexec "$@"\n' "$T" "$T" > "$T/bin/pkexec"
chmod +x "$T/bin/gamescope" "$T/bin/pacman" "$T/bin/pkexec"
echo '[{"name": "3.17.1"}]' > "$T/api/ValveSoftware/gamescope/tags"; echo '[]' > "$T/api/ValveSoftware/gamescope/releases"
echo '[{"tag_name": "render-v5.5.0"}, {"tag_name": "plugin-v9.0.0"}]' > "$T/api/eugeniosegala/MAKO/releases"
runp() { env -i PATH="$T/bin:/usr/bin:/bin" HOME="$T/home" XDG_CONFIG_HOME="$T/config" XDG_DATA_HOME="$T/data" XDG_STATE_HOME="$T/state" \
  XDG_CACHE_HOME="$T/cache" $STANDINS XDG_CONFIG_DIRS="$T/etc" XDG_DATA_DIRS="$T/share" SPATIALHUB_PLUGIN_RELEASES="file://$T/api" ODYSSEYVK_IDIOMA=es \
  ODYSSEYVK_DISTRO=arch SPATIALHUB_PLUGIN_PATH="$T/extra" SPATIALHUB_TERMINAL=fake-term "$BIN" plugin "$@"; }
G="$T/state/spatialhub/plugins/gamescope/update.conf"
out=$(runp updates --force)
check "gamescope: newer, from the repositories, which still have 3.17.0" 'echo "$out" | grep -q "^id gamescope .*installed 3.17.0 latest 3.17.1 status newer via package:gamescope" && grep -q "^pkg_source = repo" "$G" && grep -q "^repo_version = 3.17.0" "$G"'
check "MAKO: newer, from outside the repositories" 'echo "$out" | grep -q "^id mako .*installed 5.0.0 latest 5.5.0 status newer via package:mako-render" && grep -q "^pkg_source = foreign" "$T/state/spatialhub/plugins/mako/update.conf"'
# (3.0.20) «esas que no se autoapliquen, que solo avisen»: «Aplicar solas» runs nothing for a tool
runp updates --auto --force --quiet >/dev/null
check "«Aplicar solas» never runs a tool's package manager" '[ ! -e "$T/pkg/calls" ] && grep -q 3.17.0 "$T/pkg/gamescope"'
out=$(runp update gamescope); rc=$?
check "the repositories do not have it yet: nothing run (exit 5)" '[ $rc -eq 5 ] && [ ! -e "$T/pkg/calls" ] && grep -q "^result = repo-behind" "$G"'
echo 3.17.1 > "$T/pkg/repo"; touch "$T/pkg/cancel"
out=$(runp update gamescope); rc=$?
check "the password not given: exit 7, nothing changed" '[ $rc -eq 7 ] && grep -q "^result = cancelled" "$G" && grep -q 3.17.0 "$T/pkg/gamescope"'
rm -f "$T/pkg/cancel"
out=$(runp update gamescope); rc=$?
check "through pkexec: pacman updates it (exit 0)" '[ $rc -eq 0 ] && grep -q "^pkexec pacman -S --needed --noconfirm gamescope" "$T/pkg/calls" && grep -q 3.17.1 "$T/pkg/gamescope"'
check "and the state says it" 'grep -q "^status = applied" "$G" && grep -q "^applied = 3.17.1" "$G" && grep -q "^result = ok" "$G" && echo "$out" | grep -q "gamescope updated from 3.17.0 to 3.17.1"'
# (3.0.20) the guard: no stand-in helper or terminal yet, so nothing real may run (exit 4, no window)
mv "$T/bin/yay" "$T/yay.off" 2>/dev/null
out=$(runp update mako 2>&1); rc=$?
check "without stand-ins nothing is run: no helper, no terminal (exit 4)" '[ $rc -eq 4 ] && [ ! -e "$T/state/spatialhub/plugins/mako/terminal/run.sh" ]'
# (3.0.20) with yay: a terminal window (a stand-in that detaches at once, as Konsole may) runs `yay -S mako-render`, asked nothing
printf '#!/bin/sh\n[ "$1" = -e ] && shift\n("$@" </dev/null >/dev/null 2>&1 &)\n' > "$T/bin/fake-term"
printf '#!/bin/sh\necho "yay $*" >> %s/pkg/calls\n[ -e %s/pkg/yay-fails ] && exit 1\necho 5.5.0 > %s/pkg/mako\n' "$T" "$T" "$T" > "$T/bin/yay"
chmod +x "$T/bin/yay" "$T/bin/fake-term"
touch "$T/pkg/yay-fails"
out=$(runp update mako 2>&1); rc=$?
check "MAKO from the AUR: the helper stopped in the terminal (exit 7)" '[ $rc -eq 7 ] && grep -q "^result = cancelled" "$T/state/spatialhub/plugins/mako/update.conf" && grep -q 5.0.0 "$T/pkg/mako"'
rm -f "$T/pkg/yay-fails"
out=$(runp update mako); rc=$?
check "MAKO from the AUR: yay in a terminal window, the version read back (exit 0)" '[ $rc -eq 0 ] && echo "$out" | grep -q "mako updated from 5.0.0 to 5.5.0 (aur)" && grep -q "^applied = 5.5.0" "$T/state/spatialhub/plugins/mako/update.conf"'
check "the helper is asked nothing for the user, and never through pkexec or sudo" 'grep -qx "yay -S mako-render" "$T/pkg/calls" && ! grep -q "noconfirm.*mako\|pkexec.*mako\|sudo" "$T/pkg/calls"'
check "the terminal's script is the helper's command and waits for Enter" 'grep -q "( $T/bin/yay -S mako-render )" "$T/state/spatialhub/plugins/mako/terminal/run.sh" && grep -q "read -r" "$T/state/spatialhub/plugins/mako/terminal/run.sh"'
# (3.0.34) «al dar Actualizar se dé foco a la terminal de atrás»: the window carries a title the compositor side finds it by; with no
# compositor (or under the tests' guard) the raise is skipped and the update goes on
check "the terminal's window gets a title to be found by and brought to the front" 'grep -q "SpatialHub · actualizar MAKO (MAKO Renderer)" "$T/state/spatialhub/plugins/mako/terminal/run.sh"'
check "under the tests' guard the compositor is never asked, and the update still ends" '! echo "$out" | grep -q "is in front" && echo "$out" | grep -q "mako updated from 5.0.0 to 5.5.0"'
# (3.0.34) «si les vas a decir que no puedes, no lo ofrezcas»: Quitar for a tool only where SpatialHub can do it (stand-ins only)
mkdir -p "$T/home/.local/share/neural-forge/bin"
printf '#!/bin/sh\n' > "$T/home/.local/share/neural-forge/bin/neural-forge"
chmod +x "$T/home/.local/share/neural-forge/bin/neural-forge"
mv "$T/bin/pacman" "$T/pacman.away"   # (the stand-in says every file belongs to gamescope)
out=$(runp remove neural-forge 2>&1); rc=$?
check "a detected tool with no package, Flatpak or uninstaller of its own is not removable (exit 1, no command run)" '[ $rc -eq 1 ] && echo "$out" | grep -q "cannot be removed from here" && [ ! -e "$T/pkg/flatpak-calls" ]'
printf '#!/bin/sh\necho "flatpak $*" >> %s/pkg/flatpak-calls\n[ "$1" = info ] && printf "     Version: 4.5.0\\n"\nexit 0\n' "$T" > "$T/bin/flatpak"
chmod +x "$T/bin/flatpak"
out=$(runp remove neural-forge 2>&1); rc=$?
check "with its Flatpak (a stand-in): flatpak uninstall is what runs" '[ $rc -eq 0 ] && grep -q "flatpak uninstall -y io.github.labj1987.NeuralForge" "$T/pkg/flatpak-calls"'
rm -f "$T/bin/flatpak"
printf '#!/bin/sh\necho own-uninstall >> %s/pkg/flatpak-calls\n' "$T" > "$T/home/.local/share/neural-forge/bin/neural-forge-cli"; chmod +x "$T/home/.local/share/neural-forge/bin/neural-forge-cli"
out=$(runp remove neural-forge 2>&1); rc=$?
check "its own uninstaller is never run by a test: the guard refuses a program that is not a stand-in" '[ $rc -eq 1 ] && ! grep -q own-uninstall "$T/pkg/flatpak-calls" && echo "$out" | grep -q "refused by the tests"'
mv "$T/pacman.away" "$T/bin/pacman"
out=$(runp remove neural-forge 2>&1); rc=$?
check "owned by a package (the stand-in pacman says so): pkexec and the package manager, unattended, are what is asked" 'grep -q "pkexec pacman -R --noconfirm gamescope" "$T/pkg/calls"'
out=$(run update effects 2>&1); rc=$?
check "update of a plugin SpatialHub does not install says so" '[ $rc -eq 1 ] && echo "$out" | grep -q "not installed by SpatialHub"'
[ $fail -eq 0 ] && echo "plugin cli: all passed"
exit $fail
