set(SOURCES
  about.cpp
  achievementcreationwizard.cpp
  addressconverterdialog.cpp
  AvatarAssetDownloader.cpp
  boxartretriever.cpp
  certificatedialog.cpp
  clustertooldialog.cpp
  creationwizard.cpp
  deviceviewer.cpp
  discextractplan.cpp
  discextractwizard.cpp
  dragdroptreewidget.cpp
  fatxchainrepair.cpp
  fatxfiledialog.cpp
  fatxpathgendialog.cpp
  flashdriveconfigdatadialog.cpp
  gameadderdialog.cpp
  gamerpicturepackdialog.cpp
  githubcommitsdialog.cpp
  gpddownloader.cpp
  gpduploader.cpp
  imagedialog.cpp
  licensingdatadialog.cpp
  main.cpp
  mainwindow.cpp
  metadata.cpp
  multiprogressdialog.cpp
  storagechart.cpp
  packageviewer.cpp
  partitiondialog.cpp
  preferencesdialog.cpp
  profilecleanerwizard.cpp
  profilecreatorwizard.cpp
  profileeditor.cpp
  propertiesdialog.cpp
  qthelpers.cpp
  contentopener.cpp
  renamedialog.cpp
  securitysectordialog.cpp
  singleprogressdialog.cpp
  stfstoolsdialog.cpp
  stfsvolumedescriptordialog.cpp
  strbdialog.cpp
  svoddialog.cpp
  svodfileinfodialog.cpp
  streambasedevice.cpp
  svodtooldialog.cpp
  videoplayback.cpp
  isodialog.cpp
  isosectordialog.cpp
  xexdialog.cpp
  xuizdialog.cpp
  fatxdevicenotifier.cpp
  profileselectiondialog.cpp
  devicecontentviewer.cpp
  devicehelperclient.cpp
  svodvolumedescriptordialog.cpp
  stfsvolumedescriptordialog.cpp
  themecreationwizard.cpp
  textdialog.cpp
  thememanager.cpp
  titlenameservice.cpp
  titleidfinder.cpp
  titleidfinderdialog.cpp
  transferflagsdialog.cpp
  xdbfdialog.cpp
  xeniasaveexportwizard.cpp
  xmldialog.cpp
  archiveviewer.cpp
  ytgrdialog.cpp
)

set(UI_FORMS
  mainwindow.ui
  packageviewer.ui
  profileeditor.ui
  about.ui
  metadata.ui
  certificatedialog.ui
  licensingdatadialog.ui
  transferflagsdialog.ui
  xdbfdialog.ui
  strbdialog.ui
  imagedialog.ui
  renamedialog.ui
  creationwizard.ui
  achievementcreationwizard.ui
  propertiesdialog.ui
  addressconverterdialog.ui
  stfstoolsdialog.ui
  singleprogressdialog.ui
  profilecreatorwizard.ui
  themecreationwizard.ui
  gameadderdialog.ui
  titleidfinderdialog.ui
  gamerpicturepackdialog.ui
  preferencesdialog.ui
  githubcommitsdialog.ui
  fatxpathgendialog.ui
  profilecleanerwizard.ui
  svoddialog.ui
  svodfileinfodialog.ui
  svodtooldialog.ui
  svodvolumedescriptordialog.ui
  isosectordialog.ui
  xexdialog.ui
  xuizdialog.ui
  profileselectiondialog.ui
  devicecontentviewer.ui
  stfsvolumedescriptordialog.ui
  multiprogressdialog.ui
  ytgrdialog.ui
  deviceviewer.ui
  discextractwizard.ui
  clustertooldialog.ui
  fatxfiledialog.ui
  partitiondialog.ui
  securitysectordialog.ui
  flashdriveconfigdatadialog.ui
  xmldialog.ui
  textdialog.ui
  archiveviewer.ui
  xeniasaveexportwizard.ui
)

# Models and presenters (docs/MVP.md): Qt Core and XboxInternals only, no
# widgets, so tests/velocity can exercise them without a display.
add_library(velocity_core STATIC
  core/TempDirectory.cpp
  core/content/ContentType.cpp
  core/device/ContentLabels.cpp
  core/device/ContentNames.cpp
  core/device/DeviceBrowserPresenter.cpp
  core/device/DriveContent.cpp
  core/device/FatxPaths.cpp
  core/device/FolderHistory.cpp
  core/games/GameAdderPresenter.cpp
  core/games/GameAdderSession.cpp
  core/games/GameCatalog.cpp
  core/package/PackageContent.cpp
  core/package/MetadataForm.cpp
  core/package/MetadataPresenter.cpp
  core/package/PackagePresenter.cpp
  core/package/PackageSummary.cpp
  core/package/TextDecoding.cpp
  core/plugins/PluginUpdates.cpp
  core/profile/Achievements.cpp
  core/profile/AchievementsPresenter.cpp
  core/profile/AvatarAwards.cpp
  core/profile/AvatarAwardsPresenter.cpp
  core/profile/Gamercard.cpp
  core/profile/GpdCounters.cpp
  core/profile/ProfilePresenter.cpp
  core/profile/ProfileSession.cpp
  core/profile/ProfileTitles.cpp
  core/profile/Regions.cpp
  core/text/CodePageDecoder.cpp
  core/text/EncodingDetector.cpp
)
target_include_directories(velocity_core PUBLIC ${CMAKE_CURRENT_LIST_DIR}/core)
target_link_libraries(velocity_core
  PUBLIC
    Qt6::Core
    XboxInternals::XboxInternals
  PRIVATE
    velocity_compiler_flags
)
set_target_properties(velocity_core PROPERTIES FOLDER "Libraries")

# Double-byte grids of the code pages CodePageDecoder reads (built by
# tools/codepage_grid.py). On a static library Qt links the resource object
# into every target that uses velocity_core.
qt_add_resources(velocity_core velocity_codepages
  PREFIX /codepages
  BASE core/text/codepages
  FILES
    core/text/codepages/cp932.bin
    core/text/codepages/cp936.bin
    core/text/codepages/cp949.bin
    core/text/codepages/cp950.bin
)

# Platform-specific executable properties
if(APPLE)
    # macOS bundle configuration
    set(MACOSX_BUNDLE_GUI_IDENTIFIER com.velocitynext.app)
    set(MACOSX_BUNDLE_BUNDLE_NAME VelocityNext)
    set(MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION})
    set(MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION})
    set(MACOSX_BUNDLE_ICON_FILE velocity.icns)
    
    add_executable(VelocityNext MACOSX_BUNDLE ${SOURCES} ${UI_FORMS})
    
else()
    # Windows/Linux executable
    add_executable(VelocityNext ${SOURCES} ${UI_FORMS})
    
    if(WIN32)
        set_target_properties(VelocityNext PROPERTIES WIN32_EXECUTABLE TRUE)
        target_sources(VelocityNext PRIVATE velocity.rc)

        # velocity.rc embeds our own manifest (asInvoker + supportedOS). The MSVC linker would add a
        # second, generated manifest and CVTRES fails with "CVT1100: duplicate resource. type:MANIFEST".
        # (Upstream had this fix for MSVC before it dropped MSVC; the fork still builds with MSVC.)
        if(MSVC)
            target_link_options(VelocityNext PRIVATE "/MANIFEST:NO")
        endif()
    endif()
endif()

set_target_properties(VelocityNext PROPERTIES
    AUTOMOC ON
    AUTOUIC ON
    AUTORCC ON
    # moc/uic only need Qt headers, not the linked XboxInternals binary.
    AUTOGEN_ORIGIN_DEPENDS OFF
)

# Resources compile in their own object library so rcc does not wait for
# XboxInternals (and the single-TU Botan build behind it) to link.
add_library(velocity_resources OBJECT Resources.qrc)
set_target_properties(velocity_resources PROPERTIES AUTORCC ON FOLDER "Applications")
target_link_libraries(velocity_resources PRIVATE Qt6::Core)
target_sources(VelocityNext PRIVATE $<TARGET_OBJECTS:velocity_resources>)

option(VELOCITY_PCH "Precompile common Qt headers for the GUI" ON)
if(VELOCITY_PCH)
  target_precompile_headers(VelocityNext PRIVATE
    <QtWidgets/QtWidgets>
    <QtNetwork/QNetworkAccessManager>
    <QtNetwork/QNetworkReply>
  )
endif()

# Common include directories for all platforms
target_include_directories(VelocityNext
  PRIVATE
    # Current directory for header files co-located with source
    ${CMAKE_CURRENT_LIST_DIR}
)

# archiveviewer.cpp reads ZIP, 7z, RAR and tar archives through libarchive
# (vcpkg, built with only the bzip2 and lzma features; see vcpkg.json).
find_package(LibArchive REQUIRED)
# The static libarchive uses Windows CNG (BCrypt*) for temporary names and
# encrypted ZIPs. Its sources ask MSVC for bcrypt.lib with #pragma comment,
# which MinGW ignores, and vcpkg's wrapper only adds the compression
# libraries, so MinGW failed to link VelocityNext.
if(WIN32 AND TARGET LibArchive::LibArchive)
  set_property(TARGET LibArchive::LibArchive APPEND PROPERTY INTERFACE_LINK_LIBRARIES bcrypt)
endif()

# Common linking for all platforms
target_link_libraries(VelocityNext
  PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Xml
    Qt6::Widgets
    Qt6::Network
    Qt6::Concurrent
    XboxInternals::XboxInternals  # Use namespaced target (modern CMake); Botan stays private to it
    velocity_core  # Models and presenters (docs/MVP.md)
    LibArchive::LibArchive  # Archive viewer (ZIP, 7z, RAR, tar)
    device_helper_protocol  # Portable helper IPC framing
    velocity_compiler_flags  # Inherit common compile options
)

# Optional video playback. AUTO enables it when Qt Multimedia is present, ON
# requires it, OFF builds the stub that reports missing support.
set(VELOCITY_VIDEO "AUTO" CACHE STRING "Video playback support: AUTO, ON or OFF")
set_property(CACHE VELOCITY_VIDEO PROPERTY STRINGS AUTO ON OFF)
if(NOT VELOCITY_VIDEO MATCHES "^(AUTO|ON|OFF)$")
  message(FATAL_ERROR "VELOCITY_VIDEO must be AUTO, ON or OFF (got '${VELOCITY_VIDEO}')")
endif()
if(NOT VELOCITY_VIDEO STREQUAL "OFF")
  find_package(Qt6 ${QT_MIN_VERSION} QUIET COMPONENTS Multimedia MultimediaWidgets)
endif()
if(NOT VELOCITY_VIDEO STREQUAL "OFF" AND TARGET Qt6::MultimediaWidgets)
  target_sources(VelocityNext PRIVATE videodialog.cpp)
  target_link_libraries(VelocityNext PRIVATE Qt6::Multimedia Qt6::MultimediaWidgets)
  target_compile_definitions(VelocityNext PRIVATE VELOCITY_HAS_VIDEO)
  message(STATUS "Video playback: enabled (Qt Multimedia)")
elseif(VELOCITY_VIDEO STREQUAL "ON")
  message(FATAL_ERROR "VELOCITY_VIDEO=ON but Qt6 Multimedia/MultimediaWidgets were not found")
else()
  message(STATUS "Video playback: disabled")
endif()

# Define VERSION and platform build name
target_compile_definitions(VelocityNext 
  PRIVATE 
    VERSION="${PROJECT_VERSION}"
    PLATFORM_BUILD_NAME="${PLATFORM_BUILD_NAME}"
)

# App requires C++20
target_compile_features(VelocityNext PUBLIC cxx_std_20)

# Organize in the IDE tree (Qt Creator, VS Code, ...)
set_target_properties(VelocityNext PROPERTIES FOLDER "Applications")

# The device helper and the libraries VelocityNext needs are copied next to it by a
# target of its own that runs on every build. As POST_BUILD steps of VelocityNext
# they only ran when the exe was relinked, which a change inside XboxInternals that
# keeps its exports (or inside the helper) doesn't cause, so the app started with
# the previous files.
#  - the device helper, for portable deployment
#  - the XboxInternals shared library
#  - Windows: the DLLs of every SHARED/IMPORTED SHARED target VelocityNext links
#    against, transitively ($<TARGET_RUNTIME_DLLS:tgt>, CMake 3.21+), so it runs
#    without Qt's bin/ on PATH. Qt's plugins (platforms/qwindows.dll etc.) are loaded
#    at runtime and can't be found this way; windeployqt below deploys them. The
#    expression is empty on Linux/macOS, which would leave copy_if_different with a
#    single argument and fail the build, hence Windows only.
set(_velocity_runtime_copies)
set(_velocity_runtime_sources)
if(TARGET velocity-device-helper)
    list(APPEND _velocity_runtime_copies COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:velocity-device-helper> $<TARGET_FILE_DIR:VelocityNext>)
    list(APPEND _velocity_runtime_sources velocity-device-helper)
endif()
if(BUILD_XBOXINTERNALS_SHARED)
    list(APPEND _velocity_runtime_copies COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:XboxInternals::XboxInternals> $<TARGET_FILE_DIR:VelocityNext>)
    list(APPEND _velocity_runtime_sources XboxInternals)
endif()
if(WIN32)
    list(APPEND _velocity_runtime_copies COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_RUNTIME_DLLS:VelocityNext> $<TARGET_FILE_DIR:VelocityNext>)
endif()
if(_velocity_runtime_copies)
    add_custom_target(VelocityNext_runtime
        COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:VelocityNext>
        ${_velocity_runtime_copies}
        COMMAND_EXPAND_LISTS
        COMMENT "Copying the device helper and runtime libraries next to VelocityNext")
    if(_velocity_runtime_sources)
        add_dependencies(VelocityNext_runtime ${_velocity_runtime_sources})
    endif()
    add_dependencies(VelocityNext VelocityNext_runtime)
endif()

# Post-build (Windows only): deploy Qt's plugins via windeployqt. Without this, the exe
# links fine and its direct DLLs are present (via the copy step above), but it fails at
# startup with "This application failed to start because no Qt platform plugin could be
# initialized" - platforms/qwindows.dll (and friends) are loaded dynamically, not linked,
# so no generator expression can discover them. windeployqt inspects the built exe and
# copies exactly the plugins it actually needs.
if(WIN32)
    get_filename_component(_qt_bin_dir "${Qt6_DIR}/../../../bin" ABSOLUTE)
    find_program(WINDEPLOYQT_EXECUTABLE
        NAMES windeployqt6 windeployqt
        HINTS "${_qt_bin_dir}"
    )
    if(WINDEPLOYQT_EXECUTABLE)
        add_custom_command(TARGET VelocityNext POST_BUILD
            COMMAND ${WINDEPLOYQT_EXECUTABLE} --no-compiler-runtime $<TARGET_FILE:VelocityNext>
            COMMENT "Deploying Qt plugins (windeployqt)"
        )
    else()
        message(WARNING "windeployqt6/windeployqt not found near Qt6_DIR (${Qt6_DIR}) - "
            "VelocityNext.exe may fail to start with a 'Qt platform plugin' error.")
    endif()
endif()
# ------------------------------
# Install
# ------------------------------
include(GNUInstallDirs)
if(APPLE)
  # macdeployqt puts dependencies in Contents/Frameworks; also support a plain
  # prefix install where the library lives in <prefix>/lib.
  set_target_properties(VelocityNext PROPERTIES
    INSTALL_RPATH "@executable_path/../Frameworks;@executable_path/../../lib")
elseif(UNIX)
  # BUILD_RPATH: VelocityNext_runtime copies libXboxInternals.so next to the
  # executable, and the release tarball ships exactly that folder. Without
  # $ORIGIN the build-tree binary only knows the absolute path of the build's
  # XboxInternals directory, which doesn't exist on the user's machine.
  set_target_properties(VelocityNext PROPERTIES
    BUILD_RPATH "$ORIGIN"
    INSTALL_RPATH "$ORIGIN/../${CMAKE_INSTALL_LIBDIR}")
endif()

install(TARGETS VelocityNext
  BUNDLE  DESTINATION .
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

if(APPLE)
  install(TARGETS velocity-device-helper RUNTIME DESTINATION VelocityNext.app/Contents/MacOS)
else()
  install(TARGETS velocity-device-helper RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()

install(FILES ${PROJECT_SOURCE_DIR}/COPYING ${PROJECT_SOURCE_DIR}/NOTICE
  DESTINATION ${CMAKE_INSTALL_DOCDIR})
