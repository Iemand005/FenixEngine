# FenixGame.cmake - shared build helpers for Fenix games.
# Include this from a game CMakeLists.txt after project():
#   get_filename_component(FENIX_ENGINE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../FenixEngine" ABSOLUTE)
#   include("${FENIX_ENGINE_DIR}/cmake/FenixGame.cmake")

if(DEFINED _FENIX_GAME_CMAKE_INCLUDED)
  return()
endif()
set(_FENIX_GAME_CMAKE_INCLUDED TRUE)

get_filename_component(FENIX_ENGINE_CMAKE_DIR "${CMAKE_CURRENT_LIST_DIR}" ABSOLUTE)
get_filename_component(FENIX_ENGINE_DIR "${FENIX_ENGINE_CMAKE_DIR}/.." ABSOLUTE)
get_filename_component(FENIX_ROOT_DIR "${FENIX_ENGINE_DIR}/.." ABSOLUTE)

# Common defaults (safe as normal variables; callers may override before/after).
if(NOT DEFINED CMAKE_CXX_STANDARD)
  set(CMAKE_CXX_STANDARD 17)
endif()
if(NOT DEFINED CMAKE_CXX_STANDARD_REQUIRED)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
endif()

# Prefer a consistent static MSVC runtime across engine + games unless the
# caller/project has already chosen one.
if(MSVC AND NOT DEFINED CMAKE_MSVC_RUNTIME_LIBRARY)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# Windows 7 targeting is defined globally by the root meta-build; when building
# a game standalone we still want the same baseline.
if(WIN32)
  add_compile_definitions(
    _WIN32_WINNT=0x0601
    WINVER=0x0601
    NTDDI_VERSION=0x06010000
    WIN32_LEAN_AND_MEAN
  )
endif()

function(fenix_find_engine)
  # Options: (none). Uses FENIX_ENGINE_DIR from this module.
  if(TARGET Engine)
    return()
  endif()
  if(NOT EXISTS "${FENIX_ENGINE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "FenixEngine not found at ${FENIX_ENGINE_DIR}")
  endif()
  add_subdirectory("${FENIX_ENGINE_DIR}" FenixEngine)
endfunction()

function(fenix_collect_imgui_sources out_var)
  cmake_parse_arguments(FI "SDL3;OPENGL3;VULKAN;SDL2;SDLRENDERER3;SDLGPU3" "IMGUI_DIR" "" ${ARGN})
  if(NOT FI_IMGUI_DIR)
    set(FI_IMGUI_DIR "${FENIX_ENGINE_DIR}/external/imgui")
  endif()

  set(_srcs
    ${FI_IMGUI_DIR}/imgui.cpp
    ${FI_IMGUI_DIR}/imgui_tables.cpp
    ${FI_IMGUI_DIR}/imgui_widgets.cpp
    ${FI_IMGUI_DIR}/imgui_demo.cpp
    ${FI_IMGUI_DIR}/imgui_draw.cpp
  )

  # Default backend set matches most desktop/web games in this repo.
  if(NOT FI_SDL3 AND NOT FI_OPENGL3 AND NOT FI_VULKAN AND NOT FI_SDL2 AND NOT FI_SDLRENDERER3 AND NOT FI_SDLGPU3)
    set(FI_SDL3 ON)
    set(FI_SDLGPU3 ON)
    set(FI_SDLRENDERER3 ON)
    set(FI_OPENGL3 ON)
  endif()

  if(FI_SDL3)
    list(APPEND _srcs ${FI_IMGUI_DIR}/backends/imgui_impl_sdl3.cpp)
  endif()
  if(FI_SDL2)
    list(APPEND _srcs ${FI_IMGUI_DIR}/backends/imgui_impl_sdl2.cpp)
  endif()
  if(FI_SDLGPU3)
    list(APPEND _srcs ${FI_IMGUI_DIR}/backends/imgui_impl_sdlgpu3.cpp)
  endif()
  if(FI_SDLRENDERER3)
    list(APPEND _srcs ${FI_IMGUI_DIR}/backends/imgui_impl_sdlrenderer3.cpp)
  endif()
  if(FI_OPENGL3)
    list(APPEND _srcs ${FI_IMGUI_DIR}/backends/imgui_impl_opengl3.cpp)
  endif()
  if(FI_VULKAN)
    list(APPEND _srcs ${FI_IMGUI_DIR}/backends/imgui_impl_vulkan.cpp)
  endif()

  # Dear ImGui is vendored third-party code. Its .cpp files define
  # IMGUI_DEFINE_MATH_OPERATORS before including imgui.h and imgui_internal.h
  # hard-errors if that define did not come first. Keep them out of unity blobs.
  set_source_files_properties(${_srcs} PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)

  set(${out_var} ${_srcs} PARENT_SCOPE)
endfunction()

function(fenix_add_game_target target)
  cmake_parse_arguments(FG "ANDROID_MAIN;WIN32_EXE;NO_IMGUI" "NAME" "SOURCES;IMGUI_SOURCES" ${ARGN})
  if(NOT FG_NAME)
    set(FG_NAME ${target})
  endif()

  set(_sources ${FG_SOURCES})
  if(NOT FG_NO_IMGUI)
    list(APPEND _sources ${FG_IMGUI_SOURCES})
  endif()

  if(ANDROID AND FG_ANDROID_MAIN)
    add_library(${target} SHARED ${_sources})
    # SDLActivity loads "main" (libmain.so) which must export SDL_main.
    set_target_properties(${target} PROPERTIES OUTPUT_NAME main)
    target_link_libraries(${target} PRIVATE android log)
  else()
    if(WIN32 AND FG_WIN32_EXE)
      add_executable(${target} WIN32 ${_sources})
    else()
      add_executable(${target} ${_sources})
    endif()
  endif()

  set_property(TARGET ${target} PROPERTY FENIX_GAME_NAME "${FG_NAME}")
endfunction()

function(fenix_configure_game_target target)
  cmake_parse_arguments(FC "PCH;PIPEWIRE_X11;VULKAN_DEFINE" "ENGINE_DIR" "INCLUDE_DIRS;LINK_LIBS;COMPILE_DEFINITIONS" ${ARGN})
  if(NOT FC_ENGINE_DIR)
    set(FC_ENGINE_DIR "${FENIX_ENGINE_DIR}")
  endif()

  target_include_directories(${target} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${FC_ENGINE_DIR}
    ${FC_ENGINE_DIR}/include
    ${FC_ENGINE_DIR}/external
    ${FC_ENGINE_DIR}/external/imgui
    ${FC_ENGINE_DIR}/external/kissfft
    ${FC_ENGINE_DIR}/external/SDL/include
    ${FC_ENGINE_DIR}/src
    ${FC_INCLUDE_DIRS}
  )

  target_link_libraries(${target} PRIVATE Engine ${FC_LINK_LIBS})

  if(FC_PCH)
    target_precompile_headers(${target} PRIVATE
      "$<$<COMPILE_LANGUAGE:CXX>:${FC_ENGINE_DIR}/src/pch.hpp>"
    )
  endif()

  # Shared voxel/engine inline headers use FE_HAS_VULKAN. The Engine defines it
  # only inside its own directory, so sibling game targets must see the same
  # define to keep class layouts identical across translation units.
  if(FC_VULKAN_DEFINE AND NOT ANDROID AND NOT EMSCRIPTEN AND NOT FE_EXCLUDE_VULKAN)
    target_compile_definitions(${target} PRIVATE FE_HAS_VULKAN)
  endif()

  if(FC_COMPILE_DEFINITIONS)
    target_compile_definitions(${target} PRIVATE ${FC_COMPILE_DEFINITIONS})
  endif()

  if(FC_PIPEWIRE_X11 AND NOT WIN32 AND NOT EMSCRIPTEN AND NOT ANDROID)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(PIPEWIRE REQUIRED libpipewire-0.3)
    target_include_directories(${target} PRIVATE ${PIPEWIRE_INCLUDE_DIRS})
    target_link_libraries(${target} PRIVATE ${PIPEWIRE_LIBRARIES})
    target_compile_options(${target} PRIVATE ${PIPEWIRE_CFLAGS_OTHER})

    find_package(X11 REQUIRED)
    target_link_libraries(${target} PRIVATE X11::X11)
  endif()

  if(MSVC)
    target_link_options(${target} PRIVATE $<$<CONFIG:Debug>:/DEBUG>)
  endif()

  set_property(TARGET ${target} PROPERTY VS_DEBUGGER_WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
endfunction()

function(fenix_copy_resources target)
  cmake_parse_arguments(FR "" "SOURCE;DESTINATION;TARGET_NAME" "" ${ARGN})
  if(NOT FR_SOURCE)
    set(FR_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/resources")
  endif()
  if(NOT FR_DESTINATION)
    set(FR_DESTINATION "$<TARGET_FILE_DIR:${target}>/resources")
  endif()
  if(NOT FR_TARGET_NAME)
    set(FR_TARGET_NAME "CopyResources_${target}")
  endif()

  if(NOT EXISTS "${FR_SOURCE}")
    return()
  endif()

  add_custom_target(${FR_TARGET_NAME} ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${FR_SOURCE}" "${FR_DESTINATION}"
    COMMENT "Copying ${target} resources to ${FR_DESTINATION}"
  )
  add_dependencies(${target} ${FR_TARGET_NAME})
endfunction()

function(fenix_copy_resources_post_build target)
  cmake_parse_arguments(FR "" "SOURCE;DESTINATION" "" ${ARGN})
  if(NOT FR_SOURCE)
    set(FR_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/resources")
  endif()
  if(NOT FR_DESTINATION)
    set(FR_DESTINATION "$<TARGET_FILE_DIR:${target}>/resources")
  endif()
  if(NOT EXISTS "${FR_SOURCE}")
    return()
  endif()
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${FR_SOURCE}" "${FR_DESTINATION}"
    COMMENT "Copying ${target} resources to ${FR_DESTINATION}"
  )
endfunction()

function(fenix_compile_shaders target)
  cmake_parse_arguments(FS "" "SOURCE_DIR;OUTPUT_DIR;TARGET_NAME" "SOURCES;DEFINES" ${ARGN})
  if(ANDROID OR EMSCRIPTEN)
    return()
  endif()
  if(NOT FS_SOURCE_DIR)
    set(FS_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/resources/shaders")
  endif()
  if(NOT FS_OUTPUT_DIR)
    set(FS_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/resources/shaders")
  endif()
  if(NOT FS_TARGET_NAME)
    set(FS_TARGET_NAME "SPIRV_Shaders_${target}")
  endif()

  find_program(FENIX_GLSLC glslc HINTS
    $ENV{VULKAN_SDK}/Bin
    $ENV{VULKAN_SDK}/bin
  )
  if(NOT FENIX_GLSLC)
    message(WARNING "glslc not found - shader compilation skipped for ${target}. Set VULKAN_SDK environment variable.")
    return()
  endif()

  file(MAKE_DIRECTORY "${FS_OUTPUT_DIR}")
  set(_shaders ${FS_SOURCES})
  if(NOT _shaders)
    file(GLOB _shaders "${FS_SOURCE_DIR}/*.glsl")
  endif()

  set(_outputs "")
  foreach(_shader IN LISTS _shaders)
    get_filename_component(_name "${_shader}" NAME_WE)
    if(_name MATCHES ".*Fragment.*")
      set(_stage frag)
    else()
      set(_stage vert)
    endif()
    set(_out "${FS_OUTPUT_DIR}/${_name}.spv")
    add_custom_command(
      OUTPUT "${_out}"
      COMMAND "${FENIX_GLSLC}" -fshader-stage=${_stage} --target-env=vulkan1.0 ${FS_DEFINES} "${_shader}" -o "${_out}"
      DEPENDS "${_shader}"
      COMMENT "Compiling ${_name} -> ${_name}.spv"
      VERBATIM
    )
    list(APPEND _outputs "${_out}")
  endforeach()

  if(_outputs)
    add_custom_target(${FS_TARGET_NAME} ALL DEPENDS ${_outputs})
    add_dependencies(${target} ${FS_TARGET_NAME})
  endif()
endfunction()

function(fenix_setup_emscripten target)
  cmake_parse_arguments(FE "" "RESOURCE_DIR" "EXTRA_LINK_OPTIONS" ${ARGN})
  if(NOT EMSCRIPTEN)
    return()
  endif()
  include("${FENIX_ENGINE_CMAKE_DIR}/EmscriptenConfig.cmake")
  setup_emscripten_target(${target}
    RESOURCE_DIR "${FE_RESOURCE_DIR}"
    EXTRA_LINK_OPTIONS ${FE_EXTRA_LINK_OPTIONS}
  )
endfunction()
