#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
export HOME="$scratch" ODYSSEYVK_NEURAL_FORGE_CLI="$scratch/fake cli"
cat > "$ODYSSEYVK_NEURAL_FORGE_CLI" <<'CLI'
#!/bin/sh
[ "$#" = 1 ] && [ "$1" = games ] || exit 1
if [ "${FAIL_DISCOVERY:-0}" = 1 ]; then
  echo '     101  yes  First  (/games)  Partial'
  exit 1
fi
cat <<'ROWS'
   appid  on   name  (library)  target executable
     101  no   First  (/games)  not found  [tested: example]
     102  no   Second  (/games)  cannot be switched on: unsupported platform
     103  no   Third  (/games)  ?
     104  yes  Fourth  (/games)  Game A.exe,Game B.exe (chosen by hand)  [anti-cheat: example]  [tested: example]
     105  yes  Fifth  (/games)  Game (Linux)
ROWS
CLI
chmod +x "$ODYSSEYVK_NEURAL_FORGE_CLI"
"${CXX:-c++}" -std=c++17 -Isrc -Icapa -ffunction-sections -fdata-sections \
  tools/test_neural_forge_targets.cpp src/integraciones.cpp src/util.cpp \
  -Wl,--gc-sections -o "$scratch/test"
"$scratch/test"
FAIL_DISCOVERY=1 "$scratch/test" failed-discovery
