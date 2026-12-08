# ===================================
# Velocity-Next - CMake superproject
# ===================================
# Project structure:
#   cmake/            - CMake modules (msvc-toolchain.cmake, etc.)
#   DeviceHelper/     - Privileged device helper (raw disk access)
#   Velocity/         - Main GUI application
#   XboxInternals/    - Xbox file format library
#   externals/vcpkg/  - vcpkg package manager (Git submodule; provides Botan)
#   out/build/        - Generated build outputs (not in source control)
#   specs/            - Feature specifications and documentation
cmake_minimum_required(VERSION 3.25)

# Prevent in-source builds
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR "
In-source builds are not allowed!

Please create a separate build directory and run CMake from there:

  cmake -B out/build/your-preset
  cmake --build out/build/your-preset

Or use a preset:

  cmake --preset windows-mingw-release
  cmake --build --preset windows-mingw-release

To clean up, remove: CMakeCache.txt and CMakeFiles/
")
endif()

project(VelocityNext VERSION 0.3.2 LANGUAGES CXX)

# Display build configuration for debugging
message(STATUS "Generator: ${CMAKE_GENERATOR}")
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
if(CMAKE_GENERATOR_PLATFORM)
    message(STATUS "Platform: ${CMAKE_GENERATOR_PLATFORM}")
endif()

# Export compilation database for clang-tidy / clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Use folders in the IDE (Qt Creator, VS Code, ...) for cleaner grouping
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

# Build System Strategy:
# - All presets use the Ninja generator for consistency across platforms
# - Supported toolchains: GCC (Linux), Clang (macOS), MinGW-w64 (Windows)
# - Presets use single-config (separate directories per build type)

# Platform-specific settings
if(APPLE)
    set(PLATFORM_BUILD_NAME "OSX" CACHE STRING "Platform build name")
elseif(UNIX AND NOT APPLE)
    set(PLATFORM_BUILD_NAME "Unix" CACHE STRING "Platform build name") 
elseif(WIN32)
    set(PLATFORM_BUILD_NAME "Win" CACHE STRING "Platform build name")
endif()

# Enforce C++20
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Create an INTERFACE library to hold common compile options
add_library(velocity_compiler_flags INTERFACE)

# Warnings are opt-out only for consumers that cannot tolerate them; the
# project targets stay warning-clean on GCC, Clang/AppleClang, MinGW and MSVC.
# -Wsuggest-override asks for `override` wherever a function overrides one;
# /W4 is MSVC's counterpart of -Wall -Wextra.
# -Wconversion flags implicit narrowing (u64 to u32 and the like), which in
# file-format and drive code truncates sizes and offsets without a word; MSVC's
# /W4 reports the same as C4244/C4267. Narrow with XboxInternals::Narrow (it
# throws when the value does not fit) or with a commented static_cast where
# the range is known.
# -Wold-style-cast keeps C-style casts out: each one is a static_cast,
# reinterpret_cast or const_cast that does not say which. MSVC has no
# counterpart, so the GCC and Clang builds guard it.
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang|AppleClang")
    target_compile_options(velocity_compiler_flags INTERFACE -Wall -Wextra -Wsuggest-override -Wconversion
            -Wold-style-cast)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        # Clang's -Wconversion also covers signed/unsigned changes of the same
        # width, which GCC leaves out for C++ and MSVC does not report at /W4.
        target_compile_options(velocity_compiler_flags INTERFACE -Wno-sign-conversion)
    endif()
elseif(MSVC)
    # C4251 ("needs a DLL interface") fires for every std:: member of an
    # exported class when XboxInternals is a DLL. Velocity and the library are
    # always built together, with the same compiler and runtime, so the warning
    # names no real mismatch.
    target_compile_options(velocity_compiler_flags INTERFACE /W4 /wd4251)
endif()

# Sources are UTF-8. GCC and Clang assume that already; MSVC (and clang-cl)
# would read them in the system code page (e.g. CP1252) and mangle non-ASCII
# literals, so tell it, for every target including xbstore-cli.
if(MSVC)
    add_compile_options(/utf-8)
endif()

# All Velocity targets (XboxInternals, Velocity) must link against velocity_compiler_flags
# so the common compile options apply uniformly to GCC, Clang and MinGW.
# Example: target_link_libraries(MyTarget PRIVATE velocity_compiler_flags)

# Runtime instrumentation. Empty (default) keeps release builds untouched.
# Usage: -DSANITIZERS=address,undefined   or   -DSANITIZERS=thread
set(SANITIZERS "" CACHE STRING "Comma-separated sanitizer list (address,undefined,thread); empty disables")
if(SANITIZERS)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang|AppleClang")
        message(FATAL_ERROR "SANITIZERS requires GCC or Clang (found ${CMAKE_CXX_COMPILER_ID})")
    endif()
    add_compile_options(-fsanitize=${SANITIZERS} -fno-sanitize-recover=all -fno-omit-frame-pointer)
    add_link_options(-fsanitize=${SANITIZERS})
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        # Cheap container bounds checks in libstdc++ (operator[], iterators).
        add_compile_definitions(_GLIBCXX_ASSERTIONS)
    endif()
    message(STATUS "Sanitizers enabled: ${SANITIZERS}")
endif()

# libFuzzer targets (Clang only; see tests/). Off by default.
option(BUILD_FUZZERS "Build libFuzzer targets (requires Clang)" OFF)

# Configure-time network probes (GitHub API). Off by default: they are not
# needed to build and consume the anonymous rate limit.
option(VELOCITY_CHECK_DEPENDENCY_UPDATES
    "Query GitHub for newer Botan/Python versions at configure time" OFF)

# ------------------------------
# Options
# ------------------------------
# XboxInternals library build configuration:
# - Default: BUILD_XBOXINTERNALS_SHARED=ON (shared library only)
# - Both ON: Builds both shared and static variants
# - Both OFF: Automatically enables STATIC to ensure library is built
option(BUILD_XBOXINTERNALS_SHARED "Build XboxInternals as a shared library" ON)
option(BUILD_XBOXINTERNALS_STATIC "Also build XboxInternals as a static library" OFF)

# Ensure at least one library type is built
if(NOT BUILD_XBOXINTERNALS_SHARED AND NOT BUILD_XBOXINTERNALS_STATIC)
    message(STATUS "Neither SHARED nor STATIC selected for XboxInternals; defaulting to STATIC")
    set(BUILD_XBOXINTERNALS_STATIC ON)
endif()

# Qt setup
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# ------------------------------
# Qt Discovery
# ------------------------------
set(QT_MIN_VERSION "6.12.0")

# Make cmake/ available for SideloadQt.cmake
list(PREPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")
include(SideloadQt)

find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Core Xml Widgets Network Concurrent)

message(STATUS "Found Qt6 ${Qt6Core_VERSION} at: ${Qt6Core_DIR}")

# Qt <= 6.8.3 (QTBUG-137687): Qt's FindWrapOpenGL always links AGL on macOS, either as a
# literal "-framework AGL" fallback or as the path of an AGL.framework folder that the newest
# macOS SDKs still ship without a linkable library ("ld: framework 'AGL' not found"), since
# Apple removed AGL. Nothing here uses AGL (Qt 6 renders via Metal/NSOpenGL), so drop both forms.
if(APPLE AND TARGET WrapOpenGL::WrapOpenGL)
    get_target_property(_wrap_opengl_libs WrapOpenGL::WrapOpenGL INTERFACE_LINK_LIBRARIES)
    if(_wrap_opengl_libs)
        list(FILTER _wrap_opengl_libs EXCLUDE REGEX "(^-framework AGL$|(^|/)AGL\\.framework/?$)")
        set_target_properties(WrapOpenGL::WrapOpenGL PROPERTIES INTERFACE_LINK_LIBRARIES "${_wrap_opengl_libs}")
    endif()
endif()

# ====================================================================
# BOTAN INTEGRATION (via vcpkg)
# ====================================================================
# Botan is provided as a regular vcpkg dependency (see vcpkg.json). The
# vcpkg toolchain file is wired up in CMakePresets.json and resolves the
# externals/vcpkg submodule automatically, bootstrapping vcpkg on first
# configure if needed.
#
# vcpkg-configuration.json points vcpkg at vcpkg-overlay-ports/botan, a copy
# of the upstream port that builds only the modules Velocity uses (much
# shorter first build). Warn when a vcpkg submodule update left the copy
# behind the upstream port.
# ====================================================================

set(_botan_upstream_port "${CMAKE_SOURCE_DIR}/externals/vcpkg/ports/botan/vcpkg.json")
set(_botan_overlay_port "${CMAKE_SOURCE_DIR}/vcpkg-overlay-ports/botan/vcpkg.json")
if(EXISTS "${_botan_upstream_port}" AND EXISTS "${_botan_overlay_port}")
    file(READ "${_botan_upstream_port}" _botan_port_json)
    string(JSON _botan_upstream_version GET "${_botan_port_json}" version)
    file(READ "${_botan_overlay_port}" _botan_port_json)
    string(JSON _botan_overlay_version GET "${_botan_port_json}" version)
    if(NOT _botan_upstream_version STREQUAL _botan_overlay_version)
        message(WARNING
            "vcpkg-overlay-ports/botan is at Botan ${_botan_overlay_version}, but the vcpkg "
            "submodule ships ${_botan_upstream_version}. Copy externals/vcpkg/ports/botan over "
            "the overlay and re-apply the changes marked \"Velocity:\" in its portfile.cmake.")
    endif()
endif()

find_package(Botan 3 CONFIG REQUIRED)
include(cmake/BotanDebugLibrary.cmake)

# ====================================================================
# BUILD CONFIGURATION SUMMARY
# ====================================================================
# Display a comprehensive summary of the build configuration
# ====================================================================

# Capture configuration start time
string(TIMESTAMP CONFIG_START_TIME "%s")

# Detect compiler name and version
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU")
    set(COMPILER_NAME "GCC")
    execute_process(COMMAND ${CMAKE_CXX_COMPILER} -dumpversion OUTPUT_VARIABLE COMPILER_VERSION OUTPUT_STRIP_TRAILING_WHITESPACE)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set(COMPILER_NAME "Clang")
    execute_process(COMMAND ${CMAKE_CXX_COMPILER} --version OUTPUT_VARIABLE CLANG_VERSION_OUTPUT)
    string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" COMPILER_VERSION "${CLANG_VERSION_OUTPUT}")
elseif(CMAKE_CXX_COMPILER_ID MATCHES "AppleClang")
    set(COMPILER_NAME "Apple Clang")
    execute_process(COMMAND ${CMAKE_CXX_COMPILER} --version OUTPUT_VARIABLE CLANG_VERSION_OUTPUT)
    string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" COMPILER_VERSION "${CLANG_VERSION_OUTPUT}")
else()
    set(COMPILER_NAME ${CMAKE_CXX_COMPILER_ID})
    set(COMPILER_VERSION "unknown")
endif()

# Detect platform name
if(WIN32)
    set(PLATFORM_NAME "Windows")
elseif(APPLE)
    set(PLATFORM_NAME "macOS")
elseif(UNIX)
    set(PLATFORM_NAME "Linux")
else()
    set(PLATFORM_NAME ${CMAKE_SYSTEM_NAME})
endif()

# Build library types
set(LIBRARY_TYPES "")
if(BUILD_XBOXINTERNALS_SHARED)
    list(APPEND LIBRARY_TYPES "Shared")
endif()
if(BUILD_XBOXINTERNALS_STATIC)
    list(APPEND LIBRARY_TYPES "Static")
endif()
string(REPLACE ";" ", " LIBRARY_TYPES_STR "${LIBRARY_TYPES}")

# Check for ccache (compiler cache for faster rebuilds)
find_program(CCACHE_EXECUTABLE ccache)
if(CCACHE_EXECUTABLE)
    set(CCACHE_STATUS "✓ detected (faster rebuilds)")
else()
    set(CCACHE_STATUS "not found")
endif()

# Detect CPU core count for parallel build hints
cmake_host_system_information(RESULT CPU_CORES QUERY NUMBER_OF_LOGICAL_CORES)
if(CPU_CORES)
    set(PARALLEL_BUILD_HINT "-j${CPU_CORES}")
else()
    set(PARALLEL_BUILD_HINT "-j4")
    set(CPU_CORES "unknown")
endif()

message(STATUS "")
message(STATUS "═══════════════════════════════════════════════════════")
message(STATUS "             Build Configuration Summary")
message(STATUS "═══════════════════════════════════════════════════════")
message(STATUS "  Platform:  ${PLATFORM_NAME} (${COMPILER_NAME} ${COMPILER_VERSION})")
message(STATUS "  Generator: ${CMAKE_GENERATOR}")
message(STATUS "  Build:     ${CMAKE_BUILD_TYPE}")
message(STATUS "───────────────────────────────────────────────────────")
message(STATUS "  Qt:        ${Qt6Core_VERSION}   ✓ (requires ${QT_MIN_VERSION}+)")
message(STATUS "  Botan:     ${Botan_VERSION}   ✓ (via vcpkg)")
message(STATUS "  CMake:     ${CMAKE_VERSION}  ✓ (requires ${CMAKE_MINIMUM_REQUIRED_VERSION}+)")
message(STATUS "───────────────────────────────────────────────────────")
message(STATUS "  XboxInternals: ${LIBRARY_TYPES_STR}")
message(STATUS "  Output:        ${CMAKE_BINARY_DIR}")
message(STATUS "  Targets:       VelocityNext, XboxInternals")
message(STATUS "───────────────────────────────────────────────────────")
message(STATUS "  Ccache:        ${CCACHE_STATUS}")
message(STATUS "  CPU Cores:     ${CPU_CORES} (use ${PARALLEL_BUILD_HINT} for parallel builds)")
message(STATUS "═══════════════════════════════════════════════════════")

# Calculate and display configuration time
string(TIMESTAMP CONFIG_END_TIME "%s")
math(EXPR CONFIG_DURATION "${CONFIG_END_TIME} - ${CONFIG_START_TIME}")
message(STATUS "Configuration completed in ${CONFIG_DURATION} seconds")
message(STATUS "")

# Display helpful next steps
message(STATUS "Next steps:")
# Detect preset name from binary directory path
string(REGEX MATCH "out/build/([^/]+)$" _ "${CMAKE_BINARY_DIR}")
if(CMAKE_MATCH_1)
    message(STATUS "  Build:   cmake --build --preset ${CMAKE_MATCH_1}")
else()
    message(STATUS "  Build:   cmake --build ${CMAKE_BINARY_DIR}")
endif()
if(WIN32)
    message(STATUS "  Run:     ${CMAKE_BINARY_DIR}/VelocityNext/VelocityNext.exe")
elseif(APPLE)
    message(STATUS "  Run:     ${CMAKE_BINARY_DIR}/VelocityNext/VelocityNext.app/Contents/MacOS/VelocityNext")
else()
    message(STATUS "  Run:     ${CMAKE_BINARY_DIR}/VelocityNext/VelocityNext")
endif()
message(STATUS "")

# ------------------------------
# Subdirectories
# ------------------------------
add_subdirectory(DeviceHelper)
add_subdirectory(XboxInternals)
add_subdirectory(Velocity VelocityNext)

# ------------------------------
# Tests
# ------------------------------
# The corpus/differential harness lives outside the repo (tests/ at the work
# folder root). What is in-tree are the corpus-free GoogleTest suites that CI
# runs, also under the sanitizers (see tests/CMakeLists.txt).
include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()