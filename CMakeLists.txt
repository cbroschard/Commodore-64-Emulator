cmake_minimum_required(VERSION 3.25)

project(Commodore
    DESCRIPTION "CB64 Commodore 64 Emulator"
    LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(WIN32)
    enable_language(RC)
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

# Emulator source files. ImGui is supplied separately through FetchContent.
file(GLOB_RECURSE COMMODORE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)
list(FILTER COMMODORE_SOURCES EXCLUDE REGEX "/src/imgui/")

if(WIN32)
    list(APPEND COMMODORE_SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/resources/Commodore.rc"
    )
endif()

add_executable(Commodore ${COMMODORE_SOURCES})

target_include_directories(Commodore PRIVATE
    include
    include/6502
    include/Cartridge
    include/Cartridge/IDE64
    include/Chip
    include/Common
    include/ControlPort
    include/Debug
    include/Drive
    include/EEPROM
    include/Expansion
    include/Floppy
    include/GCR
    include/IEC
    include/IEEE488
    include/Printer
    include/Serial
    include/SID
    include/Tape
    include/UI
    include/UserPort
)

if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(Commodore PRIVATE
        $<$<COMPILE_LANGUAGE:CXX>:-Wall>
        "$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<CONFIG:Debug>>:-Wnon-virtual-dtor;-Wshadow;-Wextra;-O0;-g;-fno-omit-frame-pointer;-Wpedantic;-Woverloaded-virtual;-Wformat=2>"
        $<$<AND:$<COMPILE_LANGUAGE:CXX>,$<CONFIG:Release>>:-O2>
    )
endif()

target_compile_definitions(Commodore PRIVATE
    $<$<CONFIG:Debug>:Debug>
)

if(WIN32 AND MINGW)
    target_link_options(Commodore PRIVATE
        $<$<CONFIG:Release>:-s>
        $<$<CONFIG:Release>:-mwindows>
    )
endif()

# --------------------------------------------------
# External dependencies
# --------------------------------------------------
include(FetchContent)

set(SDL3_ROOT "C:/SDK/SDL3-3.4.8/x86_64-w64-mingw32"
    CACHE PATH "SDL3 SDK directory")
set(SDL3_NET_ROOT "C:/SDK/SDL3_net-source"
    CACHE PATH "SDL3_net SDK directory")
set(BOOST_SDK_ROOT "C:/SDK/boost"
    CACHE PATH "Boost SDK directory")

option(COMMODORE_FETCH_SDL3 "Automatically download and build SDL3" OFF)
set(COMMODORE_SDL3_VERSION "latest"
    CACHE STRING "SDL3 latest stable release, branch, tag or commit")
option(COMMODORE_FETCH_SDL3_NET "Automatically download and build SDL3_net" OFF)
set(COMMODORE_SDL3_NET_VERSION "latest"
    CACHE STRING "SDL3_net latest stable release, branch, tag or commit")

# Build SDL3 and SDL3_net together to avoid mixing SDK versions.
if(COMMODORE_FETCH_SDL3_NET AND NOT COMMODORE_FETCH_SDL3)
    message(FATAL_ERROR "COMMODORE_FETCH_SDL3_NET requires COMMODORE_FETCH_SDL3=ON")
endif()

set(COMMODORE_IMGUI_VERSION "docking"
    CACHE STRING "Dear ImGui branch, tag or commit")

# Select the highest published stable SDL 3.x release, not an SDL 2.x
# maintenance release. Explicit revisions bypass the release API.
function(commodore_resolve_sdl_release repository requested output)
    if(NOT requested STREQUAL "latest")
        set(${output} "${requested}" PARENT_SCOPE)
        return()
    endif()

    string(REPLACE "/" "-" metadata_name "${repository}")
    set(metadata "${CMAKE_BINARY_DIR}/${metadata_name}-releases.json")
    set(best_version "0.0.0")
    set(best_tag "")
    set(page 1)
    while(TRUE)
        file(DOWNLOAD
            "https://api.github.com/repos/${repository}/releases?per_page=100&page=${page}"
            "${metadata}"
            STATUS download_status
            TLS_VERIFY ON
            HTTPHEADER "Accept: application/vnd.github+json"
            TIMEOUT 60
        )
        list(GET download_status 0 status_code)
        if(NOT status_code EQUAL 0)
            message(FATAL_ERROR "Unable to retrieve releases for ${repository}: ${download_status}. Supply an explicit release tag to bypass discovery.")
        endif()
        file(READ "${metadata}" release_json)
        string(JSON count LENGTH "${release_json}")
        if(count GREATER 0)
            math(EXPR last "${count} - 1")
            foreach(index RANGE ${last})
                string(JSON draft GET "${release_json}" ${index} draft)
                string(JSON prerelease GET "${release_json}" ${index} prerelease)
                string(JSON tag GET "${release_json}" ${index} tag_name)
                if(NOT draft AND NOT prerelease AND tag MATCHES "^release-(3[.][0-9]+[.][0-9]+)$")
                    set(version "${CMAKE_MATCH_1}")
                    if(version VERSION_GREATER best_version)
                        set(best_version "${version}")
                        set(best_tag "${tag}")
                    endif()
                endif()
            endforeach()
        endif()
        if(count LESS 100)
            break()
        endif()
        math(EXPR page "${page} + 1")
    endwhile()
    if(NOT best_tag)
        message(FATAL_ERROR "No published stable SDL 3.x release found for ${repository}")
    endif()
    message(STATUS "${repository} resolved release: ${best_tag}")
    set(${output} "${best_tag}" PARENT_SCOPE)
endfunction()

# SDL3: either build from source or use the existing SDK.
if(COMMODORE_FETCH_SDL3)
    set(SDL_SHARED ON CACHE BOOL "" FORCE)
    set(SDL_STATIC OFF CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)

    commodore_resolve_sdl_release("libsdl-org/SDL"
        "${COMMODORE_SDL3_VERSION}" COMMODORE_SDL3_RESOLVED)
    FetchContent_Declare(SDL3
        GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG "${COMMODORE_SDL3_RESOLVED}"
    )
    FetchContent_MakeAvailable(SDL3)
    set(COMMODORE_SDL3_LINK SDL3::SDL3)
    message(STATUS "SDL3 source: FetchContent (${COMMODORE_SDL3_RESOLVED})")
else()
    find_path(SDL3_INCLUDE_DIR NAMES SDL3/SDL.h
        HINTS "${SDL3_ROOT}/include" REQUIRED)
    find_library(SDL3_LIBRARY NAMES SDL3
        HINTS "${SDL3_ROOT}/lib" REQUIRED)
    target_include_directories(Commodore PRIVATE "${SDL3_INCLUDE_DIR}")
    set(COMMODORE_SDL3_LINK "${SDL3_LIBRARY}")
    message(STATUS "SDL3 source: Local SDK")
    message(STATUS "SDL3 include: ${SDL3_INCLUDE_DIR}")
    message(STATUS "SDL3 library: ${SDL3_LIBRARY}")
endif()

# SDL3_net: build against the fetched SDL3 or use the existing SDK.
if(COMMODORE_FETCH_SDL3_NET)
    set(BUILD_SHARED_LIBS ON CACHE BOOL "Build shared libraries" FORCE)
    set(SDLNET_SAMPLES OFF CACHE BOOL "" FORCE)
    set(SDLNET_INSTALL OFF CACHE BOOL "" FORCE)
    set(SDLNET_WERROR OFF CACHE BOOL "" FORCE)

    commodore_resolve_sdl_release("libsdl-org/SDL_net"
        "${COMMODORE_SDL3_NET_VERSION}" COMMODORE_SDL3_NET_RESOLVED)
    FetchContent_Declare(SDL3_net
        GIT_REPOSITORY https://github.com/libsdl-org/SDL_net.git
        GIT_TAG "${COMMODORE_SDL3_NET_RESOLVED}"
    )
    FetchContent_MakeAvailable(SDL3_net)
    set(COMMODORE_SDL3_NET_LINK SDL3_net::SDL3_net)
    message(STATUS "SDL3_net source: FetchContent (${COMMODORE_SDL3_NET_RESOLVED})")
else()
    find_path(SDL3_NET_INCLUDE_DIR NAMES SDL3_net/SDL_net.h
        HINTS "${SDL3_NET_ROOT}/include" REQUIRED)
    find_library(SDL3_NET_LIBRARY NAMES SDL3_net
        HINTS "${SDL3_NET_ROOT}/lib" REQUIRED)
    target_include_directories(Commodore PRIVATE "${SDL3_NET_INCLUDE_DIR}")
    set(COMMODORE_SDL3_NET_LINK "${SDL3_NET_LIBRARY}")
    message(STATUS "SDL3_net source: Local SDK")
    message(STATUS "SDL3_net include: ${SDL3_NET_INCLUDE_DIR}")
    message(STATUS "SDL3_net library: ${SDL3_NET_LIBRARY}")
endif()

# Avoid conflicts with legacy MinGW read/write declarations.
if(MINGW AND TARGET SDL3_net-shared)
    target_compile_definitions(SDL3_net-shared PRIVATE NO_OLDNAMES)
endif()

target_link_libraries(Commodore PRIVATE
    ${COMMODORE_SDL3_NET_LINK}
    ${COMMODORE_SDL3_LINK}
)

# Boost.Program_options: build from source or use the existing SDK.
option(COMMODORE_FETCH_BOOST "Automatically download and build Boost.Program_options" OFF)
set(COMMODORE_BOOST_VERSION "latest"
    CACHE STRING "Boost release version or latest")

if(COMMODORE_FETCH_BOOST)
    # SDL_net uses BUILD_SHARED_LIBS=ON. Scope the static Boost setting
    # to this function so it cannot change the other dependencies.
    function(commodore_fetch_boost)
        set(BUILD_SHARED_LIBS OFF)
        set(BOOST_INCLUDE_LIBRARIES program_options)
        set(BOOST_ENABLE_CMAKE ON)
        set(BOOST_SKIP_INSTALL_RULES ON)
        set(BUILD_TESTING OFF)
        # Resolve the release through GitHub instead of guessing asset names.
        if(COMMODORE_BOOST_VERSION STREQUAL "latest")
            set(BOOST_RELEASE_API
                "https://api.github.com/repos/boostorg/boost/releases/latest")
        else()
            set(BOOST_RELEASE_API
                "https://api.github.com/repos/boostorg/boost/releases/tags/boost-${COMMODORE_BOOST_VERSION}")
        endif()

        file(DOWNLOAD
            "${BOOST_RELEASE_API}"
            "${CMAKE_BINARY_DIR}/boost-release.json"
            STATUS BOOST_DOWNLOAD_STATUS
            TLS_VERIFY ON
            HTTPHEADER "Accept: application/vnd.github+json"
            TIMEOUT 60
        )
        list(GET BOOST_DOWNLOAD_STATUS 0 BOOST_STATUS_CODE)
        if(NOT BOOST_STATUS_CODE EQUAL 0)
            message(FATAL_ERROR
                "Unable to retrieve Boost release: ${BOOST_DOWNLOAD_STATUS}")
        endif()

        file(READ "${CMAKE_BINARY_DIR}/boost-release.json" BOOST_RELEASE_JSON)
        string(JSON BOOST_RELEASE_TAG GET "${BOOST_RELEASE_JSON}" tag_name)
        string(JSON BOOST_ASSET_COUNT LENGTH "${BOOST_RELEASE_JSON}" assets)
        set(BOOST_DOWNLOAD_URL "")
        set(BOOST_HASH_ARGS "")

        if(BOOST_ASSET_COUNT GREATER 0)
            math(EXPR BOOST_LAST_ASSET "${BOOST_ASSET_COUNT} - 1")
            foreach(INDEX RANGE ${BOOST_LAST_ASSET})
                string(JSON BOOST_ASSET_NAME GET "${BOOST_RELEASE_JSON}"
                    assets ${INDEX} name)
                if(BOOST_ASSET_NAME MATCHES "-cmake[.](7z|tar[.]gz|tar[.]xz|zip)$")
                    string(JSON BOOST_DOWNLOAD_URL GET "${BOOST_RELEASE_JSON}"
                        assets ${INDEX} browser_download_url)
                    # Verify the archive against GitHub's SHA-256 digest when available.
                    string(JSON BOOST_ASSET_DIGEST ERROR_VARIABLE BOOST_DIGEST_ERROR
                        GET "${BOOST_RELEASE_JSON}" assets ${INDEX} digest)
                    if(NOT BOOST_DIGEST_ERROR AND BOOST_ASSET_DIGEST MATCHES "^sha256:([0-9a-fA-F]+)$")
                        set(BOOST_HASH_ARGS URL_HASH "SHA256=${CMAKE_MATCH_1}")
                    endif()
                    break()
                endif()
            endforeach()
        endif()

        if(NOT BOOST_DOWNLOAD_URL)
            message(FATAL_ERROR
                "No CMake-compatible archive found for ${BOOST_RELEASE_TAG}")
        endif()

        message(STATUS "Boost resolved release: ${BOOST_RELEASE_TAG}")
        message(STATUS "Boost download: ${BOOST_DOWNLOAD_URL}")
        FetchContent_Declare(Boost
            URL "${BOOST_DOWNLOAD_URL}"
            ${BOOST_HASH_ARGS}
            TLS_VERIFY ON
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        )
        FetchContent_MakeAvailable(Boost)
        set(COMMODORE_BOOST_RESOLVED "${BOOST_RELEASE_TAG}" PARENT_SCOPE)
        set(COMMODORE_BOOST_ARCHIVE "${BOOST_DOWNLOAD_URL}" PARENT_SCOPE)
        set(COMMODORE_BOOST_DIGEST "${BOOST_ASSET_DIGEST}" PARENT_SCOPE)
    endfunction()
    commodore_fetch_boost()
    target_link_libraries(Commodore PRIVATE Boost::program_options)
    message(STATUS "Boost source: FetchContent (${COMMODORE_BOOST_VERSION})")
else()
    find_path(BOOST_INCLUDE_DIR NAMES boost/program_options.hpp
        HINTS "${BOOST_SDK_ROOT}/include/boost-1_88"
              "${BOOST_SDK_ROOT}/include" "${BOOST_SDK_ROOT}"
        REQUIRED)
    find_library(BOOST_PROGRAM_OPTIONS_RELEASE
        NAMES boost_program_options-mgw14-mt-x64-1_88 boost_program_options
        HINTS "${BOOST_SDK_ROOT}/lib" REQUIRED)
    find_library(BOOST_PROGRAM_OPTIONS_DEBUG
        NAMES boost_program_options-mgw14-mt-d-x64-1_88
        HINTS "${BOOST_SDK_ROOT}/lib")
    if(NOT BOOST_PROGRAM_OPTIONS_DEBUG)
        set(BOOST_PROGRAM_OPTIONS_DEBUG "${BOOST_PROGRAM_OPTIONS_RELEASE}")
    endif()
    target_include_directories(Commodore PRIVATE "${BOOST_INCLUDE_DIR}")
    target_link_libraries(Commodore PRIVATE
        optimized "${BOOST_PROGRAM_OPTIONS_RELEASE}"
        debug "${BOOST_PROGRAM_OPTIONS_DEBUG}"
    )
    message(STATUS "Boost include: ${BOOST_INCLUDE_DIR}")
    message(STATUS "Boost Release: ${BOOST_PROGRAM_OPTIONS_RELEASE}")
    message(STATUS "Boost Debug: ${BOOST_PROGRAM_OPTIONS_DEBUG}")
endif()

# Dear ImGui: download the selected docking revision.
FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG "${COMMODORE_IMGUI_VERSION}"
)
FetchContent_MakeAvailable(imgui)

target_sources(Commodore PRIVATE
    "${imgui_SOURCE_DIR}/imgui.cpp"
    "${imgui_SOURCE_DIR}/imgui_draw.cpp"
    "${imgui_SOURCE_DIR}/imgui_tables.cpp"
    "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp"
    "${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp"
)
target_include_directories(Commodore BEFORE PRIVATE
    "${imgui_SOURCE_DIR}"
    "${imgui_SOURCE_DIR}/backends"
    "${imgui_SOURCE_DIR}/misc/cpp"
)
message(STATUS "Dear ImGui revision: ${COMMODORE_IMGUI_VERSION}")
message(STATUS "Dear ImGui source: ${imgui_SOURCE_DIR}")

# Build provenance (no additional network requests).
find_package(Git QUIET)
function(commodore_git_revision directory output)
    set(revision "unknown")
    if(GIT_FOUND AND EXISTS "${directory}/.git")
        execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD
            WORKING_DIRECTORY "${directory}"
            RESULT_VARIABLE result OUTPUT_VARIABLE hash
            OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        if(result EQUAL 0 AND hash)
            set(revision "${hash}")
        endif()
    endif()
    set(${output} "${revision}" PARENT_SCOPE)
endfunction()
commodore_git_revision("${CMAKE_CURRENT_SOURCE_DIR}" CB64_COMMIT)
commodore_git_revision("${imgui_SOURCE_DIR}" CB64_IMGUI_COMMIT)
if(COMMODORE_FETCH_SDL3)
    commodore_git_revision("${sdl3_SOURCE_DIR}" CB64_SDL_COMMIT)
    set(CB64_SDL_INFO "${COMMODORE_SDL3_RESOLVED} (${CB64_SDL_COMMIT})")
else()
    set(CB64_SDL_INFO "Local SDK (version not verified)")
endif()
if(COMMODORE_FETCH_SDL3_NET)
    commodore_git_revision("${sdl3_net_SOURCE_DIR}" CB64_NET_COMMIT)
    set(CB64_NET_INFO "${COMMODORE_SDL3_NET_RESOLVED} (${CB64_NET_COMMIT})")
else()
    set(CB64_NET_INFO "Local SDK (version not verified)")
endif()
if(COMMODORE_FETCH_BOOST)
    if(NOT COMMODORE_BOOST_DIGEST MATCHES "^sha256:[0-9a-fA-F]+$")
        set(COMMODORE_BOOST_DIGEST "unavailable")
    endif()
    set(CB64_BOOST_INFO "${COMMODORE_BOOST_RESOLVED}")
else()
    set(CB64_BOOST_INFO "Local SDK (version not verified)")
    set(COMMODORE_BOOST_ARCHIVE "not applicable")
    set(COMMODORE_BOOST_DIGEST "not applicable")
endif()
math(EXPR CB64_ARCH_BITS "${CMAKE_SIZEOF_VOID_P} * 8")
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/BUILD_INFO.txt" CONTENT
"CB64 Build Information
Source commit: ${CB64_COMMIT}
Configuration: $<CONFIG>
Architecture: ${CB64_ARCH_BITS}-bit
C++ standard: ${CMAKE_CXX_STANDARD}
Compiler: ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}
CMake: ${CMAKE_VERSION}
SDL3: ${CB64_SDL_INFO}
SDL3_net: ${CB64_NET_INFO}
Boost: ${CB64_BOOST_INFO}
Boost archive: ${COMMODORE_BOOST_ARCHIVE}
Boost archive digest: ${COMMODORE_BOOST_DIGEST}
Dear ImGui revision: ${COMMODORE_IMGUI_VERSION}
Dear ImGui commit: ${CB64_IMGUI_COMMIT}
")

# --------------------------------------------------
# Third-party license collection
# --------------------------------------------------

set(COMMODORE_LICENSE_OUTPUT
    "${CMAKE_BINARY_DIR}/licenses"
)

file(MAKE_DIRECTORY "${COMMODORE_LICENSE_OUTPUT}")

function(commodore_collect_license name source destination)
    if(EXISTS "${source}")
        configure_file(
            "${source}"
            "${COMMODORE_LICENSE_OUTPUT}/${destination}"
            COPYONLY
        )

        message(STATUS "Collected ${name} license")
    else()
        message(FATAL_ERROR
            "License file for ${name} not found: ${source}"
        )
    endif()
endfunction()

# SDL3
if(COMMODORE_FETCH_SDL3)
    commodore_collect_license(
        "SDL3"
        "${sdl3_SOURCE_DIR}/LICENSE.txt"
        "SDL3-LICENSE.txt"
    )
endif()

# SDL3_net
if(COMMODORE_FETCH_SDL3_NET)
    commodore_collect_license(
        "SDL3_net"
        "${sdl3_net_SOURCE_DIR}/LICENSE.txt"
        "SDL3_net-LICENSE.txt"
    )
endif()

# Boost
if(COMMODORE_FETCH_BOOST)
    FetchContent_GetProperties(Boost
        SOURCE_DIR COMMODORE_BOOST_SOURCE_DIR
    )

    commodore_collect_license(
        "Boost"
        "${COMMODORE_BOOST_SOURCE_DIR}/LICENSE_1_0.txt"
        "Boost-LICENSE.txt"
    )
endif()

# Dear ImGui
commodore_collect_license(
    "Dear ImGui"
    "${imgui_SOURCE_DIR}/LICENSE.txt"
    "ImGui-LICENSE.txt"
)

# --------------------------------------------------
# Windows runtime deployment
# --------------------------------------------------
if(WIN32 AND MINGW)
    get_filename_component(MINGW_BIN_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)

    # Use the generated DLL when SDL3 is built from source.
    if(COMMODORE_FETCH_SDL3)
        set(COMMODORE_SDL3_RUNTIME "$<TARGET_FILE:SDL3::SDL3-shared>")
    else()
        find_file(SDL3_RUNTIME NAMES SDL3.dll
            HINTS "${SDL3_ROOT}/bin" "${SDL3_ROOT}/lib" REQUIRED)
        set(COMMODORE_SDL3_RUNTIME "${SDL3_RUNTIME}")
    endif()

    if(COMMODORE_FETCH_SDL3_NET)
        set(COMMODORE_SDL3_NET_RUNTIME "$<TARGET_FILE:SDL3_net::SDL3_net-shared>")
    else()
        find_file(SDL3_NET_RUNTIME NAMES SDL3_net.dll
            HINTS "${SDL3_NET_ROOT}/bin"
                  "${SDL3_NET_ROOT}/lib"
                  "${SDL3_NET_ROOT}/build-mingw"
            REQUIRED)
        set(COMMODORE_SDL3_NET_RUNTIME "${SDL3_NET_RUNTIME}")
    endif()

    set(COMMODORE_RUNTIME_FILES
        "${COMMODORE_SDL3_RUNTIME}"
        "${COMMODORE_SDL3_NET_RUNTIME}"
        "${MINGW_BIN_DIR}/libgcc_s_seh-1.dll"
        "${MINGW_BIN_DIR}/libstdc++-6.dll"
        "${MINGW_BIN_DIR}/libwinpthread-1.dll"
    )

    foreach(RUNTIME_FILE IN LISTS COMMODORE_RUNTIME_FILES)
        # Generated target files are available only after compilation.
        if(RUNTIME_FILE MATCHES "^\\$<")
            continue()
        endif()
        if(NOT EXISTS "${RUNTIME_FILE}")
            message(FATAL_ERROR "Required runtime file missing: ${RUNTIME_FILE}")
        endif()
    endforeach()

    add_custom_target(CommodoreRuntime ALL
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:Commodore>"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${COMMODORE_RUNTIME_FILES} "$<TARGET_FILE_DIR:Commodore>"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/distribution/commodore.cfg"
            "$<TARGET_FILE_DIR:Commodore>/commodore.cfg"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_BINARY_DIR}/BUILD_INFO.txt" "$<TARGET_FILE_DIR:Commodore>/BUILD_INFO.txt"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${COMMODORE_LICENSE_OUTPUT}"
            "$<TARGET_FILE_DIR:Commodore>/licenses"
        DEPENDS Commodore
        COMMENT "Deploying CB64 runtime dependencies"
        VERBATIM
    )
    message(STATUS "MinGW runtime directory: ${MINGW_BIN_DIR}")
    message(STATUS "SDL3 runtime: ${COMMODORE_SDL3_RUNTIME}")
    message(STATUS "SDL3_net runtime: ${COMMODORE_SDL3_NET_RUNTIME}")
endif()

get_target_property(COMMODORE_ALL_SOURCES Commodore SOURCES)
list(LENGTH COMMODORE_ALL_SOURCES COMMODORE_SOURCE_COUNT)
message(STATUS "CB64 build configuration")
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "C++ standard: ${CMAKE_CXX_STANDARD}")
message(STATUS "Compiler: ${CMAKE_CXX_COMPILER}")
message(STATUS "Source files: ${COMMODORE_SOURCE_COUNT}")
message(STATUS "Output directory: ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
