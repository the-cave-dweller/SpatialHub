# Windows build (M0 of docs/PORT-WINDOWS.md). Included from CMakeLists.txt when SPATIALHUB_PLATFORM resolves to
# `windows`; nothing here is read on Linux.
#
# What it builds today:
#   reshadefx            the ReShade FX compiler, as on Linux
#   spatialhub_core      the common code that already compiles without POSIX (Weft, the effects chain, translations...)
#   spatialhub_platform  src/windows: plataforma.h implemented, the other seams as stubs that report "not available"
#   spatialhub-core-check  a console test that links the three and runs under CTest
#   spatialhub-dx.dll, dxgi.dll, d3d9.dll, spatialhub-dx-launch.exe   the DirectX hook (src/windows/dx, M5): injected by the
#                        launcher, or a proxy dxgi.dll or d3d9.dll next to a game's executable
#   spatialhub_hook_source  the viewer's side of the hook (Vulkan import of its shared textures)
#   spatialhub_depth     the depth network (src/depth.cpp) with ONNX Runtime and DirectML, and spatialhub-depth-bench (M-C)
#   spatialhub.exe       the viewer (M1): src/vkview.cpp and what it pulls in, with GLFW, FreeType and the Vulkan loader from
#                        vcpkg; `spatialhub --version` and `spatialhub self-check` run under CTest
#   the platform-neutral tests of tools/test_*.cpp that need no display, under CTest
#
# The viewer's files and the core are compiled with src/windows/posix_compat.h force-included (the POSIX names the common
# code uses that have a Windows equivalent) and src/windows/posix_include first on the include path (unistd.h and dirent.h
# stand-ins); what has no equivalent has a _WIN32 branch at its caller.
#
# Dependencies come from vcpkg (vcpkg.json: Vulkan headers, SPIR-V headers, glslang) or from the LunarG Vulkan SDK
# (VULKAN_SDK). The common files still tied to POSIX are listed in docs/PORT-WINDOWS.md; each one joins
# spatialhub_core once it goes through plataforma.h or another interface.
#
# A 32-bit configure (-A Win32) builds only the DirectX hook, for 32-bit games: spatialhub-dx32.dll, the proxies dxgi.dll
# and d3d9.dll, and spatialhub-dx-inject32.exe, which the x64 launcher runs to load spatialhub-dx32.dll into a 32-bit game.
# It needs nothing from vcpkg (no Vulkan, no SPIR-V: reshadefx is built with its HLSL generator only).

if(CMAKE_SIZEOF_VOID_P EQUAL 8)
  set(SPATIALHUB_HOOK_ONLY OFF)
elseif(CMAKE_SIZEOF_VOID_P EQUAL 4)
  set(SPATIALHUB_HOOK_ONLY ON)
else()
  message(FATAL_ERROR "SpatialHub for Windows is x64 (and the DirectX hook also x86)")
endif()

add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS _USE_MATH_DEFINES _WIN32_WINNT=0x0A00)
if(MSVC)
  # clang-cl takes the same switches
  add_compile_options(/utf-8 /W3 /permissive- /Zc:__cplusplus /EHsc)
endif()

if(NOT SPATIALHUB_HOOK_ONLY)
# --- Vulkan headers, SPIR-V headers and the shader compiler ------------------------------------------------------
find_package(VulkanHeaders CONFIG QUIET)            # vcpkg's vulkan-headers
if(NOT TARGET Vulkan::Headers)
  find_package(Vulkan REQUIRED)                     # the LunarG SDK (VULKAN_SDK)
endif()

set(_spatialhub_tool_hints "$ENV{VULKAN_SDK}/Bin")
if(DEFINED VCPKG_INSTALLED_DIR AND DEFINED VCPKG_TARGET_TRIPLET)
  list(PREPEND _spatialhub_tool_hints "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/tools/glslang")
endif()
# cmake/shaders.cmake looks for glslangValidator; vcpkg's glslang may only ship `glslang`, which takes the same switches
find_program(GLSLANG NAMES glslangValidator glslang HINTS ${_spatialhub_tool_hints})
include(cmake/shaders.cmake)

find_path(SPIRV_HEADERS_DIR spirv.hpp PATH_SUFFIXES spirv/unified1 HINTS "$ENV{VULKAN_SDK}/Include")
if(NOT SPIRV_HEADERS_DIR)
  message(FATAL_ERROR "SPIR-V headers not found: install vcpkg's spirv-headers or the Vulkan SDK")
endif()

endif()

# --- the ReShade FX compiler -------------------------------------------------------------------------------------
# `reshadefx` for the program (with the SPIR-V generator); `reshadefx_hook` for the DirectX hook, HLSL only and on the
# static C runtime like the rest of the hook (below)
set(_spatialhub_reshadefx_sources
  third_party/reshadefx/effect_codegen_hlsl.cpp      # Windows only: the DirectX hook's in-game effects
  third_party/reshadefx/effect_expression.cpp
  third_party/reshadefx/effect_lexer.cpp
  third_party/reshadefx/effect_parser_exp.cpp
  third_party/reshadefx/effect_parser_stmt.cpp
  third_party/reshadefx/effect_preprocessor.cpp
  third_party/reshadefx/effect_symbol_table.cpp)
# the C runtime linked into the hook's files: a game, a 32-bit one above all, may not have the Visual C++ runtime installed
set(_spatialhub_static_crt "MultiThreaded$<$<CONFIG:Debug>:Debug>")
foreach(_rfx reshadefx reshadefx_hook)
  if(_rfx STREQUAL "reshadefx" AND SPATIALHUB_HOOK_ONLY)
    continue()
  endif()
  add_library(${_rfx} STATIC ${_spatialhub_reshadefx_sources})
  set_target_properties(${_rfx} PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
  target_include_directories(${_rfx} PUBLIC third_party/reshadefx)
  # /Zc:char8_t-: on Windows the vendored preprocessor takes path::u8string() as std::string, as upstream ReShade builds it
  target_compile_options(${_rfx} PRIVATE /w /Zc:char8_t-)
endforeach()
set_target_properties(reshadefx_hook PROPERTIES MSVC_RUNTIME_LIBRARY "${_spatialhub_static_crt}")
if(NOT SPATIALHUB_HOOK_ONLY)
  target_sources(reshadefx PRIVATE third_party/reshadefx/effect_codegen_spirv.cpp)
  target_include_directories(reshadefx PRIVATE ${SPIRV_HEADERS_DIR})
endif()

if(NOT SPATIALHUB_HOOK_ONLY)

# --- the portable common code ------------------------------------------------------------------------------------
# A file belongs here when it includes nothing of POSIX, Wayland, D-Bus or OpenGL, directly or through its headers.
add_library(spatialhub_core STATIC
  src/weft.cpp
  src/weft_remote.cpp
  src/efectos_vk.cpp
  src/efectos.cpp      # compiles on Windows; links once util.cpp and ajuste.cpp join the core (M0 queue)
  src/fgvideo.cpp      # Weft's driver; MAKO answers «not here» on Windows; links once mako.cpp and util.cpp join
  src/vkdev.cpp        # the viewer's device: on Windows with the Win32 external memory and semaphore extensions
  src/idioma.cpp
  src/json_mini.cpp
  src/scene_pass.cpp
  src/hoyos.cpp
  src/barra.cpp
  src/vkprobe.cpp)
add_dependencies(spatialhub_core shaders)
target_include_directories(spatialhub_core PUBLIC src ${SP_DIR})
target_compile_definitions(spatialhub_core PUBLIC ODYSSEYVK_VERSION="${ODYSSEYVK_VERSION_STRING}")
target_link_libraries(spatialhub_core PUBLIC Vulkan::Headers reshadefx)
# the POSIX names of the common code (see the head of this file): the core's files and the viewer's
# (/bigobj: vkview.cpp's sections outgrow the default object format)
set(_spatialhub_posix_compat "/FI${CMAKE_SOURCE_DIR}/src/windows/posix_compat.h" /bigobj)
target_compile_options(spatialhub_core PRIVATE ${_spatialhub_posix_compat})
target_include_directories(spatialhub_core BEFORE PRIVATE src/windows/posix_include)

# --- the platform layer ------------------------------------------------------------------------------------------
add_library(spatialhub_platform STATIC
  src/windows/plataforma.cpp
  src/windows/anticheat.cpp       # src/anticheat.h on the core of capa/anticheat.h; needs json_mini (spatialhub_core) where used
  src/windows/game_library.cpp    # src/game_library.h's Steam folder, from the registry (M8)
  src/windows/vm_probe.cpp        # src/vm_role.h's probes: the hypervisor, the firmware, Guesthouse's agent, the displays (M8)
  src/windows/displays.cpp        # the monitors with their EDIDs (QueryDisplayConfig): pantallas::lista(), the overlay, wm (M8)
  src/windows/stubs/notify.cpp
  src/windows/stubs/bandeja.cpp
  src/windows/stubs/mpris.cpp
  src/windows/stubs/scaler.cpp
  src/windows/stubs/ircam.cpp
  src/windows/stubs/idle.cpp)
target_include_directories(spatialhub_platform PUBLIC src)
target_link_libraries(spatialhub_platform PUBLIC shell32 ole32 advapi32 user32 setupapi shcore)

# --- the M0 check ------------------------------------------------------------------------------------------------
add_executable(spatialhub-core-check tools/windows/core_check.cpp)
target_link_libraries(spatialhub-core-check PRIVATE spatialhub_core spatialhub_platform)

endif()   # NOT SPATIALHUB_HOOK_ONLY

# --- the DirectX hook (src/windows/dx, docs/PORT-WINDOWS.md M5) ---------------------------------------------------
# DXGI, D3D9, D3D11 and D3D12 are reached through COM vtables and LoadLibrary, never imported: dxgi.dll and d3d9.dll below
# ARE a dxgi.dll and a d3d9.dll
add_library(spatialhub_dx_common STATIC src/windows/dx/common.cpp)
target_include_directories(spatialhub_dx_common PUBLIC src capa)
# anticheat_env.h (common.cpp, inject.cpp): the registry, SHGetKnownFolderPath and CoTaskMemFree, on x86 too
target_link_libraries(spatialhub_dx_common PUBLIC advapi32 shell32 ole32)

add_library(spatialhub_dx_core STATIC
  src/windows/dx/publisher.cpp
  src/windows/dx/dxgi_hook.cpp
  src/windows/dx/d3d9_hook.cpp
  src/windows/dx/d3d11_hook.cpp
  src/windows/dx/d3d12_hook.cpp
  src/windows/dx/fx_runtime_d3d9.cpp
  src/windows/dx/fx_runtime_d3d11.cpp)
target_link_libraries(spatialhub_dx_core PUBLIC spatialhub_dx_common reshadefx_hook windowscodecs)

# the injected hook: spatialhub-dx.dll (x64), spatialhub-dx32.dll (x86); hook.def exports SpatialHubDxInstall undecorated
add_library(spatialhub_dx SHARED src/windows/dx/hook_main.cpp src/windows/dx/hook.def)
target_link_libraries(spatialhub_dx PRIVATE spatialhub_dx_core)
if(SPATIALHUB_HOOK_ONLY)
  set_target_properties(spatialhub_dx PROPERTIES OUTPUT_NAME spatialhub-dx32)
else()
  set_target_properties(spatialhub_dx PROPERTIES OUTPUT_NAME spatialhub-dx)
endif()

add_library(spatialhub_dxgi_proxy SHARED src/windows/dx/proxy_dxgi.cpp src/windows/dx/dxgi_proxy.def)
target_link_libraries(spatialhub_dxgi_proxy PRIVATE spatialhub_dx_core)
set_target_properties(spatialhub_dxgi_proxy PROPERTIES OUTPUT_NAME dxgi)

add_library(spatialhub_d3d9_proxy SHARED src/windows/dx/proxy_d3d9.cpp src/windows/dx/d3d9_proxy.def)
target_link_libraries(spatialhub_d3d9_proxy PRIVATE spatialhub_dx_core)
set_target_properties(spatialhub_d3d9_proxy PROPERTIES OUTPUT_NAME d3d9)

if(SPATIALHUB_HOOK_ONLY)
  # what the x64 launcher runs to put spatialhub-dx32.dll into a 32-bit game (src/windows/dx/inject.h)
  add_executable(spatialhub-dx-inject32 tools/windows/dx_inject32.cpp src/windows/dx/inject.cpp)
  target_link_libraries(spatialhub-dx-inject32 PRIVATE spatialhub_dx_common psapi)
else()
  add_executable(spatialhub-dx-launch tools/windows/dx_launch.cpp src/windows/dx/inject.cpp)
  target_link_libraries(spatialhub-dx-launch PRIVATE spatialhub_dx_common psapi)

  # the viewer's side: compiled now, linked by the viewer when it builds on Windows (M1), with the Vulkan loader
  # (with its own copy of common.cpp: the hook's is on the static C runtime, the viewer will not be)
  add_library(spatialhub_hook_source STATIC src/windows/dx/hook_source.cpp src/windows/dx/common.cpp)
  target_include_directories(spatialhub_hook_source PUBLIC src capa)
  target_link_libraries(spatialhub_hook_source PUBLIC Vulkan::Headers advapi32 shell32 ole32)

  # a stand-in for the viewer that asks a hooked game for its frames through host memory and checks what arrives
  add_executable(spatialhub-dx-readcheck tools/windows/dx_readcheck.cpp)
  target_link_libraries(spatialhub-dx-readcheck PRIVATE spatialhub_dx_common)
endif()

# every file of the hook, and what runs it, on the static C runtime
foreach(_t spatialhub_dx_common spatialhub_dx_core spatialhub_dx spatialhub_dxgi_proxy spatialhub_d3d9_proxy spatialhub-dx-inject32
        spatialhub-dx-launch spatialhub-dx-readcheck)
  if(TARGET ${_t})
    set_target_properties(${_t} PROPERTIES MSVC_RUNTIME_LIBRARY "${_spatialhub_static_crt}")
  endif()
endforeach()

# The launcher and the hook it injects go beside the viewer and the panel (build/viewer/<config>): Integraciones writes the
# launcher's path from the running program's folder into Steam's line, and the launcher finds the hook beside itself. Only
# the proxies dxgi.dll and d3d9.dll stay apart (build/<config>), so the viewer's own D3D11 devices never load them. A 32-bit
# configure lays out spatialhub-dx32.dll and spatialhub-dx-inject32.exe the same way (build32/viewer/<config>), to be put
# beside the x64 launcher as the CI's bundle does
foreach(_t spatialhub_dx spatialhub-dx-launch spatialhub-dx-inject32)
  if(TARGET ${_t})
    set_target_properties(${_t} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/viewer")
  endif()
endforeach()

if(NOT SPATIALHUB_HOOK_ONLY)   # the depth network and the tests that need Vulkan or the core: x64 only

# --- the depth network: src/depth.cpp with ONNX Runtime and DirectML (docs/PORT-WINDOWS.md, M-C) --------------------
# Microsoft's NuGet packages, pinned by SHA-256 and kept in SPATIALHUB_DOWNLOAD_CACHE: ONNX Runtime with DirectML (its headers,
# onnxruntime.dll; MIT) and the DirectML runtime it was built against (DirectML.dll; Microsoft's licence, redistributable with
# applications). Nothing is linked: depth.cpp loads onnxruntime.dll at run time (ortLoaded), so the program runs without it and
# a CUDA build of ONNX Runtime can take its place (an `onnxruntime-cuda` folder beside the program, or SPATIALHUB_ORT_DIR).
# 1.24.4 is the newest ONNX Runtime with DirectML (DirectML is in maintenance; the CUDA builds went on to 1.32).
option(SPATIALHUB_ORT "the depth network with ONNX Runtime (DirectML)" ON)
# the downloads' folder: SPATIALHUB_DOWNLOAD_CACHE, from the environment too (the CI job keeps it between runs)
if(DEFINED ENV{SPATIALHUB_DOWNLOAD_CACHE})
  set(_spatialhub_downloads "$ENV{SPATIALHUB_DOWNLOAD_CACHE}")
else()
  set(_spatialhub_downloads "${CMAKE_BINARY_DIR}/_downloads")
endif()
set(SPATIALHUB_DOWNLOAD_CACHE "${_spatialhub_downloads}" CACHE PATH "where the pinned downloads are kept between builds")
if(CMAKE_VERSION VERSION_LESS 3.18)
  message(FATAL_ERROR "the Windows build needs CMake 3.18 or newer (file(ARCHIVE_EXTRACT))")
endif()
set(SPATIALHUB_ORT_VERSION 1.24.4)
set(SPATIALHUB_ORT_SHA256 57e9f11b73437bef7a309496135d4c1f96b1a8e9ddba60013fa27bfc1d788681)
set(SPATIALHUB_DIRECTML_VERSION 1.15.4)
set(SPATIALHUB_DIRECTML_SHA256 4e7cb7ddce8cf837a7a75dc029209b520ca0101470fcdf275c1f49736a3615b9)

# spatialhub_fetch(<file> <url> <sha256>): the file in the download cache, downloaded only when missing or not matching
function(spatialhub_fetch file url sha256)
  set(dest "${SPATIALHUB_DOWNLOAD_CACHE}/${file}")
  if(EXISTS "${dest}")
    file(SHA256 "${dest}" have)
    if(have STREQUAL sha256)
      return()
    endif()
    file(REMOVE "${dest}")
  endif()
  message(STATUS "Downloading ${url}")
  file(DOWNLOAD "${url}" "${dest}.part" EXPECTED_HASH SHA256=${sha256} TLS_VERIFY ON STATUS st)
  list(GET st 0 code)
  if(NOT code EQUAL 0)
    file(REMOVE "${dest}.part")
    list(GET st 1 why)
    message(FATAL_ERROR "${url}: ${why} (SPATIALHUB_ORT=OFF builds without the depth network)")
  endif()
  file(RENAME "${dest}.part" "${dest}")
endfunction()

if(SPATIALHUB_ORT)
  set(_nuget https://api.nuget.org/v3-flatcontainer)
  set(_ort_pkg microsoft.ml.onnxruntime.directml.${SPATIALHUB_ORT_VERSION}.nupkg)
  set(_dml_pkg microsoft.ai.directml.${SPATIALHUB_DIRECTML_VERSION}.nupkg)
  spatialhub_fetch(${_ort_pkg} ${_nuget}/microsoft.ml.onnxruntime.directml/${SPATIALHUB_ORT_VERSION}/${_ort_pkg} ${SPATIALHUB_ORT_SHA256})
  spatialhub_fetch(${_dml_pkg} ${_nuget}/microsoft.ai.directml/${SPATIALHUB_DIRECTML_VERSION}/${_dml_pkg} ${SPATIALHUB_DIRECTML_SHA256})
  set(_ort_dir "${CMAKE_BINARY_DIR}/_deps/onnxruntime-directml-${SPATIALHUB_ORT_VERSION}")
  set(_dml_dir "${CMAKE_BINARY_DIR}/_deps/directml-${SPATIALHUB_DIRECTML_VERSION}")
  if(NOT EXISTS "${_ort_dir}/runtimes/win-x64/native/onnxruntime.dll")
    file(ARCHIVE_EXTRACT INPUT "${SPATIALHUB_DOWNLOAD_CACHE}/${_ort_pkg}" DESTINATION "${_ort_dir}"
         PATTERNS "build/native/include/*" "runtimes/win-x64/native/*" "LICENSE")
  endif()
  if(NOT EXISTS "${_dml_dir}/bin/x64-win/DirectML.dll")
    file(ARCHIVE_EXTRACT INPUT "${SPATIALHUB_DOWNLOAD_CACHE}/${_dml_pkg}" DESTINATION "${_dml_dir}"
         PATTERNS "bin/x64-win/DirectML.dll" "LICENSE.txt" "LICENSE-CODE.txt" "ThirdPartyNotices.txt")
  endif()
  # what goes beside the programs that run the network, with the licences
  set(SPATIALHUB_ORT_RUNTIME
    "${_ort_dir}/runtimes/win-x64/native/onnxruntime.dll"
    "${_ort_dir}/runtimes/win-x64/native/onnxruntime_providers_shared.dll"
    "${_dml_dir}/bin/x64-win/DirectML.dll")
  configure_file("${_ort_dir}/LICENSE" "${CMAKE_BINARY_DIR}/licences/onnxruntime-LICENSE.txt" COPYONLY)
  configure_file("${_dml_dir}/LICENSE.txt" "${CMAKE_BINARY_DIR}/licences/DirectML-LICENSE.txt" COPYONLY)
  configure_file("${_dml_dir}/ThirdPartyNotices.txt" "${CMAKE_BINARY_DIR}/licences/DirectML-ThirdPartyNotices.txt" COPYONLY)

  # depth.cpp; the viewer gives it util.cpp and profjuego.cpp, the bench the two stand-ins below
  add_library(spatialhub_depth STATIC src/depth.cpp)
  target_include_directories(spatialhub_depth PUBLIC src PRIVATE "${_ort_dir}/build/native/include")
  target_compile_definitions(spatialhub_depth PRIVATE HAVE_ORT=1)
  # what the bench needs of the viewer without the viewer: util.cpp's functions for the network (util_depth.cpp) and a depth
  # reader that answers «no game depth» (stubs/profjuego.cpp)
  add_library(spatialhub_depth_alone STATIC src/windows/util_depth.cpp src/windows/stubs/profjuego.cpp)
  target_include_directories(spatialhub_depth_alone PUBLIC src)
  if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    target_compile_options(spatialhub_depth PRIVATE /openmp)   # the map's cleaning, in parallel as on Linux (vcomp140.dll)
  endif()

  # the bench: maps per second and milliseconds per map for each provider, and the first open's time
  add_executable(spatialhub-depth-bench tools/depth_bench.cpp)
  target_link_libraries(spatialhub-depth-bench PRIVATE spatialhub_depth spatialhub_depth_alone)
  add_custom_command(TARGET spatialhub-depth-bench POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${SPATIALHUB_ORT_RUNTIME} "$<TARGET_FILE_DIR:spatialhub-depth-bench>"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_BINARY_DIR}/licences" "$<TARGET_FILE_DIR:spatialhub-depth-bench>/licences")
endif()

# --- the platform-neutral tests that run without a display (each also has a tools/test_*.sh for Linux) ---------------
set(_spatialhub_tests core-check depth_pick frame_source shared_region dx_share effects_core)
foreach(t depth_pick frame_source shared_region dx_share)
  add_executable(test_${t} tools/test_${t}.cpp)
  target_include_directories(test_${t} PRIVATE src capa)
  target_link_libraries(test_${t} PRIVATE Vulkan::Headers)
endforeach()
add_executable(test_effects_core tools/test_effects_core.cpp)
target_include_directories(test_effects_core PRIVATE src)
target_link_libraries(test_effects_core PRIVATE reshadefx)
set_target_properties(test_effects_core PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)

# Steam's library on fixtures (src/game_library.h): the libraries, the appmanifests, the covers and the shortcuts (M8)
add_executable(test_game_library tools/test_game_library.cpp)
# the hook's launcher in a Windows Steam line (src/dx_launch_line.h), as Integraciones writes and reads it
add_executable(test_dx_launch_line tools/test_dx_launch_line.cpp)
# an XInput controller's state as the hub's buttons (src/xinput_pad.h)
add_executable(test_xinput_pad tools/test_xinput_pad.cpp)
target_include_directories(test_xinput_pad PRIVATE src)
# the Windows port's role from its probes (src/vm_role.h), and what the runner itself is detected as (printed)
add_executable(test_vm_role tools/test_vm_role.cpp src/windows/vm_probe.cpp)
target_include_directories(test_vm_role PRIVATE src)

# Weft's test without a card (tools/weft_test.cpp, WEFT_TEST_NO_CARD): the pacing, the route, the adaptive target and the
# game's depth reader, all on the processor. The subcommands that measure Weft on the card join once the viewer links (M1)
add_executable(weft_test tools/weft_test.cpp)
target_compile_definitions(weft_test PRIVATE WEFT_TEST_NO_CARD)
target_include_directories(weft_test PRIVATE src capa)
target_link_libraries(weft_test PRIVATE Vulkan::Headers)

else()
  # the hook's own: the depth pick, and the protocol racing in two threads with 32-bit atomics
  set(_spatialhub_tests depth_pick dx_share)
  foreach(t ${_spatialhub_tests})
    add_executable(test_${t} tools/test_${t}.cpp)
    target_include_directories(test_${t} PRIVATE src capa)
  endforeach()
endif()

# the anticheat core on Windows layouts (capa/anticheat.h), which the x86 hook and helper ask too
add_executable(prueba_anticheat tools/prueba_anticheat.cpp)
target_include_directories(prueba_anticheat PRIVATE capa)

include(CTest)
if(BUILD_TESTING)
  foreach(t ${_spatialhub_tests})
    if(t STREQUAL "core-check")
      add_test(NAME core-check COMMAND spatialhub-core-check)
    else()
      add_test(NAME ${t} COMMAND test_${t})
    endif()
  endforeach()
  add_test(NAME anticheat COMMAND prueba_anticheat)
  if(TARGET test_game_library)
    add_test(NAME game_library COMMAND test_game_library "${CMAKE_SOURCE_DIR}/tools/fixtures/steam_library")
    set_tests_properties(game_library PROPERTIES PASS_REGULAR_EXPRESSION "all ok")
  endif()
  if(TARGET test_dx_launch_line)
    add_test(NAME dx_launch_line COMMAND test_dx_launch_line)
    set_tests_properties(dx_launch_line PROPERTIES PASS_REGULAR_EXPRESSION "all ok")
  endif()
  if(TARGET test_xinput_pad)
    add_test(NAME xinput_pad COMMAND test_xinput_pad)
    set_tests_properties(xinput_pad PROPERTIES PASS_REGULAR_EXPRESSION "all ok")
  endif()
  if(TARGET test_vm_role)
    add_test(NAME vm_role COMMAND test_vm_role)
    set_tests_properties(vm_role PROPERTIES PASS_REGULAR_EXPRESSION "all ok")
  endif()
  if(TARGET spatialhub-depth-bench)
    # ONNX Runtime loads from beside the program and brings DirectML (no card needed to list it)
    add_test(NAME depth_ort COMMAND spatialhub-depth-bench --list)
    set_tests_properties(depth_ort PROPERTIES PASS_REGULAR_EXPRESSION "DmlExecutionProvider")
  endif()
  if(TARGET weft_test)
    foreach(m pacing route adaptive depthreader)
      add_test(NAME weft_${m} COMMAND weft_test ${m})
    endforeach()
  endif()
endif()

if(NOT SPATIALHUB_HOOK_ONLY)
# --- Windows Graphics Capture source (src/windows/capture.cpp, docs/PORT-WINDOWS.md «Frame sources») ----------------
# The viewer's Wgc frame source: WGC (or Desktop Duplication) copied on the card into textures shared with Vulkan. It
# reaches Vulkan through the caller's vkGetInstanceProcAddr, so it needs no Vulkan loader to link
add_library(spatialhub_wgc_source STATIC src/windows/capture.cpp)
target_include_directories(spatialhub_wgc_source PUBLIC src)
target_link_libraries(spatialhub_wgc_source PUBLIC Vulkan::Headers d3d11 dxgi runtimeobject shell32 user32)

# measures a capture: frames a second, copy time on the card, stamp jitter, and the Vulkan import (vulkan-1.dll at run time)
add_executable(spatialhub-wgc-probe tools/windows/wgc_probe.cpp)
target_link_libraries(spatialhub-wgc-probe PRIVATE spatialhub_wgc_source)

add_executable(test_capture_slots tools/test_capture_slots.cpp)
if(BUILD_TESTING)
  add_test(NAME capture_slots COMMAND test_capture_slots)
endif()
endif()   # NOT SPATIALHUB_HOOK_ONLY

if(NOT SPATIALHUB_HOOK_ONLY)
# --- the viewer: spatialhub.exe (docs/PORT-WINDOWS.md, M1) -----------------------------------------------------------
# src/vkview.cpp and everything it pulls in, the same files as Linux's viewer with their _WIN32 branches. GLFW gives the
# window and the input, FreeType the interface's letters, vcpkg's loader the Vulkan import library (the program uses the
# driver's vulkan-1.dll, or the one vcpkg puts beside it on a machine without one). It presents through our own DXGI
# flip-model swapchain (src/windows/present_dxgi.cpp, W2 in docs/PORT-WINDOWS.md); SPATIALHUB_PRESENTER=vulkan presents through
# Vulkan's swapchain, to compare

# Barlow inside the program, as on Linux (assets/fuentes, cmake/embed.cmake)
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
    COMMENT "embedding ${archivo}")
  list(APPEND FUENTES_GEN "${hdr}")
endforeach()
add_custom_target(fuentes ALL DEPENDS ${FUENTES_GEN})

find_package(glfw3 CONFIG REQUIRED)
find_package(Freetype REQUIRED)
find_package(VulkanLoader CONFIG QUIET)   # vcpkg's vulkan-loader
if(TARGET Vulkan::Loader)
  set(_spatialhub_vulkan_loader Vulkan::Loader)
else()
  find_library(SPATIALHUB_VULKAN_LIB NAMES vulkan-1 vulkan HINTS "$ENV{VULKAN_SDK}/Lib" REQUIRED)
  set(_spatialhub_vulkan_loader "${SPATIALHUB_VULKAN_LIB}")
endif()

add_executable(spatialhub
  src/windows/viewer_main.cpp
  src/vkview.cpp
  src/vkweave.cpp
  src/vkui.cpp
  src/session.cpp
  src/panel.cpp          # kscreen-doctor's outputs: Panel::available() says no on Windows (the modes are not changed yet)
  src/util.cpp
  src/ajuste.cpp
  src/calib.cpp
  src/monitor.cpp
  src/profjuego.cpp      # the game's depth: the DirectX hook's numbered sections of the session
  src/neural_stage.cpp
  src/integraciones.cpp
  src/stores.cpp
  src/accounts.cpp
  src/mako.cpp           # MAKO FG is Linux's: it answers «not here»
  src/video_previews.cpp
  src/weave.cpp          # only lensCorner (the OpenGL weave is Linux's)
  src/weft_compose.cpp
  src/capasajenas.cpp    # other layers' state (vkBasalt, vkDaedalus): Linux's, it finds none on Windows
  src/linux/atajos.cpp   # without HAVE_SDBUS only the shortcut table and serve.conf's keys are left, which Windows shares
  src/windows/posix_compat.cpp
  src/windows/png_wic.cpp
  src/windows/present_dxgi.cpp   # W2: our DXGI flip-model presenter, its high-resolution sleep and the card's real-time class
  src/windows/virtual_input.cpp
  src/windows/stubs/compositor_card.cpp
  src/windows/gamepad.cpp       # the controllers through XInput (M8)
  src/windows/stubs/lens.cpp
  src/windows/spatialhub.manifest)
add_dependencies(spatialhub shaders fuentes)
target_compile_options(spatialhub PRIVATE ${_spatialhub_posix_compat})
target_include_directories(spatialhub BEFORE PRIVATE src/windows/posix_include)
target_include_directories(spatialhub PRIVATE src capa ${SP_DIR})
target_compile_definitions(spatialhub PRIVATE HAVE_PNG=1 HAVE_FREETYPE=1)
target_link_libraries(spatialhub PRIVATE spatialhub_core spatialhub_platform spatialhub_hook_source spatialhub_wgc_source
                      glfw Freetype::Freetype ${_spatialhub_vulkan_loader}
                      windowscodecs ole32 advapi32 user32 shell32 setupapi psapi d3d11 dxgi winmm)
if(TARGET spatialhub_depth)
  target_compile_definitions(spatialhub PRIVATE HAVE_ORT=1)
  target_link_libraries(spatialhub PRIVATE spatialhub_depth)
  add_custom_command(TARGET spatialhub POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${SPATIALHUB_ORT_RUNTIME} "$<TARGET_FILE_DIR:spatialhub>"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_BINARY_DIR}/licences" "$<TARGET_FILE_DIR:spatialhub>/licences")
else()
  # without ONNX Runtime: depth.cpp answers that there is no network, as on a Linux without it
  add_library(spatialhub_depth_none STATIC src/depth.cpp)
  target_include_directories(spatialhub_depth_none PUBLIC src)
  target_link_libraries(spatialhub PRIVATE spatialhub_depth_none)
endif()

# the head's shared sections (src/headshare.h's named sections), a writer in a child process and the reader
add_executable(prueba_headshare tools/prueba_headshare.cpp)
target_include_directories(prueba_headshare PRIVATE src)

if(BUILD_TESTING)
  add_test(NAME viewer_version COMMAND spatialhub --version)
  set_tests_properties(viewer_version PROPERTIES PASS_REGULAR_EXPRESSION "^spatialhub ${ODYSSEYVK_VERSION_STRING}")
  # no window: the folders, the head's shared section, the depth sections, Vulkan and GLFW as they are on the runner
  add_test(NAME viewer_self_check COMMAND spatialhub self-check)
  set_tests_properties(viewer_self_check PROPERTIES PASS_REGULAR_EXPRESSION "\\[self-check\\] all ok")
  # the role gate (src/vm_role.h): what the runner, a virtual machine, is taken for, and why
  add_test(NAME viewer_role COMMAND spatialhub role)
  set_tests_properties(viewer_role PROPERTIES PASS_REGULAR_EXPRESSION "^role (viewer|provider|off) \\((auto|serve.conf|SPATIALHUB_ROLE)\\): ")
  add_test(NAME headshare COMMAND prueba_headshare)
  set_tests_properties(headshare PROPERTIES PASS_REGULAR_EXPRESSION "all ok")
endif()

# --- the DXGI presenter's checks (src/windows/present_dxgi.cpp, W2 in docs/PORT-WINDOWS.md) ---------------------------
# present_pacing: the presenter's arithmetic (src/present_pacing.h), with JustInTime and LockWatch fed by a made-up screen's
# statistics (also tools/test_present_pacing.sh on Linux). present_check: the presenter itself driven by D3D11 alone (WARP on
# the runner): the fence handshake, a resize, a lost device, the timer, what the statistics say
add_executable(test_present_pacing tools/test_present_pacing.cpp)
add_executable(spatialhub-present-check tools/windows/present_check.cpp src/windows/present_dxgi.cpp)
target_include_directories(spatialhub-present-check PRIVATE src)
target_link_libraries(spatialhub-present-check PRIVATE Vulkan::Headers d3d11 dxgi winmm user32 gdi32)
# The viewer and the presenter's check in a folder of their own (build/viewer/<config>): beside the hook's proxies
# (build/<config>/dxgi.dll, d3d9.dll) Windows loads our dxgi.dll before the system's, so the viewer's own D3D11 devices
# (presenter, WGC) went through the hook; clang-cl's present_check crashed in D3D11CreateDevice inside that dxgi.dll
set_target_properties(spatialhub spatialhub-present-check PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/viewer")
if(BUILD_TESTING)
  add_test(NAME present_pacing COMMAND test_present_pacing)
  set_tests_properties(present_pacing PROPERTIES PASS_REGULAR_EXPRESSION "all ok")
  add_test(NAME present_check COMMAND spatialhub-present-check --frames 240)
  set_tests_properties(present_check PROPERTIES PASS_REGULAR_EXPRESSION "\\[present-check\\] all ok" TIMEOUT 120)
endif()
endif()   # NOT SPATIALHUB_HOOK_ONLY

if(NOT SPATIALHUB_HOOK_ONLY)
# --- the hub and settings panel: spatialhub-panel.exe (docs/PORT-WINDOWS.md, M8) --------------------------------------
# Linux's panel (panel_main, panel_ajustes, preferencias and the hub's Vulkan-free drawing in vkui) with its Windows backends: the
# overlay as layered topmost windows (src/windows/overlay.cpp), the window watcher (wm.cpp), XInput controllers (gamepad.cpp),
# SendInput (virtual_input.cpp), the monitors' inventory (displays.cpp, in the platform library) and the desktop features that are
# Plasma's answering «not here» (stubs/). A GUI program (no console window); started from the desktop, its output goes to the state
# folder's panel.log. In a virtual machine whose screen a Linux SpatialHub shows (role provider, src/vm_role.h) it shows nothing
add_executable(spatialhub-panel
  src/panel_main.cpp
  src/panel_ajustes.cpp
  src/preferencias.cpp
  src/vkui.cpp
  src/video_previews.cpp
  src/monitor.cpp
  src/integraciones.cpp
  src/stores.cpp
  src/accounts.cpp
  src/mako.cpp
  src/ajuste.cpp
  src/util.cpp
  src/panel.cpp
  src/profjuego.cpp
  src/weft_compose.cpp
  src/linux/atajos.cpp   # without HAVE_SDBUS only the shortcut table and serve.conf's keys, as in the viewer
  src/windows/overlay.cpp
  src/windows/wm.cpp
  src/windows/gamepad.cpp
  src/windows/virtual_input.cpp
  src/windows/png_wic.cpp
  src/windows/posix_compat.cpp
  src/windows/stubs/compositor_card.cpp
  src/windows/stubs/desktop_extras.cpp
  src/windows/stubs/service.cpp
  src/windows/stubs/entorno.cpp
  src/windows/stubs/camera.cpp
  src/windows/spatialhub.manifest)
add_dependencies(spatialhub-panel shaders fuentes)
target_compile_options(spatialhub-panel PRIVATE ${_spatialhub_posix_compat})
target_include_directories(spatialhub-panel BEFORE PRIVATE src/windows/posix_include)
target_include_directories(spatialhub-panel PRIVATE src capa ${SP_DIR})
target_compile_definitions(spatialhub-panel PRIVATE HAVE_FREETYPE=1)
target_link_libraries(spatialhub-panel PRIVATE spatialhub_core spatialhub_platform glfw Freetype::Freetype ${_spatialhub_vulkan_loader}
                      windowscodecs ole32 advapi32 user32 gdi32 shell32 dwmapi setupapi shcore psapi)
set_target_properties(spatialhub-panel PROPERTIES WIN32_EXECUTABLE TRUE)
# beside the viewer (build/viewer/<config>), which starts it from its own folder; also away from the hook's proxies, since
# the Vulkan loader opens dxgi.dll to sort the cards and the one in build/<config> would be our hook's
set_target_properties(spatialhub-panel PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/viewer")
target_link_options(spatialhub-panel PRIVATE /ENTRY:mainCRTStartup)   # main(), without a console window

if(BUILD_TESTING)
  add_test(NAME panel_version COMMAND spatialhub-panel --version)
  set_tests_properties(panel_version PROPERTIES PASS_REGULAR_EXPRESSION "^spatialhub-panel ${ODYSSEYVK_VERSION_STRING}")
  # the role this machine gets and why (the runner is a virtual machine: whatever it is, the line must say it)
  add_test(NAME panel_role COMMAND spatialhub-panel role)
  set_tests_properties(panel_role PROPERTIES PASS_REGULAR_EXPRESSION "^role (viewer|provider|off) \\((auto|serve.conf|SPATIALHUB_ROLE)\\): ")
  # the whole panel on the Games tab over the fixtures' Steam, drawn on the processor and dumped, then closed by its script
  add_test(NAME panel_games COMMAND spatialhub-panel --games)
  set_tests_properties(panel_games PROPERTIES
    ENVIRONMENT "SPATIALHUB_ROLE=viewer;SPATIALHUB_STEAM=${CMAKE_SOURCE_DIR}/tools/fixtures/steam_library/steam;SPATIALHUB_PLUGINS=0;ODYSSEYVK_PANEL_GUION=1.5 volcado ${CMAKE_BINARY_DIR}/panel-games.png\;2.5 fin"
    PASS_REGULAR_EXPRESSION "guion: volcado a [^\n]*: hecho"
    TIMEOUT 60)
endif()
endif()   # NOT SPATIALHUB_HOOK_ONLY

if(SPATIALHUB_HOOK_ONLY)
  message(STATUS "SpatialHub ${ODYSSEYVK_VERSION_STRING} for Windows x86: the DirectX hook only (32-bit games)")
else()
  message(STATUS "SpatialHub ${ODYSSEYVK_VERSION_STRING} for Windows: core and platform skeleton (M0), DirectX hook (M5), viewer (M1), hub and panel (M8)")
endif()
