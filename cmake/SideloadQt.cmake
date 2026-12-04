# ====================================================================
# Qt6 sideloading (reproducible, self-contained builds)
# ====================================================================
#
# Instead of depending on whatever Qt happens to be installed system-wide,
# this downloads a pinned copy of Qt6 straight from Qt's official archives
# (via aqtinstall: https://github.com/miurahr/aqtinstall - the same tool
# GitHub Action jurplel/install-qt-action wraps) into externals/qt/ inside
# the repository. Nothing is written outside the project directory.
#
# Set VELOCITY_SIDELOAD_QT=OFF to skip this and use a system/pre-existing
# Qt install instead (via CMAKE_PREFIX_PATH as usual).
#
# aqtinstall runs from its own virtual environment in externals/qt/.aqt-venv,
# installed from QT_SIDELOAD_AQT_SPEC. The latest aqtinstall release (3.3.0)
# cannot read the Qt 6.11+ Windows repository layout ("Failed to locate XML
# data for Qt version '6.12.0'"); the fixes (aqtinstall PRs #1000 and #1048)
# are merged but unreleased, so the spec pins a commit of aqtinstall's master.
# Switch it to a release ("aqtinstall==X.Y.Z") once one contains them.

option(VELOCITY_SIDELOAD_QT "Download a pinned, project-local copy of Qt6 instead of using a system Qt install" ON)

if(VELOCITY_SIDELOAD_QT)
    set(QT_SIDELOAD_VERSION "6.12.0" CACHE STRING "Qt version to sideload")
    set(QT_SIDELOAD_DIR "${CMAKE_SOURCE_DIR}/externals/qt" CACHE PATH "Directory Qt is sideloaded into")
    set(QT_SIDELOAD_AQT_SPEC
        "aqtinstall @ git+https://github.com/miurahr/aqtinstall.git@4c759852b1108cc801d8e24979136b895b5155d4"
        CACHE STRING "pip requirement aqtinstall is installed from (see the note at the top of SideloadQt.cmake)")
    # Add-on modules installed with Qt. qtmultimedia backs VELOCITY_VIDEO,
    # which the release presets turn ON. Changing the list after Qt was
    # sideloaded needs a fresh externals/qt.
    set(QT_SIDELOAD_MODULES "qtmultimedia" CACHE STRING "Space-separated Qt add-on modules to sideload")

    if(WIN32 AND MINGW)
        set(_qt_aqt_host "windows")
        set(_qt_aqt_arch "win64_mingw")
        set(_qt_subdir "mingw_64")
    elseif(WIN32)
        set(_qt_aqt_host "windows")
        set(_qt_aqt_arch "win64_msvc2022_64")
        set(_qt_subdir "msvc2022_64")
    elseif(APPLE)
        set(_qt_aqt_host "mac")
        set(_qt_aqt_arch "clang_64")
        set(_qt_subdir "macos")
    else()
        set(_qt_aqt_host "linux")
        set(_qt_aqt_arch "")
        set(_qt_subdir "gcc_64")
    endif()

    set(_qt_install_dir "${QT_SIDELOAD_DIR}/${QT_SIDELOAD_VERSION}/${_qt_subdir}")

    if(NOT EXISTS "${_qt_install_dir}/lib/cmake/Qt6/Qt6Config.cmake")
        find_package(Python3 COMPONENTS Interpreter REQUIRED)

        # Project-local aqtinstall, so a system-wide (possibly older) aqt is
        # never used. A stamp file records the spec it was installed from.
        set(_aqt_venv "${QT_SIDELOAD_DIR}/.aqt-venv")
        if(WIN32)
            set(_aqt_python "${_aqt_venv}/Scripts/python.exe")
        else()
            set(_aqt_python "${_aqt_venv}/bin/python")
        endif()
        set(_aqt_stamp "${_aqt_venv}/aqt-spec.txt")
        set(_aqt_installed_spec "")
        if(EXISTS "${_aqt_stamp}")
            file(READ "${_aqt_stamp}" _aqt_installed_spec)
        endif()

        if(NOT EXISTS "${_aqt_python}" OR NOT _aqt_installed_spec STREQUAL QT_SIDELOAD_AQT_SPEC)
            message(STATUS "Installing aqtinstall into ${_aqt_venv} (${QT_SIDELOAD_AQT_SPEC})...")
            execute_process(
                COMMAND ${Python3_EXECUTABLE} -m venv --clear "${_aqt_venv}"
                RESULT_VARIABLE _venv_result
            )
            if(_venv_result)
                message(FATAL_ERROR "Failed to create the aqtinstall virtual environment at ${_aqt_venv}.")
            endif()
            execute_process(
                COMMAND "${_aqt_python}" -m pip install --quiet --disable-pip-version-check "${QT_SIDELOAD_AQT_SPEC}"
                RESULT_VARIABLE _pip_result
            )
            if(_pip_result)
                message(FATAL_ERROR "Failed to install aqtinstall (${QT_SIDELOAD_AQT_SPEC}). Installing from a git URL needs git on PATH.")
            endif()
            file(WRITE "${_aqt_stamp}" "${QT_SIDELOAD_AQT_SPEC}")
        endif()

        message(STATUS "Sideloading Qt ${QT_SIDELOAD_VERSION} into ${QT_SIDELOAD_DIR} (first configure only, this downloads ~1-2 GB)...")

        set(_qt_install_args install-qt ${_qt_aqt_host} desktop ${QT_SIDELOAD_VERSION})
        if(_qt_aqt_arch)
            list(APPEND _qt_install_args ${_qt_aqt_arch})
        endif()
        if(QT_SIDELOAD_MODULES)
            separate_arguments(_qt_modules UNIX_COMMAND "${QT_SIDELOAD_MODULES}")
            list(APPEND _qt_install_args -m ${_qt_modules})
        endif()
        list(APPEND _qt_install_args --outputdir ${QT_SIDELOAD_DIR})

        execute_process(
            COMMAND "${_aqt_python}" -m aqt ${_qt_install_args}
            RESULT_VARIABLE _qt_install_result
        )
        if(_qt_install_result)
            message(FATAL_ERROR "Failed to sideload Qt via aqtinstall (host=${_qt_aqt_host} arch=${_qt_aqt_arch} version=${QT_SIDELOAD_VERSION}).")
        endif()
    endif()

    list(PREPEND CMAKE_PREFIX_PATH "${_qt_install_dir}")
    message(STATUS "Using sideloaded Qt at: ${_qt_install_dir}")
endif()
