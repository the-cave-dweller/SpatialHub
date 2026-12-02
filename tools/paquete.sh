#!/usr/bin/env bash
# paquete.sh — (2.0) the prebuilt package of one commit of main, built here and uploaded to GitHub, for `odysseyvk update`.
#
# Rodolfo: «analiza si conviene preparar un paquete precompilado para esta arquitectura en mi máquina para cada versión y que vaya en
# releases y lo use el updater para bajar de github, que solo use compilado si no halla el paquete», then «uno por push» and «si hace
# falta puedes hacerlo en mi pc, y ya irlos subiendo». Built on his machine and not on GitHub's: theirs have neither CachyOS's libraries
# nor CUDA, and a package made there would come without the CUDA converter or would not load here.
#
# What it does: takes the commit as it is in git (git archive: nothing of the working tree), builds it in Release in a folder of its own,
# at the lowest priority so that a 3D session going on does not stutter, installs it into a staging folder (DESTDIR) and packs:
#   raiz/      what `cmake --install` puts, from / (bin, lib, share under the prefix, and the udev rule)
#   capa/      the Vulkan layer's manifests, which install.sh puts per user
#   prefix     where it goes (/usr/local)
#   manifest   version, commit, machine, date, and the libraries each program needs (the updater checks them before using it)
# as spatialhub-VERSION-COMMIT12-MACHINE.tar.zst, with its .sha256, in the «paquetes» pre-release (made the first time). Only the last
# kPackages are kept there. Nothing is uploaded if that commit's package is already there.
#
#   tools/paquete.sh [COMMIT] [--local DIR]     (COMMIT: main's head by default; --local: leave it in DIR, without uploading)
#
# Run it after each push to main.
set -euo pipefail
here=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
repo=the-cave-dweller/SpatialHub
tag=paquetes
keep=10
commit="" local_dir=""
while (($#)); do
  case "$1" in
    --local) local_dir=$2; shift 2 ;;
    *) commit=$1; shift ;;
  esac
done
if [ -z "$commit" ]; then
  remote=$(git -C "$here" remote -v | awk '/SpatialHub|Odyssey3d-linux/ && /fetch/ {print $1; exit}')
  [ -n "$remote" ] && git -C "$here" fetch -q "$remote" main
  commit=$(git -C "$here" rev-parse "${remote:+$remote/}main")
fi
commit=$(git -C "$here" rev-parse "$commit^{commit}")
short=${commit:0:12}
version=$(git -C "$here" show "$commit:VERSION" | tr -d '[:space:]')
machine=$(uname -m)
name="spatialhub-$version-$short-$machine.tar.zst"

if [ -z "$local_dir" ] && gh release view "$tag" -R "$repo" --json assets --jq '.assets[].name' 2>/dev/null | grep -qxF "$name"; then
  echo "[paquete] $name is already uploaded"
  exit 0
fi

work=$(mktemp -d "${TMPDIR:-/tmp}/spatialhub-paquete.XXXXXX")
trap 'rm -rf "$work"' EXIT
trap 'echo "[paquete] stopped at line $LINENO" >&2' ERR
mkdir -p "$work/src" "$work/pkg/capa"
git -C "$here" archive "$commit" | tar -x -C "$work/src"
echo "[paquete] building $version ($short) for $machine…"
cmake -S "$work/src" -B "$work/build" -DCMAKE_BUILD_TYPE=Release > "$work/build.log" 2>&1
jobs=$(( $(nproc) / 2 )); ((jobs > 0)) || jobs=1
if ! nice -n 19 ionice -c3 cmake --build "$work/build" -j"$jobs" >> "$work/build.log" 2>&1; then
  tail -n 30 "$work/build.log" >&2
  exit 1
fi
DESTDIR="$work/pkg/raiz" cmake --install "$work/build" > /dev/null
cp "$work/build/capa/instalada/"*.json "$work/pkg/capa/"
prefix=$(sed -n 's/^CMAKE_INSTALL_PREFIX:INTERNAL=//p' "$work/build/CMakeCache.txt")
printf '%s\n' "${prefix:-/usr/local}" > "$work/pkg/prefix"
{
  echo "version $version"
  echo "commit $commit"
  echo "machine $machine"
  echo "built $(date -u +%Y-%m-%dT%H:%M:%SZ)"
  echo "glibc $(ldd --version | awk 'NR==1{print $NF}')"
  # the libraries of each program, as the loader asks for them
  (cd "$work/pkg/raiz" && find . -type f -perm -u+x -o -type f -name '*.so') | sort | while read -r f; do
    needs=$(readelf -d "$work/pkg/raiz/$f" 2>/dev/null | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p' | tr '\n' ' ') || needs=""   # (not an ELF)
    if [ -n "$needs" ]; then echo "needs ${f#.} $needs"; fi   # (a script asks for none: `[ ] &&` would end the script under set -e)
  done
  # (2.0) and the pacman package each library comes from here: `odysseyvk update` installs the missing ones, in the same password step
  # (Rodolfo: «sí, que lo instale»), and onnxruntime's in the flavour of the user's graphics card
  if command -v pacman > /dev/null; then
    (cd "$work/pkg/raiz" && find . -type f) | while read -r f; do readelf -d "$work/pkg/raiz/$f" 2>/dev/null | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p' || true; done | sort -u |
      while read -r lib; do
        path=$(ldconfig -p | awk -v l="$lib" '$1 == l {print $NF; exit}') || true   # (awk stops early: ldconfig's broken pipe is not a failure)
        pkg=""
        if [ -n "$path" ]; then pkg=$(pacman -Qqo "$path" 2>/dev/null || true); fi
        if [ -n "$pkg" ]; then echo "from $lib $pkg"; fi
      done
  fi
} > "$work/pkg/manifest"
tar --zstd -cf "$work/$name" -C "$work/pkg" .
(cd "$work" && sha256sum "$name" > "$name.sha256")
size=$(du -h "$work/$name" | cut -f1)

if [ -n "$local_dir" ]; then
  mkdir -p "$local_dir"
  cp "$work/$name" "$work/$name.sha256" "$local_dir/"
  echo "[paquete] $name ($size) left in $local_dir"
  exit 0
fi
if ! gh release view "$tag" -R "$repo" > /dev/null 2>&1; then
  gh release create "$tag" -R "$repo" --target main --prerelease --latest=false --title "Prebuilt packages (odysseyvk update)" \
    --notes "Packages built for each push to main, for \`odysseyvk update\`: it uses the one of the commit it is updating to when its libraries are on the computer, and builds from the source otherwise. Arch and CachyOS on x86_64. Nothing to download by hand." > /dev/null
fi
gh release upload "$tag" -R "$repo" "$work/$name" "$work/$name.sha256" --clobber
echo "[paquete] $name ($size) uploaded"
# only the last ones
gh release view "$tag" -R "$repo" --json assets --jq '.assets | sort_by(.createdAt) | reverse | map(.name) | .[]' | grep '\.tar\.zst$' | tail -n +$((keep + 1)) |
  while read -r old; do
    gh release delete-asset "$tag" "$old" -R "$repo" -y > /dev/null 2>&1 || true
    gh release delete-asset "$tag" "$old.sha256" -R "$repo" -y > /dev/null 2>&1 || true
  done
