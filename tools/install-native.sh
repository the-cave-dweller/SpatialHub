#!/bin/sh
# Install a local SpatialHub package with the manager of the running distribution.
set -eu
here=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
distro=$(sh "$here/distro-tag.sh")

case "$distro" in
  arch) extension=pkg.tar.zst ;;
  debian-*|ubuntu-*) extension=deb ;;
  fedora-*|opensuse-tumbleweed) extension=rpm ;;
  *) echo "Native packages are unavailable for $distro" >&2; exit 2 ;;
esac

if [ "${1:-}" = --info ]; then
  printf '%s %s\n' "$distro" "$extension"
  exit 0
fi

package=$(realpath -e -- "${1:?Usage: install-native.sh PACKAGE}")
case "${package##*/}" in
  spatialhub-*"-$distro-$(uname -m).$extension") ;;
  *) echo "This package does not match $distro on $(uname -m)" >&2; exit 2 ;;
esac
[ -f "$package" ] || exit 2

case "$distro" in
  arch) set -- /usr/bin/pacman -U --noconfirm "$package" ;;
  debian-*|ubuntu-*) set -- /usr/bin/apt-get -y install "$package" ;;
  fedora-*) set -- /usr/bin/dnf -y install "$package" ;;
  # This option applies to the local file only. Repository signature checks still apply.
  opensuse-tumbleweed) set -- /usr/bin/zypper --non-interactive install --allow-unsigned-rpm "$package" ;;
esac

if [ "$(id -u)" = 0 ]; then exec "$@"; fi
exec /usr/bin/pkexec "$@"
