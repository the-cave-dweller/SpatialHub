# Shaders: GLSL -> SPIR-V -> C++ header, shared by every platform (included from CMakeLists.txt and
# cmake/platform-windows.cmake). Moved out of CMakeLists.txt verbatim; the generated build is the same.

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
  if(variable STREQUAL "weaveRefineFragSpv")
    set(nombre "weave_refine")
    set(shader_defines "-DSPATIALHUB_REFINE_PASS=1")
  elseif(variable STREQUAL "weaveFlatPlainFragSpv")
    set(nombre "weave_flat_plain")
    set(shader_defines "-DSPATIALHUB_FLAT_OUTPUT=1" "-DSPATIALHUB_FLAT_PLAIN=1")
  elseif(variable STREQUAL "weaveFlatFragSpv")
    set(nombre "weave_flat")
    set(shader_defines "-DSPATIALHUB_FLAT_OUTPUT=1")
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
    DEPENDS "${CMAKE_SOURCE_DIR}/shaders/${archivo}" "${CMAKE_SOURCE_DIR}/cmake/embed.cmake"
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
