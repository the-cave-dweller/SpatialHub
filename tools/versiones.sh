#!/bin/sh
# versiones.sh — (v1.18) OdysseyVK's earlier versions, to be able to go back.
# Rodolfo: «implementa un sistema de fallback que permita regresar hasta dos versiones si el programa funcionaba previo
# al error».
#
#   versiones.sh guardar PREFIX VERSION si|no    before installing: what is installed now is copied to
#                                                PREFIX/lib/odysseyvk/anteriores/DATE-VERSION (the last two stay).
#                                                «si|no»: that version got to work (a minute of 3D)
#   versiones.sh lista PREFIX                    one per line, the newest first: folder|version|date|worked
#   versiones.sh volver PREFIX FOLDER            what is kept in that folder goes back to its place
#
# What is kept is the program: bin/odysseyvk, bin/odysseyvk-ajustes, bin/odysseyvk-panel and lib/odysseyvk/*.so (the Vulkan
# layer). The udev rule, the calibration, the settings and the networks do not change between versions and are not touched.
# guardar and volver write in PREFIX: install.sh or `odysseyvk volver` call them with sudo or pkexec. This script is
# installed in PREFIX/lib/odysseyvk so that whichever version stays always has it.
# Tested without root with a fake PREFIX: tools/prueba-versiones.sh
set -eu

uso() { sed -n '2,12p' "$0" >&2; exit 2; }
[ $# -ge 2 ] || uso
orden=$1
prefijo=$2
almacen="$prefijo/lib/odysseyvk/anteriores"

# the program's files there are now in PREFIX, relative to it
programa() {
  for f in bin/odysseyvk bin/odysseyvk-ajustes bin/odysseyvk-panel; do
    [ -f "$prefijo/$f" ] && echo "$f"
  done
  for f in "$prefijo"/lib/odysseyvk/*.so; do
    [ -f "$f" ] && echo "lib/odysseyvk/$(basename "$f")"
  done
  return 0
}

# the kept folders, the newest first (their name starts with the date)
guardadas() {
  [ -d "$almacen" ] || return 0
  for d in "$almacen"/*/; do
    [ -f "${d}info" ] && basename "$d"
  done | sort -r
}

huella() { [ -f "$1" ] && cksum < "$1" || echo nada; }

# with their permissions, date and capabilities (the viewer may carry setcap's); if cp cannot, at least the first
copia() { cp --preserve=all "$1" "$2" 2>/dev/null || cp -p "$1" "$2"; }

case "$orden" in
  guardar)
    [ $# -eq 4 ] || uso
    version=$3
    funcionaba=$4
    [ -f "$prefijo/bin/odysseyvk" ] || { echo "no hay nada instalado que guardar"; exit 0; }
    # the same as one already kept (the same is reinstalled, or it had been gone back to): it spends no slot, it is only
    # noted if it already worked
    ahora=$(huella "$prefijo/bin/odysseyvk")
    for g in $(guardadas); do
      if [ "$(huella "$almacen/$g/bin/odysseyvk")" = "$ahora" ]; then
        if [ "$funcionaba" = si ]; then
          sed -i 's/^funcionaba=.*/funcionaba=si/' "$almacen/$g/info"
        fi
        echo "la version instalada ya estaba guardada ($g)"
        exit 0
      fi
    done
    carpeta="$(date +%Y%m%d-%H%M%S)-$(printf '%s' "$version" | tr -c 'A-Za-z0-9._-' '_')"
    mkdir -p "$almacen/$carpeta"
    programa | while read -r f; do
      mkdir -p "$almacen/$carpeta/$(dirname "$f")"
      copia "$prefijo/$f" "$almacen/$carpeta/$f"
    done
    { echo "version=$version"; echo "fecha=$(date '+%Y-%m-%d %H:%M')"; echo "funcionaba=$funcionaba"; } > "$almacen/$carpeta/info"
    echo "guardada la version $version en $almacen/$carpeta"
    # the last two stay
    guardadas | tail -n +3 | while read -r vieja; do
      case "$vieja" in */*|""|.*) continue ;; esac
      rm -rf "${almacen:?}/$vieja"
      echo "quitada la mas vieja: $vieja"
    done
    ;;
  lista)
    guardadas | while read -r d; do
      v=$(sed -n 's/^version=//p' "$almacen/$d/info")
      f=$(sed -n 's/^fecha=//p' "$almacen/$d/info")
      w=$(sed -n 's/^funcionaba=//p' "$almacen/$d/info")
      echo "$d|$v|$f|$w"
    done
    ;;
  volver)
    [ $# -eq 3 ] || uso
    carpeta=$3
    case "$carpeta" in */*|""|.*) echo "esa no es una version guardada: $carpeta" >&2; exit 1 ;; esac
    origen="$almacen/$carpeta"
    [ -f "$origen/info" ] && [ -f "$origen/bin/odysseyvk" ] || { echo "no esta guardada: $carpeta" >&2; exit 1; }
    # each file is copied next to it and changed in one go: the running program is not left half done
    (cd "$origen" && find bin lib -type f 2>/dev/null) | while read -r f; do
      mkdir -p "$prefijo/$(dirname "$f")"
      copia "$origen/$f" "$prefijo/$f.volviendo"
      mv -f "$prefijo/$f.volviendo" "$prefijo/$f"
    done
    echo "de vuelta la version $(sed -n 's/^version=//p' "$origen/info") ($(sed -n 's/^fecha=//p' "$origen/info"))"
    ;;
  *) uso ;;
esac
