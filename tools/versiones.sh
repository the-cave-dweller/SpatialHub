#!/bin/sh
# SpatialHub rollback. The command names, snapshot metadata and storage path
# are also read by earlier releases.
set -eu

usage() {
  echo "Usage: versiones.sh guardar PREFIX VERSION si|no | lista PREFIX | volver PREFIX SNAPSHOT" >&2
  exit 2
}
[ $# -ge 2 ] || usage
command=$1
prefix=$2
store="$prefix/lib/odysseyvk/anteriores"
legacy_names='odysseyvk odysseyvk-panel odysseyvk-ajustes'
current_names='spatialhub spatialhub-panel spatialhub-workshop'

snapshots() {
  for dir in "$store"/*/; do
    [ ! -f "${dir}info" ] || basename "$dir"
  done | LC_ALL=C sort -r
}

copy_file() {
  cp -P --preserve=all -- "$1" "$2" || cp -pP -- "$1" "$2"
}

# Serialize saves, pruning and restores, including simultaneous update requests.
lock_store() {
  exec 9<"$store"
  flock -x 9
}

case "$command" in
  guardar)
    [ $# -eq 4 ] || usage
    version=$3
    worked=$4
    case "$worked" in si|no) ;; *) usage ;; esac
    [ -f "$prefix/bin/spatialhub" ] || [ -f "$prefix/bin/odysseyvk" ] || { echo "No installed version to save"; exit 0; }
    mkdir -p "$store"
    lock_store
    stage=$(mktemp -d "$store/.saving.XXXXXX")
    trap 'rm -rf -- "$stage"' EXIT
    mkdir "$stage/bin"
    # Installs since 2.6.29 ship the English commands and at most the hidden `odysseyvk` link; earlier ones also the
    # legacy aliases, which are saved when present.
    names=$legacy_names
    if [ "$(readlink "$prefix/bin/odysseyvk" || true)" = spatialhub ] || { [ ! -e "$prefix/bin/odysseyvk" ] && [ ! -L "$prefix/bin/odysseyvk" ]; }; then
      names="$names $current_names"
      for name in $current_names; do
        [ -f "$prefix/bin/$name" ] || { echo "Incomplete installation: $name" >&2; exit 1; }
      done
    fi
    for name in $names; do
      [ ! -f "$prefix/bin/$name" ] || copy_file "$prefix/bin/$name" "$stage/bin/$name"
    done
    for layer in "$prefix"/lib/odysseyvk/*.so; do
      [ -f "$layer" ] || continue
      mkdir -p "$stage/lib/odysseyvk"
      cp -L --preserve=all -- "$layer" "$stage/lib/odysseyvk/"
    done
    for snapshot in $(snapshots); do
      # The same viewer can ship with a different panel, workshop or layer.
      if diff -qr --no-dereference --exclude=info "$stage" "$store/$snapshot" >/dev/null; then
        if [ "$worked" = si ]; then
          sed -i 's/^funcionaba=.*/funcionaba=si/' "$store/$snapshot/info"
        fi
        echo "Already saved ($snapshot)"
        exit 0
      fi
    done
    snapshot="$(date +%Y%m%d-%H%M%S-%N)-$(printf '%s' "$version" | tr -c 'A-Za-z0-9._-' '_')"
    printf 'version=%s\nfecha=%s\nfuncionaba=%s\n' "$version" "$(date '+%Y-%m-%d %H:%M')" "$worked" > "$stage/info"
    # The unprivileged panel lists these root-owned snapshots.
    chmod 755 "$stage"
    mv -T -- "$stage" "$store/$snapshot"
    snapshots | tail -n +3 | while IFS= read -r expired; do rm -rf -- "$store/$expired"; done
    echo "Saved $version in $store/$snapshot"
    ;;
  lista)
    snapshots | while IFS= read -r snapshot; do
      info="$store/$snapshot/info"
      printf '%s|%s|%s|%s\n' "$snapshot" "$(sed -n 's/^version=//p' "$info")" \
        "$(sed -n 's/^fecha=//p' "$info")" "$(sed -n 's/^funcionaba=//p' "$info")"
    done
    ;;
  volver)
    [ $# -eq 3 ] || usage
    snapshot=$3
    case "$snapshot" in */*|""|.*) usage ;; esac
    lock_store
    source="$store/$snapshot"
    [ -f "$source/info" ] && { [ -f "$source/bin/spatialhub" ] || [ -f "$source/bin/odysseyvk" ]; } || { echo "Missing snapshot: $snapshot" >&2; exit 1; }

    # Prepare every file before changing the live installation. Rename within
    # each destination filesystem so even running executables can be replaced.
    bin=$(mktemp -d "$prefix/bin/.restoring.XXXXXX")
    trap 'rm -rf -- "$bin"' EXIT
    libs=$(mktemp -d "$prefix/lib/odysseyvk/.restoring.XXXXXX")
    trap 'rm -rf -- "$bin" "$libs"' EXIT
    for name in $legacy_names $current_names; do
      [ ! -f "$source/bin/$name" ] || copy_file "$source/bin/$name" "$bin/$name"
    done
    if [ ! -f "$bin/spatialhub" ]; then
      # Older viewers recognize their own executable by name. Keep their
      # original binaries and supply the canonical commands for today's unit
      # and desktop entries. Older snapshots can omit either optional binary.
      cat > "$bin/spatialhub" <<'WRAPPER'
#!/bin/sh
# Steam launch options may have been saved by a newer SpatialHub.
if [ "${1-}" = game ]; then
  shift
  set -- juego "$@"
fi
exec "$(dirname "$0")/odysseyvk" "$@"
WRAPPER
      if [ -f "$bin/odysseyvk-panel" ]; then
        panel='exec "$(dirname "$0")/odysseyvk-panel" "$@"'
      else
        panel='exec "$(dirname "$0")/odysseyvk" ajustes "$@"'
      fi
      printf '%s\n' '#!/bin/sh' "$panel" > "$bin/spatialhub-panel"
      if [ -f "$bin/odysseyvk-ajustes" ]; then
        workshop='exec "$(dirname "$0")/odysseyvk-ajustes" "$@"'
      else
        workshop="echo 'SpatialHub Workshop requires the optional Qt 6 build.' >&2; exit 1"
      fi
      printf '%s\n' '#!/bin/sh' "$workshop" > "$bin/spatialhub-workshop"
      chmod 755 "$bin"/spatialhub*
    fi
    for layer in "$source"/lib/odysseyvk/*.so; do
      [ ! -f "$layer" ] || copy_file "$layer" "$libs/"
    done
    # A snapshot made before the optional multilib layer must not inherit it.
    if [ ! -f "$libs/VkLayer_odysseyvk_capa32.so" ]; then
      rm -f -- "$prefix/lib/odysseyvk/VkLayer_odysseyvk_capa32.so"
    fi
    for layer in "$libs"/*.so; do
      [ ! -f "$layer" ] || mv -fT -- "$layer" "$prefix/lib/odysseyvk/${layer##*/}"
    done
    for name in $current_names $legacy_names; do
      if [ -e "$bin/$name" ] || [ -L "$bin/$name" ]; then
        mv -fT -- "$bin/$name" "$prefix/bin/$name"
      else
        rm -f -- "$prefix/bin/$name"
      fi
    done
    echo "Restored $(sed -n 's/^version=//p' "$source/info")"
    ;;
  *) usage ;;
esac
