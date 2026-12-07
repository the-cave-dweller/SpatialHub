# Windows build (M0 of docs/PORT-WINDOWS.md). Included from CMakeLists.txt when SPATIALHUB_PLATFORM resolves to
# `windows`; nothing here is read on Linux.
#
# What it builds today:
#   reshadefx            the ReShade FX compiler, as on Linux
#   spatialhub_core      the common code that already compiles without POSIX (Weft, the effects chain, translations...)
#   spatialhub_platform  src/windows: plataforma.h implemented, the other seams as stubs that report "not available"
#   spatialhub-core-check  a console test that links the three and runs under CTest
#
# Dependencies come from vcpkg (vcpkg.json: Vulkan headers, SPIR-V headers, glslang) or from the LunarG Vulkan SDK
# (VULKAN_SDK). The common files still tied to POSIX are listed in docs/PORT-WINDOWS.md; each one joins
# spatialhub_core once it goes through plataforma.h or another interface.

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "SpatialHub for Windows is x64 only")
endif()

add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS _USE_MATH_DEFINES _WIN32_WINNT=0x0A00)
if(MSVC)
  # clang-cl takes the same switches
  add_compile_options(/utf-8 /W3 /permissive- /Zc:__cplusplus /EHsc)
endif()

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

# --- the ReShade FX compiler -------------------------------------------------------------------------------------
add_library(reshadefx STATIC
  third_party/reshadefx/effect_codegen_spirv.cpp
  third_party/reshadefx/effect_expression.cpp
  third_party/reshadefx/effect_lexer.cpp
  third_party/reshadefx/effect_parser_exp.cpp
  third_party/reshadefx/effect_parser_stmt.cpp
  third_party/reshadefx/effect_preprocessor.cpp
  third_party/reshadefx/effect_symbol_table.cpp)
set_target_properties(reshadefx PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
target_include_directories(reshadefx PUBLIC third_party/reshadefx PRIVATE ${SPIRV_HEADERS_DIR})
# /Zc:char8_t-: on Windows the vendored preprocessor takes path::u8string() as std::string, as upstream ReShade builds it
target_compile_options(reshadefx PRIVATE /w /Zc:char8_t-)

# --- the portable common code ------------------------------------------------------------------------------------
# A file belongs here when it includes nothing of POSIX, Wayland, D-Bus or OpenGL, directly or through its headers.
add_library(spatialhub_core STATIC
  src/weft.cpp
  src/weft_remote.cpp
  src/efectos_vk.cpp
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

include(CTest)
if(BUILD_TESTING)
  add_test(NAME core-check COMMAND spatialhub-core-check)
endif()

message(STATUS "SpatialHub ${ODYSSEYVK_VERSION_STRING} for Windows: core and platform skeleton (M0)")
