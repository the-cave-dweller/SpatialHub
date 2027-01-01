#!/usr/bin/env bash
# Run as the desktop user after unpacking a verified package. The user service
# and the menu must resolve to the same installation even with an old PATH.
set -euo pipefail
fail() { echo "[desktop] $*" >&2; exit 1; }
mode=${1:-}
prefix=$(cd "$(dirname "$0")/../.." && pwd -P)
templates="$prefix/share/odysseyvk/launchers"
bin="$prefix/bin"
names=(spatialhub.desktop odysseyvk.desktop odysseyvk-play.desktop)
case "$mode" in
  --stage-native|--verify-package) destination="$prefix/share/applications"; bin=/usr/bin ;;
  --prepare|--verify|--running|--restore) (( EUID != 0 )) || fail 'Use the desktop account.' ;;
  *) fail 'Expected --stage-native, --verify-package, --prepare, --verify, --running or --restore.' ;;
esac

# TryExec is a filename, while Exec is a command. Keep the command arguments
# (especially --games, --console and the file placeholder) exactly as shipped.
render() {
  [[ "$bin" =~ ^[/A-Za-z0-9_.+\ -]+$ ]] || fail "Unsupported install path: $bin"
  sed -E -e "s@^Exec=(spatialhub(-panel|-workshop)?)( |$)@Exec=\"$bin/\\1\"\\3@" \
         -e "s@^TryExec=(spatialhub(-panel)?)\$@TryExec=$bin/\\1@" "$templates/$1"
}
if [[ "$mode" != --restore ]]; then
  for exe in spatialhub spatialhub-panel; do
    [[ -x "$prefix/bin/$exe" ]] || fail "Missing executable: $exe"
  done
  (cd "$prefix/bin" && sha256sum --check --quiet "$prefix/lib/odysseyvk/desktop.sha256") ||
    fail 'The panel and runtime do not match the installed build.'
fi
# Check the final payload after the package manager's build steps, without
# installing it or consulting another user's desktop search path.
if [[ "$mode" == --verify-package ]]; then
  for name in "${names[@]}"; do
    cmp -s "$destination/$name" <(render "$name") || fail "Invalid packaged launcher: $name"
  done
  exit 0
fi
if [[ "$mode" == --stage-native ]]; then
  mkdir -p "$destination"
  for name in "${names[@]}"; do render "$name" > "$destination/$name"; done
  exit 0
fi

apps="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
cfg="${XDG_CONFIG_HOME:-$HOME/.config}"
state="${XDG_STATE_HOME:-$HOME/.local/state}/odysseyvk"
save="$state/desktop-before-4"
native=false
if [[ -f "$prefix/share/odysseyvk/native-package" ]]; then native=true; fi

# A user copy wins over the package. Check each effective file instead of
# resolving a shell command in the updater's environment.
lookup() {
  local directory
  local -a search
  IFS=: read -ra search <<< "${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"
  for directory in "${apps%/applications}" "${search[@]}"; do
    if [[ -e "$directory/applications/$1" || -L "$directory/applications/$1" ]]; then
      printf '%s\n' "$directory/applications/$1"
      return 0
    fi
  done
  return 1
}
check_entry() {
  local file
  file=$(lookup "$1") || return 1
  [[ -f "$file" && ! -L "$file" ]] && cmp -s "$file" <(render "$1")
}
refresh() {
  if command -v update-desktop-database >/dev/null; then update-desktop-database "$apps" || return 1; fi
  if command -v kbuildsycoca6 >/dev/null && [[ -n ${DBUS_SESSION_BUS_ADDRESS:-} ]]; then kbuildsycoca6 || return 1; fi
}
# Preview builds use the same desktop IDs as an installation. Compare each
# line with the shipped template, allowing only the product label and the
# binary directory to vary. Never run an executable found in a shortcut.
preview_bins=()
matches_preview() {
  awk -v dir="${3:+$3/}" '
    NR == FNR { stock[NR] = $0; count = NR; next }
    $0 == stock[FNR] { next }
    stock[FNR] ~ /^Name(\[es_MX\])?=SpatialHub$/ {
      if ($0 ~ /^Name(\[es_MX\])?=(SpatialHub|ShaderHub|OdysseyVK)([ ._-].*)?$/ &&
          index($0, substr(stock[FNR], 1, index(stock[FNR], "="))) == 1) next
    }
    stock[FNR] ~ /^TryExec=/ {
      if ($0 == "TryExec=" dir substr(stock[FNR], 9)) next
    }
    stock[FNR] ~ /^Exec=/ {
      cmd = substr(stock[FNR], 6)
      sub(/ .*/, "", cmd)
      args = substr(stock[FNR], 6 + length(cmd))
      if ($0 == "Exec=\"" dir cmd "\"" args ||
          (dir !~ /[[:space:]]/ && $0 == "Exec=" dir cmd args)) next
    }
    { bad = 1; exit }
    END { exit (bad || FNR != count) }
  ' "$1" "$2"
}
generated_preview() {
  local name=$1 path=$2 directory template="$templates/$1"
  directory=$(sed -nE 's@^TryExec=(/.*)/spatialhub(-panel)?$@\1@p' "$path")
  if [[ -z "$directory" ]]; then
    directory=$(sed -nE 's@^Exec="?(/.*)/spatialhub(-panel)?"?( play %f)?$@\1@p' "$path" | sed -n '1p')
  fi
  [[ "$directory" != *$'\n'* && "$directory" != */../* &&
     "$directory" != *'"'* && "$directory" != *'\'* ]] || return 1
  if ! matches_preview "$template" "$path" "$directory"; then
    # Earlier versions predate the Console and Desktop actions.
    [[ "$name" == spatialhub.desktop ]] || return 1
    matches_preview <(sed -e 's/^Actions=console;desktop;/Actions=/' \
      -e '/^\[Desktop Action console\]/,$d' "$template" | sed '${/^$/d;}') "$path" "$directory" || return 1
  fi
  if [[ -n "$directory" ]]; then preview_bins+=("$directory"); fi
}

units="$cfg/systemd/user"
wants="$units/graphical-session.target.wants"
preview=spatialhub-integrado.service
saved_link="$save/preview-autostart.link"
reload_units() {
  if [[ -n ${DBUS_SESSION_BUS_ADDRESS:-} ]] && command -v systemctl >/dev/null; then
    systemctl --user daemon-reload || fail 'Could not reload the desktop service definitions.'
  fi
}
# The generated preview conflicts with the installed service at login. Keep
# its unit and binaries available, removing only its duplicate enablement.
retire_preview() {
  local target preview_bin directory
  [[ ${#preview_bins[@]} -gt 0 && -L "$wants/$preview" ]] || return 0
  target=$(readlink "$wants/$preview")
  preview_bin=
  for directory in "${preview_bins[@]}"; do
    if [[ "$target" == "${directory%/bin}/share/systemd/user/$preview" ]]; then preview_bin=$directory; fi
  done
  [[ -n "$preview_bin" && -L "$units/$preview" &&
     "$(readlink "$units/$preview")" == "$target" && -f "$target" && ! -L "$target" &&
     "$(grep '^ExecStart=' "$target")" == "ExecStart=\"$preview_bin/spatialhub\" serve" &&
     -L "$wants/odysseyvk-serve.service" && "$wants/odysseyvk-serve.service" -ef "$unit" ]] &&
    grep -Eq '^Conflicts=([^ ]+ )*odysseyvk-serve\.service( |$)' "$target" ||
    fail "Conflicting preview service needs review: $wants/$preview"
  [[ ! -e "$saved_link" && ! -L "$saved_link" ]] || fail 'A preview link was already saved.'
  mv -T -- "$wants/$preview" "$saved_link"
  reload_units
}

if [[ "$mode" == --restore ]]; then
  [[ -d "$save" ]] || fail 'No saved desktop entries.'
  for name in "${names[@]}"; do
    [[ -f "$save/$name.installed" ]] || continue
    cmp -s "$apps/$name" "$save/$name.installed" || fail "Edited since migration: $name"
  done
  if [[ -L "$saved_link" ]]; then
    [[ ! -e "$wants/$preview" && ! -L "$wants/$preview" && -L "$units/$preview" &&
       "$(readlink "$units/$preview")" == "$(readlink "$saved_link")" ]] ||
      fail 'Preview service changed since migration.'
    mv -T -- "$saved_link" "$wants/$preview"
    reload_units
  fi
  for name in "${names[@]}"; do
    [[ -f "$save/$name.installed" ]] || continue
    if [[ -f "$save/$name" ]]; then
      tmp=$(mktemp "$apps/.spatialhub-XXXXXX")
      cp -p "$save/$name" "$tmp"
      mv -fT "$tmp" "$apps/$name"
    elif [[ -f "$save/$name.absent" ]]; then
      rm -- "$apps/$name"
    fi
    rm -- "$save/$name.installed"
  done
  rm -f -- "$state/home-v1.pending"
  refresh
  exit 0
fi

unit="$cfg/systemd/user/odysseyvk-serve.service"
if [[ -e "$unit" ]]; then
  [[ "$(grep '^ExecStart=' "$unit")" == "ExecStart=$bin/spatialhub serve" ]] ||
    fail "A user service points to another installation: $unit"
fi
autostart="$cfg/autostart/odysseyvk-serve.desktop"
if [[ -e "$autostart" ]] && ! grep -qx 'Hidden=true' "$autostart"; then
  grep -Fxq "Exec=\"$bin/spatialhub\" service run" "$autostart" ||
    fail "A session autostart entry points to another installation: $autostart"
fi

if [[ "$mode" == --prepare ]]; then
  mkdir -p "$apps" "$state"
  mkdir -m 700 -p "$save"
  exec 8<"$save"
  flock -n 8 || fail 'Another desktop migration is running.'
  todo=()
  for name in "${names[@]}"; do
    if check_entry "$name"; then continue; fi
    path="$apps/$name"
    [[ ! -L "$path" ]] || fail "Linked launcher needs review: $path"
    if [[ -e "$path" ]]; then
      [[ -f "$path" && -O "$path" ]] || fail "Unexpected launcher: $path"
      # Never overwrite a wrapper, custom command, or deliberately hidden app.
      if grep -Eq '^(Hidden|DBusActivatable)=true' "$path" ||
         ! grep -Eq '^Name=SpatialHub( Neo| · ShaderHub)?$' "$path" ||
         grep -E '^(TryExec|Exec)=' "$path" | grep -Ev '^((TryExec|Exec)="?(/usr/(local/)?bin/)?(spatialhub|odysseyvk)(-panel|-workshop|-ajustes)?"?( --(games|juegos|desktop|console)| play %[fF])?)$' >/dev/null; then
        if ! generated_preview "$name" "$path" && ! cmp -s "$path" "$save/$name.installed"; then
          fail "Custom launcher needs review: $path"
        fi
      fi
    elif "$native" && [[ "$(lookup "$name" || :)" == "$prefix/share/applications/$name" ]]; then
      fail "Unexpected packaged launcher: $name"
    fi
    todo+=("$name")
  done
  retire_preview
  for name in "${todo[@]}"; do
    path="$apps/$name"
    if [[ ! -e "$save/$name" && ! -e "$save/$name.absent" ]]; then
      if [[ -e "$path" ]]; then cp -p -- "$path" "$save/$name"; else : > "$save/$name.absent"; fi
    fi
    tmp=$(mktemp "$apps/.spatialhub-XXXXXX")
    render "$name" > "$tmp"
    chmod 644 "$tmp"
    cp -- "$tmp" "$save/$name.installed"
    mv -fT -- "$tmp" "$path"
  done
  if (( ${#todo[@]} )); then refresh || fail 'Could not refresh the desktop cache.'; fi
fi

for name in "${names[@]}"; do
  check_entry "$name" || fail "The effective launcher does not belong to this build: $name"
done
# An already open panel can absorb the next click on the icon. Never
# terminate it here. An updater may have been started from that very panel.
if [[ "$mode" != --prepare && -s "$state/panel.pid" ]]; then
  read -r pid < "$state/panel.pid" || :
  if [[ "$pid" =~ ^[1-9][0-9]*$ && -d /proc/$pid &&
        ! /proc/$pid/exe -ef "$bin/spatialhub-panel" && ! /proc/$pid/exe -ef "$bin/spatialhub" ]]; then
    fail 'An old panel is still open. Close it and reopen SpatialHub before verifying.'
  fi
fi
if [[ "$mode" == --running ]]; then
  pid=$(systemctl --user show -p MainPID --value odysseyvk-serve.service 2>/dev/null || :)
  if [[ ! "$pid" =~ ^[1-9][0-9]*$ && -f "$state/service.lock" ]]; then
    pid=$(cat "$state/service.lock")
  fi
  [[ "$pid" =~ ^[1-9][0-9]*$ && /proc/$pid/exe -ef "$bin/spatialhub" ]] ||
    fail 'The active service is not the installed runtime.'
  if [[ -f "$state/hub" ]]; then
    viewer=$(sed -n 's/^runtime_viewer_pid = \([1-9][0-9]*\)$/\1/p' "$state/hub")
    if [[ -n "$viewer" && -d /proc/$viewer && ! /proc/$viewer/exe -ef "$bin/spatialhub" ]]; then
      fail 'The active viewer belongs to another installation.'
    fi
  fi
fi
if [[ "$mode" == --prepare && ! -e "$state/home-v1.seen" && ! -e "$state/home-v1.pending" ]]; then
  pin="$HOME/.config/spatialhub/panel-pestana"
  [[ -f "$pin" ]] || pin="$HOME/.config/odysseyvk/panel-pestana"
  [[ -f "$pin" ]] || pin="$state/panel-pestana"
  if [[ -f "$pin" ]] && grep -qx '1' "$pin"; then
    touch "$state/home-v1.pending"
  else
    touch "$state/home-v1.seen"
  fi
fi
echo "[desktop] Verified $bin/spatialhub-panel ($mode)"
