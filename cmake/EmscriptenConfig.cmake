# Protect against multiple inclusions
if(TARGET emscripten_wasm_settings)
    return()
endif()

# Force the canonical library path: older CMake caches can still point at the
# FenixWeb copy from before the library moved into FenixEngine/web.
set(FE_WEBXR_JS_LIBRARY "${CMAKE_CURRENT_LIST_DIR}/../web/webxr_library.js" CACHE INTERNAL "Path to the WebXR Emscripten JS library" FORCE)

option(FE_WEBXR_HOT_RELOAD "Build Emscripten targets with modularized, hot-reloadable JS glue" OFF)

function(setup_emscripten_target target_name)
    if(NOT EMSCRIPTEN)
        return()
    endif()

    set(oneValueArgs RESOURCE_DIR EXPORT_NAME HOT_RELOAD)
    set(multiValueArgs EXTRA_LINK_OPTIONS)
    cmake_parse_arguments(ARG "" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    # Debug: symbols + source maps
    target_compile_options(${target_name} PRIVATE
        $<$<CONFIG:Debug>:-g -fdebug-compilation-dir="${CMAKE_SOURCE_DIR}">
    )
    target_link_options(${target_name} PRIVATE
        $<$<CONFIG:Debug>:-g -gsource-map>
    )

    # Release: no optimization, no debug info
    # Using -O0 to prevent the optimizer from stripping typeinfo symbols
    # (e.g. "undefined symbol: typeinfo for fe::xr::IXRDevice")
    target_compile_options(${target_name} PRIVATE
        $<$<CONFIG:Release>:-O0>
    )
    target_link_options(${target_name} PRIVATE
        $<$<CONFIG:Release>:-O0>
    )

    set(_fe_exported_functions "_main,_emscripten_file_dialog_callback,_malloc,_free,_FE_AuraSetColor,_FE_ToggleImGui,_FE_IsImGuiVisible")
    if(FE_INCLUDE_WEBXR)
        set(_fe_exported_functions "${_fe_exported_functions},_FE_WebXR_RequestSession,_FE_WebXR_IsSupported,_FE_WebXR_OnSupportResult,_FE_WebXR_OnSessionStart,_FE_WebXR_OnFrame,_FE_WebXR_OnSessionEnd,_FE_WebXR_PauseLoop,_FE_WebXR_ResumeLoop")
    endif()

    # Common link flags
    target_link_options(${target_name} PRIVATE
        -sUSE_WEBGL2=1
        -sFULL_ES3=1
        -sGL_ENABLE_GET_PROC_ADDRESS=1
        -sALLOW_MEMORY_GROWTH=1
        -sINITIAL_MEMORY=128MB
        # -O0 C++ frames are large; the 64KB default stack silently overflows
        # and wraps, surfacing as "memory access out of bounds" in unrelated
        # code (e.g. SDL pointer event handlers).
        -sSTACK_SIZE=8388608
        -sNO_EXIT_RUNTIME=1
        -sEXIT_RUNTIME=0
        -sMAX_WEBGL_VERSION=2
        -sMIN_WEBGL_VERSION=2
        -sFORCE_FILESYSTEM=1
        -sEXPORTED_RUNTIME_METHODS=FS,ccall,cwrap,HEAPF32,HEAPU8
        "-sEXPORTED_FUNCTIONS=${_fe_exported_functions}"
    )

    if(FE_INCLUDE_WEBXR)
        if(NOT EXISTS "${FE_WEBXR_JS_LIBRARY}")
            message(FATAL_ERROR "FE_INCLUDE_WEBXR is ON but WebXR JS library not found: ${FE_WEBXR_JS_LIBRARY}")
        endif()
        target_link_options(${target_name} PRIVATE "--js-library=${FE_WEBXR_JS_LIBRARY}")
    endif()

    if(ARG_RESOURCE_DIR)
        if(NOT EXISTS "${ARG_RESOURCE_DIR}")
            message(WARNING "setup_emscripten_target(${target_name}): RESOURCE_DIR '${ARG_RESOURCE_DIR}' does not exist")
        endif()
        file(TO_CMAKE_PATH "${ARG_RESOURCE_DIR}" _res_cmake_path)
        target_link_options(${target_name} PRIVATE
            "--preload-file=${_res_cmake_path}@resources"
        )
    endif()

    if(ARG_EXTRA_LINK_OPTIONS)
        target_link_options(${target_name} PRIVATE ${ARG_EXTRA_LINK_OPTIONS})
    endif()

    set_target_properties(${target_name} PROPERTIES SUFFIX ".html")
endfunction()
