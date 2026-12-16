#!/usr/bin/env bash
set -eu
driver=$(realpath "$1")
profile=$(realpath "$2")
out=$(realpath "$3")
w="${4:-1920}"
exec nice -n 12 bwrap --unshare-all --die-with-parent --new-session --clearenv \
  --ro-bind /usr /usr --symlink usr/bin /bin --symlink usr/lib /lib --symlink usr/lib /lib64 \
  --dev /dev --proc /proc --tmpfs /tmp --dir /bench --dir /sw --ro-bind /etc/fonts /etc/fonts \
  --setenv PATH /usr/bin --setenv HOME /tmp/home --setenv TMPDIR /tmp --setenv XDG_RUNTIME_DIR /tmp/run \
  --setenv WINEPREFIX /tmp/prefix --setenv WINEDEBUG -all --setenv VK_LOADER_LAYERS_DISABLE '~implicit~' \
  --setenv WINEDLLOVERRIDES 'vulkan-1=n;mscoree,mshtml,winemenubuilder.exe,winex11.drv,winewayland.drv=d' \
  --ro-bind "$PWD/win-render.exe" /bench/render.exe --ro-bind "$driver/vk_swiftshader.dll" /bench/vulkan-1.dll \
  --ro-bind "$driver" /sw --ro-bind "$profile" /profile --bind "$out" /results \
  --setenv VK_DRIVER_FILES 'Z:\sw\vk_swiftshader_icd.json' --setenv VK_ICD_FILENAMES 'Z:\sw\vk_swiftshader_icd.json' \
  --chdir /bench /bin/sh -c '
set -eu
mkdir -p /tmp/home /tmp/run
chmod 700 /tmp/run
test ! -e /dev/dri && test ! -e /dev/nvidia0 && test ! -e /dev/dxg
test ! -e /dev/bus/usb && test ! -e /tmp/.X11-unix
timeout 95 wine "Z:\bench\render.exe" "$1" "Z:\results"
wineserver -w
' sh "$w"
