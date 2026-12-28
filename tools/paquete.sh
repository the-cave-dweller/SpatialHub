#!/usr/bin/env bash
# paquete.sh — (2.0) the prebuilt package of SpatialHub for this distribution, which `spatialhub update` downloads instead of building.
#
# Rodolfo: «analiza si conviene preparar un paquete precompilado ... y que lo use el updater para bajar de github, que solo use compilado si
# no halla el paquete», «uno por push», and then «siempre que haga push se va a construir?, en ese caso que el updater busque el archivo
# por distro, y si no hay ya haga el build en la pc del usuario», «si se pueden hacer siempre ahí mejor». So they are made on GitHub, on
# every push to main, one per distribution in its own container (.github/workflows/distros.yml), and uploaded to the «paquetes»
# pre-release. CUDA is not needed to build: ONNX Runtime loads its CUDA part when the program runs, from the user's own package.
#
# What it packs, from a build that is already done (--build-dir) or from a commit built here in a folder of its own:
#   raiz/      what `cmake --install` puts, from / (bin, lib, share under the prefix, and the udev rule)
#   capa/      the Vulkan layer's manifests, which install.sh puts per user
#   prefix     where it goes (/usr/local)
#   manifest   version, commit, distribution, machine, date; the libraries each program needs (the updater checks them) and the
#              distribution's package each one comes from (the updater installs the missing ones, «que instalen solos las dependencias»);
#              (3.6.28) and the library the main program opens at run time (`opens`), brought the same way but never asked of the loader
# as spatialhub-VERSION-COMMIT12-DISTRO-MACHINE.tar.zst with its .sha256 (DISTRO: tools/distro-tag.sh).
#
#   tools/paquete.sh --build-dir DIR [--commit C] [--out DIR]    (GitHub: pack what was just built)
#   tools/paquete.sh [COMMIT] [--out DIR]                       (here: git archive of the commit, built at the lowest priority)
set -euo pipefail
# The packaged files will be installed by root and used by regular users.
umask 022
here=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
commit="" out="$PWD/paquetes" build_dir=""
while (($#)); do
  case "$1" in
    --build-dir) build_dir=$(cd "$2" && pwd); shift 2 ;;
    --out | --local) out=$2; shift 2 ;;
    --commit) commit=$2; shift 2 ;;
    *) commit=$1; shift ;;
  esac
done
commit=$(git -C "$here" rev-parse "${commit:-HEAD}^{commit}")
short=${commit:0:12}
version=$(git -C "$here" show "$commit:VERSION" | tr -d '[:space:]')
machine=$(uname -m)
distro=$(sh "$here/tools/distro-tag.sh")
name="spatialhub-$version-$short-$distro-$machine.tar.zst"

work=$(mktemp -d "${TMPDIR:-/tmp}/spatialhub-paquete.XXXXXX")
trap 'rm -rf "$work"' EXIT
trap 'echo "[paquete] stopped at line $LINENO" >&2' ERR
mkdir -p "$work/pkg/capa"
if [ -z "$build_dir" ]; then
  mkdir -p "$work/src"
  git -C "$here" archive "$commit" | tar -x -C "$work/src"
  echo "[paquete] building $version ($short) for $distro $machine…"
  cmake -S "$work/src" -B "$work/build" -DCMAKE_BUILD_TYPE=Release > "$work/build.log" 2>&1
  jobs=$(($(nproc) / 2)); ((jobs > 0)) || jobs=1
  if ! nice -n 19 ionice -c3 cmake --build "$work/build" -j"$jobs" >> "$work/build.log" 2>&1; then
    tail -n 30 "$work/build.log" >&2
    exit 1
  fi
  build_dir="$work/build"
fi
DESTDIR="$work/pkg/raiz" cmake --install "$build_dir" > /dev/null
cp "$build_dir/capa/instalada/"*.json "$work/pkg/capa/"
prefix=$(sed -n 's/^CMAKE_INSTALL_PREFIX:[^=]*=//p' "$build_dir/CMakeCache.txt")
printf '%s\n' "${prefix:-/usr/local}" > "$work/pkg/prefix"
# the distribution's package a file belongs to, by its own manager
owner() {
  local real
  real=$(readlink -f "$1")   # the file itself: with /usr merged (Debian 13, Ubuntu) dpkg knows /usr/lib/..., not /lib/...
  if command -v pacman > /dev/null; then pacman -Qqo "$real" 2>/dev/null
  elif command -v dpkg > /dev/null; then { dpkg -S "$real" 2>/dev/null || dpkg -S "/usr$real" 2>/dev/null; } | head -n 1 | cut -d: -f1
  elif command -v rpm > /dev/null; then rpm -qf --qf '%{NAME}\n' "$real" 2>/dev/null | head -n 1
  fi
}
{
  echo "version $version"
  echo "commit $commit"
  echo "distro $distro"
  echo "machine $machine"
  echo "built $(date -u +%Y-%m-%dT%H:%M:%SZ)"
  echo "glibc $(ldd --version | awk 'NR==1{print $NF}')"
  # the libraries of each program, as the loader asks for them
  (cd "$work/pkg/raiz" && find . -type f -perm -u+x -o -type f -name '*.so') | sort | while read -r f; do
    needs=$(readelf -d "$work/pkg/raiz/$f" 2>/dev/null | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p' | tr '\n' ' ') || needs=""   # (not an ELF)
    if [ -n "$needs" ]; then echo "needs ${f#.} $needs"; fi   # (a script asks for none: `[ ] &&` would end the script under set -e)
  done
  # and the package each library comes from here
  (cd "$work/pkg/raiz" && find . -type f) | while read -r f; do readelf -d "$work/pkg/raiz/$f" 2>/dev/null | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p' || true; done | sort -u |
    while read -r lib; do
      path=$(ldconfig -p | awk -v l="$lib" '$1 == l {print $NF; exit}') || true   # (awk stops early: ldconfig's broken pipe is not a failure)
      pkg=""
      if [ -n "$path" ]; then pkg=$(owner "$path" || true); fi
      if [ -n "$pkg" ]; then echo "from $lib $pkg"; fi
    done
  # (3.6.28) and what the main program opens at run time instead of linking (src/ort_runtime.h): ONNX Runtime, when the
  # 2D-to-3D converter was built. The loader does not ask for it, so it is not among the `needs`: `opens` says it apart, with its
  # package, so that the updater and the native packages still bring it and the program still starts without it.
  main_program=$(find "$work/pkg/raiz" -type f -path '*/bin/spatialhub' | head -n 1)
  if [ -n "$main_program" ] && grep -q OrtGetApiBase "$main_program"; then
    ort=$(ldconfig -p | awk '$1 ~ /^libonnxruntime\.so\.[0-9.]+$/ {print $1, $NF; exit}') || true
    if [ -n "$ort" ]; then
      echo "opens ${main_program#"$work/pkg/raiz"} ${ort%% *}"
      pkg=$(owner "${ort#* }" || true)
      if [ -n "$pkg" ]; then echo "from ${ort%% *} $pkg"; fi
    fi
  fi
} > "$work/pkg/manifest"
mkdir -p "$out"
tar --zstd -cf "$out/$name" -C "$work/pkg" .
(cd "$out" && sha256sum "$name" > "$name.sha256")
echo "[paquete] $name ($(du -h "$out/$name" | cut -f1)) in $out"
