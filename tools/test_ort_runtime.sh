#!/usr/bin/env bash
# (3.6.28) ONNX Runtime opened at run time (src/ort_runtime.h, tools/test_ort_runtime.cpp), in a throwaway home.
# First the names and the answers without the real library, against two stand-ins built here: one that only knows API 29
# (an ONNX Runtime older than the headers) and one without the entry point. Then the built program itself: the loader is
# not asked for the library, the program starts with the library out of reach, and the converter says why it is off
# instead of the process dying. With a depth network at hand (MODEL, or the FP32 one of the user who runs this) the real
# library makes one map on the CPU: no card, no window.
# BUILD is a CMake build folder of this tree with spatialhub built.
#   tools/test_ort_runtime.sh BUILD [MODEL.onnx]
set -eu
build=$(cd "$1" && pwd)
model=${2:-$HOME/.local/share/odysseyvk/models/depth_anything_v2_small.onnx}
cd "$(dirname "$0")/.."
repo=$PWD
program=$build/spatialhub
scratch=$(mktemp -d "${TMPDIR:-/tmp}/ort-runtime-XXXXXX")
trap 'rm -rf -- "$scratch"' EXIT
failures=0
check() { if eval "$2"; then echo "ok     $1"; else echo "FAIL   $1"; failures=$((failures + 1)); fi; }

c++ -std=c++17 -O1 -Wall -Wextra -I"$repo/src" "$repo/tools/test_ort_runtime.cpp" -o "$scratch/test" -ldl
cat > "$scratch/old.c" <<'EOF'
#include <stdint.h>
static const void *get_api(uint32_t version) { return version <= 29 ? (const void *)"api" : (const void *)0; }
static const char *get_version(void) { return "1.29.0"; }
struct base { const void *(*get_api)(uint32_t); const char *(*get_version)(void); };
static const struct base the_base = {get_api, get_version};
const struct base *OrtGetApiBase(void) { return &the_base; }
EOF
echo 'int spatialhub_test_nothing(void) { return 0; }' > "$scratch/bare.c"
cc -shared -fPIC -o "$scratch/libonnxruntime-old.so" "$scratch/old.c"
cc -shared -fPIC -o "$scratch/libonnxruntime-bare.so" "$scratch/bare.c"
"$scratch/test" "$scratch/libonnxruntime-old.so" "$scratch/libonnxruntime-bare.so" || failures=$((failures + 1))

export HOME="$scratch/home" XDG_CONFIG_HOME="$scratch/home/.config" XDG_STATE_HOME="$scratch/home/.local/state"
export XDG_DATA_HOME="$scratch/home/.local/share" XDG_RUNTIME_DIR="$scratch/run" ODYSSEYVK_IDIOMA=es
unset WAYLAND_DISPLAY DISPLAY SPATIALHUB_ORT_LIBRARY
mkdir -p "$XDG_CONFIG_HOME" "$XDG_STATE_HOME" "$XDG_DATA_HOME" "$XDG_RUNTIME_DIR"
chmod 700 "$XDG_RUNTIME_DIR"
version=$(cat "$repo/VERSION")
"$scratch/test" --scene "$scratch/scene.ppm"

check "the program does not ask the loader for libonnxruntime" '! readelf -d "$program" | grep -q "NEEDED.*libonnxruntime"'
check "nor for any version of its symbols" '! readelf --version-info "$program" | grep -q "libonnxruntime"'
check "nor for its entry point" '! nm -D --undefined-only "$program" | grep -q "OrtGetApiBase"'
check "--version with the library out of reach" 'SPATIALHUB_ORT_LIBRARY="$scratch/none.so" "$program" --version | grep -qF "$version"'

# no library: the converter says so and leaves with 1; nothing dies on a signal
set +e
SPATIALHUB_ORT_LIBRARY="$scratch/none.so" "$program" depthmap "$scratch/scene.ppm" > "$scratch/missing.out" 2>&1
missing=$?
SPATIALHUB_ORT_LIBRARY="$scratch/libonnxruntime-old.so" "$program" depthmap "$scratch/scene.ppm" > "$scratch/old.out" 2>&1
old=$?
SPATIALHUB_ORT_LIBRARY="$scratch/libonnxruntime-bare.so" "$program" depthmap "$scratch/scene.ppm" > "$scratch/bare.out" 2>&1
bare=$?
set -e
check "no library: the converter is off, said once in the log, and the command ends with 1" \
  '[ "$missing" = 1 ] && [ "$(grep -c "^\[conversor\] ONNX Runtime could not be opened" "$scratch/missing.out")" = 1 ] && grep -q "everything else works" "$scratch/missing.out"'
check "a library older than the headers: its version and what to do" \
  '[ "$old" = 1 ] && grep -q "^\[conversor\] ONNX Runtime 1.29.0 is older than the 1\.[0-9]* this program was built with" "$scratch/old.out"'
check "a library without the entry point: not opened" '[ "$bare" = 1 ] && grep -q "has no OrtGetApiBase" "$scratch/bare.out"'

# the same with the real files hidden from the loader itself, when bubblewrap is there
real=$(ldconfig -p | awk '$1 ~ /^libonnxruntime\.so/ {print $NF}' | xargs -r readlink -f | sort -u)
if command -v bwrap > /dev/null && [ -n "$real" ]; then
  hide=()
  for f in $real; do hide+=(--ro-bind /dev/null "$f"); done
  set +e
  bwrap --dev-bind / / "${hide[@]}" "$program" --version > "$scratch/hidden-version.out" 2>&1
  hidden_version=$?
  bwrap --dev-bind / / "${hide[@]}" "$program" depthmap "$scratch/scene.ppm" > "$scratch/hidden.out" 2>&1
  hidden=$?
  set -e
  check "the system's library hidden from the loader: the program still starts" '[ "$hidden_version" = 0 ] && grep -qF "$version" "$scratch/hidden-version.out"'
  check "and the converter says it is off" '[ "$hidden" = 1 ] && grep -q "^\[conversor\] ONNX Runtime could not be opened" "$scratch/hidden.out"'
else
  echo "skip   the system's library hidden from the loader (no bwrap, or no libonnxruntime in the loader's cache)"
fi

# the real library: one map on the CPU
if [ -n "$real" ] && [ -f "$model" ]; then
  set +e
  ODYSSEYVK_PROVEEDOR=cpu "$program" depthmap "$scratch/scene.ppm" --model "$model" > "$scratch/real.out" 2>&1
  ran=$?
  set -e
  check "the real library opens at run time and says its version" '[ "$ran" = 0 ] && grep -q "^\[conversor\] ONNX Runtime [0-9.]* (.*), opened at run time" "$scratch/real.out"'
  check "the network makes a map on the CPU" 'grep -q "^\[mapa\] 1 de 1 " "$scratch/real.out" && [ -s "$scratch/scene-mapa.pgm" ]'
  check "and the map is not flat" '[ "$(tail -c +16 "$scratch/scene-mapa.pgm" | od -An -v -tu1 | tr -s " " "\n" | sort -un | wc -l)" -gt 20 ]'
  [ "$ran" = 0 ] || cat "$scratch/real.out"
else
  echo "skip   the real network (no libonnxruntime in the loader's cache, or no model at $model)"
fi

[ "$failures" = 0 ] && echo "all passed" || { echo "$failures FAILED"; exit 1; }
