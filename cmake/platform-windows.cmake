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
#   the platform-neutral tests of tools/test_*.cpp that need no display, under CTest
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

# --- the platform layer ------------------------------------------------------------------------------------------
add_library(spatialhub_platform STATIC
  src/windows/plataforma.cpp
  src/windows/stubs/notify.cpp
  src/windows/stubs/bandeja.cpp
  src/windows/stubs/mpris.cpp
  src/windows/stubs/scaler.cpp
  src/windows/stubs/ircam.cpp
  src/windows/stubs/idle.cpp)
target_include_directories(spatialhub_platform PUBLIC src)
target_link_libraries(spatialhub_platform PUBLIC shell32)

# --- the M0 check ------------------------------------------------------------------------------------------------
add_executable(spatialhub-core-check tools/windows/core_check.cpp)
target_link_libraries(spatialhub-core-check PRIVATE spatialhub_core spatialhub_platform)

endif()   # NOT SPATIALHUB_HOOK_ONLY

# --- the DirectX hook (src/windows/dx, docs/PORT-WINDOWS.md M5) ---------------------------------------------------
# DXGI, D3D9, D3D11 and D3D12 are reached through COM vtables and LoadLibrary, never imported: dxgi.dll and d3d9.dll below
# ARE a dxgi.dll and a d3d9.dll
add_library(spatialhub_dx_common STATIC src/windows/dx/common.cpp)
target_include_directories(spatialhub_dx_common PUBLIC src capa)
target_link_libraries(spatialhub_dx_common PUBLIC shell32 ole32)

add_library(spatialhub_dx_core STATIC
  src/windows/dx/publisher.cpp
  src/windows/dx/dxgi_hook.cpp
  src/windows/dx/d3d9_hook.cpp
  src/windows/dx/d3d11_hook.cpp
  src/windows/dx/d3d12_hook.cpp
  src/windows/dx/fx_runtime_d3d9.cpp
  src/windows/dx/fx_runtime_d3d11.cpp
  src/windows/dx/fx_runtime_d3d12.cpp)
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
  target_link_libraries(spatialhub_hook_source PUBLIC Vulkan::Headers shell32 ole32)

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

# --- the platform-neutral tests that run without a display (each also has a tools/test_*.sh for Linux) ---------------
if(SPATIALHUB_HOOK_ONLY)
  # the hook's own: the depth pick, and the protocol racing in two threads with 32-bit atomics
  set(_spatialhub_tests depth_pick dx_share)
  foreach(t ${_spatialhub_tests})
    add_executable(test_${t} tools/test_${t}.cpp)
    target_include_directories(test_${t} PRIVATE src capa)
  endforeach()
else()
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
endif()

include(CTest)
if(BUILD_TESTING)
  foreach(t ${_spatialhub_tests})
    if(t STREQUAL "core-check")
      add_test(NAME core-check COMMAND spatialhub-core-check)
    else()
      add_test(NAME ${t} COMMAND test_${t})
    endif()
  endforeach()
endif()

if(SPATIALHUB_HOOK_ONLY)
  message(STATUS "SpatialHub ${ODYSSEYVK_VERSION_STRING} for Windows x86: the DirectX hook only (32-bit games)")
else()
  message(STATUS "SpatialHub ${ODYSSEYVK_VERSION_STRING} for Windows: core and platform skeleton (M0), DirectX hook (M5)")
endif()
