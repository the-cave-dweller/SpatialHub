#!/usr/bin/env bash
# Build a native package from the payload prepared by paquete.sh on the same distribution.
set -euo pipefail
export LC_ALL=C
umask 022

here=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
archive=${1:?Usage: package-native.sh ARCHIVE OUTPUT_DIRECTORY}
out=${2:?Usage: package-native.sh ARCHIVE OUTPUT_DIRECTORY}
mkdir -p "$out"
out=$(cd "$out" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
payload="$work/payload"
root="$work/root"
mkdir "$payload" "$root"
tar --zstd --extract --file "$archive" --directory "$payload"

manifest="$payload/manifest"
version=$(awk '$1 == "version" {print $2}' "$manifest")
commit=$(awk '$1 == "commit" {print $2}' "$manifest")
distro=$(awk '$1 == "distro" {print $2}' "$manifest")
machine=$(awk '$1 == "machine" {print $2}' "$manifest")
prefix=$(cat "$payload/prefix")
[[ "$version" =~ ^[0-9]+(\.[0-9]+)+$ && "$commit" =~ ^[0-9a-f]{40}$ ]]
[[ "$machine" == "$(uname -m)" && "$distro" == "$(sh "$here/tools/distro-tag.sh")" ]]
[[ "$prefix" == /usr/local || "$prefix" == /usr ]]
name="spatialhub-$version-${commit:0:12}-$distro-$machine"

mv "$payload/raiz$prefix" "$root/usr"
bindir="$root/usr/bin"
# Reject stale build trees that still install a shell wrapper as the runtime.
readelf -h "$bindir/spatialhub" >/dev/null
for command in spatialhub spatialhub-panel spatialhub-workshop; do
  [[ -x "$bindir/$command" ]]
done
# The only legacy name is the hidden transition link for launch options and units written by 2.6.27 and earlier.
[[ "$(readlink "$bindir/odysseyvk")" == spatialhub ]]
[[ ! -e "$bindir/odysseyvk-panel" && ! -L "$bindir/odysseyvk-panel" ]]
[[ ! -e "$bindir/odysseyvk-ajustes" && ! -L "$bindir/odysseyvk-ajustes" ]]
lockscreen="$root/usr/share/odysseyvk/plugins/lock/org.spatialhub.lockscreen"
lockscreen_link="$root/usr/share/plasma/wallpapers/org.spatialhub.lockscreen"
[[ -L "$lockscreen_link" && "$lockscreen_link" -ef "$lockscreen" ]]
for file in metadata.json contents/config/main.xml contents/ui/main.qml contents/ui/LockScene.qml \
            contents/ui/video/Video.qml contents/ui/video/qmldir contents/ui/video/LockAudio.qml; do
  [[ -f "$lockscreen/$file" ]] || { echo "Missing lock screen wallpaper resource: $file" >&2; exit 1; }
done
for scene in bubbles snow stars lights ball; do
  [[ -s "$lockscreen/contents/ui/shaders/$scene.frag.qsb" ]] || { echo "Missing lock screen shader: $scene" >&2; exit 1; }
done
install -Dm644 "$payload/raiz/etc/udev/rules.d/70-odysseyvk.rules" "$root/usr/lib/udev/rules.d/70-odysseyvk.rules"
# CMake stages the notices with the payload. Keep the same set with both packages.
notices="$root/usr/share/doc/spatialhub"
mkdir -p "$root/usr/share/doc"
mv "$root/usr/share/odysseyvk/notices" "$notices"
install -m644 "$notices/LICENSE" "$notices/copyright"
install -m644 "$notices/LICENSES/MIT-origins.txt" "$notices/MIT-origins.txt"
# The private staging prefix becomes /usr. Do not rely on the user's PATH.
bash "$root/usr/lib/odysseyvk/desktop-migration.sh" --stage-native
install -Dm755 "$here/tools/install-native.sh" "$root/usr/lib/odysseyvk/install-native.sh"
install -Dm755 "$here/tools/distro-tag.sh" "$root/usr/lib/odysseyvk/distro-tag.sh"
mkdir -p "$root/usr/share/icons" "$root/usr/lib/systemd/user" "$root/usr/share/vulkan/"{implicit,explicit}_layer.d
cp -R "$here/assets/hicolor" "$root/usr/share/icons/"
sed 's|@BINDIR@|/usr/bin|g' "$here/systemd/odysseyvk-serve.service" > "$root/usr/lib/systemd/user/odysseyvk-serve.service"
# (3.6.28) and the unit that tells the session when the service stops at its start limit (lib/odysseyvk/service-notice.sh)
sed 's|@BINDIR@|/usr/bin|g' "$here/systemd/odysseyvk-serve-notice.service" > "$root/usr/lib/systemd/user/odysseyvk-serve-notice.service"
sed "s|$prefix/lib/odysseyvk/|/usr/lib/odysseyvk/|g" "$payload/capa/VkLayer_odysseyvk_capa.json" \
  > "$root/usr/share/vulkan/implicit_layer.d/VkLayer_odysseyvk_capa.json"
if [ -f "$payload/capa/VkLayer_odysseyvk_capa32.json" ]; then
  sed "s|$prefix/lib/odysseyvk/|/usr/lib/odysseyvk/|g" "$payload/capa/VkLayer_odysseyvk_capa32.json" > "$root/usr/share/vulkan/implicit_layer.d/VkLayer_odysseyvk_capa32.json"
fi
sed "s|$prefix/lib/odysseyvk/|/usr/lib/odysseyvk/|g" "$payload/capa/VkLayer_odysseyvk_contador.json" \
  > "$root/usr/share/vulkan/explicit_layer.d/VkLayer_odysseyvk_contador.json"
install -m644 "$payload/capa/VkLayer_odysseyvk_mako_contado.json" "$root/usr/share/vulkan/explicit_layer.d/"
printf '%s\n' "$distro" > "$root/usr/share/odysseyvk/native-package"

# The workshop (Qt) is its own package: the core must not depend on Qt. Everything else stays in the core.
wroot="$work/workshop-root"
install -d "$wroot/usr/bin"
mv "$bindir/spatialhub-workshop" "$wroot/usr/bin/"
mkdir -p "$wroot/usr/share/doc"
cp -R "$notices" "$wroot/usr/share/doc/spatialhub-workshop"
[[ ! -e "$bindir/spatialhub-workshop" ]]

# Reject an older payload staged with private permissions before archiving it as root-owned.
for tree in "$root" "$wroot"; do
  restricted=$(find "$tree/usr" \( -type d ! -perm -0555 -o -type f ! -perm -0444 -o -type f -perm /0111 ! -perm -0555 \) -print -quit)
  if [[ -n "$restricted" ]]; then
    printf 'Native package contains a file or directory inaccessible to regular users: %s\n' "${restricted#"$tree"/}" >&2
    exit 1
  fi
done

case "$distro" in
  debian-*|ubuntu-*) generator=DEB; extension=deb ;;
  fedora-*|opensuse-*) generator=RPM; extension=rpm ;;
  arch) extension=pkg.tar.zst ;;
  *) echo "No native packaging for $distro" >&2; exit 1 ;;
esac
workshop_name="spatialhub-workshop-$version-${commit:0:12}-$distro-$machine"

# Plugin packages the core recommends for one minor version (Arch: optdepend). Keep in step with
# SPATIALHUB_RECOMMENDED_PLUGINS in native-package.cmake. Add spatialhub-backgrounds here when it is split out.
recommended_plugins=(
  "spatialhub-workshop: the Qt workshop window (fine weave numbers, profiles, camera)"
)

# Arch dependencies from the manifest: `needs PATH LIB...` per ELF and `from LIB PACKAGE` per library.
# WHICH is core (every library except those only the workshop needs) or workshop (the workshop binary's libraries).
arch_deps() {
  awk -v which="$1" '
    $1 == "needs" { for (i = 3; i <= NF; i++) { if ($2 ~ /\/bin\/spatialhub-workshop$/) shop[$i] = 1; else core[$i] = 1 } }
    $1 == "from" && NF != 3 { print "No owner for " $2 > "/dev/stderr"; failed = 1 }
    $1 == "from" && NF == 3 { owner[$2] = ($2 ~ /^libonnxruntime\./ ? "onnxruntime" : $3) }
    END {
      for (lib in owner) {
        if (which == "workshop" ? (lib in shop) : (lib in core || !(lib in shop))) print owner[lib]
      }
      exit failed
    }' "$manifest"
}

# make_arch NAME DESCRIPTION TREE FILE_STEM DEPENDS_FILE EXTRA_LINES_FILE [INSTALL_SCRIPT]
make_arch() {
  local pkgname=$1 description=$2 tree=$3 stem=$4 depends=$5 extra=$6 install=${7:-}
  (
    cd "$tree"
    cat > .PKGINFO <<EOF
pkgname = $pkgname
pkgbase = $pkgname
xdata = pkgtype=pkg
pkgver = $arch_pkgver
pkgdesc = $description
url = https://github.com/the-cave-dweller/SpatialHub
builddate = $(git -C "$here" show -s --format=%ct "$commit")
packager = SpatialHub contributors
size = $(du -sb usr | cut -f1)
arch = $machine
license = LicenseRef-SpatialHub-Personal-1.0
EOF
    sed '/^$/d; s/^/depend = /' "$depends" | sort -u >> .PKGINFO
    cat "$extra" >> .PKGINFO
    local meta=(.PKGINFO)
    if [[ -n "$install" ]]; then
      cp "$install" .INSTALL
      meta+=(.INSTALL)
    fi
    bsdtar -cf - --format=mtree --options='mtree:sha256' --uid 0 --gid 0 --uname root --gname root "${meta[@]}" usr | gzip -n > .MTREE
    bsdtar -cf - --uid 0 --gid 0 --uname root --gname root "${meta[@]}" .MTREE usr | zstd -q -o "$work/$stem.$extension"
  )
  pacman -Qp "$work/$stem.$extension"
}

if [[ "$distro" == arch ]]; then
  arch_pkgver="$version-1"
  install -Dm644 "$here/LICENSE" "$root/usr/share/licenses/spatialhub/LICENSE"
  install -Dm644 "$here/LICENSE" "$wroot/usr/share/licenses/spatialhub-workshop/LICENSE"
  # Package owners were recorded when the binaries were linked. Accept any Arch ONNX provider.
  # (3.6.28) ONNX Runtime is opened at run time: its owner comes from the manifest's `opens` line and its `from`, which arch_deps
  # counts for the core as any library the workshop does not ask for.
  { arch_deps core; printf '%s\n' curl ffmpeg libcap polkit xdg-utils zstd; } > "$work/core.deps"
  { arch_deps workshop; printf '%s\n' "spatialhub=$arch_pkgver"; } > "$work/workshop.deps"
  : > "$work/core.extra"
  if ! grep -Fxq qt6-multimedia "$work/core.deps"; then
    printf '%s\n' 'optdepend = qt6-multimedia: video wallpapers and lock screen playback' >> "$work/core.extra"
  fi
  # (2.8.5) libmpv is opened at run time, so mpv is optional: `spatialhub play` and the wallpaper and screen saver videos.
  grep -Fxq mpv "$work/core.deps" && { echo "The core links libmpv again: mpv must stay optional" >&2; exit 1; }
  printf '%s\n' 'optdepend = mpv: spatialhub play, and wallpaper and screen saver videos in the viewer' >> "$work/core.extra"
  for plugin in "${recommended_plugins[@]}"; do printf 'optdepend = %s\n' "$plugin" >> "$work/core.extra"; done
  : > "$work/workshop.extra"
  # (2.7.15) the queue priority's capability, set again after every install and upgrade (tools/native-postinst.sh)
  {
    printf 'post_install() {\n'
    sed -e '1d' -e '/^#/d' -e 's/^/  /' -e 's/exit 0/return 0/' "$here/tools/native-postinst.sh"
    printf '}\n\npost_upgrade() {\n  post_install\n}\n'
  } > "$work/core.install"
  make_arch spatialhub "A 3D and depth runtime for the Linux desktop" "$root" "$name" "$work/core.deps" "$work/core.extra" "$work/core.install"
  make_arch spatialhub-workshop "The Qt workshop window of SpatialHub" "$wroot" "$workshop_name" "$work/workshop.deps" "$work/workshop.extra"
else
  # (2.7.15) the queue priority's capability after every install and upgrade: the core deb's postinst, its rpm's %post
  mkdir -p "$work/control"
  install -m755 "$here/tools/native-postinst.sh" "$work/control/postinst"
  # (3.6.28) ONNX Runtime is opened at run time (src/ort_runtime.h): dpkg-shlibdeps and rpm's automatic requirements no longer
  # see it. Its package, the one the manifest's `opens` line comes from, is asked for by name (native-package.cmake).
  ort_package=$(awk '$1 == "opens" { opened[$3] = 1 } $1 == "from" && NF == 3 && ($2 in opened) { print $3; exit }' "$manifest")
  # make_cpack KIND TREE FILE_STEM
  make_cpack() {
    local scripts=()
    if [[ "$1" == core ]]; then
      scripts=(-D "CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA=$work/control/postinst" -D "CPACK_RPM_POST_INSTALL_SCRIPT_FILE=$work/control/postinst")
    fi
    SPATIALHUB_ORT_PACKAGE=$ort_package SPATIALHUB_PACKAGE=$1 SPATIALHUB_VERSION=$version cpack --config "$here/tools/native-package.cmake" -G "$generator" -B "$work/cpack-$1" \
      -D "CPACK_INSTALLED_DIRECTORIES=$2;." -D "CPACK_PACKAGE_VERSION=$version" -D "CPACK_PACKAGE_FILE_NAME=$3" \
      -D "SPATIALHUB_PACKAGE=$1" "${scripts[@]}"
    mv "$work/cpack-$1/$3.$extension" "$work/"
    if [[ "$generator" == DEB ]]; then
      dpkg-deb --info "$work/$3.$extension"
    else
      rpm -qp --requires "$work/$3.$extension"
    fi
  }
  make_cpack core "$root" "$name"
  make_cpack workshop "$wroot" "$workshop_name"
fi

for stem in "$name" "$workshop_name"; do
  mv "$work/$stem.$extension" "$out/"
  (cd "$out" && sha256sum "$stem.$extension" > "$stem.$extension.sha256")
done
