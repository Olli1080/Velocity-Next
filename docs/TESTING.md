# Testing

## Test suites

| Executable              | What it covers                                              | ctest timeout |
|-------------------------|-------------------------------------------------------------|--------------:|
| `xbi_tests`             | XboxInternals: STFS, SVOD, FATX, XEX, GPD, IO               |         120 s |
| `velocity_tests`        | `velocity_core`: models and presenters of the GUI with fake views (no `QApplication`, no display) | 60 s |
| `discextractplan_tests` | The Qt-free disc extraction planning shared with xbstore-cli |          30 s |
| `device_policy_test`    | The device helper's device path and boot sector policy     |          30 s |
| `device_helper_rejects_*` | The device helper's command line checks                  |          10 s |

The gtest executables register every test case as its own ctest test
(`gtest_discover_tests`, `DISCOVERY_MODE PRE_TEST`): ctest starts a separate
process per case, with `--gtest_filter=<Suite.Case>`.

Run them with the preset of the build:

```
cmake --preset windows-msvc-release
cmake --build out/build/windows-msvc-release
ctest --test-dir out/build/windows-msvc-release --output-on-failure
```

A single case or suite runs faster straight from the executable:

```
out/build/windows-msvc-release/tests/velocity_tests --gtest_filter=AvatarAwards.*
```

The profile, package and FATX fixtures (`tests/velocity/gpd_fixture.h`,
`stfs_fixture.h`, `fatx_image.h`) build their files in a temporary directory
with a random name of their own and delete it afterwards, so tests can run in
parallel. The `xbi_tests` scratch files (`TempPath()` in
`tests/xbi/test_helpers.h`) have fixed names that are unique per test.

## Continuous integration

- **Build (Matrix)** (`.github/workflows/build-matrix.yml`) builds on Windows
  (MSVC, MinGW), macOS and Linux and runs `ctest --preset <preset> -j 4`.
- **Sanitizers** (`.github/workflows/sanitizers.yml`) builds the `linux-sanitize`
  preset (ASan + UBSan, `halt_on_error`) and runs every ctest test, then fuzzes
  the LZX decoder, the XEX header parser, the file parsers (XContent header,
  STFS, disc image, FATX, GPD, avatar assets) and the STFS and FATX write
  paths with libFuzzer.

ASan and UBSan catch invalid memory accesses and undefined behaviour, and
UBSan catches an uninitialized `bool` or enum by its invalid value. They do
not catch an uninitialized integer that steers a branch; Memcheck does.

## Memcheck in WSL

Valgrind's Memcheck reports every branch, system call and pointer that
depends on uninitialized memory, with the place the memory came from. It runs
on an uninstrumented build, so Qt needs no special build. On Windows it runs
in a WSL distribution that belongs to this checkout and lives in `.dev\wsl`
(ignored by git); do not use a globally installed distribution for it.

Create the distribution from an Ubuntu 24.04 WSL image (`.wsl` or root file
system tarball):

```
wsl --import velocity-dev .dev\wsl <ubuntu-24.04-wsl-amd64.wsl> --version 2
```

Inside it (`wsl -d velocity-dev`), install the tools, clone the checkout into
the Linux file system (building on `/mnt/c` is many times slower), set up
vcpkg and Qt, and build the tests:

```
apt-get install -y build-essential valgrind cmake ninja-build python3-venv \
    curl zip unzip tar pkg-config git autoconf automake libtool \
    libxcb-cursor0 libgl1-mesa-dev libxkbcommon-dev libfontconfig1-dev libegl1-mesa-dev

git clone /mnt/c/<path to the checkout> ~/vn && cd ~/vn
git clone https://github.com/microsoft/vcpkg.git externals/vcpkg
git -C externals/vcpkg checkout <commit of the externals/vcpkg submodule>
externals/vcpkg/bootstrap-vcpkg.sh -disableMetrics

python3 -m venv ~/aqt-venv && ~/aqt-venv/bin/pip install aqtinstall
~/aqt-venv/bin/aqt install-qt linux desktop 6.12.0 linux_gcc_64 -O ~/Qt

cmake --preset linux-debug -B build-vg -DVELOCITY_SIDELOAD_QT=OFF -DVELOCITY_VIDEO=OFF \
    -DCMAKE_PREFIX_PATH=$HOME/Qt/6.12.0/gcc_64
cmake --build build-vg --target velocity_tests xbi_tests
```

Run a whole suite in one process; `velocity_tests` takes about a minute,
`xbi_tests` a few seconds:

```
cd build-vg/tests
QT_QPA_PLATFORM=offscreen valgrind --tool=memcheck --track-origins=yes \
    --num-callers=25 --error-limit=no --leak-check=no --log-file=vg.log \
    ./velocity_tests
grep "ERROR SUMMARY" vg.log
```

Update the clone with `git -C ~/vn pull` and rebuild before the next run.

## Known issue: one hang of `AvatarAwards.UnlockOnlineSetsTheTimes`

On 2026-12-05 a local `ctest` run of the MSVC Release build (serial, right
after a full rebuild) reported `AvatarAwards.UnlockOnlineSetsTheTimes` as
`***Timeout` after 60 s. The test writes a few kilobytes of GPD files and
normally finishes in about 0.1 s. It passed when run again, and it has not
happened again since.

What was checked, and found nothing:

| Suspicion | Check | Result |
|-----------|-------|--------|
| A hang in the test | 160+ runs of the case as its own process; 33 in-process repeats of the `AvatarAwards` and `Achievements` suites | all passed, about 0.1 s each |
| Interference between tests | All 136 `velocity_tests` cases as separate processes: 1 round serially, 30 rounds 4 in parallel like CI (4,080 processes) | no hang, no failure |
| Files shared between tests | Fixture temp directories and `xbi_tests` scratch names | unique per test, deleted afterwards |
| Uninitialized memory | Valgrind Memcheck over all `velocity_tests` (136) and `xbi_tests` (48) (Linux, Debug, `--track-origins=yes`) | 0 errors |
| Invalid memory accesses, undefined behaviour | ASan + UBSan job in CI | green since the fixes in `3fc4e2a` and `0c3db19`, which predate the hang |
| Endless loops | Review of the path: XDBF free memory table, entry tables, `FileIO`, FILETIME conversion | every loop is bounded; failed reads throw |
| A crash held by Windows Error Reporting | WER reports and the Application event log | nothing for `velocity_tests.exe` |

The test is deterministic and single-threaded, so the most likely cause is
something outside the process holding up a file operation, such as an
antivirus scanner inspecting the new files in `%TEMP%`. This is not proven:
the ctest log of that run was overwritten before it was saved, and no stack
was taken.

If a test hangs again, keep the evidence before running anything else:

1. Copy `Testing/Temporary/LastTest.log` and `LastTestsFailed.log` from the
   build directory; the next ctest run overwrites them.
2. While the process still hangs (ctest waits up to the timeout), dump every
   thread's stack with the Windows debugger:

   ```
   cdb -p <pid of velocity_tests.exe> -c "~*kn 50;q"
   ```

   A RelWithDebInfo build of the tests gives readable stacks
   (`-DCMAKE_BUILD_TYPE=RelWithDebInfo` with the release preset and its own
   build directory). A stack inside a file system call (`NtCreateFile`,
   `NtWriteFile`, `NtClose`) points outside the process; a stack inside
   XboxInternals or `velocity_core` is a bug to fix.
