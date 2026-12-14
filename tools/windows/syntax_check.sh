#!/usr/bin/env bash
# Front-end check of Windows-only sources on a Linux machine, without MSVC or the Windows SDK: clang parses them for
# x86_64-pc-windows-msvc against Wine's Windows headers (/usr/include/wine/windows) and the C/C++ library headers Wine ships
# (/usr/include/wine/msvcrt). It catches syntax, type and missing-declaration errors; it does not link, and Wine's headers
# can differ in small ways from the SDK's, so the Windows CI job (.github/workflows/windows.yml) is still the real build.
#
#   tools/windows/syntax_check.sh                 every file listed below
#   tools/windows/syntax_check.sh FILE.cpp ...    only those
#   SHADERSP=BUILD/shadersp tools/windows/syntax_check.sh src/weft.cpp   files that include generated shader headers
#   ARCH=x86 tools/windows/syntax_check.sh FILE.cpp ...   as the 32-bit hook build (i686-pc-windows-msvc)
#
# Needs clang and Wine's development headers (the `wine` package on Arch-based systems ships them).
set -eu
cd "$(dirname "$0")/../.."
wine=/usr/include/wine
if [[ ! -f $wine/windows/d3d11.h || ! -d $wine/msvcrt ]]; then
  echo "syntax_check: Wine's headers are not in $wine (install Wine with its headers)" >&2
  exit 2
fi
scratch=$(mktemp -d /tmp/spatialhub-winsyntax-XXXXXX)
trap 'rm -rf -- "$scratch"' EXIT
# only the Vulkan headers from the host: -nostdinc keeps the Linux C library out
mkdir -p "$scratch/inc"
ln -s /usr/include/vulkan "$scratch/inc/vulkan"
[[ -d /usr/include/vk_video ]] && ln -s /usr/include/vk_video "$scratch/inc/vk_video"
spirv=$(dirname "$(find /usr/include -name spirv.hpp -path '*unified1*' 2>/dev/null | head -1)")

files=("$@")
if [[ ${#files[@]} -eq 0 ]]; then
  mapfile -t files < <(ls src/windows/dx/*.cpp 2>/dev/null; echo tools/windows/core_check.cpp)
fi

target=x86_64-pc-windows-msvc
[[ ${ARCH:-x64} == x86 ]] && target=i686-pc-windows-msvc
fail=0
for f in "${files[@]}"; do
  std=c++17
  [[ $f == third_party/* ]] && std=c++20
  if ! clang++ -fsyntax-only --target=$target -fms-extensions -fms-compatibility -std=$std \
      -Wall -Wno-unused-parameter -Wno-unknown-pragmas -Wno-pragma-pack -Wno-nonportable-include-path \
      -nostdinc -isystem "$wine/msvcrt" -isystem "$wine/windows" -isystem "$(clang -print-resource-dir)/include" \
      -isystem "$scratch/inc" ${spirv:+-isystem "$spirv"} \
      -DNOMINMAX -DWIN32_LEAN_AND_MEAN -D_CRT_SECURE_NO_WARNINGS -D_USE_MATH_DEFINES -D_WIN32_WINNT=0x0A00 \
      -DODYSSEYVK_VERSION='"0"' -Isrc -Icapa -Ithird_party/reshadefx ${SHADERSP:+-I"$SHADERSP"} "$f"; then
    echo "syntax_check: FAIL $f"
    fail=1
  else
    echo "syntax_check: ok   $f"
  fi
done
exit $fail
