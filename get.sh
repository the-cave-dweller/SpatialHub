#!/bin/sh
# get.sh — (2.9.0) install SpatialHub's native package for this distribution in one line:
#   curl -fsSL https://raw.githubusercontent.com/the-cave-dweller/SpatialHub/main/get.sh | sh
# It finds the distribution the way tools/distro-tag.sh does, downloads the package of the latest release (and the Qt
# workshop package next to it), checks both against their .sha256 files and installs them with the distribution's package
# manager, which asks for the password. Later updates come from the hub's Version page or `spatialhub update`.
#   sh get.sh [--dry] [--download-only DIR] [--no-workshop] [--release TAG]
#     --dry               download and check, then print the install command without running it
#     --download-only DIR download and check into DIR, and stop
#     --no-workshop       leave out the optional Qt workshop package
#     --release TAG       a given release (v2.9.0) instead of the latest
# ODYSSEYVK_DISTRO names the distribution instead (tests), like tools/distro-tag.sh.
set -eu

repo=the-cave-dweller/SpatialHub
dry=false
keep=
workshop=true
release=latest
while [ "$#" -gt 0 ]; do
  case "$1" in
    --dry) dry=true ;;
    --download-only) keep=${2:?--download-only needs a folder}; shift ;;
    --no-workshop) workshop=false ;;
    --release) release=${2:?--release needs a tag}; shift ;;
    -h|--help) sed -n '2,13p' "$0" 2>/dev/null | sed 's/^# \{0,1\}//'; exit 0 ;;
    *) echo "get.sh: unknown option $1" >&2; exit 2 ;;
  esac
  shift
done

say() { printf '%s\n' "$*"; }
fail() { printf 'get.sh: %s\n' "$*" >&2; exit 1; }

[ "$(uname -s)" = Linux ] || fail "SpatialHub runs on Linux only."
[ "$(uname -m)" = x86_64 ] || fail "the packages are built for x86-64; build from source instead: https://github.com/$repo#from-source"
for tool in curl sha256sum; do command -v "$tool" >/dev/null 2>&1 || fail "this needs $tool."; done

# The distribution, as tools/distro-tag.sh says it (derivatives go with their base).
distro_tag() {
  [ -n "${ODYSSEYVK_DISTRO:-}" ] && { echo "$ODYSSEYVK_DISTRO"; return; }
  [ -r /etc/os-release ] || { echo unknown; return; }
  # shellcheck disable=SC1091
  . /etc/os-release
  case " ${ID:-} ${ID_LIKE:-} " in
    *" arch "* | *" archlinux "*) echo arch ;;
    *" opensuse-tumbleweed "*) echo opensuse-tumbleweed ;;
    *)
      case "${ID:-}" in
        fedora) echo "fedora-$VERSION_ID" ;;
        debian) echo "debian-${VERSION_ID:-sid}" ;;
        ubuntu) echo "ubuntu-$VERSION_ID" ;;
        *)
          case " ${ID_LIKE:-} " in
            *" ubuntu "*)
              case "${UBUNTU_CODENAME:-}" in
                noble) echo ubuntu-24.04 ;; resolute) echo ubuntu-26.04 ;; *) echo "ubuntu-${VERSION_ID:-}" ;;
              esac ;;
            *" fedora "*) echo "fedora-$VERSION_ID" ;;
            *" debian "*) echo "debian-$VERSION_ID" ;;
            *) echo "${ID:-unknown}-${VERSION_ID:-rolling}" ;;
          esac ;;
      esac ;;
  esac
}
distro=$(distro_tag)
case "$distro" in
  arch) extension=pkg.tar.zst ;;
  debian-*|ubuntu-*) extension=deb ;;
  fedora-*|opensuse-tumbleweed) extension=rpm ;;
  *) fail "there is no native package for $distro; install from source instead: https://github.com/$repo#from-source" ;;
esac

if [ "$release" = latest ]; then api="https://api.github.com/repos/$repo/releases/latest"
else api="https://api.github.com/repos/$repo/releases/tags/$release"; fi
say "SpatialHub: looking for the $distro package of the $release release"
urls=$(curl -fsSL -H 'Accept: application/vnd.github+json' "$api" | tr ',' '\n' |
       sed -n 's/.*"browser_download_url": *"\([^"]*\)".*/\1/p') || fail "could not read $api"

# spatialhub-VERSION-COMMIT-DISTRO-x86_64.EXT and spatialhub-workshop-…; DISTRO is matched whole.
pick() {
  printf '%s\n' "$urls" | while IFS= read -r url; do
    case "${url##*/}" in
      "$1"-[0-9]*-[0-9a-f]*-"$distro"-x86_64."$extension") printf '%s\n' "$url" ;;
    esac
  done | head -n 1
}
core=$(pick spatialhub)
[ -n "$core" ] || fail "the $release release has no package for $distro; install from source instead: https://github.com/$repo#from-source"
shop=
if $workshop; then shop=$(pick spatialhub-workshop); fi

if [ -n "$keep" ]; then mkdir -p "$keep"; dir=$(cd "$keep" && pwd)
else
  dir=$(mktemp -d "${TMPDIR:-/tmp}/spatialhub-get.XXXXXX")
  trap 'rm -rf -- "$dir"' EXIT INT TERM
fi
files=
for url in $core $shop; do
  name=${url##*/}
  say "  downloading $name"
  curl -fL# -o "$dir/$name" "$url" || fail "could not download $url"
  curl -fsSL -o "$dir/$name.sha256" "$url.sha256" || fail "could not download $url.sha256"
  (cd "$dir" && sha256sum -c --quiet "$name.sha256") || fail "$name does not match its checksum"
  files="$files $dir/$name"
done
say "  checksums match"
[ -n "$keep" ] && { say "Downloaded to $dir"; exit 0; }

# shellcheck disable=SC2086
case "$distro" in
  arch) set -- pacman -U --needed $files ;;
  debian-*|ubuntu-*) set -- apt-get install -y $files ;;
  fedora-*) set -- dnf install -y $files ;;
  opensuse-tumbleweed) set -- zypper --non-interactive install --allow-unsigned-rpm $files ;;
esac
if [ "$(id -u)" != 0 ]; then
  if command -v sudo >/dev/null 2>&1; then set -- sudo "$@"
  elif command -v pkexec >/dev/null 2>&1; then set -- pkexec "$@"
  else fail "run this as root, or install sudo or pkexec"; fi
fi
if $dry; then say "Would run: $*"; exit 0; fi
say "Installing with your package manager (it asks for your password):"
say "  $*"
# A package manager reading from a pipe would take this script as its answers: give it the terminal.
if [ -t 0 ]; then "$@"; elif [ -r /dev/tty ]; then "$@" < /dev/tty; else "$@"; fi
say ""
say "SpatialHub is installed. In your KDE Plasma Wayland session, start its service once:"
say "  spatialhub service enable && spatialhub service start"
say "Then open SpatialHub from the application menu. Updates: the hub's Version page, or spatialhub update."
