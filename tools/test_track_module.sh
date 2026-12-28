#!/usr/bin/env bash
# (3.6.28) The head tracker in its own module, opened at run time (src/track_module.h), in a throwaway home: no camera, no
# card, no window. First the pure part (tools/test_track_module.cpp). Then the built program: the loader is not asked for
# OpenCV, the module shows only its table, the program starts with the module or OpenCV out of reach and the tracker says why
# it is off instead of the process dying, and with the real module the tracker's camera-less commands answer.
# With REFERENCE, a spatialhub of the same tree linked with OpenCV the old way (before the module), the same commands must
# print the same on both: the geometry of twelve points, and a recording of three frames gone through detection.
# BUILD is a CMake build folder of this tree with spatialhub and spatialhub-track.so built.
#   tools/test_track_module.sh BUILD [REFERENCE]
set -eu
build=$(cd "$1" && pwd)
reference=${2:-}
cd "$(dirname "$0")/.."
repo=$PWD
program=$build/spatialhub
module=$build/spatialhub-track.so
scratch=$(mktemp -d "${TMPDIR:-/tmp}/track-module-XXXXXX")
trap 'rm -rf -- "$scratch"' EXIT
failures=0
check() { if eval "$2"; then echo "ok     $1"; else echo "FAIL   $1"; failures=$((failures + 1)); fi; }
version=$(cat "$repo/VERSION")

c++ -std=c++17 -O1 -Wall -Wextra -I"$repo/src" -DODYSSEYVK_VERSION="\"$version\"" "$repo/tools/test_track_module.cpp" -o "$scratch/test"
"$scratch/test" || failures=$((failures + 1))

# stand-ins: a module of another build, one without the table, and one whose own library is gone
cat > "$scratch/foreign.cpp" <<'EOF'
#include "track_module.h"
static const trackmodule::Api table = {"0.0.1/1", sizeof(HeadTracker), sizeof(TrackSample), sizeof(TrackSettings), "0"};
extern "C" const trackmodule::Api *spatialhub_track_module() { return &table; }
EOF
c++ -std=c++17 -shared -fPIC -I"$repo/src" -DODYSSEYVK_VERSION="\"$version\"" -o "$scratch/foreign.so" "$scratch/foreign.cpp"
echo 'int spatialhub_test_nothing(void) { return 0; }' > "$scratch/bare.c"
cc -shared -fPIC -o "$scratch/bare.so" "$scratch/bare.c"
echo 'int spatialhub_test_gone(void) { return 0; }' > "$scratch/gone.c"
echo 'int spatialhub_test_gone(void); int spatialhub_test_needs(void) { return spatialhub_test_gone(); }' > "$scratch/needs.c"
cc -shared -fPIC -o "$scratch/libspatialhub-test-gone.so" "$scratch/gone.c"
cc -shared -fPIC -o "$scratch/needs.so" "$scratch/needs.c" -L"$scratch" -lspatialhub-test-gone
rm -f "$scratch/libspatialhub-test-gone.so"

export HOME="$scratch/home" XDG_CONFIG_HOME="$scratch/home/.config" XDG_STATE_HOME="$scratch/home/.local/state"
export XDG_DATA_HOME="$scratch/home/.local/share" XDG_RUNTIME_DIR="$scratch/run" ODYSSEYVK_IDIOMA=es
unset WAYLAND_DISPLAY DISPLAY SPATIALHUB_TRACK_MODULE
mkdir -p "$XDG_CONFIG_HOME" "$XDG_STATE_HOME" "$XDG_DATA_HOME" "$XDG_RUNTIME_DIR"
chmod 700 "$XDG_RUNTIME_DIR"

check "the program does not ask the loader for OpenCV" '! readelf -d "$program" | grep -q "NEEDED.*libopencv"'
check "nor for any symbol of it" '! nm -D --undefined-only "$program" | grep -q "_ZN2cv"'
check "the module is the one that does" 'readelf -d "$module" | grep -q "NEEDED.*libopencv_core"'
check "the module shows its table" 'nm -D --defined-only "$module" | grep -q " T spatialhub_track_module$"'
# (the standard library's templates stay visible, weak, as its headers ask: they are not the tracker's)
check "and nothing else of its own" '[ "$(nm -D --defined-only "$module" | grep -c -v -E " [WVu] ")" = 1 ] && ! nm -D --defined-only "$module" | grep -q -E "_ZN11HeadTracker|_ZN9facewatch"'

# the arithmetic of the single-view path goes through the module: with it, it adds up; without it, the reason and 1
run_track() { "$program" ctl track "$@"; }
set +e
run_track --mono-simulated > "$scratch/real.out" 2>&1; real=$?
SPATIALHUB_TRACK_MODULE="$scratch/none.so" run_track --mono-simulated > "$scratch/missing.out" 2>&1; missing=$?
SPATIALHUB_TRACK_MODULE="$scratch/foreign.so" run_track --mono-simulated > "$scratch/foreign.out" 2>&1; foreign=$?
SPATIALHUB_TRACK_MODULE="$scratch/bare.so" run_track --mono-simulated > "$scratch/bare.out" 2>&1; bare=$?
SPATIALHUB_TRACK_MODULE="$scratch/needs.so" run_track --mono-simulated > "$scratch/needs.out" 2>&1; needs=$?
set -e
check "with the module built beside the program the single-view arithmetic adds up" \
  '[ "$real" = 0 ] && grep -q "la cuenta cuadra" "$scratch/real.out" && ! grep -q "^\[rastreo\]" "$scratch/real.out"'
check "no module: said once in the log, and the command ends with 1" \
  '[ "$missing" = 1 ] && [ "$(grep -c "^\[rastreo\] head tracking is off, its module spatialhub-track.so is not installed" "$scratch/missing.out")" = 1 ] && grep -q "everything else works" "$scratch/missing.out"'
check "a module of another build is refused by name" \
  '[ "$foreign" = 1 ] && grep -q "^\[rastreo\] head tracking is off, its module belongs to another version (.*it is of build 0.0.1/1 and this program is $version/" "$scratch/foreign.out"'
check "a library without the table is refused" \
  '[ "$bare" = 1 ] && grep -q "^\[rastreo\] head tracking is off, its module belongs to another version (.*it has no spatialhub_track_module" "$scratch/bare.out"'
check "a module whose own library is gone: the loader's words and what to do" \
  '[ "$needs" = 1 ] && grep -q "^\[rastreo\] head tracking is off, its module could not be loaded (.*libspatialhub-test-gone.so" "$scratch/needs.out" && grep -q "spatialhub update" "$scratch/needs.out"'
check "--version without the module" 'SPATIALHUB_TRACK_MODULE="$scratch/none.so" "$program" --version | grep -qF "$version"'

# the incident itself: OpenCV's own files out of the loader's reach (the next OpenCV has other names), not only the module
if command -v bwrap > /dev/null; then
  hide=()
  while read -r file; do hide+=(--ro-bind /dev/null "$file"); done < <(ldd "$module" | awk '/libopencv_/ && $3 ~ /^\// {print $3}' | while read -r f; do readlink -f "$f"; done | sort -u)
  if [ "${#hide[@]}" -gt 0 ]; then
    set +e
    bwrap --dev-bind / / "${hide[@]}" "$program" --version > "$scratch/hidden-version.out" 2>&1; hidden_version=$?
    bwrap --dev-bind / / "${hide[@]}" "$program" ctl track --mono-simulated > "$scratch/hidden.out" 2>&1; hidden=$?
    set -e
    check "with OpenCV's files hidden the program still starts" '[ "$hidden_version" = 0 ] && grep -qF "$version" "$scratch/hidden-version.out"'
    check "and the tracker says OpenCV is what is missing" \
      '[ "$hidden" = 1 ] && grep -q "^\[rastreo\] head tracking is off, its module could not be loaded (.*libopencv" "$scratch/hidden.out"'
  else
    echo "skip   OpenCV's files were not found to hide them"
  fi
else
  echo "skip   no bwrap: OpenCV is not hidden from the program"
fi

# the real tracker through the module: the factory calibration and YuNet of this tree, twelve known points there and back
model=$repo/modelos/face_detection_yunet_2023mar.onnx
if [ -f "$model" ]; then
  synthetic=(--synthetic --calib-dir "$repo/calib" --track-model "$model")
  set +e
  run_track "${synthetic[@]}" > "$scratch/synthetic.out" 2> "$scratch/synthetic.err"; made=$?
  set -e
  check "the geometry's round trip runs through the module" '[ "$made" = 0 ] && [ "$(grep -c " px " "$scratch/synthetic.out")" = 12 ]'
  check "and every point comes back within a tenth of a pixel" \
    '[ "$(awk "/ px / { for (i = 1; i < NF; i++) if (\$(i + 1) == \"px\" && \$i + 0 > 0.1) bad++ } END { print bad + 0 }" "$scratch/synthetic.out")" = 0 ]'
  # three frames as the monitor's camera gives them (1280x480 MJPG) and their clock: decoding and detection, with no face
  recording=""
  if command -v ffmpeg > /dev/null; then
    mkdir -p "$scratch/recording"
    if ffmpeg -loglevel error -f lavfi -i "testsrc2=size=1280x480:rate=30" -frames:v 3 -start_number 0 -q:v 3 "$scratch/recording/%06d.jpg" 2> /dev/null; then
      printf '0.000\n0.033\n0.066\n' > "$scratch/recording/tiempos.txt"
      recording=$scratch/recording
    fi
  fi
  if [ -n "$recording" ]; then
    set +e
    run_track --repeat "$recording" --csv "$scratch/repeat.csv" --calib-dir "$repo/calib" --track-model "$model" > "$scratch/repeat.out" 2> "$scratch/repeat.err"; repeated=$?
    set -e
    check "a recording goes through decoding and detection" '[ "$repeated" = 0 ] && grep -q "^3 cuadros repetidos" "$scratch/repeat.out" && [ "$(wc -l < "$scratch/repeat.csv")" = 4 ]'
  else
    echo "skip   no ffmpeg to make a recording: decoding and detection are not run"
  fi
  if [ -n "$reference" ]; then
    ref_track() { "$reference" ctl track "$@"; }
    ref_track "${synthetic[@]}" > "$scratch/synthetic.ref" 2> /dev/null || true
    check "the geometry prints the same as the program linked with OpenCV" 'cmp -s "$scratch/synthetic.out" "$scratch/synthetic.ref"'
    ref_track --mono-simulated > "$scratch/real.ref" 2> /dev/null || true
    check "the single-view arithmetic too" 'cmp -s "$scratch/real.out" "$scratch/real.ref"'
    if [ -n "$recording" ]; then
      ref_track --repeat "$recording" --csv "$scratch/repeat.ref.csv" --calib-dir "$repo/calib" --track-model "$model" > "$scratch/repeat.ref" 2> /dev/null || true
      check "and the recording, frame by frame" 'cmp -s "$scratch/repeat.csv" "$scratch/repeat.ref.csv" && cmp -s "$scratch/repeat.out" "$scratch/repeat.ref"'
    fi
  fi
else
  echo "skip   no face model in this tree ($model): the real tracker is not run"
fi

[ "$failures" -eq 0 ] && echo "all passed" || { echo "$failures failed"; exit 1; }
