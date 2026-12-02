#!/bin/sh
# instalar-paquete.sh — (2.0) the root part of `install.sh --prebuilt DIR`: what `cmake --install` would put, from the package's raiz/
# (tools/paquete.sh). Run as root, with install.sh's password. Each file is put with `install`, which removes the old one first: a
# program that is running (the panel, the viewer) does not stop it («Text file busy»). Owned by root, with the package's modes; the
# folders that are already there are left as they are.
#   instalar-paquete.sh DIR [ROOT]    (ROOT: / by default; another folder, to test it)
set -eu
src=$1/raiz
to=${2:-}
[ -d "$src" ] || { echo "instalar-paquete: there is no $src" >&2; exit 1; }
cd "$src"
find . -type d | while IFS= read -r d; do mkdir -p "$to/$d"; done
find . -type f | while IFS= read -r f; do install -o root -g root -m "$(stat -c %a "$f")" "$f" "$to/$f"; done
find . -type l | while IFS= read -r l; do ln -sfn "$(readlink "$l")" "$to/$l"; done
