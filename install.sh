#!/usr/bin/env bash
# Builds and installs odysseyvk (binary, udev rule and calibration data).
set -euo pipefail

here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
cd "$here"
# (2.0) `install.sh --prebuilt DIR`: from a package already built (tools/paquete.sh; `odysseyvk update` downloads it from GitHub): no
# dependencies to build with and no build; the rest is the same
prebuilt=""
deps=""
if [ "${1:-}" = "--prebuilt" ]; then
  [ -f "${2:-}/prefix" ] || { echo "install.sh --prebuilt: ${2:-} is not an unpacked package" >&2; exit 1; }
  prebuilt=$(cd "$2" && pwd)
  # (2.0) `--deps "a b"`: the libraries the package needs and the computer lacks, installed with pacman in the same password step. If
  # pacman cannot, it ends with 3 and `odysseyvk update` builds from the source instead
  if [ "${3:-}" = "--deps" ]; then
    deps=${4:-}
    case "$deps" in *[!a-z0-9._+\ -]*) echo "install.sh --deps: not package names: $deps" >&2; exit 1 ;; esac
  fi
fi
if [ -z "$prebuilt" ]; then

# --- dependencies -----------------------------------------------------------
missing=()
for pc in glfw3 libcrypto; do
  pkg-config --exists "$pc" || missing+=("$pc")
done
# (v1.18) the compiler of the ReShade effects (third_party/reshadefx) outputs SPIR-V with Khronos's headers
[ -f /usr/include/spirv/unified1/spirv.hpp ] || missing+=("spirv-headers")
opt=()
pkg-config --exists mpv    || opt+=("mpv (hace falta para `play`)")
pkg-config --exists libpng || opt+=("libpng (mapas de corrección del panel)")
if ((${#missing[@]})); then
  echo "faltan dependencias: ${missing[*]}" >&2
  echo "  sudo pacman -S --needed cmake gcc pkgconf glfw openssl libpng mpv spirv-headers" >&2
  exit 1
fi
if ((${#opt[@]})); then
  echo "aviso: sin estas el binario pierde funciones:" >&2
  printf '  - %s\n' "${opt[@]}" >&2
fi

# --- build ------------------------------------------------------------------
# (v1.17) Quietly: all the detail goes to build/compilacion.log and of the configuration only OdysseyVK's lines saying what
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
    echo "la compilación falló; el registro entero está en $log. Lo último:" >&2
    { grep -E -i -B2 -A3 'error|no se encontr|not found' "$log" || cat "$log"; } | tail -n 40 >&2
    exit 1
  }
  cmake -S "$here" -B "$here/build" -DCMAKE_BUILD_TYPE=Release > "$log" 2>&1 || fallo
  { grep -E '^-- (ONNX Runtime|Sin ONNX|Ventana de ajustes|sin xdg-shell|sin fractional)' "$log" | sed 's/^-- /  /'
    grep -E -A3 '^CMake Warning' "$log"; } || true
  echo "compilando OdysseyVK (unos minutos; el detalle queda en build/compilacion.log)…"
  cmake --build "$here/build" -j"$(nproc)" >> "$log" 2>&1 || fallo
  echo "compilado"
fi

fi
# --- install ----------------------------------------------------------------
echo
# ODYSSEYVK_SUDO=pkexec is used by `odysseyvk actualizar` (v0.95): it asks for the password in a desktop window instead
# of the terminal. A single request for the binary, the udev rule and the data.
su=${ODYSSEYVK_SUDO:-sudo}
echo "se va a pedir la clave ($su) para instalar el binario, la regla udev y los datos de calibración"
if [ -n "$prebuilt" ]; then
  prefix=$(cat "$prebuilt/prefix")
  instalar="sh '$here/tools/instalar-paquete.sh' '$prebuilt'"
  capas_de="$prebuilt/capa"
else
  prefix=$(sed -n 's/^CMAKE_INSTALL_PREFIX:INTERNAL=//p' "$here/build/CMakeCache.txt")
  instalar="cmake --install '$here/build'"
  capas_de="$here/build/capa/instalada"
fi
prefix=${prefix:-/usr/local}
# (v1.18) before installing, what is there now is kept to be able to go back (tools/versiones.sh: the last two stay in
# $prefix/lib/odysseyvk/anteriores; `odysseyvk volver` gives them back). With the same password as the installation.
# «funcionaba»: the service notes in ~/.local/state/odysseyvk/funcionaba the binary with which there was a minute of 3D
# (its checksum, not its version number: many binaries come out of one version)
ver_ahora=""
[ -x "$prefix/bin/odysseyvk" ] && ver_ahora=$("$prefix/bin/odysseyvk" --version 2>/dev/null | awk 'NR==1{print $2}') || true
funcionaba=no
[ -n "$ver_ahora" ] && grep -qxF "$(cksum < "$prefix/bin/odysseyvk")" "${XDG_STATE_HOME:-$HOME/.local/state}/odysseyvk/funcionaba" 2>/dev/null && funcionaba=si
guardar=":"
[ -n "$ver_ahora" ] && guardar="sh '$here/tools/versiones.sh' guardar '$prefix' '$ver_ahora' $funcionaba || echo 'aviso: no se pudo guardar la versión anterior'"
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
[ -z "$deps" ] || dependencias="pacman -S --needed --noconfirm $deps || exit 3"
$su sh -c "$dependencias; $guardar; $instalar && $reglas && { $permiso; } && { $luces; }"

# --- background service (per user, without sudo) -----------------------------
unit_dir=${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user

mkdir -p "$conf_dir"
[ -f "$conf_dir/serve.conf" ] || cp "$here/config/serve.conf" "$conf_dir/serve.conf"
# (v1.95) under any init system (src/service.h): with systemd, its unit; without it (OpenRC, runit, dinit, s6...), with the desktop's session
como=$("$prefix/bin/odysseyvk" service install --unit "$here/systemd/odysseyvk-serve.service") || true
# and running already, with the version just installed (v0.97: before, it stayed stopped until the next login or until
# somebody started it by hand; if it was running, it restarts with the new one)
if "$prefix/bin/odysseyvk" service restart >/dev/null 2>&1; then
  echo "service installed, enabled and running (${como:-?})"
else
  echo "service installed and enabled for the next session (it could not be started now: odysseyvk service start)"
fi

# --- the Vulkan layer of DLSS's depth (v1.13): its manifest, per user -------------
# Only loaded in the games that carry `ODYSSEYVK=1` in their launch options (Steam).
capas=${XDG_DATA_HOME:-$HOME/.local/share}/vulkan/implicit_layer.d
mkdir -p "$capas"
cp -f "$capas_de/VkLayer_odysseyvk_capa.json" "$capas/VkLayer_odysseyvk_capa.json"
# (v1.18) MAKO's frame generation, counted: the counter (explicit: only the meta-layer loads it) and the meta-layer that puts
# [the layer, MAKO, the counter] with ODYSSEYVK_CONTAR_MAKO=1 (Integraciones writes it with ODYSSEYVK and MAKO set)
explicitas=${XDG_DATA_HOME:-$HOME/.local/share}/vulkan/explicit_layer.d
mkdir -p "$explicitas"
cp -f "$capas_de/VkLayer_odysseyvk_contador.json" "$explicitas/VkLayer_odysseyvk_contador.json"
cp -f "$capas_de/VkLayer_odysseyvk_mako_contado.json" "$capas/VkLayer_odysseyvk_mako_contado.json"
echo "capa de la profundidad de DLSS puesta: añade ODYSSEYVK=1 a las opciones de lanzamiento del juego en Steam"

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
    cp -f "$carpeta/odysseyvk.png" "$datos/icons/hicolor/$tam/apps/odysseyvk.png"
  fi
done
mkdir -p "$datos/applications"
# The menu launcher opens the settings window. It used to do `odysseyvk play %F`, and pressing it without a file behind
# leaves %F empty: the viewer answers "falta el archivo" and exits with code 2, so the menu icon opened nothing. The
# association with videos lives apart, in odysseyvk-play.desktop (NoDisplay, it does not appear in the menu).
cp -f "$here/odysseyvk.desktop" "$datos/applications/odysseyvk.desktop"
cp -f "$here/odysseyvk-play.desktop" "$datos/applications/odysseyvk-play.desktop"
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
  gtk-update-icon-cache -q -t -f "$datos/icons/hicolor" || true
fi
update-desktop-database "$datos/applications" 2>/dev/null || true
echo "icono y dos lanzadores del menú puestos en $datos (Icon=odysseyvk)"

# --- the old name (odyssey3d): turn off and remove what gets in the way -------
# Since v0.57 everything is called odysseyvk. The old service has to be turned off: two watchers looking at the same
# windows fight over the lens and the panel. The rest is kept apart.
if [ -f "$unit_dir/odyssey3d-serve.service" ]; then
  systemctl --user disable --now odyssey3d-serve.service >/dev/null 2>&1 || true   # (only systemd ever had it)
  rm -f "$unit_dir/odyssey3d-serve.service"
  echo "servicio viejo apagado y quitado: odyssey3d-serve.service"
fi
rm -f "$datos/applications/odyssey3d.desktop"
if [ -e "$prefix/bin/odyssey3d" ] || [ -e "$prefix/bin/odyssey3d-ajustes" ]; then
  # (v1.13) through $su like the rest: with `odysseyvk actualizar` there is no terminal and `sudo` cannot ask for the password
  $su mkdir -p "$prefix/bin/viejo-odyssey3d"
  for b in odyssey3d odyssey3d-ajustes; do
    if [ -e "$prefix/bin/$b" ]; then
      $su mv "$prefix/bin/$b" "$prefix/bin/viejo-odyssey3d/$b"
    fi
  done
  echo "los binarios del nombre viejo se guardaron en $prefix/bin/viejo-odyssey3d"
fi
if [ -f /etc/udev/rules.d/70-odyssey-3d.rules ]; then
  $su rm -f /etc/udev/rules.d/70-odyssey-3d.rules
  echo "regla udev del nombre viejo quitada (la nueva es 70-odysseyvk.rules)"
fi

cat <<'EOF'

Instalado. Los datos del nombre viejo (config/odyssey3d, .local/state/odyssey3d y
.local/share/odyssey3d, con la calibración, las redes y los perfiles) se copian solos la
primera vez que arranca odysseyvk: a partir de ahí viven en las carpetas .../odysseyvk.
Lo del nombre viejo no se borra, por si quieres volver atrás.

Para que los permisos surtan efecto:

  * NO ejecutes `udevadm trigger` sobre el monitor: reinicializa su hub interno y
    desconecta la lente, el scaler y la cámara hasta que vuelvas a conectar el USB.
  * En su lugar, desenchufa y vuelve a enchufar el cable USB-B del monitor
    (o apágalo y enciéndelo).

Comprueba con:  odysseyvk doctor
Reproduce con:  odysseyvk play tu_video_sbs.mkv

Servicio de ventanas (avisa cuando algo se pone a pantalla completa y lo pone en 3D):
  odysseyvk service start      # start it now
  odysseyvk service stop       # stop it
  odysseyvk service disable    # not with the session
  odysseyvk service log -f     # what it does
  odysseyvk service status     # what starts it (systemd, OpenRC, runit, dinit, s6...)
  ~/.config/spatialhub/serve.conf   # ignorar apps, tiempo del aviso, modo
EOF
