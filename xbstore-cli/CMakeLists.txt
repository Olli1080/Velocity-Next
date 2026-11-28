# xbstore-cli: headless command line tool for disc images dumped from your own discs.
#
# Builds without Qt, Botan or vcpkg: it only compiles the XboxInternals sources that read ISO
# images (none of them uses Qt or Botan) plus the Qt-free planning module of the GUI.
#
# Standalone: cmake -S xbstore-cli -B build-cli && cmake --build build-cli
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
