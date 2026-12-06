# XboxInternals library - Xbox 360 file format processing
# Provides: FATX filesystem, STFS packages, GPD files, Account data, Avatar assets, Disc images
#
# License Compliance:
# - XboxInternals: GPL-3.0 (inherits from Velocity project)
# - Botan (via vcpkg): BSD-2-Clause - See ../LICENSE-Botan.txt
#   Botan is statically linked (see vcpkg.json / CMakePresets.json for the vcpkg wiring)

set(_lib_type "STATIC")
if(BUILD_XBOXINTERNALS_SHARED)
  set(_lib_type "SHARED")
endif()

add_library(XboxInternals ${_lib_type}
  # Source files are in src/ with module subdirectories
  src/Account/Account.cpp
  src/Account/AccountHelpers.cpp
  src/AvatarAsset/AssetHelpers.cpp
  src/AvatarAsset/AvatarAsset.cpp
  src/AvatarAsset/Ytgr.cpp
  src/Cryptography/XeCrypt.cpp
  src/Cryptography/XeKeys.cpp
  src/Disc/Asf.cpp
  src/Disc/Gdfx.cpp
  src/Disc/ISO.cpp
  src/Disc/Svod.cpp
  src/Fatx/FatxDrive.cpp
  src/Fatx/FatxDriveDetection.cpp
  src/Fatx/FatxFormatter.cpp
  src/Fatx/FatxHelpers.cpp
  src/Fatx/XContentDevice.cpp
  src/Fatx/XContentDeviceItem.cpp
  src/Fatx/XContentDeviceProfile.cpp
  src/Fatx/XContentDeviceSharedItem.cpp
  src/Fatx/XContentDeviceTitle.cpp
  src/Gpd/AvatarAwardGpd.cpp
  src/Gpd/DashboardGpd.cpp
  src/Gpd/GameGpd.cpp
  src/Gpd/GpdBase.cpp
  src/Gpd/Xdbf.cpp
  src/Gpd/XdbfHelpers.cpp
  src/IO/BaseIO.cpp
  src/IO/DeviceIO.cpp
  src/IO/FatxIndexableMultiFileIO.cpp
  src/IO/FatxIO.cpp
  src/IO/FileIO.cpp
  src/IO/IndexableMultiFileIO.cpp
  src/IO/IsoIO.cpp
  src/IO/JoinedMultiFileIO.cpp
  src/IO/LocalIndexableMultiFileIO.cpp
  src/IO/MemoryIO.cpp
  src/IO/MultiFileIO.cpp
  src/IO/SvodIO.cpp
  src/IO/SvodMultiFileIO.cpp
  src/IO/XexAesIO.cpp
  src/IO/XexBaseIO.cpp
  src/IO/XexZeroBasedCompressionIO.cpp
  src/Stfs/StfsDefinitions.cpp
  src/IO/StfsIO.cpp
  src/Stfs/StfsPackage.cpp
  src/Stfs/StfsHashTree.cpp
  src/Stfs/StfsBlocks.cpp
  src/Stfs/StfsFileListing.cpp
  src/Stfs/StfsTransfer.cpp
  src/Stfs/IXContentHeader.cpp
  src/Stfs/XContentHeader.cpp
  src/Xex/Xex.cpp
  src/Xex/XexLzxDecoder.cpp
  src/Xex/LzxBitReader.cpp
  src/Xex/LzxHuffman.cpp
  src/Xex/Xuiz.cpp
  src/Utils.cpp
)

# Include directories with generator expressions for proper package support
target_include_directories(XboxInternals
  PUBLIC
    # When building: use include/ for public headers
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    # When installing: headers will be in <prefix>/include/
    $<INSTALL_INTERFACE:include>
  PRIVATE
    # Source files in src/ can access private headers
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# Export macro for Windows DLLs
target_compile_definitions(XboxInternals
  PRIVATE
    # Define when building the library to export symbols
    $<$<BOOL:${BUILD_XBOXINTERNALS_SHARED}>:BUILD_XBOXINTERNALS_SHARED>
  INTERFACE
    # Consumers will import symbols when using shared library
    $<$<BOOL:${BUILD_XBOXINTERNALS_SHARED}>:USING_XBOXINTERNALS_SHARED>
)

# Fuzz builds: a FileIO path starting with "mem:" names a file in memory (see
# src/IO/FuzzMemoryFile.h). It changes FileIO's layout, so the fuzz targets get
# the definition too; it is not part of the installed package.
if(BUILD_FUZZERS)
  target_compile_definitions(XboxInternals
    PRIVATE XBOXINTERNALS_FUZZ_MEMFILES
    INTERFACE $<BUILD_INTERFACE:XBOXINTERNALS_FUZZ_MEMFILES>)
endif()

# Requires C++20
target_compile_features(XboxInternals PUBLIC cxx_std_20)

# Link dependencies with correct visibility:
# - Botan: PRIVATE; no public header includes a Botan header (XexAesIO.h only
#   forward-declares Botan::BlockCipher). A static XboxInternals still passes
#   it on as a link-only dependency.
# - Qt: PRIVATE because Qt types are not exposed in public headers (uses std::string, std::vector, etc.)
# - velocity_compiler_flags: PRIVATE to avoid propagating compile options to consumers
target_link_libraries(XboxInternals
  PRIVATE
    botan::botan-static
    $<BUILD_INTERFACE:velocity_compiler_flags>
    $<$<PLATFORM_ID:Windows>:shlwapi>
)

# Organize in the IDE tree (Qt Creator, VS Code, ...)
set_target_properties(XboxInternals PROPERTIES
  FOLDER "Libraries"
  CXX_VISIBILITY_PRESET hidden
  VISIBILITY_INLINES_HIDDEN ON
)
if(BUILD_XBOXINTERNALS_SHARED AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
  # Keep the embedded Botan out of the .so's dynamic symbol table (vcpkg's
  # Botan 3 archive is libbotan-3.a).
  target_link_options(XboxInternals PRIVATE "LINKER:--exclude-libs,libbotan-3.a")
endif()

# Create alias target for namespaced access (modern CMake pattern)
# Allows: target_link_libraries(MyApp PRIVATE XboxInternals::XboxInternals)
add_library(XboxInternals::XboxInternals ALIAS XboxInternals)

# ====================================================================
# INSTALLATION RULES FOR STANDALONE DISTRIBUTION
# ====================================================================
# XboxInternals can be installed as a standalone library package.
# Botan is statically embedded (linked in via vcpkg) and does not need a
# separate install rule. Consumers of the shared library need no Botan at
# all; a static XboxInternals (or XboxInternalsStatic) still needs a Botan
# CMake package at link time, see cmake/XboxInternalsConfig.cmake.in.

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

# Install XboxInternals library (shared or static)
install(TARGETS XboxInternals
  EXPORT XboxInternalsTargets
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

# Install public headers preserving directory structure
install(DIRECTORY include/XboxInternals
  DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
  FILES_MATCHING PATTERN "*.h"
)

# Install LICENSE-Botan.txt alongside the library
install(FILES ${CMAKE_SOURCE_DIR}/LICENSE-Botan.txt
  DESTINATION ${CMAKE_INSTALL_DOCDIR}
)

# Generate and install CMake package config files
# Botan is a private dependency: the exported shared library does not refer
# to it, a static one carries it as a link-only dependency.
if(BUILD_XBOXINTERNALS_SHARED AND NOT BUILD_XBOXINTERNALS_STATIC)
  set(XBOXINTERNALS_NEEDS_BOTAN OFF)
else()
  set(XBOXINTERNALS_NEEDS_BOTAN ON)
endif()

configure_package_config_file(
  ${CMAKE_SOURCE_DIR}/cmake/XboxInternalsConfig.cmake.in
  ${CMAKE_CURRENT_BINARY_DIR}/XboxInternalsConfig.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/XboxInternals
)

write_basic_package_version_file(
  ${CMAKE_CURRENT_BINARY_DIR}/XboxInternalsConfigVersion.cmake
  VERSION ${PROJECT_VERSION}
  COMPATIBILITY SameMajorVersion
)

# Install CMake package files
install(FILES
  ${CMAKE_CURRENT_BINARY_DIR}/XboxInternalsConfig.cmake
  ${CMAKE_CURRENT_BINARY_DIR}/XboxInternalsConfigVersion.cmake
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/XboxInternals
)

# Install export targets for find_package() support
install(EXPORT XboxInternalsTargets
  FILE XboxInternalsTargets.cmake
  NAMESPACE XboxInternals::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/XboxInternals
)

# Optional second build as static if requested
# Use case: Link XboxInternals statically when BUILD_XBOXINTERNALS_STATIC=ON
# The main XboxInternals target follows BUILD_XBOXINTERNALS_SHARED setting
if(BUILD_XBOXINTERNALS_STATIC)
  add_library(XboxInternalsStatic STATIC
    $<TARGET_OBJECTS:XboxInternals>
  )
  target_link_libraries(XboxInternalsStatic
    PRIVATE
      botan::botan-static
      $<BUILD_INTERFACE:velocity_compiler_flags>
  )
  target_include_directories(XboxInternalsStatic
    PUBLIC
      $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
      $<INSTALL_INTERFACE:include>
    PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/src
  )
  target_compile_features(XboxInternalsStatic PUBLIC cxx_std_20)
  set_target_properties(XboxInternalsStatic PROPERTIES 
    FOLDER "Libraries"
    OUTPUT_NAME XboxInternals_static
  )
  
  # Create alias for static variant
  add_library(XboxInternals::XboxInternalsStatic ALIAS XboxInternalsStatic)
  
  # Install static variant if built
  install(TARGETS XboxInternalsStatic
    EXPORT XboxInternalsTargets
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  )
endif()

