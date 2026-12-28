cmake_minimum_required(VERSION 3.16)
project(SpatialHub C CXX)

# (v1.18) The platform. What talks to the desktop and the devices goes behind an interface of src/ (wm.h, capture.h,
# overlay.h, atajos.h, notify.h, bandeja.h, mpris.h, camera.h, lens.h, scaler.h, ircam.h, plataforma.h) and its
# implementation lives in its folder: src/linux is the only one made. Another platform needs a sister folder with those
# same files (docs/PORT-WINDOWS.md and docs/PORT-MAC.md say what goes in each one and what is still mixed in the common
# code). What Linux and macOS share for being POSIX is in src/posix: of the lens, everything but finding its port; of
# plataforma.h, launching a loose program. That is why those two pieces are a list and not a file.
if (APPLE)
  message(FATAL_ERROR "La plataforma de macOS no esta hecha. De src/posix le sirven lens.cpp y plataforma.cpp; faltan en "
                      "src/mac: wm, capture, overlay, atajos, notify, bandeja, mpris, camera, lens_puerto, scaler, ircam y "
                      "plataforma. Ver docs/PORT-MAC.md")
elseif (UNIX)
  set(PLAT src/linux)
  set(PLAT_PLATAFORMA ${PLAT}/plataforma.cpp src/posix/plataforma.cpp)
  set(PLAT_LENS ${PLAT}/lens_puerto.cpp src/posix/lens.cpp)
else()
  message(FATAL_ERROR "Solo esta hecha la plataforma de Linux (src/linux y src/posix). Para esta hacen falta las "
                      "implementaciones de wm, capture, overlay, atajos, notify, bandeja, mpris, camera, lens, scaler, "
                      "ircam y plataforma: ver docs/PORT-WINDOWS.md")
endif()
file(READ "${CMAKE_SOURCE_DIR}/VERSION" ODYSSEYVK_VERSION_STRING)
string(STRIP "${ODYSSEYVK_VERSION_STRING}" ODYSSEYVK_VERSION_STRING)
# If the VERSION file changes, it has to be configured again: otherwise the binary keeps the old version (we saw it: with
# VERSION at 0.26 the installed one said 0.25).
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS VERSION)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# (v1.17) without -Wmissing-field-initializers: Vulkan's and Wayland's structures are written on purpose with their first
# field (VkImageCreateInfo ii{VK_STRUCTURE_TYPE_...}) and the rest at zero; that warning came out 554 times per build
add_compile_options(-Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)

find_package(PkgConfig REQUIRED)
pkg_check_modules(GLFW REQUIRED glfw3)
pkg_check_modules(CRYPTO REQUIRED libcrypto)
pkg_check_modules(MPV mpv)          # optional: wallpaper and screen saver videos (headers only: libmpv is loaded at run time)
pkg_check_modules(PNG libpng)      # optional: the panel's correction maps
pkg_check_modules(FREETYPE freetype2)  # optional: font atlas for the interface
pkg_check_modules(WAYLAND_CLIENT wayland-client)   # window watching / capture
pkg_check_modules(ATTRACT egl glesv2 wayland-egl)   # optional: the covers of the panel at rest (src/linux/attract_gl.cpp)
# (2.0) and GLES 3's header, which openSUSE ships apart (Mesa-libGLESv3-devel)
if(ATTRACT_FOUND)
  include(CheckIncludeFileCXX)
  set(CMAKE_REQUIRED_INCLUDES ${ATTRACT_INCLUDE_DIRS})
  check_include_file_cxx(GLES3/gl3.h HAVE_GLES3_HEADER)
  if(NOT HAVE_GLES3_HEADER)
    message(STATUS "Sin GLES3/gl3.h: sin las caratulas en reposo")
    set(ATTRACT_FOUND OFF)
  endif()
endif()
pkg_check_modules(WAYLAND_CURSOR wayland-cursor)   # optional: the theme's arrow over the panel and its veil
pkg_check_modules(PIPEWIRE libpipewire-0.3)        # optional: the capture's frames
pkg_check_modules(LIBSYSTEMD libsystemd)           # optional: notice through the portal (sd-bus)
# (v1.95) without systemd, the same library comes with elogind or on its own (basu)
if(NOT LIBSYSTEMD_FOUND)
  pkg_check_modules(LIBSYSTEMD libelogind)
endif()
if(NOT LIBSYSTEMD_FOUND)
  pkg_check_modules(LIBSYSTEMD basu)
  if(LIBSYSTEMD_FOUND)
    add_compile_definitions(HAVE_BASU=1)
  endif()
endif()
pkg_check_modules(XKBCOMMON xkbcommon)             # optional: which symbol Shift+number gives (global shortcuts)
pkg_check_modules(VULKAN REQUIRED vulkan)          # all the drawing goes through Vulkan
pkg_check_modules(OPENCV opencv5)   # optional: head tracking (face, eyes, triangulation)
# (2.0) or OpenCV 4 from 4.8 on (YuNet 2023's model asks for it), what Fedora, openSUSE, Debian and Ubuntu have: the same calls, with the
# triangulation in calib3d instead of OpenCV 5's geometry
set(OPENCV_3D opencv_geometry)
if(NOT OPENCV_FOUND)
  pkg_check_modules(OPENCV opencv4>=4.8)
  set(OPENCV_3D opencv_calib3d opencv_flann)   # (2.0) calib3d's templates reach flann: named, or openSUSE's linker misses it
endif()
if(OPENCV_FOUND)
  message(STATUS "OpenCV ${OPENCV_VERSION}: seguimiento de la cabeza")
else()
  message(STATUS "Sin OpenCV 5 ni OpenCV 4.8 o mas: sin seguimiento de la cabeza")
endif()

# --- 2D to 3D converter (optional): ONNX Runtime + a depth model --------
# With ONNX Runtime for CUDA (package onnxruntime-cuda) a 518x518 frame comes out in some 7 milliseconds on an NVIDIA
# card; without a card it is done with the CPU and is much slower.
# (2.0) through pkg-config's libonnxruntime first (Arch, Fedora, openSUSE, Debian and Ubuntu 26.04 have it), and also a folder of its own,
# as in Microsoft's tarball (-DCMAKE_PREFIX_PATH=...)
# (3.6.28) Headers only: the library is not linked, it is opened at run time (src/ort_runtime.h). Linked, the program asked
# for the version node of the release it was built with (OrtGetApiBase@VERS_1.29.0), which ONNX Runtime renames in every
# release: the first update of the library left `spatialhub` unable to start. ORT_LIB is only looked for to tell the
# program the folder it was in, for a library outside the loader's path.
option(ODYSSEYVK_ORT "the 2D-to-3D converter with ONNX Runtime, when its headers are there" ON)
pkg_check_modules(ORT_PC libonnxruntime)
find_path(ORT_INC NAMES onnxruntime_cxx_api.h HINTS ${ORT_PC_INCLUDE_DIRS} PATH_SUFFIXES onnxruntime onnxruntime/core/session)
find_library(ORT_LIB NAMES onnxruntime HINTS ${ORT_PC_LIBRARY_DIRS})

# --- shaders: GLSL -> SPIR-V -> C++ header -------------------------------------
# They are compiled during the build itself and embedded as bytes: the program carries no shader files and has no paths
# to look for.
find_program(GLSLANG glslangValidator)
if(NOT GLSLANG)
  message(FATAL_ERROR "Falta glslangValidator (paquetes glslang o shaderc): sin el no se compilan los shaders Vulkan")
endif()
set(SP_DIR ${CMAKE_BINARY_DIR}/shadersp)
file(MAKE_DIRECTORY ${SP_DIR})
set(SP_FILES
  "fs.vert|fsVertSpv"
  "probe.frag|probeFragSpv"
  "weave.vert|weaveVertSpv"
  "weave.frag|weaveFragSpv"
  "weave.frag|weaveRefineFragSpv"
  "weave.frag|weaveFullSourceFragSpv"
  "weave.frag|weaveDesktopFragSpv"
  "weave.frag|weaveFlatFragSpv"
  "weave.frag|weaveFlatPlainFragSpv"
  "hud.vert|hudVertSpv"
  "hud.frag|hudFragSpv"
  "cursor.frag|cursorFragSpv"
  "native_out.frag|nativeOutFragSpv"
  "vista_colour.frag|vistaColourFragSpv"
  "mesh.vert|meshVertSpv"
  "mesh.frag|meshFragSpv"
  "card.vert|cardVertSpv"
  "card.frag|cardFragSpv"
  "efx_prof.frag|efxProfFragSpv"
  "see_split.comp|seeSplitCompSpv"
  # Weft, our own frame generation (src/weft.h): compute shaders
  "weft_luma.comp|weftLumaCompSpv"
  "weft_down.comp|weftDownCompSpv"
  "weft_search.comp|weftSearchCompSpv"
  "weft_median.comp|weftMedianCompSpv"
  "weft_fill.comp|weftFillCompSpv"
  "weft_project.comp|weftProjectCompSpv"
  "weft_compose.comp|weftComposeCompSpv"
  "weft_scene.comp|weftSceneCompSpv"
  "weft_region.comp|weftRegionCompSpv"
)
set(SP_GEN "")
foreach(entry ${SP_FILES})
  string(REPLACE "|" ";" partes "${entry}")
  list(GET partes 0 archivo)
  list(GET partes 1 variable)
  get_filename_component(nombre "${archivo}" NAME_WE)
  set(shader_defines "")
  set(shader_extra "")
  if(archivo STREQUAL "weave.frag" OR archivo STREQUAL "see_split.comp")
    set(shader_extra "${CMAKE_SOURCE_DIR}/shaders/see_drag.glsl")
  endif()
  if(variable STREQUAL "weaveRefineFragSpv")
    set(nombre "weave_refine")
    set(shader_defines "-DSPATIALHUB_REFINE_PASS=1")
  elseif(variable STREQUAL "weaveFlatPlainFragSpv")
    set(nombre "weave_flat_plain")
    set(shader_defines "-DSPATIALHUB_FLAT_OUTPUT=1" "-DSPATIALHUB_FLAT_PLAIN=1")
  elseif(variable STREQUAL "weaveFlatFragSpv")
    set(nombre "weave_flat")
    set(shader_defines "-DSPATIALHUB_FLAT_OUTPUT=1")
  elseif(variable STREQUAL "weaveDesktopFragSpv")
    set(nombre "weave_desktop")
    set(shader_defines "-DSPATIALHUB_FULL_SOURCE_WEAVE=1" "-DSPATIALHUB_DESKTOP_WEAVE=1")
  elseif(variable STREQUAL "weaveFullSourceFragSpv")
    set(nombre "weave_full_source")
    set(shader_defines "-DSPATIALHUB_FULL_SOURCE_WEAVE=1")
  endif()
  get_filename_component(extension "${archivo}" EXT)
  string(SUBSTRING "${extension}" 1 -1 extension)
  set(spv "${SP_DIR}/${nombre}_${extension}.spv")
  set(hdr "${SP_DIR}/${nombre}_${extension}_sp.h")
  add_custom_command(
    OUTPUT "${hdr}"
    COMMAND ${GLSLANG} -V ${shader_defines} "${CMAKE_SOURCE_DIR}/shaders/${archivo}" -o "${spv}"
    COMMAND ${CMAKE_COMMAND} -DSRC=${spv} -DNAME=${variable} -DDST=${hdr} -P "${CMAKE_SOURCE_DIR}/cmake/embed.cmake"
    DEPENDS ${shader_extra} "${CMAKE_SOURCE_DIR}/shaders/${archivo}" "${CMAKE_SOURCE_DIR}/cmake/embed.cmake"
    COMMENT "compilando shaders/${archivo} a SPIR-V")
  list(APPEND SP_GEN "${hdr}")
endforeach()
# (2.8.0) where the screen savers' scenes are downloaded from: the folder that holds their ABI folders (<abi>/index). Empty: the plugins
# repository's backgrounds/scenes (src/linux/screensavers.cpp, base())
set(SPATIALHUB_SCENES_URL "" CACHE STRING "base URL of the downloadable screen-saver scenes")
if(SPATIALHUB_SCENES_URL)
  add_compile_definitions(SPATIALHUB_SCENES_URL="${SPATIALHUB_SCENES_URL}")
endif()
# (1.98) the screen savers that go inside the program: already compiled (tools/screensavers.py). (2.8.2) Their sources and the downloadable
# scenes live in the plugins repository (backgrounds/scenes); only these six compiled ones stay here, in assets/scenes
foreach(n bubbles snow stars lights ball recorded)
  set(hdr "${SP_DIR}/${n}_spv.h")
  add_custom_command(
    OUTPUT "${hdr}"
    COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_SOURCE_DIR}/assets/scenes/${n}.spv -DNAME=${n}Spv -DDST=${hdr} -P "${CMAKE_SOURCE_DIR}/cmake/embed.cmake"
    DEPENDS "${CMAKE_SOURCE_DIR}/assets/scenes/${n}.spv" "${CMAKE_SOURCE_DIR}/cmake/embed.cmake")
  list(APPEND SP_GEN "${hdr}")
endforeach()
add_custom_target(shaders ALL DEPENDS ${SP_GEN})

# --- (v1.16) the letters of the vkDaedalus-style interface: Barlow (SIL Open Font License, see
# assets/fuentes/OFL-Barlow.txt), inside the program like the shaders
set(FUENTES_GEN "")
foreach(entry "Barlow-Regular.ttf|kBarlowNormal" "Barlow-SemiBold.ttf|kBarlowSemi")
  string(REPLACE "|" ";" partes "${entry}")
  list(GET partes 0 archivo)
  list(GET partes 1 variable)
  set(hdr "${SP_DIR}/${variable}.h")
  add_custom_command(
    OUTPUT "${hdr}"
    COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_SOURCE_DIR}/assets/fuentes/${archivo} -DNAME=${variable} -DDST=${hdr} -P "${CMAKE_SOURCE_DIR}/cmake/embed.cmake"
    DEPENDS "${CMAKE_SOURCE_DIR}/assets/fuentes/${archivo}" "${CMAKE_SOURCE_DIR}/cmake/embed.cmake"
    COMMENT "metiendo ${archivo} en el programa")
  list(APPEND FUENTES_GEN "${hdr}")
endforeach()
add_custom_target(fuentes ALL DEPENDS ${FUENTES_GEN})

# --- KWin protocols (windows and capture) -------------------------------------
# XMLs of the plasma-wayland-protocols package. LGPL-2.1-or-later: we generate them when the build starts and do not
# ship them with the program.
set(PROTO_PROTOCOLS plasma-window-management zkde-screencast-unstable-v1)
set(PROTO_DIR ${CMAKE_BINARY_DIR}/proto)
set(PROTO_GEN "")
if(WAYLAND_CLIENT_FOUND)
  find_program(WAYLAND_SCANNER wayland-scanner)
  find_file(PLASMA_WM_XML NAMES plasma-window-management.xml
            PATHS /usr/share/plasma-wayland-protocols /usr/local/share/plasma-wayland-protocols)
  if(NOT WAYLAND_SCANNER OR NOT PLASMA_WM_XML)
    message(WARNING "Faltan wayland-scanner o plasma-wayland-protocols: el servicio de ventanas a pantalla completa no se compilara")
    set(WAYLAND_CLIENT_FOUND OFF)
  else()
    get_filename_component(PLASMA_PROTO_DIR ${PLASMA_WM_XML} DIRECTORY)
    set(PROTO_XML_plasma-window-management ${PLASMA_PROTO_DIR}/plasma-window-management.xml)
    set(PROTO_XML_zkde-screencast-unstable-v1 ${PLASMA_PROTO_DIR}/zkde-screencast-unstable-v1.xml)
    find_file(PRESENTATION_TIME_XML NAMES presentation-time.xml
              PATHS /usr/share/wayland-protocols/stable/presentation-time /usr/local/share/wayland-protocols/stable/presentation-time)
    if(PRESENTATION_TIME_XML)
      set(PROTO_XML_presentation-time ${PRESENTATION_TIME_XML})
      list(APPEND PROTO_PROTOCOLS presentation-time)
      add_compile_definitions(HAVE_PRESENTATION_FEEDBACK=1)
    endif()
    # (2.0) Plasma's shell: the place of Full 3D mode's window, above what is at full screen too
    if(EXISTS ${PLASMA_PROTO_DIR}/plasma-shell.xml)
      set(PROTO_XML_plasma-shell ${PLASMA_PROTO_DIR}/plasma-shell.xml)
      list(APPEND PROTO_PROTOCOLS plasma-shell)
      add_compile_definitions(HAVE_PLASMA_SHELL=1)
    endif()
    # KWin's blur behind the pill and the settings panel (v0.91)
    if(EXISTS ${PLASMA_PROTO_DIR}/blur.xml)
      set(PROTO_XML_blur ${PLASMA_PROTO_DIR}/blur.xml)
      list(APPEND PROTO_PROTOCOLS blur)
      add_compile_definitions(HAVE_KWIN_BLUR=1)
    endif()
    # (v1.18) and through the common protocol, ext-background-effect-v1: Plasma 6.8's KWin no longer announces its own
    # above (MEASURED: not a mention in its binaries), so v0.91's blur never got to be seen
    find_file(EXT_FONDO_XML NAMES ext-background-effect-v1.xml
              PATHS /usr/share/wayland-protocols/staging/ext-background-effect
                    /usr/local/share/wayland-protocols/staging/ext-background-effect)
    if(EXT_FONDO_XML)
      set(PROTO_XML_ext-background-effect-v1 ${EXT_FONDO_XML})
      list(APPEND PROTO_PROTOCOLS ext-background-effect-v1)
      add_compile_definitions(HAVE_EXT_FONDO=1)
    endif()
    # (v1.18) a surface's opacity, set by the compositor (alpha-modifier-v1): the panel opens with a single painting and
    # it is the compositor that fades it (and, with the viewport, brings it down)
    find_file(ALFA_MOD_XML NAMES alpha-modifier-v1.xml
              PATHS /usr/share/wayland-protocols/staging/alpha-modifier
                    /usr/local/share/wayland-protocols/staging/alpha-modifier)
    if(ALFA_MOD_XML)
      set(PROTO_XML_alpha-modifier-v1 ${ALFA_MOD_XML})
      list(APPEND PROTO_PROTOCOLS alpha-modifier-v1)
      add_compile_definitions(HAVE_ALFA_MOD=1)
    endif()
    # (v1.59) moving the mouse to the middle of the screen when it is taken with its key (pointer-warp-v1)
    find_file(POINTER_WARP_XML NAMES pointer-warp-v1.xml
              PATHS /usr/share/wayland-protocols/staging/pointer-warp
                    /usr/local/share/wayland-protocols/staging/pointer-warp)
    if(POINTER_WARP_XML)
      set(PROTO_XML_pointer-warp-v1 ${POINTER_WARP_XML})
      list(APPEND PROTO_PROTOCOLS pointer-warp-v1)
      add_compile_definitions(HAVE_POINTER_WARP=1)
    endif()
    # wlr-layer-shell is not in the wayland-protocols package: we carry it ourselves
    # (the copy is swaybg's, MIT; see protocols/LEEME.txt).
    set(PROTO_XML_wlr-layer-shell-unstable-v1 ${CMAKE_SOURCE_DIR}/protocols/wlr-layer-shell-unstable-v1.xml)
    list(APPEND PROTO_PROTOCOLS wlr-layer-shell-unstable-v1)
    # layer-shell mentions xdg_popup in get_popup, so the generated code links against
    # xdg-shell's interface even if we never use that request
    find_file(XDG_SHELL_XML NAMES xdg-shell.xml
              PATHS /usr/share/wayland-protocols/stable/xdg-shell /usr/local/share/wayland-protocols/stable/xdg-shell)
    if(XDG_SHELL_XML)
      set(PROTO_XML_xdg-shell ${XDG_SHELL_XML})
      list(APPEND PROTO_PROTOCOLS xdg-shell)
    else()
      message(STATUS "sin xdg-shell.xml: layer-shell no se puede generar")
    endif()
    # fractional scale: it makes the interface look sharp when the desktop is, say, at
    # 150 %. If the distribution does not bring it, the integer scale is used.
    find_file(WP_FRACTIONAL_XML NAMES fractional-scale-v1.xml
              PATHS /usr/share/wayland-protocols/staging/fractional-scale)
    # the monitor's logical size (zxdg_output) is the only reliable way to know the
    # real scale: with the desktop at 150 % wl_output announces integer scale 2
    find_file(XDG_OUTPUT_XML NAMES xdg-output-unstable-v1.xml
              PATHS /usr/share/wayland-protocols/unstable/xdg-output)
    if(XDG_OUTPUT_XML)
      set(PROTO_XML_xdg-output-unstable-v1 ${XDG_OUTPUT_XML})
      list(APPEND PROTO_PROTOCOLS xdg-output-unstable-v1)
    endif()
    find_file(WP_VIEWPORTER_XML NAMES viewporter.xml
              PATHS /usr/share/wayland-protocols/stable/viewporter)
    if(WP_FRACTIONAL_XML AND WP_VIEWPORTER_XML)
      set(PROTO_XML_fractional-scale-v1 ${WP_FRACTIONAL_XML})
      set(PROTO_XML_viewporter ${WP_VIEWPORTER_XML})
      list(APPEND PROTO_PROTOCOLS fractional-scale-v1 viewporter)
      add_compile_definitions(HAVE_FRACTIONAL_SCALE=1)
    else()
      message(STATUS "sin fractional-scale/viewporter: la superposicion usara la escala entera del monitor")
    endif()
    # (1.98) how long the computer has not been used, for the screen savers
    find_file(EXT_IDLE_XML NAMES ext-idle-notify-v1.xml
              PATHS /usr/share/wayland-protocols/staging/ext-idle-notify /usr/local/share/wayland-protocols/staging/ext-idle-notify)
    if(EXT_IDLE_XML)
      set(PROTO_XML_ext-idle-notify-v1 ${EXT_IDLE_XML})
      list(APPEND PROTO_PROTOCOLS ext-idle-notify-v1)
      add_compile_definitions(HAVE_IDLE_NOTIFY=1)
    endif()
    # (2.0) the controller's on-screen keyboard is KWin's input method: it is told when a text field gets the focus
    find_file(INPUT_METHOD_XML NAMES input-method-unstable-v1.xml
              PATHS /usr/share/wayland-protocols/unstable/input-method /usr/local/share/wayland-protocols/unstable/input-method)
    if(INPUT_METHOD_XML)
      set(PROTO_XML_input-method-unstable-v1 ${INPUT_METHOD_XML})
      list(APPEND PROTO_PROTOCOLS input-method-unstable-v1)
      add_compile_definitions(HAVE_INPUT_METHOD=1)
    endif()
    # (2.6.20) the card the compositor composites on: the main device of linux-dmabuf's default feedback (v4)
    find_file(LINUX_DMABUF_XML NAMES linux-dmabuf-v1.xml
              PATHS /usr/share/wayland-protocols/stable/linux-dmabuf /usr/local/share/wayland-protocols/stable/linux-dmabuf)
    if(LINUX_DMABUF_XML)
      set(PROTO_XML_linux-dmabuf-v1 ${LINUX_DMABUF_XML})
      list(APPEND PROTO_PROTOCOLS linux-dmabuf-v1)
      add_compile_definitions(HAVE_LINUX_DMABUF=1)
    endif()
    foreach(p ${PROTO_PROTOCOLS})
      add_custom_command(
        OUTPUT ${PROTO_DIR}/${p}-client-protocol.h ${PROTO_DIR}/${p}-protocol.c
        COMMAND ${CMAKE_COMMAND} -E make_directory ${PROTO_DIR}
        COMMAND ${WAYLAND_SCANNER} client-header ${PROTO_XML_${p}} ${PROTO_DIR}/${p}-client-protocol.h
        COMMAND ${WAYLAND_SCANNER} private-code ${PROTO_XML_${p}} ${PROTO_DIR}/${p}-protocol.c
        DEPENDS ${PROTO_XML_${p}}
        COMMENT "generando ${p} (wayland-scanner)")
      list(APPEND PROTO_GEN ${PROTO_DIR}/${p}-protocol.c)
    endforeach()
  endif()
endif()

find_package(OpenMP)

# (v1.18) the ReShade FX compiler (Patrick Mours / crosire, BSD-3; LICENSE.md next to it), in vkDaedalus's version with its
# fixes (subprojects/reshade-7bf9de8b): ReShade's .fx effects in the viewer. Only the SPIR-V part
find_path(SPIRV_HEADERS_DIR spirv.hpp PATH_SUFFIXES spirv/unified1)
if(NOT SPIRV_HEADERS_DIR)
  message(FATAL_ERROR "faltan las cabeceras de SPIR-V (sudo pacman -S spirv-headers)")
endif()
add_library(reshadefx STATIC
  third_party/reshadefx/effect_codegen_spirv.cpp
  third_party/reshadefx/effect_expression.cpp
  third_party/reshadefx/effect_lexer.cpp
  third_party/reshadefx/effect_parser_exp.cpp
  third_party/reshadefx/effect_parser_stmt.cpp
  third_party/reshadefx/effect_preprocessor.cpp
  third_party/reshadefx/effect_symbol_table.cpp)
set_target_properties(reshadefx PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON POSITION_INDEPENDENT_CODE ON)
target_include_directories(reshadefx PUBLIC third_party/reshadefx PRIVATE ${SPIRV_HEADERS_DIR})
target_compile_options(reshadefx PRIVATE -w)

add_executable(odysseyvk
  src/main.cpp
  src/profjuego.cpp
  src/util.cpp ${PLAT_PLATAFORMA} ${PLAT}/entorno.cpp ${PLAT}/service.cpp ${PLAT}/compositor_card.cpp
  ${PLAT}/cpu_placement.cpp
  src/ajuste.cpp
  src/sha3.c
  ${PLAT_LENS}
  ${PLAT}/scaler.cpp
  ${PLAT}/ircam.cpp
  src/calib.cpp
  src/ddc.cpp
  ${PLAT}/camera.cpp
  src/panel.cpp
  src/glutil.cpp
  src/pngsave.cpp
  src/weave.cpp
  src/testsrc.cpp
  src/wallvideo.cpp
  src/glimport.cpp
  src/viewer.cpp
  src/vkdev.cpp
  src/vkprobe.cpp
  src/vkweave.cpp
  src/forge_sink_wire.cpp
  src/forge_sink_socket.cpp
  src/forge_sink_vk.cpp
  src/forge_sink_source.cpp
  src/neural_stage.cpp
  src/scene_pass.cpp
  src/vkui.cpp
  src/video_previews.cpp
  src/session.cpp
  src/vkview.cpp
  ${PLAT}/mpris.cpp
  ${PLAT}/atajos.cpp
  ${PLAT}/gamepad.cpp
  ${PLAT}/virtual_input.cpp
  ${PLAT}/teclado.cpp
  ${PLAT}/teclado_link.cpp
  src/barra.cpp
  src/preferencias.cpp
  src/monitor.cpp
  src/mako.cpp
  src/mako_instalar.cpp
  src/fgvideo.cpp
  src/weft.cpp
  src/weft_remote.cpp
  src/weft_compose.cpp
  src/integraciones.cpp
  src/stores.cpp
  src/accounts.cpp
  src/json_mini.cpp
  ${PLAT}/lockscreen.cpp
  src/anticheat.cpp
  src/efectos.cpp
  src/efectos_vk.cpp
  src/see_split.cpp
  src/efectos_fuentes.cpp
  src/capasajenas.cpp
  src/panel_ajustes.cpp
  src/idioma.cpp
  src/depth.cpp
  src/hoyos.cpp
)

add_dependencies(odysseyvk shaders fuentes)

target_compile_definitions(odysseyvk PRIVATE ODYSSEYVK_VERSION="${ODYSSEYVK_VERSION_STRING}")

if(WAYLAND_CLIENT_FOUND)
  target_sources(odysseyvk PRIVATE ${PLAT}/wm.cpp ${PLAT}/depth_preview.cpp ${PLAT}/desk_session.cpp ${PLAT}/desk_panels.cpp ${PLAT}/full3d_kde.cpp ${PLAT}/saver_windows.cpp ${PLAT}/window_shots.cpp ${PLAT}/wallpaper.cpp ${PLAT}/screensavers.cpp ${PLAT}/idle.cpp ${PLAT}/saver.cpp ${PLAT}/overlay.cpp ${PLAT}/attract_gl.cpp ${PLAT}/kde_corners.cpp ${PROTO_GEN})
  if(PIPEWIRE_FOUND)
    target_sources(odysseyvk PRIVATE ${PLAT}/capture.cpp ${PLAT}/see_through.cpp)
    target_compile_definitions(odysseyvk PRIVATE HAVE_CAPTURE=1)
  endif()
  target_compile_definitions(odysseyvk PRIVATE HAVE_WAYLAND_WM=1)
endif()

target_include_directories(odysseyvk PRIVATE src ${GLFW_INCLUDE_DIRS} ${CRYPTO_INCLUDE_DIRS} ${PROTO_DIR} ${SP_DIR} ${VULKAN_INCLUDE_DIRS})
if(OpenMP_CXX_FOUND)
  target_link_libraries(odysseyvk PRIVATE OpenMP::OpenMP_CXX)
endif()

target_link_libraries(odysseyvk PRIVATE reshadefx ${GLFW_LIBRARIES} ${CRYPTO_LIBRARIES} ${VULKAN_LIBRARIES} GL EGL pthread m)
if(WAYLAND_CLIENT_FOUND)
  target_include_directories(odysseyvk PRIVATE ${WAYLAND_CLIENT_INCLUDE_DIRS})
  target_link_libraries(odysseyvk PRIVATE ${WAYLAND_CLIENT_LIBRARIES})
  if(WAYLAND_CURSOR_FOUND)
    target_include_directories(odysseyvk PRIVATE ${WAYLAND_CURSOR_INCLUDE_DIRS})
    target_link_libraries(odysseyvk PRIVATE ${WAYLAND_CURSOR_LIBRARIES})
    target_compile_definitions(odysseyvk PRIVATE HAVE_WAYLAND_CURSOR=1)
  endif()
endif()
if(PIPEWIRE_FOUND)
  target_include_directories(odysseyvk PRIVATE ${PIPEWIRE_INCLUDE_DIRS} ${SPA_INCLUDE_DIRS})
  target_link_libraries(odysseyvk PRIVATE ${PIPEWIRE_LIBRARIES})
  target_compile_definitions(odysseyvk PRIVATE HAVE_PIPEWIRE=1)
endif()
if(LIBSYSTEMD_FOUND)
  target_sources(odysseyvk PRIVATE ${PLAT}/notify.cpp ${PLAT}/bandeja.cpp)
  target_include_directories(odysseyvk PRIVATE ${LIBSYSTEMD_INCLUDE_DIRS})
  target_link_libraries(odysseyvk PRIVATE ${LIBSYSTEMD_LIBRARIES})
  target_compile_definitions(odysseyvk PRIVATE HAVE_SDBUS=1)
endif()
if(XKBCOMMON_FOUND)
  target_include_directories(odysseyvk PRIVATE ${XKBCOMMON_INCLUDE_DIRS})
  target_link_libraries(odysseyvk PRIVATE ${XKBCOMMON_LIBRARIES})
  target_compile_definitions(odysseyvk PRIVATE HAVE_XKBCOMMON=1)
endif()

# (2.8.5) Not linked: src/wallvideo.cpp opens libmpv with dlopen on the first wallpaper or screen saver video, so the core
# starts without it and its libraries, and `spatialhub play` runs the mpv player. mpv is an optional package.
if(MPV_FOUND)
  target_include_directories(odysseyvk PRIVATE ${MPV_INCLUDE_DIRS})
  target_link_libraries(odysseyvk PRIVATE ${CMAKE_DL_LIBS})
  target_compile_definitions(odysseyvk PRIVATE HAVE_MPV=1)
endif()
if(FREETYPE_FOUND)
  target_include_directories(odysseyvk PRIVATE ${FREETYPE_INCLUDE_DIRS})
  target_link_libraries(odysseyvk PRIVATE ${FREETYPE_LIBRARIES})
  target_compile_definitions(odysseyvk PRIVATE HAVE_FREETYPE=1)
endif()

if(OPENCV_FOUND)
  # (3.6.28) OpenCV is not linked into the program. The head tracker and the face watcher, the only code that calls it, are a
  # module the program opens the first time it needs them (src/track_module.h): OpenCV's libraries are renamed with every minor
  # release, and a program linked with them stops starting the day the distribution brings the next one. The module shows one
  # symbol, its table; the program's side is src/track_facade.cpp.
  add_library(spatialhub-track MODULE src/track.cpp src/face_watch.cpp src/track_module.cpp)   # (2.7.9) face_watch: «Caras con detalle»
  set_target_properties(spatialhub-track PROPERTIES PREFIX "" CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
  target_include_directories(spatialhub-track PRIVATE src)
  target_include_directories(spatialhub-track SYSTEM PRIVATE ${OPENCV_INCLUDE_DIRS})   # (v1.17) its warnings are not ours
  target_link_directories(spatialhub-track PRIVATE ${OPENCV_LIBRARY_DIRS})
  target_link_libraries(spatialhub-track PRIVATE opencv_objdetect opencv_dnn ${OPENCV_3D} opencv_imgcodecs opencv_imgproc opencv_photo opencv_core pthread)
  target_compile_definitions(spatialhub-track PRIVATE HAVE_OPENCV=1 ODYSSEYVK_VERSION="${ODYSSEYVK_VERSION_STRING}")
  install(TARGETS spatialhub-track LIBRARY DESTINATION lib/odysseyvk)
  target_sources(odysseyvk PRIVATE src/track_facade.cpp src/trackfeed.cpp)
  target_link_libraries(odysseyvk PRIVATE ${CMAKE_DL_LIBS})
  add_dependencies(odysseyvk spatialhub-track)   # run from the build tree, the program finds it beside itself
  target_compile_definitions(odysseyvk PRIVATE HAVE_OPENCV=1)
endif()

# (v1.16) the covers of Juegos are read with libjpeg (without OpenCV: that way the light panel does not load it)
pkg_check_modules(JPEG libjpeg)
if(JPEG_FOUND)
  target_include_directories(odysseyvk PRIVATE ${JPEG_INCLUDE_DIRS})
  target_link_libraries(odysseyvk PRIVATE ${JPEG_LIBRARIES})
  target_compile_definitions(odysseyvk PRIVATE HAVE_JPEG=1)
elseif(OPENCV_FOUND)
  # (3.6.28) without libjpeg the covers are read with OpenCV, and then the program itself is linked with it after all
  message(STATUS "No libjpeg: the covers are read with OpenCV, and the program itself is linked with it")
  target_include_directories(odysseyvk SYSTEM PRIVATE ${OPENCV_INCLUDE_DIRS})
  target_link_directories(odysseyvk PRIVATE ${OPENCV_LIBRARY_DIRS})
  target_link_libraries(odysseyvk PRIVATE opencv_imgcodecs opencv_imgproc opencv_core)
  target_compile_definitions(odysseyvk PRIVATE HAVE_OPENCV_IMAGES=1)
endif()
if(PNG_FOUND)
  target_include_directories(odysseyvk PRIVATE ${PNG_INCLUDE_DIRS})
  target_link_libraries(odysseyvk PRIVATE ${PNG_LIBRARIES})
  target_compile_definitions(odysseyvk PRIVATE HAVE_PNG=1)
endif()

if(ODYSSEYVK_ORT AND ORT_INC)
  target_include_directories(odysseyvk PRIVATE ${ORT_INC})
  target_link_libraries(odysseyvk PRIVATE ${CMAKE_DL_LIBS})   # (3.6.28) not ${ORT_LIB}: opened at run time
  target_compile_definitions(odysseyvk PRIVATE HAVE_ORT=1)
  if(ORT_LIB)
    get_filename_component(ORT_LIB_REAL "${ORT_LIB}" REALPATH)
    get_filename_component(ORT_LIB_DIR "${ORT_LIB_REAL}" DIRECTORY)
    target_compile_definitions(odysseyvk PRIVATE SPATIALHUB_ORT_LIBDIR="${ORT_LIB_DIR}")
  endif()
  message(STATUS "ONNX Runtime's headers found (${ORT_INC}): the 2D-to-3D converter is built; its library is opened at run time")
else()
  message(STATUS "Sin ONNX Runtime: el conversor 2D a 3D no estara disponible (paquete onnxruntime-cuda, u onnxruntime-rocm con AMD)")
endif()

# --- the settings window (optional): Qt6, a process APART --------------------------------
# It serves to choose the depth network (.onnx) and move the weave's numbers with the overlay running: the viewer keeps
# the keyboard of the panel's screen and nothing can be typed there. It does not link with the viewer: it talks to it
# through the three files of src/ajuste.h (~/.local/state/odysseyvk/ajuste, estado and preferencias.log), so it can
# neither break the weave nor hang the 3D. Without Qt6 the project configures and builds the same.
option(ODYSSEYVK_UI "Build the separate Qt workshop settings window" ON)
if(ODYSSEYVK_UI)
  find_package(Qt6 COMPONENTS Widgets QUIET)
  if(Qt6_FOUND)
    add_executable(odysseyvk-ajustes src/ui_ajustes.cpp src/ajuste.cpp src/idioma.cpp src/util.cpp ${PLAT_PLATAFORMA} ${PLAT}/camera.cpp)
    target_include_directories(odysseyvk-ajustes PRIVATE src)
    target_link_libraries(odysseyvk-ajustes PRIVATE Qt6::Widgets)
    add_dependencies(odysseyvk-ajustes odysseyvk)   # the viewer first: the window without a viewer has nothing to handle
    message(STATUS "Workshop settings: enabled with Qt ${Qt6_VERSION}")
    install(TARGETS odysseyvk-ajustes RUNTIME DESTINATION bin)   # the window goes to /usr/local/bin too
  else()
    message(STATUS "Workshop settings: disabled because Qt 6 Widgets is unavailable")
  endif()
endif()

# --- the Vulkan layer that finds the depth the game gives DLSS (v1.13, trial) ----------
# A separate library loaded INSIDE the game when it carries ODYSSEYVK_CAPA=1 (see capa/). It has the C++ library inside:
# Proton games run in Steam's container, with its own.
function(spatialhub_layer target)
  add_library(${target} SHARED capa/spatialhub_layer.cpp src/json_mini.cpp)
  set_target_properties(${target} PROPERTIES CXX_VISIBILITY_PRESET hidden PREFIX ""
                        LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/capa)
  target_include_directories(${target} PRIVATE ${VULKAN_INCLUDE_DIRS})
  target_compile_options(${target} PRIVATE -Wno-missing-field-initializers)
  # -O2, not the -O3 of Release. MEASURED on 30 Nov with Raji in gamescope with MAKO and Neural Forge: with the layer at -O3 the
  # game rebuilt its swapchain after every frame and stayed at 0 fps in 24 of 79 starts; at -O2, in 0 of 78 (same source).
  # What in -O3 sets it off is not known: every present returns VK_SUCCESS through this layer, and it also happens with
  # ODYSSEYVK_COMPARTIR=0. Stack variables start at zero, so that none is ever read uninitialised
  target_compile_options(${target} PRIVATE -O2 -ftrivial-auto-var-init=zero)
  target_compile_definitions(${target} PRIVATE SPATIALHUB_LAYER_VERSION="${ODYSSEYVK_VERSION_STRING}")   # (3.0.24) Smoke's per-game memory (feature_guard.h)
  target_link_options(${target} PRIVATE -static-libstdc++ -static-libgcc -Wl,--no-undefined)
  # (2.6.31) the optional neural rendering plugin is a library the layer opens itself (capa/neural_hook.h): dlopen is in libdl before glibc 2.34
  target_link_libraries(${target} PRIVATE ${CMAKE_DL_LIBS})
endfunction()
spatialhub_layer(VkLayer_odysseyvk_capa)
set(CAPA_RUTA ${CMAKE_BINARY_DIR}/capa/VkLayer_odysseyvk_capa.so)
configure_file(capa/VkLayer_odysseyvk_capa.json.in ${CMAKE_BINARY_DIR}/capa/VkLayer_odysseyvk_capa.json @ONLY)
# (v1.18) the counter of MAKO's frame generation (same library) and the meta-layer that puts it below MAKO
configure_file(capa/VkLayer_odysseyvk_contador.json.in ${CMAKE_BINARY_DIR}/capa/VkLayer_odysseyvk_contador.json @ONLY)
configure_file(capa/VkLayer_odysseyvk_mako_contado.json ${CMAKE_BINARY_DIR}/capa/VkLayer_odysseyvk_mako_contado.json COPYONLY)
# and the manifest of the installed one (install.sh puts it in ~/.local/share/vulkan/implicit_layer.d, where Steam's
# container finds it too, like Neural Forge's)
set(CAPA_RUTA ${CMAKE_INSTALL_PREFIX}/lib/odysseyvk/VkLayer_odysseyvk_capa.so)
configure_file(capa/VkLayer_odysseyvk_capa.json.in ${CMAKE_BINARY_DIR}/capa/instalada/VkLayer_odysseyvk_capa.json @ONLY)
configure_file(capa/VkLayer_odysseyvk_contador.json.in ${CMAKE_BINARY_DIR}/capa/instalada/VkLayer_odysseyvk_contador.json @ONLY)
configure_file(capa/VkLayer_odysseyvk_mako_contado.json ${CMAKE_BINARY_DIR}/capa/instalada/VkLayer_odysseyvk_mako_contado.json COPYONLY)
install(TARGETS VkLayer_odysseyvk_capa LIBRARY DESTINATION lib/odysseyvk)
# 32-bit DXVK games need a matching layer. Keep normal 64-bit builds usable
# on distributions without a multilib toolchain. No 32-bit Vulkan SDK is linked.
option(SPATIALHUB_LAYER32 "Build the x86 Vulkan layer when multilib is available" ON)
if(SPATIALHUB_LAYER32 AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$")
  include(CMakePushCheckState)
  include(CheckCXXSourceCompiles)
  cmake_push_check_state(RESET)
  set(CMAKE_REQUIRED_FLAGS "-m32 -static-libstdc++ -static-libgcc")
  set(CMAKE_REQUIRED_LIBRARIES ${CMAKE_DL_LIBS})
  set(CMAKE_REQUIRED_INCLUDES ${VULKAN_INCLUDE_DIRS})
  check_cxx_source_compiles("#include <string>
    #include <vulkan/vulkan.h>
    static_assert(sizeof(void *) == 4);
    int main() { std::string value; return value.size(); }" SPATIALHUB_HAS_MULTILIB)
  cmake_pop_check_state()
endif()
if(SPATIALHUB_LAYER32 AND SPATIALHUB_HAS_MULTILIB)
  spatialhub_layer(VkLayer_odysseyvk_capa32)
  target_compile_options(VkLayer_odysseyvk_capa32 PRIVATE -m32)
  target_link_options(VkLayer_odysseyvk_capa32 PRIVATE -m32)
  install(TARGETS VkLayer_odysseyvk_capa32 LIBRARY DESTINATION lib/odysseyvk)
  set(CAPA_RUTA ${CMAKE_BINARY_DIR}/capa/VkLayer_odysseyvk_capa32.so)
  configure_file(capa/VkLayer_odysseyvk_capa32.json.in ${CMAKE_BINARY_DIR}/capa/VkLayer_odysseyvk_capa32.json @ONLY)
  set(CAPA_RUTA ${CMAKE_INSTALL_PREFIX}/lib/odysseyvk/VkLayer_odysseyvk_capa32.so)
  configure_file(capa/VkLayer_odysseyvk_capa32.json.in ${CMAKE_BINARY_DIR}/capa/instalada/VkLayer_odysseyvk_capa32.json @ONLY)
else()
  file(REMOVE "${CMAKE_BINARY_DIR}/capa/VkLayer_odysseyvk_capa32.json" "${CMAKE_BINARY_DIR}/capa/instalada/VkLayer_odysseyvk_capa32.json")
endif()
# (v1.18) the earlier versions (tools/versiones.sh): `spatialhub rollback` calls it from here with pkexec
install(PROGRAMS tools/settings_archive.py tools/versiones.sh tools/install-mako.sh tools/install-native.sh tools/distro-tag.sh tools/service-notice.sh DESTINATION lib/odysseyvk)
# (v1.64) the one that passes the viewer the permission for the queue's priority (src/linux/priority.cpp; install.sh gives it to it)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  add_executable(odysseyvk-priority src/linux/priority.cpp)
  install(TARGETS odysseyvk-priority RUNTIME DESTINATION lib/odysseyvk)
endif()

install(TARGETS odysseyvk RUNTIME DESTINATION bin)

# --- (v1.16) the settings panel, light -------------------------------------------------------------------
# The same panel as `spatialhub settings`, in an executable that only links its own (Wayland, FreeType, libjpeg, xkbcommon,
# sd-bus): without onnxruntime, OpenCV, mpv or ffmpeg, which loaded ~45 ms on each opening. Whoever opens the panel uses
# it if it is next to `spatialhub`; otherwise, `spatialhub settings`.
if(WAYLAND_CLIENT_FOUND)
  add_executable(odysseyvk-panel src/panel_main.cpp src/panel_ajustes.cpp ${PLAT}/overlay.cpp ${PLAT}/attract_gl.cpp src/vkui.cpp src/video_previews.cpp src/preferencias.cpp src/monitor.cpp
                 src/integraciones.cpp src/stores.cpp src/accounts.cpp src/json_mini.cpp src/anticheat.cpp src/mako.cpp ${PLAT}/wm.cpp ${PLAT}/wallpaper.cpp ${PLAT}/screensavers.cpp ${PLAT}/service.cpp ${PLAT}/entorno.cpp src/ajuste.cpp src/idioma.cpp src/util.cpp ${PLAT}/compositor_card.cpp ${PLAT_PLATAFORMA} ${PLAT}/atajos.cpp src/pngsave.cpp
                 src/efectos.cpp src/panel.cpp ${PLAT}/gamepad.cpp ${PLAT}/virtual_input.cpp ${PLAT}/teclado_link.cpp ${PLAT}/kde_corners.cpp
                 ${PLAT}/camera.cpp   # (3.0.22) the webcams by sysfs, for «Detalle donde miras»
                 ${PROTO_GEN})
  target_sources(odysseyvk-panel PRIVATE ${PLAT}/lockscreen.cpp)
  add_dependencies(odysseyvk-panel fuentes shaders)
  if(ODYSSEYVK_ORT AND ORT_INC)
    target_compile_definitions(odysseyvk-panel PRIVATE SPATIALHUB_DEPTH_CONVERTER=1)
  endif()
  target_compile_definitions(odysseyvk-panel PRIVATE ODYSSEYVK_VERSION="${ODYSSEYVK_VERSION_STRING}" HAVE_WAYLAND_WM=1)
  target_include_directories(odysseyvk-panel PRIVATE src ${PROTO_DIR} ${SP_DIR} ${WAYLAND_CLIENT_INCLUDE_DIRS})
  target_link_libraries(odysseyvk-panel PRIVATE reshadefx ${WAYLAND_CLIENT_LIBRARIES} pthread m ${CMAKE_DL_LIBS})   # (1.98) Lutris's SQLite, loaded only if it is there (stores.cpp)
  if(ATTRACT_FOUND)
    target_include_directories(odysseyvk-panel PRIVATE ${ATTRACT_INCLUDE_DIRS})
    target_link_libraries(odysseyvk-panel PRIVATE ${ATTRACT_LIBRARIES})
    target_compile_definitions(odysseyvk-panel PRIVATE HAVE_ATTRACT=1)
  endif()
  if(WAYLAND_CURSOR_FOUND)
    target_include_directories(odysseyvk-panel PRIVATE ${WAYLAND_CURSOR_INCLUDE_DIRS})
    target_link_libraries(odysseyvk-panel PRIVATE ${WAYLAND_CURSOR_LIBRARIES})
    target_compile_definitions(odysseyvk-panel PRIVATE HAVE_WAYLAND_CURSOR=1)
  endif()
  if(LIBSYSTEMD_FOUND)
    target_include_directories(odysseyvk-panel PRIVATE ${LIBSYSTEMD_INCLUDE_DIRS})
    target_link_libraries(odysseyvk-panel PRIVATE ${LIBSYSTEMD_LIBRARIES})
    target_compile_definitions(odysseyvk-panel PRIVATE HAVE_SDBUS=1)
  endif()
  if(XKBCOMMON_FOUND)
    target_include_directories(odysseyvk-panel PRIVATE ${XKBCOMMON_INCLUDE_DIRS})
    target_link_libraries(odysseyvk-panel PRIVATE ${XKBCOMMON_LIBRARIES})
    target_compile_definitions(odysseyvk-panel PRIVATE HAVE_XKBCOMMON=1)
  endif()
  if(FREETYPE_FOUND)
    target_include_directories(odysseyvk-panel PRIVATE ${FREETYPE_INCLUDE_DIRS})
    target_link_libraries(odysseyvk-panel PRIVATE ${FREETYPE_LIBRARIES})
    target_compile_definitions(odysseyvk-panel PRIVATE HAVE_FREETYPE=1)
  endif()
  if(JPEG_FOUND)
    target_include_directories(odysseyvk-panel PRIVATE ${JPEG_INCLUDE_DIRS})
    target_link_libraries(odysseyvk-panel PRIVATE ${JPEG_LIBRARIES})
    target_compile_definitions(odysseyvk-panel PRIVATE HAVE_JPEG=1)
  endif()
  if(PNG_FOUND)
    target_include_directories(odysseyvk-panel PRIVATE ${PNG_INCLUDE_DIRS})
    target_link_libraries(odysseyvk-panel PRIVATE ${PNG_LIBRARIES})
    target_compile_definitions(odysseyvk-panel PRIVATE HAVE_PNG=1)
  endif()
  install(TARGETS odysseyvk-panel RUNTIME DESTINATION bin)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  # Keep the CMake target names so existing build commands still work.
  set_target_properties(odysseyvk PROPERTIES OUTPUT_NAME spatialhub)
  # Windows Support runs outside the overlay. Qt for Python is needed only when opened.
  find_program(NEO_PYTHON python3)
  if(NEO_PYTHON)
    set(windows_setup "${CMAKE_CURRENT_BINARY_DIR}/spatialhub-windows.pyz")
    add_custom_command(OUTPUT "${windows_setup}"
      COMMAND "${NEO_PYTHON}" -IB "${CMAKE_CURRENT_SOURCE_DIR}/tools/build_guesthouse_setup.py" "${windows_setup}"
      DEPENDS tools/build_guesthouse_setup.py tools/guesthouse_setup.py tools/guesthouse_host.py
              tools/guesthouse_vm.py tools/guesthouse_media.py tools/guesthouse_plugins.py
      VERBATIM)
    add_custom_target(windows_setup_files DEPENDS "${windows_setup}")
    add_dependencies(odysseyvk windows_setup_files)
    if(TARGET odysseyvk-panel)
      add_dependencies(odysseyvk-panel windows_setup_files)
    endif()
    install(FILES "${windows_setup}" DESTINATION bin)
    install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/windows-plugins/" DESTINATION bin/windows-plugins
            OPTIONAL FILES_MATCHING PATTERN "app-fit-v1.zip" PATTERN "shared-cpu-v1.zip")
  endif()
  set(launcher_dir "${CMAKE_CURRENT_BINARY_DIR}/launchers")
  file(MAKE_DIRECTORY "${launcher_dir}")
  # Commands are English only. The one legacy name left is a hidden link for launch options and user units written by
  # 2.6.27 and earlier (`odysseyvk juego`, `odysseyvk serve`): the program rewrites those on its first run and the link
  # goes in the next minor version. The panel and workshop aliases are gone.
  file(CREATE_LINK spatialhub "${launcher_dir}/odysseyvk" SYMBOLIC)
  install(PROGRAMS "${launcher_dir}/odysseyvk" DESTINATION bin)
  if(TARGET odysseyvk-panel)
    set_target_properties(odysseyvk-panel PROPERTIES OUTPUT_NAME spatialhub-panel)
  else()
    file(GENERATE OUTPUT "${launcher_dir}/spatialhub-panel" CONTENT [=[#!/bin/sh
exec "$(dirname "$0")/spatialhub" settings "$@"
]=])
    install(PROGRAMS "${launcher_dir}/spatialhub-panel" DESTINATION bin)
  endif()

  if(TARGET odysseyvk-ajustes)
    set_target_properties(odysseyvk-ajustes PROPERTIES OUTPUT_NAME spatialhub-workshop)
  else()
    file(GENERATE OUTPUT "${launcher_dir}/spatialhub-workshop" CONTENT [=[#!/bin/sh
printf '%s\n' 'SpatialHub Workshop requires the optional Qt 6 build.' >&2
exit 1
]=])
    install(PROGRAMS "${launcher_dir}/spatialhub-workshop" DESTINATION bin)
  endif()
  # Record the installed files, including any RPATH edits. A version alone cannot
  # distinguish two builds of the same preview, or a stale panel on PATH.
  install(PROGRAMS tools/desktop-migration.sh DESTINATION lib/odysseyvk)
  install(FILES spatialhub.desktop odysseyvk.desktop odysseyvk-play.desktop DESTINATION share/odysseyvk/launchers)
  install(CODE [=[
    set(root "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}")
    file(SHA256 "${root}/bin/spatialhub" runtime_hash)
    file(SHA256 "${root}/bin/spatialhub-panel" panel_hash)
    file(WRITE "${root}/lib/odysseyvk/desktop.sha256"
         "${runtime_hash}  spatialhub\n${panel_hash}  spatialhub-panel\n")
  ]=])
endif()

# Include the same notices in source installs, prebuilt archives and native packages.
set(spatialhub_notices share/odysseyvk/notices)
install(FILES LICENSE CONTRIBUTORS.md DESTINATION ${spatialhub_notices})
install(FILES LICENSES/README LICENSES/MIT-origins.txt LICENSES/PolyForm-Noncommercial-1.0.0.txt
        DESTINATION ${spatialhub_notices}/LICENSES)
install(FILES assets/fuentes/OFL-Barlow.txt third_party/reshadefx/LICENSE.md
        DESTINATION ${spatialhub_notices}/LICENSES)
install(FILES modelos/LEEME.txt DESTINATION ${spatialhub_notices}/LICENSES RENAME face-models.txt)
install(FILES udev/70-odysseyvk.rules DESTINATION /etc/udev/rules.d)
# (v1.96) the desktop's wallpaper; each user's copy is put when it is turned on (src/wallpaper.h)
install(DIRECTORY plasma/org.spatialhub.wallpaper DESTINATION share/odysseyvk/plasma)
# KDE discovers the packaged lock screen through a relative link in its standard wallpaper directory.
set(lockscreen_package org.spatialhub.lockscreen)
set(lockscreen_resources share/odysseyvk/plugins/lock)
set(lockscreen_link_dir "${CMAKE_CURRENT_BINARY_DIR}/lockscreen-links")
file(MAKE_DIRECTORY "${lockscreen_link_dir}")
file(CREATE_LINK "../../odysseyvk/plugins/lock/${lockscreen_package}" "${lockscreen_link_dir}/${lockscreen_package}" SYMBOLIC)
install(DIRECTORY "plasma/${lockscreen_package}" DESTINATION "${lockscreen_resources}")
install(FILES "${lockscreen_link_dir}/${lockscreen_package}" DESTINATION share/plasma/wallpapers)
# the default calibration (src/calib.cpp): one unit's, for whoever has not read their own
install(FILES calib/3DStackCorrection_A.png calib/3DStackCorrection_B.png calib/SR+CALCAM.bin calib/SR+CALET.bin
        DESTINATION share/odysseyvk/calib)
# (3.0.44) the packaged head calibration, by monitor model and camera (head_calibration.h)
install(FILES assets/head-calibration-defaults DESTINATION share/odysseyvk)
install(DIRECTORY assets/game-effects/ DESTINATION share/odysseyvk/game-effects)
# the screen tests (v1.63): `spatialhub screentest`
install(PROGRAMS tools/screentest.sh DESTINATION share/odysseyvk/screentest)
install(FILES assets/screentest/bars.png assets/screentest/letters.png assets/screentest/phase-left.png assets/screentest/phase-right.png
              assets/screentest/zones-left.png assets/screentest/zones-right.png
              assets/screentest/black-left.png assets/screentest/black-right.png assets/screentest/hdr.png
        DESTINATION share/odysseyvk/screentest)
if(EXISTS "${CMAKE_SOURCE_DIR}/modelos/face_detection_yunet_2023mar.onnx")
  install(FILES modelos/face_detection_yunet_2023mar.onnx DESTINATION share/odysseyvk/modelos)
endif()
# (3.1.2) MediaPipe's face mesh for the head's angles (src/face_mesh.h)
if(EXISTS "${CMAKE_SOURCE_DIR}/modelos/face_landmarks_detector.tflite")
  install(FILES modelos/face_landmarks_detector.tflite DESTINATION share/odysseyvk/modelos)
endif()

# Weft's test without a window (tools/weft_test.cpp): built on request, `ninja weft_test`
# it also drives FgVideo (src/fgvideo.h) as the viewer does, on a device made by VkDev with no surface
add_executable(weft_test EXCLUDE_FROM_ALL tools/weft_test.cpp src/weft.cpp src/weft_remote.cpp src/weft_compose.cpp src/fgvideo.cpp src/vkdev.cpp src/mako.cpp src/util.cpp)
set_target_properties(weft_test PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_dependencies(weft_test shaders)
target_include_directories(weft_test PRIVATE src ${SP_DIR} ${VULKAN_INCLUDE_DIRS})
target_link_libraries(weft_test PRIVATE ${VULKAN_LIBRARIES})

# a window's frames as KWin gives them, to raw RGBA files for `weft_test clip` (tools/weft_record.cpp): built on request
if(WAYLAND_CLIENT_FOUND AND PIPEWIRE_FOUND)
  add_executable(weft_record EXCLUDE_FROM_ALL tools/weft_record.cpp ${PLAT}/capture.cpp src/util.cpp ${PROTO_DIR}/zkde-screencast-unstable-v1-protocol.c)
  set_target_properties(weft_record PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
  target_include_directories(weft_record PRIVATE src ${PROTO_DIR} ${WAYLAND_CLIENT_INCLUDE_DIRS} ${PIPEWIRE_INCLUDE_DIRS} ${SPA_INCLUDE_DIRS})
  target_link_libraries(weft_record PRIVATE ${WAYLAND_CLIENT_LIBRARIES} ${PIPEWIRE_LIBRARIES} pthread)
endif()

# (3.0.52) the toasters behind «Tus ventanas» in Full 3D, as the left eye sees them: built on request, `ninja test_saver_toasters_behind`
add_executable(test_saver_toasters_behind EXCLUDE_FROM_ALL tools/test_saver_toasters_behind.cpp src/scene_pass.cpp src/vkdev.cpp src/mako.cpp src/idioma.cpp src/util.cpp src/pngsave.cpp)
set_target_properties(test_saver_toasters_behind PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_dependencies(test_saver_toasters_behind shaders)
target_include_directories(test_saver_toasters_behind PRIVATE src ${SP_DIR} ${VULKAN_INCLUDE_DIRS})
target_link_libraries(test_saver_toasters_behind PRIVATE ${VULKAN_LIBRARIES})
if(PNG_FOUND)
  target_include_directories(test_saver_toasters_behind PRIVATE ${PNG_INCLUDE_DIRS})
  target_link_libraries(test_saver_toasters_behind PRIVATE ${PNG_LIBRARIES})
  target_compile_definitions(test_saver_toasters_behind PRIVATE HAVE_PNG=1)
endif()

# (2.6.27) a scene with the wallpaper's video behind it, as each eye sees it, without a window (tools/test_saver_backdrop.sh): built on
# request, `ninja test_saver_backdrop`. The screen saver's own pass on a device made by VkDev with no surface
add_executable(test_saver_backdrop EXCLUDE_FROM_ALL tools/test_saver_backdrop.cpp src/scene_pass.cpp src/vkdev.cpp src/mako.cpp src/idioma.cpp src/util.cpp src/pngsave.cpp)
set_target_properties(test_saver_backdrop PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
add_dependencies(test_saver_backdrop shaders)
target_include_directories(test_saver_backdrop PRIVATE src ${SP_DIR} ${VULKAN_INCLUDE_DIRS})
target_link_libraries(test_saver_backdrop PRIVATE ${VULKAN_LIBRARIES})
if(PNG_FOUND)
  target_include_directories(test_saver_backdrop PRIVATE ${PNG_INCLUDE_DIRS})
  target_link_libraries(test_saver_backdrop PRIVATE ${PNG_LIBRARIES})
  target_compile_definitions(test_saver_backdrop PRIVATE HAVE_PNG=1)
endif()
