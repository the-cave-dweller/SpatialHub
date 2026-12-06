#!/bin/sh
# Manage the installed SpatialHub package with the running distribution's tools.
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

authorize() {
  if [ "$(id -u)" = 0 ]; then exec "$@"; fi
  exec /usr/bin/pkexec "$@"
}

case "${1:-}" in
--remove|--remove-all|--remove-mako)
  action=$1
  shift
  dry=false
  if [ "${1:-}" = --dry ]; then dry=true; shift; fi
  [ "$#" -eq 0 ] || exit 2
  # These transactions refuse broken dependencies and remove only named packages.
  if [ "$action" != --remove-mako ]; then
    set -- spatialhub
    # The workshop package depends on the core, so it goes in the same transaction when it is installed.
    case "$extension" in
      pkg.tar.zst) /usr/bin/pacman -Qq spatialhub-workshop >/dev/null 2>&1 && set -- "$@" spatialhub-workshop ;;
      deb) /usr/bin/dpkg-query -W -f='${Status}' spatialhub-workshop 2>/dev/null | grep -q '^install ok installed' && set -- "$@" spatialhub-workshop ;;
      rpm) /usr/bin/rpm -q spatialhub-workshop >/dev/null 2>&1 && set -- "$@" spatialhub-workshop ;;
    esac
  fi
  if [ "$action" != --remove ]; then
    for file in /usr/share/vulkan/implicit_layer.d/VkLayer_MAKO_render.json \
                /usr/lib/libmako-render.so /usr/lib32/libmako-render.so \
                /usr/lib64/libmako-render.so /usr/lib/*-linux-gnu/libmako-render.so; do
      [ -f "$file" ] || continue
      case "$extension" in
        pkg.tar.zst) owner=$(/usr/bin/pacman -Qqo -- "$file" 2>/dev/null) || continue ;;
        deb) match=$(/usr/bin/dpkg-query -S "$file" 2>/dev/null) || continue; owner=${match%: *} ;;
        rpm) owner=$(/usr/bin/rpm -qf --queryformat '%{NAME}.%{ARCH}' "$file" 2>/dev/null) || continue ;;
      esac
      case "$owner" in ''|-*|*[!a-zA-Z0-9.+_:-]*) continue ;; esac
      case " $* " in *" $owner "*) continue ;; esac
      set -- "$@" "$owner"
    done
  fi
  [ "$#" -gt 0 ] || { echo "No installed package owns the MAKO layer" >&2; exit 1; }
  case "$distro" in
    arch) set -- /usr/bin/pacman -R --noconfirm "$@" ;;
    debian-*|ubuntu-*)
      if ! "$dry"; then /usr/bin/dpkg --no-act --remove "$@"; fi
      set -- /usr/bin/apt-get -y -o APT::Get::AutomaticRemove=false remove "$@" ;;
    fedora-*)
      if ! "$dry"; then /usr/bin/rpm --test --erase "$@"; fi
      set -- /usr/bin/dnf -y --setopt=clean_requirements_on_remove=False remove "$@" ;;
    opensuse-tumbleweed) set -- /usr/bin/zypper --non-interactive remove --no-force-resolution --no-clean-deps "$@" ;;
  esac
  if "$dry"; then printf '%s\n' "$*"; exit 0; fi
  authorize "$@"
  ;;
esac

package=$(realpath -e -- "${1:?Usage: install-native.sh PACKAGE}")
case "${package##*/}" in
  spatialhub-*"-$distro-$(uname -m).$extension") ;;
  *) echo "This package does not match $distro on $(uname -m)" >&2; exit 2 ;;
esac
[ -f "$package" ] || exit 2

# The Qt workshop is a separate package built from the same payload. Install it with the core when it sits next to it.
set -- "$package"
case "${package##*/}" in
  spatialhub-workshop-*) ;;
  *)
    workshop="${package%/*}/spatialhub-workshop-${package##*/spatialhub-}"
    if [ -f "$workshop" ]; then set -- "$package" "$workshop"; fi ;;
esac

case "$distro" in
  arch) set -- /usr/bin/pacman -U --noconfirm "$@" ;;
  debian-*|ubuntu-*) set -- /usr/bin/apt-get -y install "$@" ;;
  fedora-*) set -- /usr/bin/dnf -y install "$@" ;;
  # This option applies to the local file only. Repository signature checks still apply.
  opensuse-tumbleweed) set -- /usr/bin/zypper --non-interactive install --allow-unsigned-rpm "$@" ;;
esac

authorize "$@"
