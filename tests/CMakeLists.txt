# Tests.
#
# The C++ tests use GoogleTest (vcpkg.json lists gtest). Each TEST becomes its own
# ctest entry: gtest_discover_tests lists them when ctest runs (PRE_TEST), so a
# cross-compiled or sanitized build does not have to run the executable at build
# time.
#
# Two ways to use this file:
#  - standalone (cmake -S tests -B build-tests && cmake --build build-tests && ctest --test-dir build-tests):
#    only the Qt-free test of the disc extract planning logic is built. GoogleTest
#    must be findable: pass the vcpkg toolchain or point CMAKE_PREFIX_PATH at an
#    installed GTest.
#  - from the top-level build (add_subdirectory(tests)): that test plus the in-tree smoke, helper
#    and fuzz targets below.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  cmake_minimum_required(VERSION 3.20)
  project(VelocityNextTests LANGUAGES CXX)
  set(CMAKE_CXX_STANDARD 20)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  enable_testing()
  set(VELOCITY_TESTS_STANDALONE ON)
endif()

find_package(GTest CONFIG REQUIRED)
include(GoogleTest)

add_executable(discextractplan_tests
  discextractplan_tests.cpp
  ${CMAKE_CURRENT_LIST_DIR}/../Velocity/discextractplan.cpp)
target_include_directories(discextractplan_tests PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/../Velocity
  ${CMAKE_CURRENT_LIST_DIR}/../XboxInternals/include)
target_link_libraries(discextractplan_tests PRIVATE GTest::gtest_main)
gtest_discover_tests(discextractplan_tests
  DISCOVERY_MODE PRE_TEST
  PROPERTIES TIMEOUT 30)

if(VELOCITY_TESTS_STANDALONE)
  return()
endif()

# In-tree tests.
#
# The real corpus/differential/fuzz harness lives outside the checkout in
# tests/ at the work folder root. This directory only holds what CI can run on a
# bare runner: the corpus-free XboxInternals tests in xbi/ (one file per area:
# IO, XEX/LZX, STFS, SVOD/ASF, FATX, XDBF, garbage input), the device policy
# and helper argument checks, plus (optionally) libFuzzer targets.

# XboxInternals (and Qt for velocity_tests) are DLLs on Windows; without them next
# to the test executable it dies with 0xc0000135 (STATUS_DLL_NOT_FOUND). The copy
# is a target of its own that runs on every build: a POST_BUILD step would only
# run when the executable is relinked, which a change inside XboxInternals that
# keeps its exports doesn't cause, and the tests would load the old DLL.
function(copy_runtime_dlls target)
    if(WIN32)
        add_custom_target(${target}_runtime_dlls
            COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:${target}>
            COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:${target}> $<TARGET_FILE_DIR:${target}>
            COMMAND_EXPAND_LISTS)
        add_dependencies(${target}_runtime_dlls XboxInternals)
        add_dependencies(${target} ${target}_runtime_dlls)
    endif()
endfunction()

add_executable(xbi_tests
  xbi/disc_test.cpp
  xbi/fatx_format_test.cpp
  xbi/fatx_test.cpp
  xbi/io_test.cpp
  xbi/lzx_internal_test.cpp
  xbi/robustness_test.cpp
  xbi/stfs_test.cpp
  xbi/text_test.cpp
  xbi/xdbf_test.cpp
  xbi/xex_test.cpp
  # The LZX bit reader and Huffman decoder are internal to XboxInternals (not
  # exported); lzx_internal_test.cpp tests them by compiling them in directly.
  ${CMAKE_CURRENT_SOURCE_DIR}/../XboxInternals/src/Xex/LzxBitReader.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/../XboxInternals/src/Xex/LzxHuffman.cpp)
target_include_directories(xbi_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../XboxInternals/src)
# disc_test.cpp hashes with Botan itself; XboxInternals keeps Botan private.
target_link_libraries(xbi_tests PRIVATE XboxInternals botan::botan-static GTest::gtest_main velocity_compiler_flags)
copy_runtime_dlls(xbi_tests)
# Discovery runs the executable, so on Windows it needs the DLLs copied above,
# which PRE_TEST guarantees (the copy is part of the build).
gtest_discover_tests(xbi_tests
  DISCOVERY_MODE PRE_TEST
  PROPERTIES TIMEOUT 120)

# Models and presenters of the GUI (docs/MVP.md): velocity_core with fake views,
# so no QApplication and no display.
add_executable(velocity_tests
  velocity/gpd_fixture.cpp
  velocity/gpd_sync_test.cpp
  velocity/achievements_test.cpp
  velocity/avatar_awards_test.cpp
  velocity/achievements_presenter_test.cpp
  velocity/avatar_awards_presenter_test.cpp
  velocity/profile_package.cpp
  velocity/profile_session_test.cpp
  velocity/profile_presenter_test.cpp
  velocity/fatx_image.cpp
  velocity/fatx_image_test.cpp
  velocity/device_models_test.cpp
  velocity/device_browser_presenter_test.cpp
  velocity/stfs_fixture.cpp
  velocity/package_models_test.cpp
  velocity/package_presenter_test.cpp
  velocity/game_adder_test.cpp
  velocity/metadata_test.cpp
  velocity/content_type_test.cpp
  velocity/text_encoding_test.cpp
  velocity/plugin_updates_test.cpp)
target_link_libraries(velocity_tests PRIVATE velocity_core GTest::gtest_main velocity_compiler_flags)
copy_runtime_dlls(velocity_tests)
gtest_discover_tests(velocity_tests
  DISCOVERY_MODE PRE_TEST
  PROPERTIES TIMEOUT 60)

add_executable(device_policy_test device_policy_test.cpp)
target_link_libraries(device_policy_test PRIVATE device_validation GTest::gtest_main velocity_compiler_flags)
gtest_discover_tests(device_policy_test
  DISCOVERY_MODE PRE_TEST
  PROPERTIES TIMEOUT 30)

# Headers may not pull foreign namespaces into their includers: no
# `using namespace std;`, no `using std::string;` (tools/check_header_usings.py).
# Only std::exception types are thrown and caught, by const reference
# (tools/check_exception_types.py).
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
  add_test(NAME header_usings
           COMMAND Python3::Interpreter -I
                   ${CMAKE_SOURCE_DIR}/tools/check_header_usings.py ${CMAKE_SOURCE_DIR})
  add_test(NAME exception_types
           COMMAND Python3::Interpreter -I
                   ${CMAKE_SOURCE_DIR}/tools/check_exception_types.py ${CMAKE_SOURCE_DIR})
  set_tests_properties(header_usings exception_types PROPERTIES TIMEOUT 60)
endif()

# Argument hard-fail tests for the privileged helper. These only assert that
# malformed invocations exit before binding/waiting; they do not need root.
# The wrapper checks both the documented exit code (2) and the diagnostic, so
# a helper that prints the message and then crashes still fails.
set(HELPER_ARG_TEST ${CMAKE_CURRENT_SOURCE_DIR}/expect_helper_exit.cmake)
add_test(NAME device_helper_rejects_missing_pid
         COMMAND ${CMAKE_COMMAND}
                 "-DHELPER=$<TARGET_FILE:velocity-device-helper>"
                 "-DARGS=--endpoint;test"
                 "-DEXPECT=usage:"
                 -P ${HELPER_ARG_TEST})
set_tests_properties(device_helper_rejects_missing_pid PROPERTIES TIMEOUT 10)
add_test(NAME device_helper_rejects_zero_pid
         COMMAND ${CMAKE_COMMAND}
                 "-DHELPER=$<TARGET_FILE:velocity-device-helper>"
                 "-DARGS=--endpoint;test;--client-pid;0"
                 "-DEXPECT=invalid --client-pid"
                 -P ${HELPER_ARG_TEST})
set_tests_properties(device_helper_rejects_zero_pid PROPERTIES TIMEOUT 10)
if(UNIX)
    add_test(NAME device_helper_rejects_bad_endpoint
             COMMAND ${CMAKE_COMMAND}
                     "-DHELPER=$<TARGET_FILE:velocity-device-helper>"
                     "-DARGS=--endpoint;/tmp/velocity-bad.sock;--client-pid;123"
                     "-DEXPECT=invalid endpoint:"
                     -P ${HELPER_ARG_TEST})
    set_tests_properties(device_helper_rejects_bad_endpoint PROPERTIES TIMEOUT 10)
endif()

if(BUILD_FUZZERS)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR "BUILD_FUZZERS requires Clang (libFuzzer runtime)")
    endif()

    # The library should be built with -fsanitize=fuzzer-no-link (plus
    # address,undefined) so libFuzzer gets coverage from it; these targets add the
    # fuzzer runtime itself.
    function(add_fuzz_target name source)
        add_executable(${name} ${source})
        target_link_libraries(${name} PRIVATE XboxInternals)
        target_compile_options(${name} PRIVATE -fsanitize=fuzzer,address,undefined -fno-omit-frame-pointer)
        target_link_options(${name} PRIVATE -fsanitize=fuzzer,address,undefined)
    endfunction()

    add_fuzz_target(lzx_fuzz fuzz/lzx_fuzz.cpp)
    add_fuzz_target(xex_fuzz fuzz/xex_fuzz.cpp)

    # Parsers of files the user might open, fed whole inputs. The ones that
    # take a path read from memory ("mem:", see XboxInternals/src/IO/FuzzMemoryFile.h).
    add_fuzz_target(header_fuzz fuzz/header_fuzz.cpp)      # XContent header
    add_fuzz_target(stfs_fuzz fuzz/stfs_fuzz.cpp)          # STFS package: tree, hash chains, reads
    add_fuzz_target(iso_fuzz fuzz/iso_fuzz.cpp)            # disc image: tree and file reads
    add_fuzz_target(fatx_fuzz fuzz/fatx_fuzz.cpp)          # FATX drive: tree and file reads
    add_fuzz_target(gpd_fuzz fuzz/gpd_fuzz.cpp)            # GPD / XDBF
    add_fuzz_target(avatar_fuzz fuzz/avatar_fuzz.cpp)      # avatar asset and YTGR
    # Write paths: random operations on a fresh package or drive, then a reopen
    # and a comparison with a model of what it must hold.
    add_fuzz_target(stfs_write_fuzz fuzz/stfs_write_fuzz.cpp)
    add_fuzz_target(fatx_write_fuzz fuzz/fatx_write_fuzz.cpp)
    add_fuzz_target(fatx_format_fuzz fuzz/fatx_format_fuzz.cpp)   # FatxFormatter on images in memory

    # Writes seed inputs for the targets above through the real API. It is a
    # fuzz target only to get the fuzzer's main():
    #   SEED_OUT=<dir> fuzz_seedgen  ->  <dir>/fatx/*.img, <dir>/gpd/*.gpd
    add_fuzz_target(fuzz_seedgen fuzz/fuzz_seedgen.cpp)
    target_sources(fuzz_seedgen PRIVATE velocity/fatx_image.cpp)
    target_include_directories(fuzz_seedgen PRIVATE velocity)
endif()
