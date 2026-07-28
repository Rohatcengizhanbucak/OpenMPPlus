cmake_minimum_required(VERSION 3.25)

project(
    OpenMPPlus
    VERSION 1.0.0
    DESCRIPTION "Native client extension platform for open.mp"
    LANGUAGES CXX
)

include(CTest)
include(FetchContent)

if(CMAKE_VERSION VERSION_GREATER_EQUAL 4.0)
    set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
endif()

option(OPENMP_PLUS_BUILD_CLIENT "Build the Win32 client library" ${WIN32})
option(OPENMP_PLUS_BUILD_SERVER_COMPONENT "Build the open.mp server component" ON)
option(OPENMP_PLUS_STRICT_WARNINGS "Treat project warnings as errors" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

function(openmp_plus_target_defaults target)
    target_compile_features(${target} PUBLIC cxx_std_20)

    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /Zc:preprocessor)
        if(OPENMP_PLUS_STRICT_WARNINGS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
        if(OPENMP_PLUS_STRICT_WARNINGS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()

add_library(openmp_plus_protocol STATIC
    src/protocol/protocol.cpp
)
target_include_directories(openmp_plus_protocol PUBLIC include)
openmp_plus_target_defaults(openmp_plus_protocol)

add_library(openmp_plus_core STATIC
    src/core/asset_store.cpp
    src/core/connection_controller.cpp
    src/core/document_controller.cpp
    src/core/document_registry.cpp
    src/core/input_manager.cpp
    src/core/rate_limiter.cpp
    src/core/runtime.cpp
    src/core/samp_profile.cpp
    src/core/session_registry.cpp
    src/core/target_controller.cpp
    src/core/target_ui_model.cpp
    src/core/target_registry.cpp
    src/core/ui_debugger.cpp
    src/core/ui_localization.cpp
    src/core/ui_scaling.cpp
    src/core/vehicle_controller.cpp
    src/core/vehicle_registry.cpp
)
target_include_directories(openmp_plus_core PUBLIC include)
target_link_libraries(openmp_plus_core PUBLIC openmp_plus_protocol)
openmp_plus_target_defaults(openmp_plus_core)

if(OPENMP_PLUS_BUILD_CLIENT)
    if(NOT WIN32)
        message(FATAL_ERROR "The client library currently supports Windows only.")
    endif()
    if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
        message(FATAL_ERROR "The GTA: San Andreas client library must be built for Win32.")
    endif()

    set(BUILD_SHARED_LIBS OFF)
    set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
    set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
    set(FT_DISABLE_PNG ON CACHE BOOL "" FORCE)
    set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
    set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)
    FetchContent_Declare(
        freetype
        GIT_REPOSITORY https://github.com/freetype/freetype.git
        GIT_TAG 534ad3456055ee1f65ecde3bcf22a656a31514d1
        GIT_SHALLOW FALSE
    )
    FetchContent_MakeAvailable(freetype)
    if(NOT TARGET Freetype::Freetype)
        add_library(Freetype::Freetype ALIAS freetype)
    endif()

    set(RMLUI_SAMPLES OFF CACHE BOOL "" FORCE)
    set(RMLUI_FONT_ENGINE freetype CACHE STRING "" FORCE)
    set(RMLUI_LUA_BINDINGS OFF CACHE BOOL "" FORCE)
    set(RMLUI_PRECOMPILED_HEADERS OFF CACHE BOOL "" FORCE)
    set(RMLUI_COMPILER_OPTIONS OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(
        rmlui
        GIT_REPOSITORY https://github.com/mikke89/RmlUi.git
        GIT_TAG d3d5793ca4caba7e14e368186acc2c6a5233af98
        GIT_SHALLOW FALSE
    )
    FetchContent_MakeAvailable(rmlui)

    add_library(openmp_plus_client SHARED
        src/client/client_log.cpp
        src/client/client_runtime.cpp
        src/client/crash_diagnostics.cpp
        src/client/d3d9_render_backend.cpp
        src/client/dllmain.cpp
        src/client/game_input_module.cpp
        src/client/gta_ui_state.cpp
        src/client/rmlui_d3d9_renderer.cpp
        src/client/rmlui_interfaces.cpp
        src/client/rmlui_runtime.cpp
        src/client/samp_cursor_bridge.cpp
        src/client/transport_module.cpp
        src/client/win32_rak_transport.cpp
    )
    target_include_directories(openmp_plus_client PRIVATE include src/client)
    target_link_libraries(openmp_plus_client
        PRIVATE openmp_plus_core RmlUi::Core RmlUi::Debugger d3d9 dbghelp
    )
    target_compile_definitions(openmp_plus_client PRIVATE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        OPENMP_PLUS_CLIENT_EXPORTS
    )
    set_target_properties(openmp_plus_client PROPERTIES
        OUTPUT_NAME "openmp-plus"
        PREFIX ""
        SUFFIX ".asi"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/dist/client"
    )
    openmp_plus_target_defaults(openmp_plus_client)

    set(openmp_plus_ui_output "$<TARGET_FILE_DIR:openmp_plus_client>/openmp-plus/ui")
    set(openmp_plus_license_output
        "$<TARGET_FILE_DIR:openmp_plus_client>/openmp-plus/licenses")
    add_custom_target(openmp_plus_client_package ALL
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "${openmp_plus_ui_output}/fonts"
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "${openmp_plus_license_output}"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/ui"
            "${openmp_plus_ui_output}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${rmlui_SOURCE_DIR}/Samples/assets/LatoLatin-Regular.ttf"
            "${openmp_plus_ui_output}/fonts/LatoLatin-Regular.ttf"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${rmlui_SOURCE_DIR}/Samples/assets/LICENSE.txt"
            "${openmp_plus_ui_output}/fonts/LICENSE.txt"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${rmlui_SOURCE_DIR}/LICENSE.txt"
            "${openmp_plus_license_output}/RmlUi-LICENSE.txt"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${freetype_SOURCE_DIR}/docs/FTL.TXT"
            "${openmp_plus_license_output}/FreeType-FTL.txt"
        DEPENDS openmp_plus_client
        VERBATIM
    )
endif()

if(OPENMP_PLUS_BUILD_SERVER_COMPONENT)
    FetchContent_Declare(
        openmp_sdk
        GIT_REPOSITORY https://github.com/openmultiplayer/open.mp-sdk.git
        GIT_TAG 473b732b2de159773b2e2908fd11aa99f07db284
        GIT_SHALLOW FALSE
    )
    FetchContent_MakeAvailable(openmp_sdk)

    FetchContent_Declare(
        openmp_network
        GIT_REPOSITORY https://github.com/openmultiplayer/open.mp-network.git
        GIT_TAG f223fbd90e414f6c35f1d20cf916314ea5dcff6f
        GIT_SHALLOW FALSE
    )
    FetchContent_MakeAvailable(openmp_network)

    FetchContent_Declare(
        pawn_compiler_headers
        GIT_REPOSITORY https://github.com/pawn-lang/compiler.git
        GIT_TAG 134ad7a836c581546665340aedb59efd4636e269
        GIT_SHALLOW FALSE
        SOURCE_SUBDIR openmp-plus-header-only
    )
    FetchContent_MakeAvailable(pawn_compiler_headers)

    add_library(openmp_plus_component SHARED
        src/server/component.cpp
        src/server/entry.cpp
        src/server/pawn_bridge.cpp
    )
    target_include_directories(openmp_plus_component PRIVATE
        include
        src/server
        "${pawn_compiler_headers_SOURCE_DIR}/source"
    )
    target_link_libraries(openmp_plus_component PRIVATE
        openmp_plus_core
        OMP-SDK
        OMP-Network
    )
    target_compile_definitions(openmp_plus_component PRIVATE
        HAVE_STDINT_H=1
        PAWN_CELL_SIZE=32
    )
    set_target_properties(openmp_plus_component PROPERTIES
        OUTPUT_NAME "openmp-plus"
        PREFIX ""
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/dist/server/components"
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/dist/server/components"
    )
    if(MSVC)
        target_compile_options(openmp_plus_component PRIVATE
            /external:anglebrackets
            /external:W0
        )
    endif()
    openmp_plus_target_defaults(openmp_plus_component)
endif()

if(BUILD_TESTING)
    add_executable(openmp_plus_tests
        tests/asset_store_tests.cpp
        tests/connection_controller_tests.cpp
        tests/document_controller_tests.cpp
        tests/document_registry_tests.cpp
        tests/input_manager_tests.cpp
        tests/protocol_tests.cpp
        tests/rate_limiter_tests.cpp
        tests/runtime_tests.cpp
        tests/samp_profile_tests.cpp
        tests/session_registry_tests.cpp
        tests/target_controller_tests.cpp
        tests/target_ui_model_tests.cpp
        tests/target_registry_tests.cpp
        tests/ui_debugger_tests.cpp
        tests/ui_localization_tests.cpp
        tests/ui_scaling_tests.cpp
        tests/ui_visibility_tests.cpp
        tests/vehicle_controller_tests.cpp
        tests/vehicle_registry_tests.cpp
        tests/test_main.cpp
    )
    target_include_directories(openmp_plus_tests PRIVATE include tests)
    target_link_libraries(openmp_plus_tests PRIVATE openmp_plus_core)
    openmp_plus_target_defaults(openmp_plus_tests)
    add_test(NAME openmp_plus_tests COMMAND openmp_plus_tests)

    add_executable(openmp_plus_integration_tests
        tests/integration_tests.cpp
    )
    target_include_directories(openmp_plus_integration_tests PRIVATE include tests)
    target_link_libraries(openmp_plus_integration_tests PRIVATE openmp_plus_core)
    openmp_plus_target_defaults(openmp_plus_integration_tests)
    add_test(NAME openmp_plus_integration_tests COMMAND openmp_plus_integration_tests)

    if(WIN32 AND OPENMP_PLUS_BUILD_CLIENT)
        add_executable(openmp_plus_client_load_smoke
            tests/client_load_smoke.cpp
        )
        target_compile_definitions(openmp_plus_client_load_smoke PRIVATE
            WIN32_LEAN_AND_MEAN
            NOMINMAX
        )
        openmp_plus_target_defaults(openmp_plus_client_load_smoke)
        add_dependencies(openmp_plus_client_load_smoke openmp_plus_client_package)
        add_test(
            NAME openmp_plus_client_load_smoke
            COMMAND openmp_plus_client_load_smoke
                $<TARGET_FILE:openmp_plus_client>
                "$<TARGET_FILE_DIR:openmp_plus_client>/openmp-plus/ui"
                "$<TARGET_FILE_DIR:openmp_plus_client>/openmp-plus/licenses"
        )
    endif()

    if(WIN32)
        find_program(OPENMP_PLUS_POWERSHELL_EXECUTABLE
            NAMES powershell pwsh
            REQUIRED
        )
        add_test(
            NAME openmp_plus_release_pipeline
            COMMAND "${OPENMP_PLUS_POWERSHELL_EXECUTABLE}"
                -NoProfile
                -ExecutionPolicy Bypass
                -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/release_pipeline_tests.ps1"
                -SourceRoot "${CMAKE_CURRENT_SOURCE_DIR}"
        )
    endif()
endif()
