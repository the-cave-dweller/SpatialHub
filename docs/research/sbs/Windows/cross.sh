set -eu
: "${CXX:?Set CXX to x86_64-w64-mingw32-clang++}"
: "${WIN_INC:?Set WIN_INC to a Windows Vulkan include directory}"
: "${VK_IMPORT:?Set VK_IMPORT to the Vulkan import library}"
cc="$CXX"
opts=(-std=c++20 -O1 -w -ffunction-sections -fdata-sections -DNOMINMAX -DWIN32_LEAN_AND_MEAN -D_CRT_SECURE_NO_WARNINGS -D_USE_MATH_DEFINES -D_WIN32_WINNT=0x0A00 -Iwintree/src/windows/posix_include -Iwintree/src -Iwintree/third_party/reshadefx -Iwinobj -isystem "$WIN_INC" -isystem /usr/include/spirv/unified1)
opts+=(-fno-char8_t)
case "$1" in wintree/src/*|link) opts+=(-include toolchain.hpp -std=c++17);; *) opts+=(-include share.h -DSH_DENYWR=_SH_DENYWR);; esac
if test "$1" = link; then
   "$cc" "${opts[@]}" win-render.cpp winobj/*.o -static -Wl,--gc-sections "$VK_IMPORT" -lshell32 -lole32 -ladvapi32 -luser32 -lversion -lwinpthread -lws2_32 -lshlwapi -luuid -o win-render.exe
else
   "$cc" "${opts[@]}" -c "$1" -o "winobj/$(basename "$1" .cpp).o"
fi
