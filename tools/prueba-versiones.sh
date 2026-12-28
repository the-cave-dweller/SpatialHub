#!/bin/bash
# prueba-versiones.sh — tools/versiones.sh with a fake PREFIX (without root and without touching what is installed): keep,
# not spend a slot on the same thing, stay with two, the list and going back.
set -u
aqui=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
v="$aqui/versiones.sh"
p=$(mktemp -d "${TMPDIR:-/tmp}/odysseyvk-versiones.XXXXXX")
trap 'rm -rf "$p"' EXIT
fallos=0
mira() { if eval "$1"; then echo "bien   $2"; else echo "MAL    $2"; fallos=$((fallos + 1)); fi; }
instala() {   # a fake «version»: its content is its name
  mkdir -p "$p/bin" "$p/lib/odysseyvk"
  for f in bin/odysseyvk bin/odysseyvk-ajustes bin/odysseyvk-panel lib/odysseyvk/VkLayer_odysseyvk_capa.so; do echo "$1 $f" > "$p/$f"; done
  chmod 755 "$p/bin/odysseyvk"
}
n() { sh "$v" lista "$p" | wc -l; }

sh "$v" guardar "$p" 1.16 si > /dev/null
mira '[ "$(n)" = 0 ]' "sin nada instalado no se guarda nada"
instala 1.16
sh "$v" guardar "$p" 1.16 si > /dev/null; sleep 1
mira '[ "$(n)" = 1 ]' "antes de instalar la 1.17 queda guardada la 1.16"
sh "$v" guardar "$p" 1.16 si > /dev/null
mira '[ "$(n)" = 1 ]' "reinstalar lo mismo no gasta otro hueco"
instala 1.17
sh "$v" guardar "$p" 1.17 no > /dev/null; sleep 1
instala 1.18
sh "$v" guardar "$p" 1.18 si > /dev/null; sleep 1
mira '[ "$(n)" = 2 ]' "se quedan dos"
mira '[ "$(sh "$v" lista "$p" | cut -d"|" -f2 | tr "\n" " ")" = "1.18 1.17 " ]' "las dos ultimas, la mas nueva primero (la 1.16 se fue)"
mira '[ "$(sh "$v" lista "$p" | cut -d"|" -f4 | tr "\n" " ")" = "si no " ]' "cada una con si funcionaba"
instala 1.19
touch "$p/lib/odysseyvk/VkLayer_odysseyvk_capa32.so"
vieja=$(sh "$v" lista "$p" | sed -n 2p | cut -d"|" -f1)
sh "$v" volver "$p" "$vieja" > /dev/null
mira '[ "$(cat "$p/bin/odysseyvk")" = "1.17 bin/odysseyvk" ] && [ "$(cat "$p/lib/odysseyvk/VkLayer_odysseyvk_capa.so")" = "1.17 lib/odysseyvk/VkLayer_odysseyvk_capa.so" ]' \
     "volver a la segunda deja su programa y su capa"
mira '[ ! -e "$p/lib/odysseyvk/VkLayer_odysseyvk_capa32.so" ]' "a legacy version does not inherit a newer 32-bit layer"
mira '[ -x "$p/bin/odysseyvk" ] && ! ls "$p"/bin/*.volviendo > /dev/null 2>&1' "con sus permisos y sin restos"
mira '[ "$(n)" = 2 ]' "y las guardadas siguen ahi"
mira '! sh "$v" volver "$p" ../../bin > /dev/null 2>&1 && ! sh "$v" volver "$p" no-existe > /dev/null 2>&1' "una carpeta que no es de las guardadas no se acepta"
sh "$v" guardar "$p" 1.17 si > /dev/null   # what is installed now is the 1.17 gone back to
mira '[ "$(sh "$v" lista "$p" | cut -d"|" -f2,4 | tr "\n" " ")" = "1.18|si 1.17|si " ]' \
     "instalar encima de la version a la que se volvio no la guarda otra vez: siguen la 1.18 y la 1.17, y esta ya consta que funcionaba"
# Exercise both on-disk formats, including a pre-rename snapshot without
# either optional executable.
(
  set -eu
  # A multicall coreutils executable cannot run after renaming it to a runtime alias.
  cc -x c -o "$p/echo-elf" - <<'SOURCE'
#include <stdio.h>

int main(int count, char **arguments) {
    for (int index = 1; index < count; ++index) {
        if (index > 1) putchar(' ');
        fputs(arguments[index], stdout);
    }
    putchar('\n');
    return 0;
}
SOURCE
  cc -x c -o "$p/true-elf" - <<'SOURCE'
int main(void) {
    return 0;
}
SOURCE
  prefix="$p/migration"
  store="$prefix/lib/odysseyvk/anteriores"
  old="$store/20010101-000000-old"
  bin="$prefix/bin"
  mkdir -p "$old/bin" "$old/lib/odysseyvk" "$bin" "$prefix/share/odysseyvk/calib"
  printf 'version=old\nfecha=yesterday\nfuncionaba=si\n' > "$old/info"
  cp "$p/echo-elf" "$old/bin/odysseyvk"
  echo old > "$old/lib/odysseyvk/layer.so"
  echo untouched > "$prefix/share/odysseyvk/calib/probe"

  cp "$p/true-elf" "$bin/spatialhub"
  cp "$p/echo-elf" "$bin/spatialhub-panel"
  cp "$p/true-elf" "$bin/spatialhub-workshop"
  ln -s spatialhub "$bin/odysseyvk"
  ln -s spatialhub-panel "$bin/odysseyvk-panel"
  ln -s spatialhub-workshop "$bin/odysseyvk-ajustes"
  echo current > "$prefix/lib/odysseyvk/layer.so"
  sh "$v" guardar "$prefix" current no
  current=$(sh "$v" lista "$prefix" | head -n1 | cut -d'|' -f1)
  sh "$v" volver "$prefix" "${old##*/}"
  test "$("$bin/spatialhub" --old 'two words')" = '--old two words'
  test "$("$bin/odysseyvk" old)" = old
  test "$("$bin/spatialhub-panel" --games)" = 'ajustes --games'
  if "$bin/spatialhub-workshop" 2>"$p/message"; then exit 1; fi
  grep -q 'optional Qt 6' "$p/message"
  test ! -e "$bin/odysseyvk-ajustes" && test ! -L "$bin/odysseyvk-ajustes"
  test "$(cat "$prefix/lib/odysseyvk/layer.so")" = old
  sh "$v" guardar "$prefix" old si
  test -d "$old"

  sh "$v" volver "$prefix" "$current"
  for pair in 'spatialhub odysseyvk' 'spatialhub-panel odysseyvk-panel' 'spatialhub-workshop odysseyvk-ajustes'; do
    read -r canonical legacy <<< "$pair"
    readelf -h "$bin/$canonical" >/dev/null
    test "$(readlink "$bin/$legacy")" = "$canonical"
  done
  test "$(cat "$prefix/lib/odysseyvk/layer.so")" = current
  # Two builds can have byte-identical viewers and different Qt support.
  printf '%s\n' '#!/bin/sh' 'exit 1' > "$bin/spatialhub-workshop"
  sh "$v" guardar "$prefix" no-qt no
  noqt=$(sh "$v" lista "$prefix" | head -n1 | cut -d'|' -f1)
  test "$noqt" != "$current"
  sh "$v" volver "$prefix" "$current"
  "$bin/odysseyvk-ajustes"
  sh "$v" volver "$prefix" "$noqt"
  if "$bin/odysseyvk-ajustes"; then exit 1; fi
  # A prebuilt installation from before the rename already supplied a
  # spatialhub shell wrapper around the legacy runtime. Save that layout
  # and restore it over a canonical ELF, as on a real upgrade and rollback.
  rm "$bin/odysseyvk" "$bin/spatialhub"
  cat > "$bin/odysseyvk" <<'LEGACY'
#!/bin/sh
printf '%s\0' "$@"
LEGACY
  printf '%s\n' '#!/bin/sh' 'exec "$(dirname "$0")/odysseyvk" "$@"' > "$bin/spatialhub"
  chmod 755 "$bin/odysseyvk" "$bin/spatialhub"
  rm "$bin/odysseyvk-panel" "$bin/odysseyvk-ajustes" "$bin/spatialhub-panel" "$bin/spatialhub-workshop"
  cp "$p/true-elf" "$bin/odysseyvk-panel"
  printf '%s\n' '#!/bin/sh' 'exec "$(dirname "$0")/odysseyvk-panel" "$@"' > "$bin/spatialhub-panel"
  printf '%s\n' '#!/bin/sh' 'exit 1' > "$bin/spatialhub-workshop"
  chmod 755 "$bin"/spatialhub-*
  sh "$v" guardar "$prefix" prebuilt si
  prebuilt=$(sh "$v" lista "$prefix" | head -n1 | cut -d'|' -f1)
  sh "$v" volver "$prefix" "$noqt"
  sh "$v" volver "$prefix" "$prebuilt"
  "$bin/spatialhub" game -- '/games/Two Words' '' game > "$p/argv"
  printf '%s\0' juego -- '/games/Two Words' '' game > "$p/expected"
  cmp "$p/expected" "$p/argv"
  "$bin/spatialhub" play game > "$p/argv"
  printf '%s\0' play game > "$p/expected"
  cmp "$p/expected" "$p/argv"
  test ! -L "$bin/odysseyvk"
  "$bin/spatialhub-panel"
  if "$bin/spatialhub-workshop"; then exit 1; fi
  test "$(cat "$prefix/share/odysseyvk/calib/probe")" = untouched
)
migration_status=$?
mira '[ "$migration_status" = 0 ]' "legacy snapshot, canonical aliases, optional Qt and calibration"
# (2.6.29) English commands only: the panel and workshop aliases are gone and one hidden `odysseyvk` link is left.
(
  set -eu
  prefix="$p/english"
  bin="$prefix/bin"
  mkdir -p "$bin" "$prefix/lib/odysseyvk"
  cp "$p/true-elf" "$bin/spatialhub"
  cp "$p/echo-elf" "$bin/spatialhub-panel"
  cp "$p/true-elf" "$bin/spatialhub-workshop"
  ln -s spatialhub "$bin/odysseyvk"
  sh "$v" guardar "$prefix" 2.6.29 si
  saved=$(sh "$v" lista "$prefix" | head -n1 | cut -d'|' -f1)
  test -f "$prefix/lib/odysseyvk/anteriores/$saved/bin/spatialhub-panel"
  echo newer > "$bin/spatialhub-panel"
  sh "$v" volver "$prefix" "$saved"
  readelf -h "$bin/spatialhub-panel" >/dev/null
  test "$(readlink "$bin/odysseyvk")" = spatialhub
  test ! -e "$bin/odysseyvk-panel" && test ! -e "$bin/odysseyvk-ajustes"
)
mira '[ "$?" = 0 ]' "an English-only install is saved and restored without the old aliases"
[ "$fallos" = 0 ] && echo "todo bien" || echo "HAY FALLOS"
exit "$fallos"
