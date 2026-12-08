# xbstore-cli: headless command line tool for disc images dumped from your own discs.
#
# Builds without Qt: it compiles the XboxInternals sources for ISO images and STFS packages plus the
# Qt-free planning module of the GUI. Botan 3 is required (the ISO reader reads the title name from an
# STFS package on the image, and `header` reads the XContent header with XContentHeader); xbstore-cli/vcpkg.json
# lists the dependency, so configure with the vcpkg toolchain. The command line is parsed with CLI11 and the JSON
# output is written with nlohmann-json (both header-only, also from xbstore-cli/vcpkg.json).
#
# cmake -S xbstore-cli -B build-cli -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake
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

find_package(CLI11 CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
target_link_libraries(xbstore-cli PRIVATE CLI11::CLI11 nlohmann_json::nlohmann_json)

find_package(Botan 3 CONFIG REQUIRED)
include(${CMAKE_CURRENT_LIST_DIR}/../cmake/BotanDebugLibrary.cmake)
target_sources(xbstore-cli PRIVATE
  ${XI}/src/Stfs/XContentHeader.cpp
  ${XI}/src/Stfs/StfsDefinitions.cpp
  ${XI}/src/Stfs/StfsPackage.cpp
  ${XI}/src/Stfs/StfsHashTree.cpp
  ${XI}/src/Stfs/StfsBlocks.cpp
  ${XI}/src/Stfs/StfsFileListing.cpp
  ${XI}/src/Stfs/StfsTransfer.cpp
  ${XI}/src/Stfs/IXContentHeader.cpp
  ${XI}/src/IO/StfsIO.cpp
  ${XI}/src/Utils.cpp
  ${XI}/src/Account/Account.cpp
  ${XI}/src/Account/AccountHelpers.cpp
  ${XI}/src/Cryptography/XeCrypt.cpp
  ${XI}/src/Gpd/XdbfHelpers.cpp
  ${XI}/src/AvatarAsset/AssetHelpers.cpp
  ${XI}/src/IO/MemoryIO.cpp
  ${XI}/src/Xex/Xex.cpp
  ${XI}/src/Xex/XexLzxDecoder.cpp
  ${XI}/src/Xex/LzxBitReader.cpp
  ${XI}/src/Xex/LzxHuffman.cpp
  ${XI}/src/IO/XexAesIO.cpp
  ${XI}/src/IO/XexBaseIO.cpp
  ${XI}/src/IO/XexZeroBasedCompressionIO.cpp)
target_link_libraries(xbstore-cli PRIVATE botan::botan-static)
