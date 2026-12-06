#!/usr/bin/env bash
# Efectos → RENDERIZADO NEURONAL on the CPU: the rows, what each click sends to Neural Forge and, with a path as the second
# argument, the painted column. BUILD is a CMake build folder of this tree with spatialhub-panel already built.
#   tools/test_neural_section.sh BUILD [COLUMN.png]
set -eu
build=$(cd "$1" && pwd)
render=${2:-}
cd "$(dirname "$0")/.."
repo=$PWD
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
compile=$(ninja -C "$build" -t commands CMakeFiles/odysseyvk-panel.dir/src/preferencias.cpp.o | tail -1 | sed 's/ -MD .*//')
(cd "$build" && eval "$compile -c '$repo/tools/test_neural_section.cpp' -o '$scratch/test.o'")
objects=$(ninja -C "$build" -t commands spatialhub-panel | tail -1 | tr ' ' '\n' | grep '\.o$' | grep -v 'panel_main\.cpp\.o$' | tr '\n' ' ')
libs=$(ninja -C "$build" -t commands spatialhub-panel | tail -1 | sed 's/.* -o spatialhub-panel //; s/ && :$//')
(cd "$build" && c++ -O1 -o "$scratch/test" "$scratch/test.o" $objects $libs)
export HOME="$scratch/home" XDG_CONFIG_HOME="$scratch/home/.config" XDG_STATE_HOME="$scratch/home/.local/state" XDG_DATA_HOME="$scratch/home/.local/share"
export XDG_RUNTIME_DIR="$scratch/run" ODYSSEYVK_NEURAL_FORGE_CLI="$scratch/fake cli" NFCTL_FIXTURE="$scratch/asked" ODYSSEYVK_IDIOMA="${ODYSSEYVK_IDIOMA:-es}"
mkdir -p "$XDG_CONFIG_HOME/neural-forge" "$XDG_STATE_HOME" "$XDG_DATA_HOME" "$XDG_RUNTIME_DIR"
chmod 700 "$XDG_RUNTIME_DIR"
printf 'set_placement=1\nset_intensity=1.3\nset_local_tone=1.25\nset_local_structure=1.45\nset_skin_structure=1.2\n' > "$XDG_CONFIG_HOME/neural-forge/config.ini"
: > "$NFCTL_FIXTURE"
cat > "$ODYSSEYVK_NEURAL_FORGE_CLI" <<'CLI'
#!/bin/sh
# Stands in for neural-forge-cli: `shmctl set` rewrites config.ini as the real one does, `shmctl status` shows a game holding.
ini="$XDG_CONFIG_HOME/neural-forge/config.ini"
if [ "$1 $2" = "shmctl status" ]; then
  printf '# live status\nlayer_frames=1200\npreupscale_state=2 (holding before the upscaler)\nlayer_reason=\n# settings (x)\n'
  exit 0
fi
[ "${NFCTL_REFUSE:-0}" = 1 ] && { echo "shmctl set: no"; exit 1; }
echo "$*" >> "$NFCTL_FIXTURE"
if [ "$1 $2" = "game-settings set" ]; then
  case "$4=$5" in placement=auto) v=0 ;; placement=before) v=1 ;; placement=upscaled) v=2 ;; placement=present) v=3 ;; *) v=$5 ;; esac
  printf '[%s]\nset_%s=%s\n' "$3" "$4" "$v" >> "$XDG_CONFIG_HOME/neural-forge/games.ini"
  exit 0
fi
[ "$1 $2" = "shmctl set" ] || exit 2
case "$3=$4" in placement=auto) v=0 ;; placement=before) v=1 ;; placement=upscaled) v=2 ;; placement=present) v=3 ;; *) v=$4 ;; esac
grep -v "^set_$3=" "$ini" > "$ini.new" || true
echo "set_$3=$v" >> "$ini.new"
mv "$ini.new" "$ini"
CLI
chmod +x "$ODYSSEYVK_NEURAL_FORGE_CLI"
if [ -n "$render" ]; then NEURAL_SECTION_RENDER="$render" "$scratch/test"; else "$scratch/test"; fi
