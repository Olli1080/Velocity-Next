# ===================================
# Velocity-Next - CMake superproject
# ===================================
# Project structure:
#   cmake/          - CMake modules (FindBotan.cmake, botan_modules.cmake, etc.)
#   Velocity/       - Main GUI application
#   XboxInternals/  - Xbox file format library
#   botan/          - Cryptography library (Git submodule, optional)
#   out/build/      - Generated build outputs (not in source control)
#   specs/          - Feature specifications and documentation
#
# Botan CMake integration adapted from: https://github.com/Tectu/botan-cmake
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

project(VelocityNext VERSION 0.2.0.0 LANGUAGES CXX)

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
# - All presets use the Ninja generator (including MSVC) for consistency across platforms
# - This provides faster builds and uniform behavior between MinGW/MSVC/GCC/Clang
# - If you prefer the Visual Studio generator for IDE integration:
#   * Use: cmake -G "Visual Studio 17 2022" -A x64 -S . -B build
#   * Note: VS generator uses multi-config (Debug/Release in same tree)
#   * Presets use single-config (separate directories per build type)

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
# project targets stay warning-clean on GCC, Clang/AppleClang and MinGW.
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang|AppleClang")
    target_compile_options(velocity_compiler_flags INTERFACE -Wall -Wextra)
endif()

# All Velocity targets (XboxInternals, Velocity) must link against velocity_compiler_flags
# to inherit common compile options (e.g., MSVC /Zc:__cplusplus for C++20 compliance)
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
set(QT_MIN_VERSION "6.7.3")

# Make cmake/ available for SideloadQt.cmake
list(PREPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")
include(SideloadQt)

find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Core Xml Widgets Network Concurrent)

message(STATUS "Found Qt6 ${Qt6Core_VERSION} at: ${Qt6Core_DIR}")

# Find Qt6Concurrent separately (needed for isodialog.cpp)
# Qt 6.10 stopped adding private include directories to Qt6::Core. Ask for the
# private module when the installation ships it (Arch, official Qt 6.10+), and
# fall back to the include directories Qt6::Core already provides on older Qt.
find_package(Qt6 QUIET COMPONENTS CorePrivate)
if(Qt6CorePrivate_FOUND AND TARGET Qt6::CorePrivate)
  message(STATUS "Using Qt6::CorePrivate for private headers")
else()
  message(STATUS "Qt6::CorePrivate not available; relying on Qt6::Core include paths (Qt < 6.10)")
endif()

find_package(Qt6 COMPONENTS Concurrent REQUIRED)

# Make cmake/ available
list(PREPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")

# ====================================================================
# BOTAN INTEGRATION
# ====================================================================
# The FindBotan.cmake module will:
# 1. Use an existing tree (Botan_PATH, or ./botan when it contains configure.py)
# 2. Otherwise fetch BOTAN_URL, optionally verified against BOTAN_SHA256
# 3. Generate the amalgamated build (botan_all.cpp/h) with the required modules
# ====================================================================

# Locate Botan source and generate amalgamation
find_package(Botan ${BOTAN_VERSION} REQUIRED)

# ====================================================================
# CHECK FOR NEWER BOTAN VERSIONS (ONLINE)
# ====================================================================
# Query GitHub API to notify users of available updates
# Skipped if curl is not available or network request fails
# ====================================================================
find_program(CURL_EXECUTABLE curl)
if(VELOCITY_CHECK_DEPENDENCY_UPDATES AND CURL_EXECUTABLE)
    message(STATUS "Checking for Botan updates...")
    execute_process(
        COMMAND ${CURL_EXECUTABLE} -s https://api.github.com/repos/randombit/botan/tags?per_page=1
        OUTPUT_VARIABLE BOTAN_LATEST_JSON
        ERROR_QUIET
        RESULT_VARIABLE CURL_RESULT
        TIMEOUT 5
    )
    
    if(CURL_RESULT EQUAL 0 AND BOTAN_LATEST_JSON)
        # Parse JSON for first "name": "3.x.x" (latest tag)
        string(REGEX MATCH "\"name\"[^\"]*\"([0-9]+\\.[0-9]+\\.[0-9]+)\"" _ "${BOTAN_LATEST_JSON}")
        set(BOTAN_LATEST_VERSION "${CMAKE_MATCH_1}")
        
        if(BOTAN_LATEST_VERSION AND BOTAN_LATEST_VERSION VERSION_GREATER BOTAN_VERSION)
            message(STATUS "")
            message(STATUS "===============================================")
            message(STATUS "  Newer Botan version available!")
            message(STATUS "  Current:   ${BOTAN_VERSION}")
            message(STATUS "  Available: ${BOTAN_LATEST_VERSION}")
            message(STATUS "")
            message(STATUS "  To upgrade:")
            message(STATUS "  1. Update BOTAN_VERSION in CMakeLists.txt")
            message(STATUS "  2. Or run: cmake -DBOTAN_VERSION=${BOTAN_LATEST_VERSION} ..")
            message(STATUS "  3. Download: https://github.com/randombit/botan/archive/refs/tags/${BOTAN_LATEST_VERSION}.tar.gz")
            message(STATUS "===============================================")
            message(STATUS "")
        elseif(BOTAN_LATEST_VERSION VERSION_EQUAL BOTAN_VERSION)
            message(STATUS "Botan ${BOTAN_VERSION} is up to date")
        endif()
    endif()
endif()

# ====================================================================
# BOTAN INTEGRATION (via vcpkg)
# ====================================================================
# Botan is provided as a regular vcpkg dependency (see vcpkg.json). The
# vcpkg toolchain file is wired up in CMakePresets.json and resolves the
# externals/vcpkg submodule automatically, bootstrapping vcpkg on first
# configure if needed.
# ====================================================================

# Create an amalgamated botan static library for ALL platforms
botan_generate(
  BotanAmalgamation
    ${VELOCITY_BOTAN_MODULES}
)

# Install Botan amalgamation header for standalone XboxInternals distribution
# This allows consumers to use XboxInternals without rebuilding Botan
include(GNUInstallDirs)
install(FILES ${CMAKE_BINARY_DIR}/botan_all.h
  DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/botan
)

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
elseif(CMAKE_CXX_COMPILER_ID MATCHES "MSVC")
    set(COMPILER_NAME "MSVC")
    set(COMPILER_VERSION ${MSVC_VERSION})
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

# Get Python version (used by Botan configure.py)
find_package(Python COMPONENTS Interpreter)
if(Python_FOUND)
    set(PYTHON_VERSION_STR "${Python_VERSION}")
    
    # Check for newer Python versions online via GitHub API
    if(VELOCITY_CHECK_DEPENDENCY_UPDATES AND CURL_EXECUTABLE)
        execute_process(
            COMMAND ${CURL_EXECUTABLE} -s https://api.github.com/repos/python/cpython/tags?per_page=100
            OUTPUT_VARIABLE PYTHON_TAGS_JSON
            ERROR_QUIET
            TIMEOUT 5
        )
        
        # Parse for latest stable Python 3.x version (v3.x.x format)
        # Filter out alpha/beta/rc releases by looking for clean version tags
        string(REGEX MATCHALL "\"name\"[^\"]*\"v([0-9]+\\.[0-9]+\\.[0-9]+)\"" PYTHON_VERSIONS "${PYTHON_TAGS_JSON}")
        
        # Extract just version numbers and find the latest
        set(PYTHON_LATEST_VERSION "")
        foreach(VERSION_MATCH ${PYTHON_VERSIONS})
            string(REGEX MATCH "v([0-9]+\\.[0-9]+\\.[0-9]+)" _ "${VERSION_MATCH}")
            set(VERSION_NUM "${CMAKE_MATCH_1}")
            if(NOT PYTHON_LATEST_VERSION OR VERSION_NUM VERSION_GREATER PYTHON_LATEST_VERSION)
                set(PYTHON_LATEST_VERSION "${VERSION_NUM}")
            endif()
        endforeach()
        
        if(PYTHON_LATEST_VERSION AND PYTHON_LATEST_VERSION VERSION_GREATER Python_VERSION)
            set(PYTHON_UPDATE_STATUS "⚠ (${PYTHON_LATEST_VERSION} available)")
        elseif(PYTHON_LATEST_VERSION VERSION_EQUAL Python_VERSION)
            set(PYTHON_UPDATE_STATUS "✓ (up to date)")
        else()
            set(PYTHON_UPDATE_STATUS "✓")
        endif()
    else()
        set(PYTHON_UPDATE_STATUS "✓")
    endif()
else()
    set(PYTHON_VERSION_STR "not found")
    set(PYTHON_UPDATE_STATUS "✗")
endif()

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
add_subdirectory(XboxInternals)
add_subdirectory(Velocity VelocityNext)

# ------------------------------
# Tests
# ------------------------------
# The corpus/differential harness lives outside the repo (tests/ at the work
# folder root). What is in-tree is a smoke target used by the sanitizer CI job.
include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()