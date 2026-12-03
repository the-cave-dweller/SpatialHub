#!/bin/sh
# Install the upstream Renderer paired with the FG integration in this release.
set -eu
here=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
[ "$(uname -m)" = x86_64 ] || { echo "MAKO Renderer requires x86_64 Linux" >&2; exit 1; }
state=${XDG_STATE_HOME:-"$HOME/.local/state"}/odysseyvk
mkdir -p "$state"
exec 9>"$state/mako-renderer.lock"
flock -n 9 || { echo "MAKO Renderer installation already in progress" >&2; exit 1; }
version=5.0.0
case "$(sh "$here/distro-tag.sh")" in
  arch)
    asset=mako-renderer-bin-$version-1-x86_64.pkg.tar.zst
    digest=acad8403f68914e3d5a7ae4227f3ff47472f2523de553af2423e5ff3a36934f1
    native=true ;;
  *)
    asset=MAKO-Renderer-v$version-linux.tar.xz
    digest=c59eda9681aab614474fc74a99194fe6445190fcea500eed89367e09b299fb9f
    native=false ;;
esac
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
trap 'exit 1' HUP INT TERM
cd "$work"
curl -q -fsSL --proto '=https' --proto-redir '=https' --max-time 300 -o "$asset" \
  "https://github.com/eugeniosegala/MAKO/releases/download/render-v$version/$asset"
printf '%s  %s\n' "$digest" "$asset" | sha256sum --check --status
if "$native"; then
  /usr/bin/pkexec /usr/bin/pacman -U --noconfirm "$work/$asset"
else
  tar -xJf "$asset"
  MAKO_INSTALLER_NO_LAUNCH=1 bash './Install MAKO Renderer' --install
fi
