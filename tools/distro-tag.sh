#!/bin/sh
# distro-tag.sh — (2.0) which distribution's prebuilt package fits this system: arch, fedora-45, debian-13, ubuntu-26.04, opensuse-tumbleweed...
# Derivatives go with their base: CachyOS, EndeavourOS, Manjaro and SteamOS are arch; Mint and Pop!_OS, the Ubuntu they are built on; Nobara and
# Bazzite, their Fedora. tools/paquete.sh names the packages with it (on GitHub, in each distribution's container), and `spatialhub update`
# looks for the one of its system the same way (main.cpp, distroTag). ODYSSEYVK_DISTRO says it instead (tests).
[ -n "${ODYSSEYVK_DISTRO:-}" ] && { echo "$ODYSSEYVK_DISTRO"; exit 0; }
[ -r /etc/os-release ] || { echo unknown; exit 0; }
. /etc/os-release
ubuntu_of() {
  case "${UBUNTU_CODENAME:-}" in
    noble) echo 24.04 ;; oracular) echo 24.10 ;; plucky) echo 25.04 ;; questing) echo 25.10 ;; resolute) echo 26.04 ;;
    *) echo "${VERSION_ID:-}" ;;
  esac
}
case " ${ID:-} ${ID_LIKE:-} " in
  *" arch "* | *" archlinux "*) echo arch ;;
  *" opensuse-tumbleweed "* ) echo opensuse-tumbleweed ;;
  *)
    case "${ID:-}" in
      fedora) echo "fedora-$VERSION_ID" ;;
      debian) echo "debian-${VERSION_ID:-sid}" ;;
      ubuntu) echo "ubuntu-$VERSION_ID" ;;
      *)
        case " ${ID_LIKE:-} " in
          *" ubuntu "*) echo "ubuntu-$(ubuntu_of)" ;;
          *" fedora "*) echo "fedora-$VERSION_ID" ;;
          *" debian "*) echo "debian-$VERSION_ID" ;;
          *) echo "${ID:-unknown}-${VERSION_ID:-rolling}" ;;
        esac ;;
    esac ;;
esac
