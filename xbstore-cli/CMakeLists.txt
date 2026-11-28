# xbstore-cli: headless command line tool for disc images dumped from your own discs.
#
# Builds without Qt, Botan or vcpkg: it only compiles the XboxInternals sources that read ISO
# images (none of them uses Qt or Botan) plus the Qt-free planning module of the GUI.
#
# The `header` command (reads the STFS/XContent header of a package with XContentHeader) needs
# Botan 3, which XContentHeader.cpp links for signing. It is compiled in when CMake finds Botan,
# e.g. with the vcpkg toolchain (xbstore-cli/vcpkg.json lists the dependency); without Botan the
# other commands are unchanged and `header` reports that it is not built in.
#
# Standalone: cmake -S xbstore-cli -B build-cli && cmake --build build-cli
# With header: cmake -S xbstore-cli -B build-cli -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake
cmake_minimum_required(VERSION 3.20)
project(xbstore_cli LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(XI ${CMAKE_CURRENT_LIST_DIR}/../XboxInternals)

add_executable(xbstore-cli
  main.cpp
  ${CMAKE_CURRENT_LIST_DIR}/../Velocity/discextractplan.cpp
  ${XI}/src/Disc/ISO.cpp
  ${XI}/src/Disc/Gdfx.cpp
  ${XI}/src/IO/IsoIO.cpp
  ${XI}/src/IO/FileIO.cpp
  ${XI}/src/IO/BaseIO.cpp)
target_include_directories(xbstore-cli PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/../Velocity
  ${XI}/include)
if(MSVC)
  target_compile_options(xbstore-cli PRIVATE /utf-8 /W3)
endif()

find_package(Botan 3 CONFIG QUIET)
if(Botan_FOUND)
  message(STATUS "xbstore-cli: Botan ${Botan_VERSION} found, building the header command")
  target_sources(xbstore-cli PRIVATE
    ${XI}/src/Stfs/XContentHeader.cpp
    ${XI}/src/Stfs/StfsDefinitions.cpp
    ${XI}/src/Cryptography/XeCrypt.cpp
    ${XI}/src/Gpd/XdbfHelpers.cpp
    ${XI}/src/AvatarAsset/AssetHelpers.cpp
    ${XI}/src/IO/MemoryIO.cpp)
  target_compile_definitions(xbstore-cli PRIVATE XBSTORE_WITH_HEADER)
  target_link_libraries(xbstore-cli PRIVATE botan::botan-static)
else()
  message(STATUS "xbstore-cli: Botan not found, the header command is not built in")
endif()
