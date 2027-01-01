#!/usr/bin/env bash
# Builds and installs SpatialHub (binary, udev rule and calibration data).
set -euo pipefail

here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
if [ "${1:-}" = --native ]; then
  sh "$here/tools/install-native.sh" "${2:?Usage: install.sh --native PACKAGE}"
  # A direct package installation may leave an old user override ahead of /usr.
  if [[ "${2##*/}" != spatialhub-workshop-* && $EUID != 0 ]]; then
    helper=/usr/lib/odysseyvk/desktop-migration.sh
    check=--verify
    if /usr/bin/spatialhub service status >/dev/null 2>&1; then check=--running; fi
    # The package is installed. An entry that needs a look is reported, not an error.
    if ! bash "$helper" --prepare || ! bash "$helper" "$check"; then
      echo "[install] Desktop verification failed. Check with: bash $helper --verify" >&2
    fi
  fi
  exit 0
fi
cd "$here"
# (2.0) `install.sh --prebuilt DIR`: from a package already built (tools/paquete.sh; `spatialhub update` downloads it from GitHub): no
# dependencies to build with and no build; the rest is the same
prebuilt=""
deps=""
if [ "${1:-}" = "--prebuilt" ]; then
  [ -f "${2:-}/prefix" ] || { echo "install.sh --prebuilt: ${2:-} is not an unpacked package" >&2; exit 1; }
  prebuilt=$(cd "$2" && pwd)
  # (2.0) `--deps "a b"`: the libraries the package needs and the computer lacks, installed with the distribution's own manager (pacman,
  # apt, dnf or zypper) in the same password step. If it cannot, it ends with 3 and `spatialhub update` builds from the source instead
  if [ "${3:-}" = "--deps" ]; then
    deps=${4:-}
    case "$deps" in *[!A-Za-z0-9._+\ -]*) echo "install.sh --deps: not package names: $deps" >&2; exit 1 ;; esac
  fi
fi
if [ -z "$prebuilt" ]; then

# --- dependencies -----------------------------------------------------------
# (2.0) with this distribution's package manager, not only pacman (Rodolfo: «estima qué paquetes se deben meter en otras distros
# populares, recuerda que no todas usan pacman»). What the build needs or uses is looked for; if something is missing, the distribution's
# list is offered (each manager skips what is already there). Image-based systems (Bazzite, SteamOS) are not touched: a distrobox there.
# `install.sh --faltan`: only says what is missing (0 = nothing). ODYSSEYVK_DEPS=no: neither asked nor installed
faltan_deps() {
  local f=()
  command -v pkg-config >/dev/null 2>&1 || { echo pkg-config; return; }   # without it nothing can be looked for: the whole list goes
  for pc in glfw3 libcrypto vulkan wayland-client libpipewire-0.3 xkbcommon libpng freetype2 libjpeg mpv; do
    pkg-config --exists "$pc" || f+=("$pc")
  done
  pkg-config --exists opencv5 || pkg-config --exists 'opencv4 >= 4.8' || f+=("opencv")
  pkg-config --exists libonnxruntime || [ -f /usr/include/onnxruntime/onnxruntime_cxx_api.h ] || f+=("onnxruntime")
  # (2.8.5) the mpv player as well as its headers: `spatialhub play` hands files to it
  for p in cmake g++ glslangValidator wayland-scanner git curl ffmpeg mpv; do command -v "$p" >/dev/null 2>&1 || f+=("$p"); done
  [ -f /usr/include/spirv/unified1/spirv.hpp ] || f+=("spirv-headers")
  ls /usr/share/plasma-wayland-protocols/plasma-window-management.xml >/dev/null 2>&1 || f+=("plasma-wayland-protocols")
  # (2.4.1) with nothing missing, nothing: printf with an empty list still writes one empty line, `mapfile` took it as one missing thing, and
  # with everything installed the whole list was offered to pacman (Rodolfo, installing 2.4.1)
  ((${#f[@]})) && printf '%s\n' "${f[@]}"
  return 0
}
# the card's maker, for onnxruntime's flavour where there are several (Arch)
tarjeta() {
  local v
  for v in /sys/class/drm/card*/device/vendor; do
    case "$(cat "$v" 2>/dev/null)" in 0x10de) echo nvidia; return ;; 0x1002) echo amd ;; esac
  done
}
# the distribution's list, with only what its repositories have
lista_deps() {
  local gestor=$1 cand=() p
  case "$gestor" in
    pacman)
      case "$(tarjeta | head -n 1)" in nvidia) ort=onnxruntime-cuda ;; amd) ort=onnxruntime-rocm ;; *) ort=onnxruntime-cpu ;; esac
      cand=(base-devel cmake pkgconf git curl ffmpeg zstd glfw openssl vulkan-icd-loader vulkan-headers glslang spirv-headers wayland libglvnd
            plasma-wayland-protocols wayland-protocols libpipewire systemd-libs libxkbcommon libpng freetype2 libjpeg-turbo mpv opencv "$ort" qt6-base)
      for p in "${cand[@]}"; do pacman -Si "$p" >/dev/null 2>&1 && echo "$p"; done ;;
    apt)
      cand=(build-essential cmake pkgconf git curl ffmpeg zstd libglfw3-dev libglfw3-wayland libssl-dev libvulkan-dev glslang-tools spirv-headers
            libwayland-dev libegl-dev libgles-dev plasma-wayland-protocols wayland-protocols libpipewire-0.3-dev libsystemd-dev libxkbcommon-dev
            libpng-dev libfreetype-dev libjpeg-dev libmpv-dev mpv libopencv-dev libonnxruntime-dev qt6-base-dev)
      for p in "${cand[@]}"; do apt-cache show "$p" >/dev/null 2>&1 && echo "$p"; done ;;
    dnf)
      cand=(gcc-c++ libstdc++-static cmake pkgconf-pkg-config git curl zstd glfw-devel openssl-devel vulkan-loader-devel vulkan-headers glslang spirv-headers-devel
            wayland-devel libglvnd-devel plasma-wayland-protocols wayland-protocols-devel pipewire-devel systemd-devel libxkbcommon-devel
            libpng-devel freetype-devel libjpeg-turbo-devel mpv-devel mpv opencv-devel onnxruntime-devel qt6-qtbase-devel)
      command -v ffmpeg >/dev/null 2>&1 || cand+=(/usr/bin/ffmpeg)
      printf '%s\n' "${cand[@]}" ;;   # dnf skips what it does not have (--skip-unavailable)
    zypper)
      cand=(gcc-c++ cmake pkgconf-pkg-config git curl zstd glfw-devel libopenssl-devel vulkan-devel vulkan-headers glslang-devel spirv-headers
            wayland-devel Mesa-libEGL-devel Mesa-libGLESv2-devel Mesa-libGLESv3-devel plasma-wayland-protocols wayland-protocols-devel pipewire-devel systemd-devel
            libxkbcommon-devel libpng16-compat-devel freetype2-devel libjpeg8-devel mpv-devel mpv opencv-devel onnxruntime-devel qt6-widgets-devel)
      command -v ffmpeg >/dev/null 2>&1 || echo /usr/bin/ffmpeg
      for p in "${cand[@]}"; do zypper -q info "$p" 2>/dev/null | grep -q "^Name" && echo "$p"; done ;;
  esac
}
gestor_deps() {
  if [ -e /run/ostree-booted ] || command -v steamos-readonly >/dev/null 2>&1; then echo inmutable
  elif command -v pacman >/dev/null 2>&1; then echo pacman
  elif command -v apt-get >/dev/null 2>&1; then echo apt
  elif command -v dnf >/dev/null 2>&1; then echo dnf
  elif command -v zypper >/dev/null 2>&1; then echo zypper
  fi
}
# `install.sh --deps-only`: installs them without asking and ends (the GitHub build uses it, as root in each distribution's container)
solo_deps=""
[ "${1:-}" = "--deps-only" ] && solo_deps=1
# 2.6.32: the option is English only; refused rather than read as a full install
[ "${1:-}" = "--solo-dependencias" ] && { echo "install.sh: --solo-dependencias is now --deps-only" >&2; exit 2; }
if [ "${1:-}" = "--faltan" ]; then
  f=$(faltan_deps)
  [ -z "$f" ] && exit 0
  echo "$f"
  exit 1
fi
mapfile -t missing < <(faltan_deps | grep -v '^$')
if ((${#missing[@]})) && [ "${ODYSSEYVK_DEPS:-}" != no ]; then
  gestor=$(gestor_deps)
  echo "Missing build dependencies (some features are optional): ${missing[*]}"
  case "$gestor" in
    inmutable)
      echo "  This system is read-only. Build in a Fedora or Arch distrobox and install the dependencies listed there." ;;
    "")
      echo "  Install the dependencies listed above using your distribution’s package manager." ;;
    *)
      mapfile -t lista < <(lista_deps "$gestor")
      case "$gestor" in
        pacman) orden=(pacman -S --needed --noconfirm "${lista[@]}") ;;
        apt) orden=(apt-get install -y "${lista[@]}") ;;
        dnf) orden=(dnf install -y --skip-unavailable "${lista[@]}") ;;
        zypper) orden=(zypper --non-interactive install "${lista[@]}") ;;
      esac
      echo "  Using $gestor: ${orden[*]}"
      respuesta=n   # without a terminal (spatialhub update) nothing is installed: only said, so that no password is asked at each update
      if [ -n "$solo_deps" ]; then respuesta=s
      elif [ -t 0 ]; then read -r -p "Install them now? [Y/n] " respuesta || respuesta=n; [ -n "$respuesta" ] || respuesta=s; fi
      case "$respuesta" in [nN]*) ;; *) ${ODYSSEYVK_SUDO-sudo} "${orden[@]}" || echo "  Some dependencies could not be installed. Continuing with the available features." ;; esac ;;
  esac
  # what cannot be done without (the optional ones only take features away)
  for req in glfw3 libcrypto vulkan; do
    pkg-config --exists "$req" || { echo "Missing required build dependency: $req" >&2; exit 1; }
  done
  for req in cmake g++ glslangValidator; do
    command -v "$req" >/dev/null 2>&1 || { echo "Missing required build dependency: $req" >&2; exit 1; }
  done
  [ -f /usr/include/spirv/unified1/spirv.hpp ] || { echo "Missing required SPIR-V headers (spirv-headers)" >&2; exit 1; }
fi
[ -z "$solo_deps" ] || exit 0

# --- build ------------------------------------------------------------------
# (v1.17) Quietly: all the detail goes to build/compilacion.log and of the configuration only SpatialHub's lines saying what
# it brings (the 2D to 3D converter, the settings window) and the warnings come out; if something fails, the errors do.
# Before, hundreds of compiler warnings came out, which scared whoever was installing without saying anything.
# ODYSSEYVK_VERBOSO=1 leaves everything in sight, as before.
if [ -n "${ODYSSEYVK_VERBOSO:-}" ]; then
  cmake -S "$here" -B "$here/build" -DCMAKE_BUILD_TYPE=Release
  cmake --build "$here/build" -j"$(nproc)"
else
  mkdir -p "$here/build"
  log="$here/build/compilacion.log"
  fallo() {
    echo "Build failed. Full log: $log. Last messages:" >&2
    { grep -E -i -B2 -A3 'error|no se encontr|not found' "$log" || cat "$log"; } | tail -n 40 >&2
    exit 1
  }
  cmake -S "$here" -B "$here/build" -DCMAKE_BUILD_TYPE=Release > "$log" 2>&1 || fallo
  { grep -E '^-- (ONNX Runtime|Sin ONNX|OpenCV|Sin OpenCV|Ventana de ajustes|sin xdg-shell|sin fractional)' "$log" | sed 's/^-- /  /'
    grep -E -A3 '^CMake Warning' "$log"; } || true
  echo "Building SpatialHub (see build/compilacion.log for details)…"
  cmake --build "$here/build" -j"$(nproc)" >> "$log" 2>&1 || fallo
  echo "Build complete"
fi

fi
# --- install ----------------------------------------------------------------
echo
# ODYSSEYVK_SUDO=pkexec is used by `spatialhub update` (v0.95): it asks for the password in a desktop window instead
# of the terminal. A single request for the binary, the udev rule and the data.
su=${ODYSSEYVK_SUDO:-sudo}
echo "Administrator access ($su) is required to install the binary, udev rule and calibration data."
if [ -n "$prebuilt" ]; then
  prefix=$(cat "$prebuilt/prefix")
  instalar="sh '$here/tools/instalar-paquete.sh' '$prebuilt'"
  capas_de="$prebuilt/capa"
else
  prefix=$(sed -n 's/^CMAKE_INSTALL_PREFIX:[^=]*=//p' "$here/build/CMakeCache.txt")
  instalar="cmake --install '$here/build'"
  capas_de="$here/build/capa/instalada"
fi
prefix=${prefix:-/usr/local}
# (v1.18) before installing, what is there now is kept to be able to go back (tools/versiones.sh: the last two stay in
# $prefix/lib/odysseyvk/anteriores; `spatialhub rollback` gives them back). With the same password as the installation.
# «funcionaba»: the service notes in ~/.local/state/odysseyvk/funcionaba the binary with which there was a minute of 3D
# (its checksum, not its version number: many binaries come out of one version)
ver_ahora=""
actual="$prefix/bin/spatialhub"
[ -x "$actual" ] || actual="$prefix/bin/odysseyvk"   # installs from before the rename
[ -x "$actual" ] && ver_ahora=$("$actual" --version 2>/dev/null | awk 'NR==1{print $2}') || true
funcionaba=no
[ -n "$ver_ahora" ] && grep -qxF "$(cksum < "$actual")" "${XDG_STATE_HOME:-$HOME/.local/state}/odysseyvk/funcionaba" 2>/dev/null && funcionaba=si
guardar=":"
[ -n "$ver_ahora" ] && guardar="sh '$here/tools/versiones.sh' guardar '$prefix' '$ver_ahora' $funcionaba || echo 'Warning: could not save the previous version'"
# (v1.64) the permission for the viewer's queue, given here with the same password (src/linux/priority.cpp says what it does): an installation
# that replaces the file takes it away, and one that leaves it as it was does not. (v1.68) real time over a video and high over a game are
# the defaults, so it is given unless both were taken off (src/priority_choice.h, the same rules), and then it is taken away
permiso="setcap -r '$prefix/lib/odysseyvk/odysseyvk-priority' 2>/dev/null || true"
# (v1.87) the settings are in spatialhub; where they still have the old name, they are read from there: the program moves them on starting
conf_dir=${XDG_CONFIG_HOME:-$HOME/.config}/spatialhub
[ -d "$conf_dir" ] || [ ! -d "${conf_dir%/*}/odysseyvk" ] || conf_dir=${conf_dir%/*}/odysseyvk
elegida() { sed -n "s/^[[:space:]]*$1[[:space:]]*=[[:space:]]*\([A-Za-z_]*\).*/\1/p" "$conf_dir/serve.conf" 2>/dev/null | tail -n 1 | tr 'A-Z' 'a-z' || true; }
antigua=$(elegida exp_prioridad)
video=$(elegida prioridad_video)
juego=$(elegida prioridad_juego)
case "$video" in normal|alta|tiempo_real) ;; *) video=$antigua ;; esac
case "$juego" in normal|alta|tiempo_real) ;; *) juego=$antigua ;; esac
if [ "$video" != normal ] || [ "$juego" != normal ]; then
  permiso="setcap cap_sys_nice=p '$prefix/lib/odysseyvk/odysseyvk-priority' || echo 'notice: no setcap, the viewer goes with the normal priority on the card'"
fi
# (v1.65) EdgeSync (the lights under the screen, over DDC/CI) needs the i2c-dev module: only for whoever turned it on
luces=":"
if grep -qE '^[[:space:]]*edgesync[[:space:]]*=[[:space:]]*(si|on|1)' "$conf_dir/serve.conf" 2>/dev/null; then
  luces="install -m 644 '$here/config/modules-load-odysseyvk.conf' /etc/modules-load.d/odysseyvk.conf; modprobe i2c-dev || true"
fi
# (v1.95) without udev's tool (another device manager) the rules are read at the next start
reglas="{ ! command -v udevadm >/dev/null 2>&1 || udevadm control --reload-rules || true; }"
dependencias=":"
if [ -n "$deps" ]; then
  if command -v pacman >/dev/null 2>&1; then dependencias="pacman -S --needed --noconfirm $deps || exit 3"
  elif command -v apt-get >/dev/null 2>&1; then dependencias="DEBIAN_FRONTEND=noninteractive apt-get install -y $deps || exit 3"
  elif command -v dnf >/dev/null 2>&1; then dependencias="dnf install -y $deps || exit 3"
  elif command -v zypper >/dev/null 2>&1; then dependencias="zypper --non-interactive install $deps || exit 3"
  else dependencias="exit 3"
  fi
fi
# (2.6.29) commands are English only: the panel and workshop aliases an earlier install left are removed, but only while
# they are still the links it made. The hidden `odysseyvk` link stays one more version for old launch options.
alias_links="for pair in odysseyvk-panel:spatialhub-panel odysseyvk-ajustes:spatialhub-workshop; do \
  [ \"\$(readlink '$prefix/bin/'\"\${pair%%:*}\" 2>/dev/null)\" = \"\${pair#*:}\" ] && rm -f '$prefix/bin/'\"\${pair%%:*}\"; done; true"
$su sh -c "$dependencias; $guardar; $instalar && $reglas && { $alias_links; } && { $permiso; } && { $luces; }"

# --- background service (per user, without sudo) -----------------------------
unit_dir=${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user

mkdir -p "$conf_dir"
[ -f "$conf_dir/serve.conf" ] || cp "$here/config/serve.conf" "$conf_dir/serve.conf"
# (v1.95) under any init system (src/service.h): with systemd, its unit; without it (OpenRC, runit, dinit, s6...), with the desktop's session
como=$("$prefix/bin/spatialhub" service install --unit "$here/systemd/odysseyvk-serve.service") || true
# and running already, with the version just installed (v0.97: before, it stayed stopped until the next login or until
# somebody started it by hand; if it was running, it restarts with the new one)
desktop_check=--verify
if "$prefix/bin/spatialhub" service restart >/dev/null 2>&1; then
  desktop_check=--running
  echo "service installed, enabled and running (${como:-?})"
else
  echo "service installed and enabled for the next session (it could not be started now: spatialhub service start)"
fi

# --- the Vulkan layer of DLSS's depth (v1.13): its manifest, per user -------------
# Only loaded in the games that carry `ODYSSEYVK=1` in their launch options (Steam).
capas=${XDG_DATA_HOME:-$HOME/.local/share}/vulkan/implicit_layer.d
mkdir -p "$capas"
cp -f "$capas_de/VkLayer_odysseyvk_capa.json" "$capas/VkLayer_odysseyvk_capa.json"
if [ -f "$capas_de/VkLayer_odysseyvk_capa32.json" ]; then
  cp -f "$capas_de/VkLayer_odysseyvk_capa32.json" "$capas/VkLayer_odysseyvk_capa32.json"
else
  rm -f "$capas/VkLayer_odysseyvk_capa32.json"
fi
# (v1.18) MAKO's frame generation, counted: the counter (explicit: only the meta-layer loads it) and the meta-layer that puts
# [the layer, MAKO, the counter] with ODYSSEYVK_CONTAR_MAKO=1 (Integraciones writes it with ODYSSEYVK and MAKO set)
explicitas=${XDG_DATA_HOME:-$HOME/.local/share}/vulkan/explicit_layer.d
mkdir -p "$explicitas"
cp -f "$capas_de/VkLayer_odysseyvk_contador.json" "$explicitas/VkLayer_odysseyvk_contador.json"
cp -f "$capas_de/VkLayer_odysseyvk_mako_contado.json" "$capas/VkLayer_odysseyvk_mako_contado.json"
echo "DLSS depth layer installed. Add ODYSSEYVK=1 to the game launch options in Steam."

# (v1.96) the desktop's wallpaper, for whoever has it: its package as it is now (the program puts it when it is turned on)
fondo=${XDG_DATA_HOME:-$HOME/.local/share}/plasma/wallpapers/org.spatialhub.wallpaper
if [ -d "$fondo" ]; then
  rm -rf "$fondo"
  cp -r "$here/plasma/org.spatialhub.wallpaper" "$fondo"
fi

# --- the icon and the menu launcher (per user, without sudo) ------------------
datos=${XDG_DATA_HOME:-$HOME/.local/share}
for carpeta in "$here"/assets/hicolor/*x*/apps; do
  if [ -d "$carpeta" ]; then
    tam=$(basename "$(dirname "$carpeta")")
    mkdir -p "$datos/icons/hicolor/$tam/apps"
    cp -f "$carpeta/spatialhub.png" "$datos/icons/hicolor/$tam/apps/spatialhub.png"
    ln -sfn spatialhub.png "$datos/icons/hicolor/$tam/apps/odysseyvk.png"
  fi
done
# the scalable and the symbolic (monochrome) versions of the same mark
for variante in scalable:spatialhub.svg symbolic:spatialhub-symbolic.svg; do
  carpeta=${variante%%:*}; fichero=${variante#*:}
  if [ -f "$here/assets/hicolor/$carpeta/apps/$fichero" ]; then
    mkdir -p "$datos/icons/hicolor/$carpeta/apps"
    cp -f "$here/assets/hicolor/$carpeta/apps/$fichero" "$datos/icons/hicolor/$carpeta/apps/$fichero"
  fi
done
mkdir -p "$datos/applications"
# The menu launcher opens the settings window. It used to do `spatialhub play %F`, and pressing it without a file behind
# leaves %F empty: the viewer answers "falta el archivo" and exits with code 2, so the menu icon opened nothing. The
# association with videos lives apart, in odysseyvk-play.desktop (NoDisplay, it does not appear in the menu).
# Bind both desktop IDs to this prefix, including the legacy taskbar icon.
# A service restart by itself cannot confirm what the next menu click opens.
desktop_ok=true
if ! bash "$prefix/lib/odysseyvk/desktop-migration.sh" --prepare ||
   ! bash "$prefix/lib/odysseyvk/desktop-migration.sh" "$desktop_check"; then
  desktop_ok=false
  echo "[install] Installed the files but could not verify the desktop. Check with: bash $prefix/lib/odysseyvk/desktop-migration.sh --verify" >&2
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
  gtk-update-icon-cache -q -t -f "$datos/icons/hicolor" || true
fi
update-desktop-database "$datos/applications" 2>/dev/null || true
# (3.2.8) the open KDE programs (task bar, menu) keep the icons they already drew: KIconLoader's signal reloads them
if command -v dbus-send >/dev/null 2>&1 && [ -n "${DBUS_SESSION_BUS_ADDRESS:-}" ]; then
  dbus-send --session --type=signal /KIconLoader org.kde.KIconLoader.iconChanged int32:0 >/dev/null 2>&1 || true
fi
if "$desktop_ok"; then echo "Installed the SpatialHub icon and launchers in $datos"; fi

# --- the old name (odyssey3d): turn off and remove what gets in the way -------
# Since v0.57 everything is called odysseyvk. The old service has to be turned off: two watchers looking at the same
# windows fight over the lens and the panel. The rest is kept apart.
if [ -f "$unit_dir/odyssey3d-serve.service" ]; then
  systemctl --user disable --now odyssey3d-serve.service >/dev/null 2>&1 || true   # (only systemd ever had it)
  rm -f "$unit_dir/odyssey3d-serve.service"
  echo "Disabled and removed the legacy service: odyssey3d-serve.service"
fi
rm -f "$datos/applications/odyssey3d.desktop"
if [ -e "$prefix/bin/odyssey3d" ] || [ -e "$prefix/bin/odyssey3d-ajustes" ]; then
  # (v1.13) through $su like the rest: with `spatialhub update` there is no terminal and `sudo` cannot ask for the password
  $su mkdir -p "$prefix/bin/viejo-odyssey3d"
  for b in odyssey3d odyssey3d-ajustes; do
    if [ -e "$prefix/bin/$b" ]; then
      $su mv "$prefix/bin/$b" "$prefix/bin/viejo-odyssey3d/$b"
    fi
  done
  echo "Saved legacy binaries in $prefix/bin/viejo-odyssey3d"
fi
if [ -f /etc/udev/rules.d/70-odyssey-3d.rules ]; then
  $su rm -f /etc/udev/rules.d/70-odyssey-3d.rules
  echo "Removed the legacy udev rule (current rule: 70-odysseyvk.rules)"
fi

cat <<'EOF'

SpatialHub is installed. On first launch, earlier odyssey3d calibration,
models and profiles are copied to the existing odysseyvk data directories.

If new USB permissions are needed, reconnect the monitor's USB-B cable.
Running udevadm trigger on the monitor disconnects its lens, scaler and camera.

Check the installation with spatialhub doctor.
Play a video with spatialhub play video_sbs.mkv.

Window watcher commands:
  spatialhub service start
  spatialhub service stop
  spatialhub service disable
  spatialhub service log -f
  spatialhub service status
EOF
# Existing updaters already use pkexec. Reserve 4 for incomplete desktop
# updates and keep direct manual installs usable with custom launchers.
if ! "$desktop_ok" && [[ "$su" == pkexec ]]; then exit 4; fi
