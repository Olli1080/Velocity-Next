# Building Velocity-Next

## Prerequisites

- **Qt 6.12.0 or higher** (Components: Core, Xml, Widgets, Network;
  optionally Multimedia and MultimediaWidgets for video playback)
  - No Qt private headers are needed
  - Qt 6.12.0 is the minimum and the version used by CI and the releases
- **CMake 3.25+** (the presets use schema version 6; 3.20+ works when configuring
  manually without `--preset`)
- **C++20 compiler**:
  - **Windows**: MinGW 13.1.0+ (Qt's MinGW kit; MSVC is not supported)
  - **macOS**: Clang (Xcode Command Line Tools)
  - **Linux**: GCC 11+ or Clang 14+
- **Git**, **Python 3**, and a working internet connection (for vcpkg building Botan, libarchive and GoogleTest, and for sideloading Qt - see below; both happen automatically on first configure)
- **Qt is not a manual prerequisite** - see "Qt Configuration" below

## Quick Start

```bash
# Clone the repository (--recurse-submodules pulls in the vcpkg submodule)
git clone --recurse-submodules https://github.com/Pandoriaantje/Velocity-Next
cd Velocity-Next

# If you already cloned without --recurse-submodules:
# git submodule update --init --recursive

# Configure (choose one preset)
cmake --preset windows-mingw-release    # Windows Release
cmake --preset windows-mingw-debug      # Windows Debug
cmake --preset macos-release            # macOS Release  
cmake --preset macos-debug              # macOS Debug
cmake --preset linux-release            # Linux Release
cmake --preset linux-debug              # Linux Debug

# Build
cmake --build --preset [chosen-preset]
```

## Automated Builds (GitHub Actions)

Prefer not to build locally? `build-matrix.yml` builds, tests and packages
every platform on each push to `master`, on pull requests and on `v*` tags,
and can be run manually from the Actions tab (`workflow_dispatch`).

### Available Workflows

- **Build (Matrix)** (`build-matrix.yml`) - Windows MSVC, Windows MinGW, macOS
  and Linux with Qt 6.12.0; runs `ctest` on each and uploads one package per
  platform:
  - `Velocity-Next-Windows-MSVC.zip`, `Velocity-Next-Windows-MinGW.zip` -
    portable, with Qt (including the Multimedia backend) bundled
  - `Velocity-Next-macOS.dmg` - .app bundle
  - `Velocity-Next-Linux.tar.gz` - without Qt (see below)
- **Build Linux** (`build-linux.yml`) - manual Linux-only build and tarball
- **Sanitizers** (`sanitizers.yml`) - ASan/UBSan test run and libFuzzer smoke
  runs on Linux, on every push to `master` and on pull requests

### Triggering Builds

1. **Fork the repository** on GitHub
2. **Enable Actions** in your fork (Settings → Actions → General)
3. **Manual builds**: Go to Actions tab → Select workflow → "Run workflow"
4. **Automated releases**: Push a version tag (e.g., `v0.3.0`); after all four
   matrix builds succeed, the matrix's release job publishes the packages as a
   GitHub release named after the tag

### Downloading Pre-built Releases

See the [Releases page](https://github.com/Mordaur/Velocity-Next/releases).
**v0.3.2** is the latest release; it publishes the Windows zip, the macOS DMG
and the Linux tarball. Every archive keeps `velocity-device-helper` next to the
executable. The Linux tarball does not bundle Qt — install Qt 6.12.0 on the
host, or build from source with the presets above.

## Botan Dependency

The cryptography library is managed by [vcpkg](https://vcpkg.io), pinned as a Git submodule at `externals/vcpkg`:

- **Manifest-driven**: Declared in `vcpkg.json`; CMake resolves and builds it automatically on first configure
- **Static linkage**: Built as a static library and embedded into XboxInternals (see the `VCPKG_TARGET_TRIPLET` set per-preset in `CMakePresets.json`)
- **Submodule required**: Run `git submodule update --init --recursive` if you cloned without `--recurse-submodules`
- **Minimized build**: `vcpkg-configuration.json` points vcpkg at the overlay port in `vcpkg-overlay-ports/botan`, which builds only the modules Velocity uses (SHA-1, HMAC, RC4, AES, RSA with PKCS#1 v1.5, the auto-seeded RNG) and skips the Botan CLI and test suite
- **First configure compiles Botan**: it is built from source the first time; subsequent configures reuse the vcpkg build cache

`vcpkg.json` lists two more libraries, built the same way:

- **libarchive** reads the archives the Archive viewer opens (ZIP, 7z, RAR, tar with gzip, bzip2 or xz). Only the `bzip2` and `lzma` features are enabled, which pull in bzip2, liblzma and zlib; the default OpenSSL, LZ4, Zstandard and XAR support is left out
- **GoogleTest** runs the C++ tests under `tests/`

## Video playback

Video playback uses Qt Multimedia when it is available and is controlled by
`VELOCITY_VIDEO`:

- `AUTO` (default): enabled when Qt Multimedia and MultimediaWidgets are found,
  otherwise the app builds without a player and reports that when a video is
  opened.
- `ON`: fail the configure when the modules are missing. Release presets use
  this so packages never silently lose video support.
- `OFF`: always build the stub.

Changing `VELOCITY_VIDEO` in an existing build tree requires a fresh AUTOMOC
output (`VelocityNext_autogen`) or a clean build directory, because the source
list changes when the option changes.

The player needs a working Qt Multimedia backend at runtime: Media Foundation on
Windows, GStreamer (with `gst-libav` for WMV/VC-1) or the Qt FFmpeg backend on
Linux, and the Qt FFmpeg backend on macOS. The Linux tarball does not bundle Qt,
so `libQt6Multimedia` and a backend plugin must be installed on the target
system. Marketplace video content is DRM-protected (PlayReady) and cannot be
played.

## Qt Configuration

- **Components Required**: Core, Xml, Widgets, Network, Concurrent
- **Version**: pinned to 6.12.0 (see `QT_SIDELOAD_VERSION` in `cmake/SideloadQt.cmake`)

### Sideloaded by default

Qt is **not** a manual prerequisite. On first configure, `cmake/SideloadQt.cmake` downloads a pinned copy of Qt straight from Qt's official archives (via [aqtinstall](https://github.com/miurahr/aqtinstall), the same tool `jurplel/install-qt-action` uses in CI) into `externals/qt/` inside the repository - nothing is installed system-wide, and nothing is written outside the project directory. This makes builds reproducible across machines without depending on whatever Qt happens to already be on the system.

- **Requires**: Python 3, Git and internet access (only on the first configure per Qt version/platform)
- **Own aqtinstall**: aqtinstall is installed into its own virtual environment, `externals/qt/.aqt-venv`, from `QT_SIDELOAD_AQT_SPEC`; an aqtinstall already installed on the system is not used. The latest aqtinstall release (3.3.0) cannot read the Qt 6.11+ Windows repository layout, so the spec pins a commit of aqtinstall's master that contains the merged fixes (PRs #1000 and #1048). Switch it to `aqtinstall==X.Y.Z` once a release includes them
- **Add-on modules**: `QT_SIDELOAD_MODULES` (default `qtmultimedia`, needed for `VELOCITY_VIDEO`, which the release presets turn on). Changing it after Qt was sideloaded needs a fresh `externals/qt/`
- **First configure is slow**: downloads roughly 1-2 GB; subsequent configures reuse `externals/qt/` and are instant
- **MinGW note**: the MinGW *compiler* itself is still expected on PATH and must match the sideloaded Qt's MinGW kit (13.1.0+) - only the Qt libraries/headers are sideloaded, not the compiler

### Using a system Qt install instead

To opt out of sideloading and use your own Qt install:

```bash
cmake --preset windows-msvc-release -DVELOCITY_SIDELOAD_QT=OFF -DCMAKE_PREFIX_PATH="/path/to/your/qt"
```

## Build Options

### Release Builds (Recommended for end users)

```bash
# Windows Release
cmake --preset windows-mingw-release
cmake --build --preset windows-mingw-release

# macOS Release
cmake --preset macos-release
cmake --build --preset macos-release

# Linux Release
cmake --preset linux-release
cmake --build --preset linux-release
```

### Debug Builds (For development)

```bash
# Windows Debug
cmake --preset windows-mingw-debug
cmake --build --preset windows-mingw-debug

# macOS Debug
cmake --preset macos-debug
cmake --build --preset macos-debug

# Linux Debug
cmake --preset linux-debug
cmake --build --preset linux-debug
```

### Library Configuration

#### Shared Library (Default)
```bash
# Build XboxInternals as shared library (default - no flags needed)
cmake --preset windows-mingw-release
```
- **Windows**: Creates `libXboxInternals.dll` (automatically copied to Velocity output directory)
- **macOS**: Creates `libXboxInternals.dylib` (handled by macOS bundle system)
- **Linux**: Creates `libXboxInternals.so` (system finds via rpath)
- **Note**: Shared library is automatically placed alongside the executable - no manual copying needed

#### Static Library
```bash
# Build only static library
cmake --preset windows-mingw-release -DBUILD_XBOXINTERNALS_SHARED=OFF
```
- Creates `libXboxInternals.a` (all platforms)
- Library code is compiled directly into VelocityNext executable
- No separate DLL/shared library needed at runtime
- Results in larger executable but simpler distribution (single file)
- **Note**: When shared is OFF, static is automatically enabled

#### Both Shared and Static
```bash
# Build both shared and static versions (for library distribution)
cmake --preset windows-mingw-release -DBUILD_XBOXINTERNALS_STATIC=ON
```
- Creates both `libXboxInternals.dll` and `libXboxInternals.a`
- Velocity executable uses the shared version
- Useful for developers who want both options available

### Botan Version

The Botan version is pinned by the `externals/vcpkg` submodule commit (see its `ports/botan/vcpkg.json`) and by the overlay copy in `vcpkg-overlay-ports/botan`, which vcpkg uses instead. To pick up a newer Botan release, update the submodule to a newer vcpkg commit:

```bash
cd externals/vcpkg
git fetch
git checkout <newer-commit>
cd ../..
git add externals/vcpkg
```

Then copy `externals/vcpkg/ports/botan` over `vcpkg-overlay-ports/botan` and re-apply the changes marked `Velocity:` in its `portfile.cmake` (module list, library-only build targets, no tool copies). Configure warns while the two versions differ.

To use a Botan module that is not built yet, add it to `VELOCITY_BOTAN_MODULES` in `vcpkg-overlay-ports/botan/portfile.cmake`; module names are the directory names under Botan's `src/lib`.

### Sanitizer and Fuzzer Builds

Runtime instrumentation is behind `-DSANITIZERS` (empty by default, so release
builds are unchanged):

```bash
# AddressSanitizer + UndefinedBehaviorSanitizer, with the in-tree tests
cmake -S . -B build/sanitize -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=externals/vcpkg/scripts/buildsystems/vcpkg.cmake \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DSANITIZERS=address,undefined
cmake --build build/sanitize -j \
  --target xbi_tests velocity_tests discextractplan_tests device_policy_test velocity-device-helper
ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 \
  ctest --test-dir build/sanitize --output-on-failure

# ThreadSanitizer uses the same switch: -DSANITIZERS=thread

# libFuzzer (Clang only). The library needs coverage instrumentation, so the
# fuzzer runtime itself is only added on the target.
cmake -S . -B build/fuzz -G Ninja -DCMAKE_CXX_COMPILER=clang++ \
  -DSANITIZERS=address,undefined -DBUILD_FUZZERS=ON \
  -DCMAKE_CXX_FLAGS="-fsanitize=fuzzer-no-link"
cmake --build build/fuzz --target lzx_fuzz xex_fuzz -j
./build/fuzz/tests/lzx_fuzz -runs=50000 -max_len=8192
./build/fuzz/tests/xex_fuzz -dict=tests/fuzz/xex.dict -runs=200000 -max_len=8192
```

`xex_fuzz` parses arbitrary input as a complete XEX through `MemoryIO`, including
the optional-header, section and rating tables. `lzx_fuzz` feeds the LZX decoder.

The other targets in `tests/fuzz/` are for the files a user can open:
`header_fuzz` (XContent header), `stfs_fuzz` (package tree, hash chains and
file reads), `iso_fuzz`, `fatx_fuzz`, `gpd_fuzz` (GPD/XDBF) and `avatar_fuzz`
(avatar asset, YTGR). Build them the same way, with the target names added.
`BUILD_FUZZERS` also defines `XBOXINTERNALS_FUZZ_MEMFILES`, which lets a
`FileIO` path starting with `mem:` name a buffer in memory
(`XboxInternals/src/IO/FuzzMemoryFile.h`), so a parser that takes a path needs
no file per input. The define changes `FileIO`'s layout and is only set for
fuzz builds.

`stfs_write_fuzz` and `fatx_write_fuzz` fuzz the write paths. They start from a
fresh package or a freshly formatted 1 MiB FATX partition and apply a stream of
operations chosen by the input (inject, create a folder, remove, rename or
replace, write in place, rehash, reopen; for FATX also a fill that pushes a
directory past its first cluster). A model tracks what the container must hold,
and after a reopen it is compared with what is on "disk"; any difference, or an
exception from an operation the model says is valid, aborts with the trace of
operations. `SEED_OUT=<dir> fuzz_seedgen` writes seed inputs for the FATX, GPD
and STFS targets through the real API; `tests/make_test_pkg.py <dir>` and
`tests/make_test_iso.py <dir>` write header-only packages and disc images. The
Sanitizers workflow generates all of them before it fuzzes the parsers and
passes them as starting points (`corpus_dir seeds_dir ...`), which reaches
several times as much code in the same 20 seconds.

```bash
cmake --build build/fuzz -j --target stfs_write_fuzz fatx_write_fuzz
./build/fuzz/tests/fatx_write_fuzz corpus/fatx_write -max_total_time=300 -timeout=10
```

`tests/` in this repository contains only what CI can run on a bare runner: the
GoogleTest suites (`xbi_tests`, built from `tests/xbi/` with one file per area;
`velocity_tests`, the GUI's models and presenters from `tests/velocity/`, see
`docs/MVP.md`; `discextractplan_tests` and `device_policy_test`),
the helper argument checks and the fuzz targets. ctest lists every GoogleTest
case as its own test (`Lzx.Garbage`, `Stfs.CounterRepair`, ...), so
`ctest -R <name>` runs a single case. The corpus, differential and mutation harness
lives outside the checkout.

## Platform-Specific Notes

### Windows

- **Presets**: `windows-mingw-release` or `windows-mingw-debug`
- **Compiler**: MinGW 13.1.0+ on PATH (must match the sideloaded Qt's MinGW kit - Qt itself is sideloaded automatically, see "Qt Configuration")
- **Output**: Executable with Windows resource data

#### MSVC (Visual Studio 2022)
- **Presets**: `windows-msvc-release` or `windows-msvc-debug`
- **Requirements**: Visual Studio 2022 (17.0+) with C++ workload
- **Setup**: Run from **Developer Command Prompt for VS 2022** or **Developer PowerShell for VS 2022**
- **Output**: Executable with Windows resource data

**MSVC Build Example:**
```bash
# Open Developer Command Prompt for VS 2022 or Developer PowerShell for VS 2022
# Then run:
cmake --preset windows-msvc-release
cmake --build --preset windows-msvc-release
```

**Note**: MSVC builds require:
- Visual Studio 2022 or Build Tools for Visual Studio 2022
- C++ CMake tools for Windows component
- Ninja build system (included with Visual Studio)
- Qt is sideloaded automatically on first configure (see "Qt Configuration")

### macOS
- **Bundle**: Creates .app bundle with proper metadata
- **Icons**: Uses velocity.icns for application icon
- **Output**: Velocity.app bundle

#### macOS Distribution

**Prerequisites:**
- Qt 6.12.0 or higher installed on your system
- Xcode command line tools installed
- Build the project first using the presets above (this sideloads Qt into `externals/qt/`)
- `app.entitlements` file exists in project root

**Note**: The deployment script (`deploy_mac.sh`) automatically finds `macdeployqt6` in this order:
1. The sideloaded Qt at `externals/qt/*/macos/bin`
2. Your PATH
3. QT6_PREFIX_PATH environment variable
4. Common installation locations (~/Qt, Homebrew, etc.)

If you built with `-DVELOCITY_SIDELOAD_QT=OFF` and need to point at your own Qt:

```bash
export PATH="$HOME/Qt/[version]/macos/bin:$PATH"
# or
export QT6_PREFIX_PATH="/path/to/your/qt"

# Make the deployment script executable (first time only)
chmod +x deploy_mac.sh

# Deploy and sign (from project root)
./deploy_mac.sh

# For debug builds
./deploy_mac.sh out/build/macos-debug
```

**Note**: Uses ad-hoc signing by default. For distribution, replace `-` with your Developer ID in the script.

### Linux
- **Standard**: Creates standard Linux executable
- **Output**: Velocity binary

## Editor Setup (VS Code / clangd)

The build is plain CMake + Ninja, so any editor that consumes a compile database
works. Dropping MSVC does not cost IntelliSense or debugging: VS Code drives an
editor-side parser (the C/C++ extension or clangd) and GDB/LLDB, none of which
needs `cl.exe`.

### Compile database

`CMAKE_EXPORT_COMPILE_COMMANDS` is already on, so configuring a preset writes
`compile_commands.json` into its build directory:

| Platform | Database |
|---|---|
| Windows | `out/build/windows-mingw-release/compile_commands.json` |
| macOS | `out/build/macos-release/compile_commands.json` |
| Linux | `out/build/linux-release/compile_commands.json` |

If you configure outside the checkout (for example `-B build/linux-release` from
a parent directory), point the editor at that directory instead.

**Option A — Microsoft C/C++ extension** (`.vscode/c_cpp_properties.json`):

```jsonc
{
  "version": 4,
  "configurations": [
    {
      "name": "Windows (MinGW)",
      "compileCommands": "${workspaceFolder}/out/build/windows-mingw-release/compile_commands.json",
      "intelliSenseMode": "windows-gcc-x64"
    },
    {
      "name": "Linux (GCC)",
      "compileCommands": "${workspaceFolder}/out/build/linux-release/compile_commands.json",
      "intelliSenseMode": "linux-gcc-x64"
    },
    {
      "name": "macOS (Clang)",
      "compileCommands": "${workspaceFolder}/out/build/macos-release/compile_commands.json",
      "intelliSenseMode": "macos-clang-arm64"
    }
  ]
}
```

**Option B — clangd**, usually more accurate on a large C++ tree. It searches
upwards from each source file for `compile_commands.json`; when the database
lives in the build tree, add a `.clangd` at the repository root:

```yaml
CompileFlags:
  CompilationDatabase: out/build/linux-release
```

(or pass `--compile-commands-dir=` to clangd).

Two things that cause phantom editor errors:

- **Use the same toolchain the database was generated with.** An MSVC database
  against a MinGW build (or the reverse) evaluates different `_WIN32`/`_MSC_VER`
  branches; MSVC is not a supported toolchain here.

Re-run CMake after adding or removing source files so the database stays current.

### Debugging

Use GDB on Windows/Linux and LLDB (or GDB) on macOS. On Windows, use the GDB that
matches the Qt MinGW kit (`mingw1310_64`) and put its `bin` directory on `PATH`
so `libstdc++-6.dll`, `libgcc_s_seh-1.dll` and `libwinpthread-1.dll` resolve
when the debugger launches.

`.vscode/launch.json` (Windows example; adjust the Qt paths to your kit):

```jsonc
{
  "version": "0.2.0",
  "configurations": [
    {
      "name": "VelocityNext (MinGW + gdb)",
      "type": "cppdbg",
      "request": "launch",
      "program": "${workspaceFolder}/out/build/windows-mingw-release/VelocityNext/VelocityNext.exe",
      "cwd": "${workspaceFolder}/out/build/windows-mingw-release/VelocityNext",
      "MIMode": "gdb",
      "miDebuggerPath": "C:/Qt/Tools/mingw1310_64/bin/gdb.exe",
      "environment": [
        {
          "name": "PATH",
          "value": "C:/Qt/6.12.0/mingw_64/bin;C:/Qt/Tools/mingw1310_64/bin;${env:PATH}"
        }
      ],
      "setupCommands": [
        { "text": "-enable-pretty-printing", "ignoreFailures": true }
      ]
    }
  ]
}
```

Qt Creator works with the same kit (Qt MinGW + CMake + GDB) and has better Qt
integration if you prefer a full IDE.

### What is still MSVC-only

`/analyze`, the Visual Studio profiler/PIX integration and `cppvsdbg` belong to
the MSVC toolchain, not to VS Code; they are not part of this project's toolchain
any more. Static analysis comes from clang-tidy/clangd, runtime checks from the
Linux sanitizer CI job, and Windows behaviour from manual runs on the built
binary (MinGW's ASan/UBSan support is uneven).

## Troubleshooting

### Qt Sideload Issues

```bash
# Check the project-local aqtinstall (Windows: externals/qt/.aqt-venv/Scripts/python)
externals/qt/.aqt-venv/bin/python -m aqt version

# "Failed to locate XML data for Qt version": the aqtinstall in use is too old
# for this Qt version; delete externals/qt/.aqt-venv so configure reinstalls it

# Force a clean re-download (delete the sideloaded copy)
rm -rf externals/qt
cmake --preset your-preset

# Check internet connection (aqtinstall needs it to fetch Qt on first configure)
```

To bypass sideloading entirely and use your own Qt install:
```bash
cmake --preset your-preset -DVELOCITY_SIDELOAD_QT=OFF -DCMAKE_PREFIX_PATH="/path/to/qt"
```

### Botan / vcpkg Build Issues
```bash
# Ensure the vcpkg submodule is initialized
git submodule update --init --recursive

# Clean and rebuild (also clears the vcpkg install tree for this preset)
rm -rf out/build
cmake --preset your-preset

# Check internet connection (vcpkg needs it to fetch Botan sources on first build)
```
### Compiler Issues
- Ensure your compiler supports C++20
- Match Qt kit with your compiler (MinGW Qt with MingGW compiler)

## Output Locations

Build outputs are organized in:
- `out/build/windows-mingw-release/` - Windows MinGW Release
- `out/build/windows-mingw-debug/` - Windows MinGW Debug
- `out/build/macos-release/` - macOS Release
- `out/build/macos-debug/` - macOS Debug
- `out/build/linux-release/` - Linux Release
- `out/build/linux-debug/` - Linux Debug

## Running Velocity

### Windows - Raw Device Access

Velocity starts normally (as invoker). Browsing uses read-only raw access where
Windows permits it. When a device probe is denied, the app launches
`velocity-device-helper.exe` (shipped next to `VelocityNext.exe`) through a UAC
prompt; only the helper runs elevated, and it exits when the viewer closes.

**Manual fallback** (if the helper cannot start, for example on a machine where
UAC is disabled or the helper was not copied):

1. Navigate to the VelocityNext executable:
   - Release: `out/build/windows-mingw-release/VelocityNext/VelocityNext.exe`
   - Debug: `out/build/windows-mingw-debug/VelocityNext/VelocityNext.exe`

2. **Right-click** `VelocityNext.exe` → **"Run as administrator"**

You can also create an administrator shortcut: right-click the executable → **Create shortcut** → shortcut **Properties** → **Advanced** → **Run as administrator**.

Declining the UAC prompt leaves the device list empty and shows
"Administrator access was not granted" — that is expected, not a detection bug.

### Linux

On Linux, raw block devices are normally `root:disk` with mode `0660`. Velocity
starts `velocity-device-helper` through `pkexec` (or passwordless `sudo` when it
is available) as soon as a probe is denied, so normally no manual step is
required.

**Option 1: Run with sudo** (manual fallback for testing or one-off use)
```bash
sudo ./out/build/linux-release/VelocityNext/VelocityNext
```

**Option 2: Add user to the disk group** (for regular use; deploy via local or central group policy)
```bash
sudo usermod -a -G disk $USER
# Log out and log back in
```

**Note**: Xbox 360 drives connected via USB should appear as `/dev/sd*` devices (e.g., `/dev/sdb`).

### macOS

On macOS, raw disk devices (`/dev/rdisk*`) can only be opened by root.

macOS has **experimental** helper support: when a probe is denied, Velocity asks
the system to run `velocity-device-helper` with administrator privileges
(`osascript … with administrator privileges`). This path has not been verified on
real hardware. If the prompt does not appear, or the drive is still missing, run
the application itself with `sudo`:

```bash
sudo ./out/build/macos-release/VelocityNext.app/Contents/MacOS/VelocityNext
```

**Note**: Xbox 360 drives appear as whole-disk nodes (`/dev/disk*`); Velocity
enumerates them and opens the raw counterpart (`/dev/rdisk*`). Drive detection
on macOS is a known gap tracked in the issue tracker.

---

For more details, see the project documentation or check the CMakeLists.txt files for advanced configuration options.