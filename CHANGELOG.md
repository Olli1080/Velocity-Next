# Changelog

## Unreleased

### 🧱 Build and IO

- `DeviceIO::Length()` now falls back to the file size when the block-geometry
  ioctl fails, so an image file can be used as a device without a loop device
  (`fstat` on POSIX, `GetFileSizeEx` on Windows).
- `Account.h` no longer includes `<botan_all.h>`; the public header compiles
  without the Botan build include path.
- Botan is built from a vcpkg overlay port (`vcpkg-overlay-ports/botan`) with
  only the modules Velocity uses and without the Botan CLI and test suite,
  which shortens the first configure considerably.
- The Sanitizers workflow checks out the vcpkg submodule and configures with
  the vcpkg toolchain again; it had failed at `find_package(Botan)` since Botan
  moved to vcpkg.
- The Qt sideload works on Windows again: aqtinstall runs from its own
  virtual environment (`externals/qt/.aqt-venv`), installed from a pinned
  commit of aqtinstall's master (`QT_SIDELOAD_AQT_SPEC`), because the 3.3.0
  release cannot read the Qt 6.11+ Windows repository layout. Qt Multimedia is
  sideloaded too (`QT_SIDELOAD_MODULES`), so the release presets'
  `VELOCITY_VIDEO=ON` configures.
- Botan is private to XboxInternals: `Xex.h` and `XexAesIO.h` no longer include
  Botan headers, the library links Botan `PRIVATE`, and the installed package
  only looks up Botan for a static XboxInternals. On Linux the shared library
  hides the embedded Botan symbols again (`--exclude-libs` named the old
  amalgamation archive).
- The archive viewer reads archives through libarchive (vcpkg, with only its
  bzip2 and lzma features) instead of Qt's private `QZipReader`, so the build
  no longer needs Qt private headers (`Qt6::CorePrivate`).
- The C++ tests use GoogleTest from vcpkg; ctest lists each case separately.
  The 2000-line `tests/smoke.cpp` is split by area into `tests/xbi/` (IO,
  XEX/LZX, STFS, SVOD/ASF, FATX, XDBF, garbage input) and its target is renamed
  from `xbi_smoke` to `xbi_tests`.
- The unused `Velocity/json.{h,cpp}` (not part of any target) is removed.
- New static library `velocity_core` (Qt Core and XboxInternals, no widgets)
  for the GUI's models and presenters, tested by `velocity_tests`
  (`tests/velocity/`) with fake views and real GPD files. `docs/MVP.md`
  describes the split and the order in which the dialogs move over.
- VelocityNext and the test executables get the device helper and their DLLs
  from a copy step that runs on every build. The copy was a post-build step of
  the executables, which a change inside XboxInternals that keeps its exports
  (or inside the helper) doesn't relink, so the app and the tests kept loading
  the previous `XboxInternals.dll`.
- Temporary file names (`Utils::GetTemporaryFileName`, the decrypted and
  re-encrypted `Account`) are random 64-bit names in
  `std::filesystem::temp_directory_path()`. `_tempnam` and the clock reading
  used before are only unique within one process, so two programs (or two
  test processes under `ctest -j`) could read each other's Account.
- The Sanitizers job passes again. The fields of `XContentHeader` were
  uninitialised in a package being created (`enabled`, the file system, the
  skeleton version and the rest), so `WriteMetaData` wrote whatever was in
  memory and creating a package could fail its own file system check; every
  field starts out zero now. `AssetSubcategory` is based on `u32`,
  so the 0xFFFFFFFF the dashboard writes for unlocked avatar awards is a valid
  value instead of undefined behaviour. A package viewer test used its
  presenter after closing the package under it.
- Hex and decimal text goes through `XboxInternals/Hex.h` (`std::format`,
  `std::from_chars`) instead of `ostringstream`, `snprintf`, `strtoul` and
  hand-written digit loops in XboxInternals, velocity_core and xbstore-cli.
  Parsing is strict everywhere: no prefix, sign, white space or trailing text,
  and the number has to fit. `AvatarAwardGpd::GetGUID` reads the award flags
  with `std::bit_cast` instead of through a `u16` pointer, and an unused
  diagnostic message in `Xex` is gone.
- Owned IO objects are `std::unique_ptr`s: `Account`, `Ytgr` and the ISO
  extraction no longer delete their file by hand on every path, and
  `StfsPackage::GetStfsIO` and `IsoImage::GetIO` return
  `std::unique_ptr` so the caller's ownership is in the signature.
- The profile cleaner no longer works on a deleted profile: opening a valid
  profile and then one that isn't a profile freed the first but kept it
  marked as opened. It also no longer leaks the profile it had open. The theme
  creator no longer leaks the package when creating it fails, its UI or the
  wallpaper previews.
- Case-insensitive names go through `XboxInternals/AsciiCase.h`
  (`std::ranges::equal` with a projection) instead of nine hand-written loops
  over `std::toupper`/`std::tolower`. Only a-z and A-Z fold, as in the
  console's lookups, whatever the C locale is.
- `ProfileSession` and the device viewer's GPD labels use `TempDirectory`
  instead of their own random temporary names, and the `Utf8` helpers they
  carried are gone.
- Byte swapping goes through `XboxInternals/ByteOrder.h` (`std::bit_cast`,
  until C++23's `std::byteswap`), which also asserts at compile time that the
  host is little-endian, as `BaseIO` assumes. `FileIO::ReverseGenericArray`,
  which wrote past the end of an empty vector it had only `reserve`d, is
  removed.
  `StfsPackage::SplitString` uses `std::views::split`.
- The build matrix builds with Qt 6.12.0 and Qt Multimedia again (it still
  installed Qt 6.8.0, which the minimum version and `VELOCITY_VIDEO=ON` in the
  release presets reject). On Windows Qt comes from the same aqtinstall commit
  as the sideload. The matrix runs on every push to `master` and on pull
  requests, runs `ctest` on all four platforms, and uploads one archive per
  platform with `velocity-device-helper`, `COPYING` and `NOTICE`. The release
  is a job of the matrix that runs for `v*` tags: `release.yml` uploaded every
  file of the package folders as its own release asset, and the two Windows
  packages collided. The manual single-platform workflows for MSVC, MinGW and
  macOS, which still used Qt 6.8.0, are removed, and nothing installs the
  unused `qtnetworkauth` any more.
- MinGW links VelocityNext again: the static libarchive needs `bcrypt` (Windows
  CNG), which only MSVC pulled in by itself through a `#pragma comment` in the
  libarchive sources.
- `StfsPackage.cpp` (2600 lines) is split by area into `StfsPackage.cpp`
  (opening, parsing, resigning), `StfsHashTree.cpp` (block addresses and hash
  tables), `StfsBlocks.cpp` (allocating and freeing blocks),
  `StfsFileListing.cpp` (the file listing) and `StfsTransfer.cpp` (extracting,
  injecting, replacing). The functions are moved unchanged; the hash tree's
  block counts per level are shared through `StfsPackageInternal.h`.
- The device helper's `main.cpp` (1470 lines) is split by platform:
  `main.cpp` keeps the protocol and the open handles, `helper_windows.cpp`
  (raw disk handles, named pipe) and `helper_posix.cpp` (block devices, Unix
  socket) each sit entirely in their own `#if`, so CMake lists all three on
  every platform. `helper_platform.h` declares what they share. The code is
  moved unchanged.
- `MultiProgressDialog` loses its second, synchronous copy of the STFS, SVOD
  and FATX extraction: extracting always runs on `ExtractionWorker`, so only
  injecting files onto a FATX drive still runs on the GUI thread
  (`injectFatxFiles()`). The worker extracts one file per file system function
  and reports errors through one helper, so every file system now names the
  file in its error message, and errors from opening a file on the SVOD or
  FATX device no longer end up as "Unknown extraction error occurred".
- `HelperClient::start()` (200 lines) is split into its steps: the socket
  path (`socketEndpoint()`), launching the helper with administrator rights
  per platform (`launchHelper()`, on Linux and macOS `prepareElevation()` for
  root, passwordless sudo, pkexec or osascript), waiting for the connection
  and the failure message. The helper's arguments are built once instead of
  three times; the behaviour is unchanged.
- `docs/TESTING.md` describes the test suites, the CI jobs, how to run
  Valgrind's Memcheck over the tests in a WSL distribution of the checkout,
  and the one unexplained 60 s hang of `AvatarAwards.UnlockOnlineSetsTheTimes`:
  what was ruled out and what to save if a test hangs again.
- The text viewer's code pages (Shift-JIS/CP932, GBK/CP936, UHC/CP949,
  Big5/CP950) no longer come from 64,000 lines of generated C++ tables and
  four copies of the same decoder: one `CodePageDecoder` reads each code
  page's double-byte pairs from a 34–48 KB grid in a Qt resource
  (`Velocity/core/text/codepages`, built from the Unicode.org mapping files
  by `tools/codepage_grid.py`). The unused encoding side, the reverse lookup
  caches and the dead detection helpers are gone. Decoding is unchanged:
  every one- and two-byte input and 80,000 random buffers decode the same
  as before. The module now lives in `velocity_core` (`core/text`), with
  tests in `velocity_tests`.
- MSVC compiles with `/utf-8`, so non-ASCII literals in the sources are read
  as UTF-8 instead of the system code page, as GCC and Clang already do.
- Headers no longer pull foreign names into every file that includes them:
  the four `using namespace std;` in the GUI headers and the 40
  `using std::string;`-style declarations in the XboxInternals headers are
  gone, and the code names `std::string`, `std::vector`, ... explicitly. The
  `header_usings` test (`tools/check_header_usings.py`) fails on any
  `using namespace` or `using X::name` in a header unless `X` is one of the
  project's own namespaces.
- Headers no longer include platform headers under `#ifdef` that only their
  sources need: `<windows.h>` moves from the device helper's
  `helper_platform.h` into `helper_windows.cpp` (the device handle is a
  `void *` there, as `protocol.h` already does), and the unused `<direct.h>`
  (`qthelpers.h`), `<unistd.h>` (`Account.h`) and `<sys/stat.h>`
  (`XContentDevice.h`) are gone.
- Paths held in a `std::string` are UTF-8 throughout XboxInternals:
  `Utils::Utf8ToPath` and `Utils::PathToUtf8` convert to and from
  `std::filesystem::path`, and replace the copies in `ISO.cpp`, the device
  detection and Velocity's `TempDirectory`. Ten places turned paths into
  strings with `path.string()`, which on Windows gives the ANSI code page and
  throws on anything outside it, so a temporary directory or a folder name
  with, say, Japanese characters on a German Windows failed (temporary files,
  directory listings, SVOD data folders, GPD rewrites, XEX temp data). They
  now give UTF-8, and `FileIO` opens every path as UTF-8 without a platform
  branch or an ANSI fallback. On Windows a path that is not UTF-8 is now an
  error instead of being guessed at; ISO entries whose names are not UTF-8
  are not extracted.
- `BigFileIO` is gone. It came from the 2016 ISO viewer of the original
  Velocity, as a Win32 `CreateFileA` detour for files over 4 GB that the
  MinGW `fstream` of the time could not seek in; the ISO code has used
  `FileIO` since the IO stack was unified, so nothing used it any more.
  `FileIO` handles files over 4 GB and, unlike `BigFileIO`, UTF-8 paths on
  Windows.
- Only `std::exception` types are thrown. XboxInternals and Velocity threw
  about 350 bare `std::string`s (and one `QString`) for expected errors such
  as a damaged file or a missing entry; these are now
  `XboxInternals::Error`, a `std::runtime_error` exported from the library so
  it can be caught across it. Handlers keep telling an expected error
  (`XboxInternals::Error`, shown as is) from an unexpected one (any other
  `std::exception`). `ProfileOpenError` derives from it and carries its
  title, the ISO and extraction cancel signals derive from
  `std::exception`, and `Utils::Utf8ToPath` and `PathToUtf8` throw it too.
  Every catch takes a const reference: catching `std::exception` by value
  sliced it, and on libstdc++ the copy's `what()` lost the message. The
  `exception_types` test (`tools/check_exception_types.py`) fails on any
  other throw or catch.
- USB flash drive detection lists the drives' `Xbox360` folders as
  `std::filesystem::path` on every platform instead of `std::wstring` on
  Windows and `std::string` elsewhere, and finds their `Data0000`... files
  with one `std::filesystem` loop instead of `FindFirstFileW` and `opendir`
  copies. The file name match is now case-insensitive on Linux and macOS as
  well (FAT names are), and Windows only probes the drive letters A–Z.
- On Linux VelocityNext has `$ORIGIN` in its build-tree RPATH, so the release
  tarball finds `libXboxInternals.so` next to the executable instead of only
  in the build machine's XboxInternals directory.
- Stricter warnings, and the project builds without any: MSVC at `/W4`
  (C4251 off, see the comment in `CMakeLists.txt`), GCC and Clang with
  `-Wsuggest-override` and `-Wconversion`. Every implicit narrowing was
  looked at: where a size or offset read from a file or given by the caller
  can exceed the target type it now goes through `XboxInternals::Narrow<T>`
  (`Narrow.h`), which throws `XboxInternals::Error` instead of truncating;
  where the range is known the `static_cast` says why. The fixes this turned
  up are listed under FATX, STFS, GPD and Account below.
- Code cleanup: `#define` constants are `constexpr` (`FAT_*`, `FATX_*`,
  `XEX_*`, `ISO_*`, XUIZ), and the `DOWN_TO_NEAREST_SECTOR`/`UP_TO_...`
  macros are `DownToNearestSector`/`UpToNearestSector`; C headers
  (`<string.h>`, `<time.h>`, ...) are their `<cstring>`/`<ctime>` forms or
  gone where unused; `NULL` is `nullptr`; every override says `override`.
  `SvodMultiFileIO.h` had the same include guard as `MultiFileIO.h`, so the
  second of the two included was skipped.
- `FileIO` reports errors with `std::generic_category().message` and
  `TimetToMSTime` uses `localtime_s`/`localtime_r`; `strerror` and
  `localtime` return buffers shared between threads.
- `MultiFileIO::ReadBytes` past the end of the last file looped forever; it
  throws now, like `WriteBytes`. `BaseIO::Write(std::string, forceLen)` with a
  string longer than its field wrote past the field into the next one; it
  throws now. SVOD and multi-file parts of 4 GB or more throw instead of
  having their length cut to 32 bits.
- XEX zero-compression block sizes are added up in 64 bits; block sizes from
  a damaged file could wrap the 32-bit sum and map reads to the wrong block.
- GCC and Clang also build with `-Wold-style-cast`. The 185 C-style casts
  are `static_cast`/`reinterpret_cast`, named enumerators or no cast at all;
  reading a `u32` through a cast byte pointer (STFS hash table footers, the GPD
  PNG check) is `std::memcpy`/`std::memcmp`, since the cast broke strict
  aliasing. `UINT32_MAX`, `INT_MAX` and `SIZE_MAX` are `std::numeric_limits`.
- Points in time are `std::chrono` values. `XboxInternals/FileTime.h` has
  `FileTimePoint` (a `sys_time` in 100 ns FILETIME ticks) and lossless
  conversions to and from the on-disk `FileTime`; it replaces `time_t` in
  `XContentHeader::lastModified`, the GPD sync and setting timestamps,
  `Ytgr::dateAddedToServer` and the GPD unlock and last-played times, and
  replaces `FILETIMEtoTimeT`, `FILETIMEtoMilliseconds` and
  `TimeTtoFILETIME`. Times before 1970 or after 2106 no longer wrap, and the
  sub-second part is kept to the tick instead of being cut to seconds (and
  milliseconds for unlock times). "No time" (FILETIME 0) is an empty
  `std::optional` for unlock and last-played times instead of 1970.
  `TimetToMSTime` is `LocalTimeToMSTime` (a `local_seconds`) and
  `CurrentMSTime`; `localtime_s`/`localtime_r` remains only in the latter,
  since libstdc++ before GCC 14 has no `current_zone`.
- Every header uses `#pragma once`; 141 still had `#ifndef` include guards.
  `StfsConstants.h` guarded itself with the macro `StfsConstants`, which
  would have silently removed that word from any code after the include.
  `BaseIO.cpp`, `SvodMultiFileIO.cpp` and `XContentHeader.cpp` no longer
  have `using namespace std;`, and the unused `QListTile` typedef in the
  gamer picture pack dialog is gone.
- The XboxInternals enums are `enum class`, with a fixed underlying type where
  the value is read from or written to a file, so their enumerators no longer
  leak into the global namespace (a bare `Image`, `Title`, `Other` or
  `Unknown` meant whichever header was included last). Enumerators drop the
  prefix that repeated the enum's name (`XexRegion::Japan`,
  `XexModuleFlag::Title`, `FatxDirentAttributes::Directory`,
  `ESRBRating::E10Plus`, `EntryType::Unknown`, `Gamerzone::None`), and the
  misspelt `GdfxDirentAttributesutes` is `GdfxDirentAttributes`. `SettingIDs`
  is a namespace of `constexpr u64` ids instead of an enum, since the ids are
  compared with `XdbfEntry::id`.
- `XboxInternals/Flags.h` gives flag enums that opt in through
  `EnableFlags<E>` the bitwise operators and `XboxInternals::HasFlag`. Fields
  that hold such bits have the enum's type (XEX module, image, region and
  media flags, STFS package, XContent and file entry flags, FATX and GDFX
  attributes, achievement, avatar award and title flags), and literal bit
  values in their place are named, such as `AchievementFlags::UnlockedMarker`
  (`0x100000`). `EnumTraits.h` adds `ToUnderlying`, `RawInRange` and
  `RawOneOf`, which check a raw value read from a file against an enum without
  converting the enumerators to `u64`.
- Everything XboxInternals declares is in `namespace XboxInternals`
  (`XboxInternals::StfsPackage`, `XboxInternals::Hex`, `XboxInternals::Utils`);
  only the fixed-width aliases in `Types.h` (`u8` … `u64`) stay global. The
  existing `Iso`, `Asf`, `SvodLayout` and `Disc` namespaces are nested in it as
  before. Velocity's headers qualify the names, its sources and the tests have
  `using namespace XboxInternals;`, and plugins must be rebuilt against the new
  interface headers. The device list connected its signal by string
  (`SIGNAL(newDevicesDetected(QList<FatxDrive*>))`), which would have stopped
  matching at run time; it connects through member pointers now.
- Velocity's own enums are `enum class` too (`BoxArtSize`, `CleanOperation`,
  `VelocityDropAction`, `TypedPath::Kind`); `Dust`, `Sweep` and `Purify` were
  global names, and `TypedPath::Location` hid the `Location` struct inside
  `TypedPath`. The ISO dialog's item data roles are `constexpr int` roles in
  `isodialog.cpp` instead of an enum added to `Qt::UserRole` at every use.
- Plugins can be checked for updates again, without the retired central
  `plugin.php` endpoint. A plugin opts in with an `updateManifest` HTTPS URL in
  the JSON of its `Q_PLUGIN_METADATA`; the manifest is
  `{"version": "1.2.0", "download": "https://..."}`. Velocity reads the URL
  through `QPluginLoader::metaData()`, fetches each manifest once per session
  the first time the plugin runs, refuses redirects to less safe schemes,
  ignores manifests over 64 KiB, and only ever opens an HTTPS download page.
  Dotted versions compare numerically (`1.10` is newer than `1.9`). The
  checks live in `core/plugins/PluginUpdates` and are covered by
  `tests/velocity/plugin_updates_test.cpp`; the plugin interfaces are
  unchanged.
- `BaseIO::WriteInt24` throws for a value above `0xFFFFFF`; it dropped the
  top byte.
- The tests turn paths into strings with `Utils::PathToUtf8` instead of
  `path::string()`, which converts through the ANSI code page on Windows. An
  STFS test named its file `"d68\inside.bin"`; `\i` is no escape, so the file
  was `d68inside.bin` in the root folder and the folder case went untested.
- Velocity owns what it allocates. The progress dialogs take typed jobs
  (`ProgressJob`, `SingleJob`) instead of an operation enum and `void*`
  arguments, and the single progress dialogs (rebuild, inject, backup,
  restore, copy) no longer leak. A plugin's `Arguments` leaked on every
  successful run; `PluginFinished` threw out of a Qt slot and, called a second
  time, dereferenced the package it had already handed back. Dialogs that take
  over a package, asset or executable get it as `std::unique_ptr`.
- The libFuzzer targets cover the file parsers (XContent header, STFS, disc
  image, FATX, GPD, avatar assets) and the STFS and FATX write paths, in
  `tests/fuzz/` and in the Sanitizers workflow. The write fuzzers apply random
  operations to a fresh package or drive, reopen it and compare it with a model
  of what it must hold; they found the FATX and STFS removal and replacement
  bugs listed below. With `BUILD_FUZZERS`, a `FileIO` path starting with `mem:`
  names a buffer in memory (`XBOXINTERNALS_FUZZ_MEMFILES`), which makes the
  path-based parsers about twenty times faster to fuzz. The define is only set
  for fuzz builds; other builds are unchanged (see `BUILD.md`). The workflow
  generates starting inputs for the parsers (`fuzz_seedgen`, which also writes
  STFS packages with a folder, files of several sizes and a second level of
  hash tables, `make_test_pkg.py`, `make_test_iso.py`) instead of fuzzing from
  nothing: in 20 seconds the STFS target reaches about five times as much code,
  the FATX and disc image targets ten times as much or more.

### 🗜️ Archive viewer

- The ZIP viewer is now the Archive viewer and opens 7z, RAR and tar archives
  (plain or compressed with gzip, bzip2 or xz) as well as ZIP, both from the
  package viewer and from the device viewer. Files are recognised by their 7z
  and RAR signatures too.
- The listing shows each entry's modification time instead of its compressed
  size (7z and RAR do not record that per file); sizes an archive does not
  record up front show as "?". The info line names the archive format.
- Encrypted entries are skipped on extraction and counted in the summary.
- The 16 GiB extraction limit counts the bytes actually decompressed rather
  than the sizes the archive claims, and applies to Extract Selected too.
- The temporary copy the package viewer writes for an archive is deleted when
  the viewer closes.

### 👤 Profile creator

- New offline profile IDs are `0xE000` followed by 48 bits from
  `QRandomGenerator::system()`. They were built from time-seeded `rand()`
  calls, which gave at most 30 random bits (the second value was added instead
  of shifted, and `RAND_MAX` is `0x7FFF` on Windows) and the same ID for two
  profiles created within the same second.
- `Account::SetGamertag` and saving an account reject gamertags of more than
  15 characters. The account's gamertag field holds 15 and a terminator; with
  a longer one the padding length wrapped around and saving read far past a
  32-byte buffer.

### 🗃️ GPD

- Settings are read again. Since v0.3.2 every setting in a GPD (gamerscore,
  name, motto, bio, region, ...) was read with an unknown type and without its
  value, so the profile editor showed them empty and saved none of the edits.
  `SettingEntryType` had gained its `Unknown` sentinel as the first
  enumerator, which moved every type off the byte stored in the file.
- Entry lengths for achievements, avatar awards, titles and string settings
  count UTF-16 code units (`XdbfHelpers::EntryLength`/`StringBytes`). They
  counted `wchar_t`s, which on Linux are UTF-32, while the writer stores a
  character above U+FFFF (an emoji, say) as a surrogate pair, so such an entry
  was sized two bytes short per character. Lengths that do not fit 32 bits
  throw.
- `XdbfHelpers::CompareEntries` compared one entry's ID with the other's
  type. A thumbnail shorter than four bytes was read past its end by the PNG
  check of `GameGpd::CreateAchievement`; it is rejected now.
- Changing an entry that was the last one waiting for sync queued it a
  second time, and the longer sync list was written over the old one's place
  without moving it, so its last 16 bytes landed on whatever followed it in
  the file. Creating an achievement does exactly that, since it writes the new
  entry right after queueing it. Every entry is queued once now, and deleting
  one removes all of its syncs, also the duplicates older versions wrote.
  Covered by `GpdSync.AnEntryIsQueuedOnce`.
- The dashboard GPD writes FILETIME 0 for a game never played. It skipped
  the field instead, leaving whatever the entry held there before.
- Image entries, context settings and binary settings that extend past the
  end of the file throw before their data is allocated. A corrupt length
  allocated up to 4 GiB first. The check moved into the XDBF reader, which
  now covers every entry, the sync lists' too, in 64 bits (a start address
  near 4 GiB wrapped around). Covered by `Xdbf.EntriesLieInTheFile`.

### 🏅 Profile editor

- The achievement and avatar award tabs run on presenters in
  `velocity_core`; the counter arithmetic is tested against real GPD files.
- Opening, the front page, "Extract Gpd" and saving run on a presenter too;
  tests open, change and save real profile packages with an encrypted
  Account and a PEC.
- Profiles without avatar awards (no PEC) are saved on close again. Whether
  they were saved depended on an uninitialised flag.
- A bio longer than 499 characters keeps the editor open with a warning;
  closing used to discard every change.
- Turning Xbox LIVE off no longer sets the service provider back to
  production when saving, and a region the editor doesn't list is kept
  instead of becoming Albania.
- Opening a retail profile no longer clears its console type flags; only
  choosing a console type does.
- Temporary copies go to one directory per open profile, which is removed
  when the editor closes or the profile fails to open.
- Switching an achievement between "Unlocked Online" and "Unlocked Offline"
  now adjusts the game's online count in both directions.
- "Unlock All" and "Unlock Everything" add the newly unlocked achievements to
  the gamercard's achievement count, not only to its gamerscore. "Unlock
  Everything" shows the gamercard's gamerscore afterwards instead of the sum
  of every game's total.
- "Create Achievement" opens the game GPD for writing first (it wrote to a
  closed file), and a failed creation leaves the list and the game's totals
  unchanged.
- A failed write no longer leaves a game GPD open or the counters half
  updated, and counters that are already inconsistent stop at zero instead of
  wrapping around.
- The "x out of y unlocked" lines follow every state change, locking
  included, and "Unlock All" updates the state box of the open achievement
  or award.
- A downloaded award image is stored under the title and image ID it was
  requested for, and a late download no longer replaces the image of the
  award now on screen.
- The gamer picture pack dialog kept every search's title list alive until
  it closed, and decoded HTML entities in title names by writing through a
  cast into a list that may share its strings with the search result; the
  title ID finder did the same. Both work on a copy now.
- Unlock times are edited to the millisecond without dropping the finer part
  of a time that is only shown, and a game without a last-played time
  (FILETIME 0) shows N/A on both tabs instead of a date in 1970.
- Creating a profile from the downloaded assets reports a failed injection of
  the avatar asset files; an empty `catch` swallowed it and the profile was
  saved without them. A package that was left half written is deleted. The
  thumbnails were never saved either: the metadata was written before they
  were set, and the rehash only rewrites the volume descriptor and the header
  hash.

### ⌨️ xbstore-cli

- Arguments are parsed with CLI11 and the JSON output is written with
  nlohmann-json (both from vcpkg). The JSON keys, their order and the exit codes
  are unchanged; `--help` now works for every command, `--prefix-len` rejects
  values that are not numbers, and options a command does not take (such as
  `--json` on `extract`) are reported instead of ignored.
- On Windows the arguments are read as UTF-8, so image and output paths with
  characters outside the ANSI code page work.
- A missing or unreadable image is reported with exit code 1 again; it
  aborted the tool. `IsoImage::open(path)` created its `FileIO` outside its
  `try`, so the exception for a file it could not open escaped instead of
  `open` returning `false`; the disc extraction wizard and the ISO dialog call
  it the same way. Any other error a command does not handle is reported with
  exit code 1 instead of aborting.
- The extraction plan rejects paths that are not UTF-8, like unsafe paths, and
  the extraction skips them. XboxInternals extracts only UTF-8 paths, so a
  Latin-1 name stopped `extract` halfway with part of the files written. The
  check (`DiscExtract::isValidUtf8`) is strict: no overlong forms, surrogates
  or code points above U+10FFFF. `tests/verify_cli.py` checks both, and
  passes again.

### 📀 Disc images

- `IsoImage::GetFileEntry` throws for a name that a folder does not have. It
  kept the folder itself as the match and looked for the name again, forever,
  which hung the app. Covered by `Robustness.IsoLookupOfAMissingFile`.
- The disc image dialog keeps each entry's path as the raw bytes of the image
  instead of decoding it as UTF-8 and encoding it again, so opening and
  extracting entries with non-UTF-8 names (and the selection of a folder's
  contents) finds them. `GetFileEntry` throws for a missing entry; the dialog
  checked for `nullptr`, so the exception left the slot and went through the Qt
  event loop. It shows a warning now.

### 💿 SVOD / GOD

- Enhanced packages are detected by flag bit `0x40` again (the kernel rejects
  bits 0..5 and treats `0x80` as down-level-only), `dataBlockOffset` is a
  single byte unless the package is enhanced, and the one-block shift is
  applied before the data-block index is split into parts. A package whose
  skipped prefix covers the GDF volume descriptor now uses the kernel's alias
  (volume block 16 -> data block 0); previously the whole enhanced mapping
  drifted by one block at every 204-block group and part boundary.
- The GDF volume descriptor is located from `dataBlockOffset` and the enhanced
  flag instead of being hardcoded at `0x12000`/`0x2000`, and `SvodIO` sizes its
  contiguous reads from the level-0 hash-block stride rather than a per-part
  data-start constant.
- The volume descriptor dialog read the data block count from the root hash
  row, and a root hash that was not 40 hex digits threw out of the dialog. The
  descriptor fields are checked against their width (`u8`, 24 bit) instead of
  being cut, and the "KeyVault is from another console" question defaults to
  No.

### 📦 STFS

- Package name lookup now mirrors the kernel: `StfsLookupElementNameInDirectory`
  uses `IoIsNameInExpression`, so matching is case-insensitive and accepts
  `*`/`?`. Internal lookups (`GetFileEntry`, `FileExists`, directory listing)
  use the new `StfsPackage::MatchesFileName`.
- Added the kernel's block geometry inverse,
  `StfsPackage::ComputeNumberOfDataBlocks` (and
  `ComputeAllocatedBlocksForSize`), matching `StfsComputeNumberOfDataBlocks`
  for male volumes; the kernel skips this conversion for female volumes.
- Installer data (title update, system update and progress cache headers) is
  saved again. `WriteMetaData` wrote it straight after the title thumbnail
  instead of at `0x971A`, where it is read, so a package's installer type and
  versions were lost on every save.
- Packages with 64 or more folders are written correctly. Writing the file
  table moved to the next block one folder early (`(i + 1) % 0x40`), so from
  the 64th folder on every entry sat one slot off, the last slot of the first
  block kept stale data and the second block overflowed into the block after
  it. Covered by `Stfs.FileTableSpanningBlocks`.
- A file or folder name of more than 255 characters slipped past the 40
  character limit: its length was cut to one byte before the check.
- Injecting a file of 4 GB or more throws; its size was stored modulo 4 GB.
  Too many folders for the 16-bit path indicators, or too many entries for
  the 16-bit table block count, throw instead of wrapping.
- The block cache marked itself empty with `(Level)-1`, a value outside the
  enum; an empty cache is marked by block number `0xFFFFFFFF` alone now.
- A package whose file table's block chain comes back to a block is refused.
  The chain was followed for the stored block count, up to 0xFFFF blocks, so
  a 54 KB file listed the same 64 entries over 40,000 times. Sorting the entries
  into their folders is linear now; it scanned the whole table once per
  folder. Covered by `Stfs.FileTableChainLoop`.
- Folders nest at most 128 deep. Copying, walking and searching the listing
  recurses once per level, so a long chain of nested folders overflowed the
  stack. A deeper package is refused, and a folder or file is not created
  deeper than a package may be read back (`Stfs.FolderNestingLimit`). A folder
  at index 0xFFFF, which is the root's index, no longer gets the root's entries
  as its own.
- Thumbnail sizes are checked against the header's fixed 0x4000-byte fields.
  A larger size read from a package was allocated as it was, up to 4 GiB, and
  read into the next field. On saving, a size beyond the image read past it
  and a larger image overwrote the title thumbnail or the installer data;
  `WriteMetaData` throws before writing anything now. Covered by
  `Stfs.ThumbnailSizes`.
- Removing the last file of a package left its entry in the file table, and
  the file was back after the next open: an empty listing wrote nothing.
  Found by a fuzzer that applies random writes and compares the reopened
  package with a model. Covered by `Stfs.RemovingTheLastFile`.

### 🕒 FATX

- Written file timestamps match the console codec again. The FAT date/time
  encoder used `tm_year - 4` and masked the year with `0xEF`, so years whose
  `(year - 1980)` has bit 4 set (1996, 2028, 2030, ...) were stored and read
  back 16 years later; it also wrote plain seconds where the kernel stores
  two-second units. The encoder/decoder now match `FatxFatTimestampToTime` /
  `FatxTimeToFatTimestamp` (and the identical STFS pair), verified against the
  16547 kernel and covered by a 1980..2050 round-trip test in
  `tests/xbi/fatx_test.cpp`.
- Entry names of more than 255 characters slipped past the 42 character
  limit: `WriteEntryToDisk` cut the length to one byte before checking it, so
  a 258-character name was written as a two-character one. New entries had no
  length check at all.
- Freeing clusters keeps the partition's free list sorted. Its hand-written
  binary search could stop on a smaller cluster and insert before it, and
  later allocations treat the list as sorted. Freeing a cluster that is
  already free is caught for the whole range, not only its first cluster.
- Injecting a file and restoring a drive backup take UTF-8 paths on Windows.
  `InjectFile` sized the file through the ANSI `GetFileAttributesExA`, and
  `RestoreFromBackup` widened the UTF-8 bytes one by one, so non-ASCII paths
  failed or opened the wrong file. `InjectFile` and `ReplaceFile` throw for
  files of 4 GB or more; `ReplaceFile` stored their size modulo 4 GB.
- A partition too small for its header and cluster map, or with more
  clusters than 32-bit cluster numbers allow, throws when the drive is
  opened; the cluster count underflowed or was cut to 32 bits.
- Loading a drive's content no longer dereferences a package whose header
  could not be read before checking for it.
- Growing a file allocated the wrong number of clusters:
  `FatxIO::AllocateMemory` added the unused tail of the last cluster where it
  had to subtract it, so a file could get a cluster too many or one too few.
  The new size was computed in 32 bits; growing past 4 GiB throws now.
  Covered by `FatxClusters.GrowingAFileAllocatesWhatTheNewSizeNeeds` and
  `FatxClusters.RejectsGrowingPast4GiB`.
- Replacing a file with an empty one empties it. `FatxIO::ReplaceFile`
  returned early for an empty source and left the old content and clusters in
  place.
- Clusters that a smaller replacement no longer needs go back into the
  partition's free list. They were only marked free on disk, so until the
  drive was opened again they could not be used and the free space shown was
  too small. Covered by `FatxClusters.ReplacingWithAnEmptyFileEmptiesIt` and
  `FatxClusters.ShrinkingAFileReturnsItsClusters`.
- `SecurityInfo::validSignature` is gone. It was always `false`: the security
  sector's RSA signature is read but not verified, because no public source
  describes the key, the signed range or the padding (FATXplorer does not
  verify it either). The signature bytes are still in
  `SecurityInfo::rsaSignature`. `SecurityInfo` documents what is known about
  the console's check: the serial, firmware and model strings are compared
  with the drive's ATA IDENTIFY data, and `msLogoHash` is said to be the SHA-1
  of the logo; neither is checked.
- The logo size in a hard drive's security sector is checked: the logo has to
  end before the system cache partition. A corrupt size was allocated as it
  was, up to 4 GiB. Such a drive still opens, with an empty logo, and
  extracting or replacing its security blob throws.
- Removing an empty file no longer crashes: the insertion sort that orders a
  file's clusters dereferenced the first element of the empty list. It is
  `std::sort` now, and `XeCrypt::InsertionSort` accepts an empty range.
  Covered by `FatxImage.RemovesAnEmptyFile`.
- Creating a file over a deleted entry of the same name reused its slot but
  also appended the entry to the cached list, which was then one slot longer
  than the directory. The next new entry was written one slot too far, behind
  the end marker, so it vanished on the next open and its clusters were lost.
  Covered by `FatxImage.ReusedSlotKeepsLaterEntries`.
- Replacing a file with a smaller one frees the clusters at its end, but the
  last cluster that stays still pointed to them in the cluster map. Reading
  the chain back ran into free clusters, and removing the file failed with
  "cluster already free" (or, once another file had taken them, took them
  along). The chain is ended before the rest is freed. Covered by
  `FatxImage.ShrinkingReplaceEndsTheChain`.
- Drives that older versions left in that state are handled. A file whose
  chain runs past the clusters its size needs, or ends in a free cluster, is
  marked `FatxFileEntry::chainDamaged`, and its chain is read as only the
  clusters its size needs: the file still reads and extracts, and removing it
  releases only its own clusters, never the one past the end (free, or another
  file's). Writing the chain (replacing the file, growing it into a new cluster)
  throws `FatxDamagedChainError` before anything is written, until
  `FatxDrive::RepairClusterChain` has cut the chain at the file's size. The
  repair changes the drive, so the device viewer asks first: it says what is
  wrong and what the repair does, and repairs only if the user agrees. It asks
  when a file is opened from the drive and when a file is replaced while
  copying; declining skips that file or leaves it readable. Covered by
  `FatxImage.ADamagedChainStillReads`, `ADamagedChainIsNotWrittenWithoutARepair`,
  `RepairingADamagedChain` and `RemovingADamagedFileLeavesAnotherFilesClusters`.

### 🧩 XEX

- `XexLzxDecoder` keeps its state behind a pointer: the bit reader and the
  Huffman decoder moved out of the installed header into
  `src/Xex/LzxBitReader.*` and `src/Xex/LzxHuffman.*`, and the decoder is
  move-only. Both parts have their own unit tests now
  (`tests/xbi/lzx_internal_test.cpp`); the decoding itself is unchanged.
- Type 1 (raw/zero-based) extraction now zero-pads the block runs to
  `imageSize`, matching `XexpLoadRawImage`. A title image whose runs stop short
  (`Default.xex`: 32 KiB) no longer produces a truncated file; verified on the
  two type 1 samples (29.5 MB encrypted, 71.4 MB plain).
- LZX stored blocks (type 3) work again: the stored path never advanced the
  output counter, so a stored block looped and then failed with "zero block
  length". No corpus image uses stored blocks; `tests/xbi/xex_test.cpp` now builds one.
- `Xex::IsHeaderHashValid()` verifies the header digest the way
  `XexpVerifyXexHeaders` does, over all 24 corpus modules. It is independent of
  the image key, so it also validates headers whose data cannot be decrypted.
- The LZX decoder takes the window size from the XEX base-file descriptor
  instead of assuming 32 KiB. Retail 17559 `xam.xex` and `dash.xex` use a 1 MiB
  window and 42 position slots (instead of 30); they now decompress to valid
  PE32 images, verified byte-for-byte against an independent decoder.

### 🧍 Avatar assets

- Creating an avatar award package no longer fails at the final rehash. The
  creation, theme, gamer-picture and profile wizards now use the new
  `StfsPackage::RebuildHashes()`, which is also allowed for the LIVE/PIRS
  packages we create ourselves; `Rehash()` keeps refusing retail LIVE/PIRS
  content so its signature is never silently invalidated.
- The package skeleton version now reports "both" when both asset versions are
  injected, instead of always "Natal". The per-asset value inside the STRB is
  unchanged and remains the value the SDK and the console validate.
- Block lengths in an STRB file are checked before they are narrowed to
  `int`, and the next block's address is computed in 64 bits. A huge length
  could wrap the 32-bit address back into the file and send the reader over
  the same blocks again.
- An animation whose frame rate is 0 (or rounds to 0) has a duration of 0
  instead of infinity or NaN. Only the frame count and rate of the animation
  block are read; the keyframes after them stay unparsed, since their layout
  is not publicly described.
- A color table with more entries than the file can hold, and a block that
  extends past the end of the file, throw before their memory is allocated.
  A corrupt count asked for up to 96 GiB. Covered by
  `Robustness.AvatarColorTableCount`.

### 🔑 KeyVault

- Keyvault handling for CON resigning now accepts the `0x3FF0` form (the
  `0x4000` keyvault with its leading 0x10-byte digest stripped, so every field
  moves 0x10 bytes earlier) via `XContentHeader::KeyvaultOffsetShift`, and no
  longer accepts `0x4010`, which had no defined layout. The resign path now
  also rejects a keyvault whose private key does not match its certificate
  (`n`, exponent `0x10001`) or where `n != p*q`, instead of writing an invalid
  signature. The keyvault pickers in `qthelpers.cpp` and `svoddialog.cpp` use
  the same rule.
- A failed resign no longer damages the package. The certificate, header hash
  and signature are built in memory and only written once signing succeeds; a
  wrong or unusable keyvault now throws with the file untouched. Previously the
  failed resign left the rejected keyvault's empty certificate in memory, the
  next rehash wrote it to disk, and the package could no longer be opened
  (`STFS: Invalid console type`).
- Cancelling the keyvault picker in the Package Viewer reports
  "No KeyVault ... the package was not resigned" instead of announcing a
  successful rehash.

### 🎬 Video playback

- Videos on the FATX drive now stream straight from the device instead of
  being copied to a temporary file, so playback starts immediately and no
  "Copying video…" progress appears for helper-backed drives. The reader walks
  the file's contiguous FATX extents and issues offset reads through the
  helper's existing handle, so it never touches the drive's shared IO position
  and needs no locking. Drives opened directly (root or `disk` group) and
  ISO/package videos still use the copy path for now.
- The player has a mute button (`M`, persisted) and an audio-track selector,
  shown when a file carries more than one track. Bink FMVs commonly store a
  music mix plus several localized dialogue tracks and carry no language
  metadata, so tracks are labelled "Track 1…N"; switching tracks takes effect
  after the media is loaded.
- Bink video (`.bik`) is now routed to the player from the device viewer,
  PackageViewer and the ISO browser, and Bink files are also recognised by
  their `BIK`/revision magic so a renamed file still detects. The extension
  list now has a single source (`VideoPlayback::IsVideoExtension`) shared with
  `GetFileIcon`. `.xmv` stays force-only through Open As until a real sample is
  verified: FFmpeg demuxes it, but some audio tracks may not decode.
- Optional video playback through Qt Multimedia (`VELOCITY_VIDEO` = `AUTO`,
  `ON` or `OFF`; release presets use `ON`). A player window provides
  play/pause, stop, seeking, volume (persisted) and fullscreen, and reports
  decoder failures inline.
- Disc clips such as `ESRB_720.wmv` can be played from the ISO browser through
  a new Play action or by opening the file; video files on FATX drives are
  detected by ASF/EBML magic or by extension and opened from the device viewer
  (Open or Open As → Video). Each open extracts into its own temporary
  directory, which the player removes after releasing the file.
- DRM-protected ASF (Windows Media DRM / PlayReady) is detected in the backend
  by the new `XboxInternals::Asf` probe before anything is extracted, instead of
  failing with an opaque codec error. Files larger than 2 GiB or without
  enough temp space are refused up front, and the copy can be cancelled.
- CI installs the `qtmultimedia` module and verifies the multimedia backend is
  present in the Windows and macOS packages; `NOTICE` documents the FFmpeg
  runtime, and `BUILD.md` documents the option and the Linux runtime
  requirement.

### 📂 Opening files

- The device viewer, the package viewer, the disc image viewer and files
  dropped on the main window open files through one `ContentOpener`, and
  every file list takes the type from `Content::Detect` (`velocity_core`,
  tested). There were four copies of the type switch, each with its own
  extension lists, size checks and video code. What this changes:
  - The disc image viewer opens every type the other viewers open (GPDs,
    avatar assets and textures, XUIZ, archives, disc images inside the image);
    before, it only opened packages and XEX files by magic and everything
    else by its own extension list. Editing a GPD there says that the changes
    were discarded, since the image is read-only. Nothing opens while an
    extraction is running, which only videos checked before: the extraction
    reads the image on another thread.
  - The package viewer also opens XUIZ files, avatar textures (YTGR) and disc
    images, and its text viewer detects the encoding like the device
    viewer's (Shift-JIS, GBK, Big5, EUC-KR), instead of reading only UTF-8 or
    Latin-1.
  - Dropped files also open as XEX1, XUIZ, image, text, XML, archive and
    video.
  - JPEG and GIF files are recognised by their magic, BMP and GIF files by
    their extension. `.tga` and `.dds` files are no longer offered to the
    image viewer, which can't read them; "Extract" still saves them.
  - On a device, image, text, XML, avatar and archive viewers no longer
    block the device viewer: they work on a copy. A video streamed through
    the device helper is no longer refused for being larger than 2 GiB or
    for the free space in the temporary directory, which only matter for a
    copy.
  - Temporary copies keep the file's name in a `velocity-open-*` directory
    of their own and are removed when the viewer closes, and copying shows a
    progress dialog that can be cancelled when it takes a while. The disc
    image viewer's previews no longer collect in `velocity_iso_preview`.
  - A file that can't be opened shows one "Problem Opening" message with its
    name, in every viewer.
- Extracting a file of 4 GiB or more from a disc image copies it in 1 MiB
  pieces; it was read in one 32-bit call and cut to its size modulo 4 GiB.

### 📦 Package Viewer

- The header, the file tree, rehash and resign, remove and rename run in
  `PackagePresenter` (`velocity_core`, see `docs/MVP.md`), tested against real
  STFS packages. The tree keeps what was expanded and selected when it is
  reloaded. Fixed on the way:
  - A profile's GPDs are offered in "Open In" again. Their names were
    compared with `".Gpd"` appended to an upper-case name, which never
    matched.
  - The game adder no longer adds the whole file list a second (and third)
    time when it finishes.
  - Cancelling the folder dialog of "Extract All" no longer extracts into the
    root of the drive.
  - "Extract All" no longer extracts files that were removed or renamed in
    the meantime; the listing it used was only read when the viewer opened.
  - "Extract Selected" also takes folders, with their files in folders named
    after them.
  - Opening an image, text, XML, archive or avatar asset (STRB) that can't be
    read shows an error instead of letting the exception end the app, and
    the temporary copy is removed in every case.
  - "Replace File" no longer reports success after it failed, and the row
    shows the new size afterwards.
  - Text and XML files without a byte order mark are only read as Latin-1
    when they aren't valid UTF-8, not whenever they contain U+FFFD.
  - LIVE and PIRS packages can be rehashed again, for consoles that don't
    check signatures (RGH, JTAG) but still check the hash chain of an edited
    package. The viewer asks first, because the rehash invalidates
    Microsoft's signature, and uses `RebuildHashes`; `StfsPackage::Rehash`
    keeps refusing them, so no other caller loses the signature by accident.
    Since that refusal the button only showed an error.
  - The magic is shown as "CON" instead of "CON " and the profile and device
    IDs only take hex digits ("0x" was read as a zero byte).
- The metadata dialog's fields are read, checked and written by
  `MetadataPresenter` (`MetadataForm`), and nothing is changed unless every
  field is valid. Fixed on the way:
  - "Last Modified" of a progress cache is saved as chosen; it always stored
    the current time.
  - An avatar item's subcategory or skeleton version and a resume state that
    the lists don't know show as "Unknown (0x...)" and are kept on saving.
    They were shown as another entry and written back as that.
  - A video's series and season IDs have to be 32 hex digits. Any length was
    accepted, and the hex parser's exception then ended the app.
  - Numbers are checked against the size of their field (a platform of 300
    was stored as 44) and hex numbers take up to 8 digits.
  - The dialog stays open when writing fails, and the GUID's message asks for
    32 digits instead of 16.
- A video's Season ID is saved. `WriteMetaData` read it back from the file
  where it should have written it, so a changed Season ID was lost and the
  old one was shown again.
- The thumbnail and title thumbnail sizes can be set from 0 to the size of
  the image, not to any number. A larger size made saving read past the image
  into the header's next field.
- The creation wizard takes only a 64x64 thumbnail. It refused an image only
  when neither side was 64 pixels.
- The overall progress of an extraction counts every file once. The worker
  thread reset the dialog's previous progress at the start of each file while
  updates for the file before were still queued for the GUI thread, which then
  counted them again; the GUI thread keeps that value by itself now.

### 🎮 Game Adder

- The listing, the queue, the downloads and adding the games run in
  `GameAdderPresenter` and `GameAdderSession` (`velocity_core`), tested against
  real profile packages; the dialog keeps the networking. Fixed on the way:
  - Every downloaded game was counted twice, so with two or more games the
    profile was written and resigned when half of them had arrived, and the
    rest were left out.
  - The dialog read an uninitialised `ok` flag, so it could open although the
    dashboard GPD couldn't be read, and a missing network information backend
    (`QNetworkInformation::instance()` is null) ended the app. Only a network
    that is known to be down stops the dialog now.
  - A title listed twice is offered once, entries without a title ID are
    left out, and the search and the avatar award filter work together.
  - The "Remove from Queue" button puts the games back into the list, as the
    context menu does; it dropped them.
  - A game's tile isn't added a second time when its GPD has one already.
  - A listing that times out shows one message instead of two.
  - Choosing a file that isn't a package for the Game Adder in the main window
    shows an error instead of ending the app.
- The certificate dialog read its first cell with `itemAt(0, 0)`, a lookup
  by pixel position, instead of `item(0, 0)`. Certificate, licensing,
  transfer-flag and STFS volume descriptor fields that do not fit their field
  are rejected with a message; they were cut to the field's width. The
  "unlock licensing" question defaults to No.

### 🗂️ Device Viewer

- The used/free space chart of the device viewer and the partition dialog is a
  small `StorageChart` widget instead of the bundled NightCharts library (2010,
  LGPL). It draws a ring in palette colours at the widget's real size, so it
  follows dark mode and stays sharp at high display scaling; the partition
  dialog's chart grows with the window and its legend shows size and share.
- Typing an invalid path into the device viewer's path box no longer crashes
  the app. A host path, a path without the `Drive:\` prefix, an unknown
  partition or a file path is rejected with a message, and the box is restored
  to the folder it last showed. Paths are normalised for `/` separators and for
  the partition name's case, `Drive:\` returns to the partition list, and Enter
  is ignored while a folder is still loading. `LoadFolderTree` now also catches
  `std::exception`, so a failure in its expand handler cannot escape the event
  loop either.
- Ctrl+clicking a column header in the file list now toggles Friendly Folder
  Names again. The event filter was installed on the header widget, but Qt
  delivers header mouse events through its viewport, so the shortcut never
  fired. Press, double-click and release are filtered together so the header
  never keeps a pressed section or a half-finished section drag.
- Every format the app can render can now be opened from the file list:
  STFS packages (including PEC awards), SVOD/GOD, XEX, XUIZ, XDBF/GPD, STRB,
  YTGR, images, ZIP, text, XML and ISO. The context menu offers Open (the
  default action) for any detected type and an Open As submenu that forces a
  viewer, so a misdetected file can still be opened as text or an image.
- ISO images are read in place through `FatxIO` instead of being copied to a
  temporary file: `IsoImage::open(std::unique_ptr<BaseIO>)` and the matching
  `IsoDialog::loadIsoContents` overload take ownership of the IO. The dialog is
  modal here so the drive outlives it. Images of 4 GiB or more cannot exist on
  FATX (32-bit file size) and fail with an explicit message.
- GPD edits made in the viewer are written back with `FatxIO::ReplaceFile`
  instead of being discarded, and the row size and cached GPD title are
  refreshed. ZIP, XDBF, STRB and YTGR use a per-open temporary copy that is
  removed after the dialog is destroyed.
- Detection now also recognises XEX1, XUIZ, YTGR and `.iso`.
- Title-name and icon callbacks are deferred while a device file is open in a
  modal viewer, so they cannot read the same FATX drive concurrently with an
  ISO's Extract All worker.
- Right-clicking a package, SVOD/GOD or XEX row now offers Open (also the
  menu's default action), matching what double-click does. Both gestures go
  through `OpenFileEntry`, so the two cannot drift apart again.
- Opening a folder from the right-hand list now reveals it in the left
  navigation tree: the ancestors are expanded and the folder is selected. The
  same happens after the Back button and after typing a path into the path box,
  which previously left the tree on whatever was selected before.
- The tree sync walks the FATX path one component at a time, matches the exact
  cached entry before falling back to the kernel's case-insensitive name rule,
  skips deleted entries, and keeps the deepest ancestor selected when a folder
  cannot be found.
- Navigating to a folder on another drive no longer dereferences a null parent
  or points `currentDriveItem` at a partition or folder row.
- Browsing, the back button, the path box, friendly names, the drive name, new
  folder, rename and delete run in `DeviceBrowserPresenter` (`velocity_core`,
  see `docs/MVP.md`), tested against a real FATX image. Fixed on the way:
  - Cancelling the rename dialog no longer asks again forever. A name another
    entry in the folder already has is asked for again, changing only the
    case is allowed, and the row shows the friendly name afterwards.
  - "Create Folder Here" checks the name's characters, not only its length,
    and updates the free space.
  - "Copy File(s) Here" no longer deletes the strings of the file dialog's
    list after the copy, which corrupted the heap.
  - The back history holds drive and folder locations instead of a fake
    "Drive Root" entry that was allocated on every visit to a partition list
    and never freed. A folder that fails to load keeps the history as it was,
    and restoring a backup forgets only that drive's folders.
  - The drive name is compared with the name of the drive being renamed, not
    with the name of the last drive loaded, and a failed rename puts that
    drive's name back.
  - Expanding a folder in the navigation tree lists it from its own drive
    instead of the drive currently shown on the right.
  - A title folder's name is taken from the first readable package of that
    title; a damaged package no longer ends the search.
  - Covers from the online title lookup stay after the list is reloaded.

### 🔍 Device Content Viewer

- The "Scanning for content..." overlay and the busy bar track their own state,
  so opening the viewer while it is hidden or minimised no longer leaves them
  running.

## Velocity-Next v0.3.2 - 2026-11-18

### 🐞 Extraction

- Closing an ISO or package dialog during a copy no longer frees the device
  under the worker. Both dialog types cancel and join their worker before
  releasing state, refuse a second concurrent extraction, and delete
  themselves when the worker finishes. This is the same lifetime class as #11,
  on the ISO path.

### 🔑 KeyVault

- Cancelling the keyvault picker, or choosing a missing, short or foreign file,
  no longer crashes or silently skips resigning. The resigner rejects an empty
  path and any file that is not 0x4000/0x4010 bytes, the UI warns when nothing
  is selected, and backend errors are shown instead of escaping the event loop.

### 🛡️ Robustness

- Enum values read from packages are validated at the read boundary
  (`BaseIO::ReadEnum` / `EnumTraits`) instead of being cast, so malformed
  headers can no longer produce out-of-range enumerators. STFS magic and
  `MemoryIO` writes are bounds-checked as well.
- LZX: invalid pretree deltas and code lengths above 16 are rejected; a
  fuzzer-found out-of-bounds write in the Huffman table is fixed.

### 🧱 Build

- **MSVC support removed.** Windows builds use the MinGW kit only. The
  `windows-msvc-*` presets, `cmake/msvc-toolchain.cmake`, the MSVC CI job and
  `Velocity-Next-Windows-MSVC.zip` are gone; the remaining Windows artifact is
  `Velocity-Next-Windows.zip`. The library's C++ ABI is compiler-family
  specific, so an MSVC build was never linkable from MinGW consumers or the
  reverse; a C ABI is the planned interoperability path.
- **Qt 6.12 is the minimum.** `QT_MIN_VERSION`, the CI jobs and the Windows
  preset now require Qt 6.12.0 (the releases are built against it).
- **Sanitizer and fuzz gates.** CI runs an ASan/UBSan smoke target plus
  libFuzzer targets for the LZX decoder and the XEX header parser on every push
  and pull request.
- CMake presets require 3.25+ (schema version 6); 3.20+ still works when
  configuring manually.

## Velocity-Next v0.3.1 - 2026-11-18

### 📀 Disc images

- **ISO/XGD directory enumeration**: a multi-sector directory no longer stops
  at the first sector tail. The walk now follows the kernel's
  `OdfxGdfFindNextDirectoryEntry` rule (0xFFFFFFFF end marker → next sector,
  unmarked corrupt tail → stop). On a retail XGD2 image this restores 33 files
  in `Shaders\_ps` and 7 in `AlbumJackets`, and all six retail XGD2/XGD3 test
  images now match a record-level parser (13,376 files).
- **GOD/SVOD directory enumeration**: the same fix for the GDF volume inside a
  GOD package. A complete 30-part GOD package lists 1576 files (previously
  1536) and previously invisible files open and extract.
- **SVOD verification**: the root hash is checked at open and `Verify()` walks
  every data block, level-0 table and the master chain. Verified on a complete
  30-part package.
- ISO 2352-byte Mode 1/2 dumps are detected; XGD1 and 2352-byte images are
  labelled **experimental** in the UI and README.

### 🎮 XEX

- **XCompress/LZX (compression type 2) extraction is implemented.** Retail XEXs
  now decode to the full `imageSize` instead of an empty file. The image key is
  selected from the signed block-0 SHA-1, the digest chain is verified per
  block, and every chunk is decoded with a standalone LZX decoder.
- Delta compression (type 3) remains an explicit unsupported error.

### 🔐 STFS / signatures

- **LIVE/PIRS package signatures are verified**: RSA-2048 PKCS#1 v1.5/SHA-1
  over `[0x22C,0x344)` with the signature byte-reversed. All four corpus PIRS
  packages verify against the retail key.
- Avatar items with skeleton version 0 (retail PIRS) open again and the
  metadata editor preserves the value instead of rewriting it to 1.
- SVOD `dataBlockCount`/`dataBlockOffset` are read big-endian as u24, matching
  the kernel.

### 🐞 Extraction

- **Saved-game extraction no longer crashes with `std::bad_alloc`.** The
  extraction dialog runs on a worker thread and outlives the caller, but the
  "Extract Selected" path kept pointers into a temporary `QList<StfsFileEntry>`;
  the worker then read freed entries. File entries are now owned by value, and
  the progress calculation no longer reinterprets the wrong entry type (#11).
- Choosing a folder as the destination for a single file now writes the file
  inside it instead of failing with "is a directory".
- A file whose size exceeds its allocated block count is rejected with a clear
  error instead of overrunning the extraction buffer.

### 🖥️ Device and content

- Content tree and device UI crash fixes: the tree is enabled when devices
  finish loading, SVOD ownership is not freed twice, and profile/title export
  to local disk no longer segfaults.
- Background device loading with an overlay and status-bar progress; the
  overlay is non-dismissible and closing the window waits for the loader.
- Profiles and titles export as folder trees or flat files.
- Device reads are cached in aligned 64 KiB windows, with correct handling of
  reads at or past the device end.
- The Qt 6.10 private-include build path is fixed and the tree is warning-free
  on GCC, Clang and MSVC.

---
## Velocity-Next v0.3.0 - 2026-11-11

### 🔐 Device Access

- **On-demand privileged helper** (`velocity-device-helper`), shipped next to the
  application and started only when a raw-device probe is denied:
  - Windows: named-pipe transport with a DACL for the owning user and a
    medium-integrity label, launched with `ShellExecuteEx(..., "runas")`
  - Linux: Unix socket with peer-credential checks, launched with `pkexec` or
    passwordless `sudo`
  - macOS: `getpeereid()` peer check (elevation still requires `sudo`)
- The GUI no longer needs a right-click "Run as administrator" or a whole-app
  relaunch; declining the prompt reports "Administrator access was not granted"
  on both Windows and Linux
- Typed device diagnostics (permission denied / not found / busy) instead of a
  bare "no drives detected"

### 🐞 Fixes

- FATX: corrupt cluster chains are rejected instead of looping until the process
  dies; zero-length files extract correctly
- DeviceIO: honours the device's logical sector size (4Kn media) and fixes the
  POSIX partial-sector write that wrote the wrong buffer
- Partitions and Cluster Tool dialogs own their data by value, fixing garbage
  values and a SIGSEGV after the dialogs were made non-modal
- GPD editor: `indexToEntry()` returns `std::optional` and no longer hands
  callers an uninitialised entry
- GUI handlers also catch `std::exception`, so container range errors surface as
  a message instead of terminating the app
- ISO: initialised `gdfxHeader` and entry headers; account encryption no longer
  dereferences a null output path
- Disk enumeration probes candidates instead of listing phantom device paths

### 🧩 Formats and UI

- XEX and SVOD files open from the device tree (ported from Gualdimar)
- SVOD packages are tagged as SVOD rather than STFS
- Repository links point at `Mordaur/Velocity-Next`

### 🛠️ Build

- Requires `Qt6::CorePrivate`, fixing builds against Qt 6.10+ (Fedora 44,
  Arch with Qt 6.11/6.12)
- Botan configuration passes an explicit `--prefix`, fixing MinGW builds on
  Windows
- Clean build is warning-free on GCC

## Velocity-Next v0.2.1 - 2025-11-16

### 🔧 Core Refactoring & Improvements

**Memory Management Modernization**
- Integrated ISO/XEX support from [Gualdimar/Velocity](https://github.com/Gualdimar/Velocity)
- Converted XboxInternals library to C++20 smart pointers (std::unique_ptr, std::vector)
- Eliminated manual memory management throughout codebase
- Improved exception safety with RAII patterns
- Fixed STFS package handling and hash table operations

**Benefits**
- Eliminates potential memory leaks through automatic cleanup
- Improved stability and reliability
- Better exception safety for edge cases
- Maintains compatibility with all existing file formats

## Velocity-Next v0.2.0 - 2025-10-30

Complete modernization of the original Velocity project with new build system, Qt 6 migration, and major feature additions.

### 🏗️ Build System & Architecture
- **CMake 3.20+ Superproject**: Modern target-based build system with cross-platform presets
- **MSVC 2022 Support**: Full Visual Studio 2022 compatibility alongside MinGW-w64 13.1.0+
- **Qt 6.7.3+ Migration**: Updated from Qt 5 to modern Qt 6 with signal/slot patterns
- **Botan 3.x Integration**: Cryptography library with amalgamation build (no system dependency)
- **C++20 Standard**: Modern C++ with filesystem library and improved type safety
- **XboxInternals Library**: Standalone redistributable library with include/src separation
- **CMakePresets**: Convenient windows-mingw-debug/release and windows-msvc-debug/release presets
- **Toolchain Files**: Dedicated MSVC toolchain for proper compiler detection

### 🎮 Xbox 360 ISO Support
- **XISO Parser**: Full support for GDF, XGD3, and Redump ISO formats
- **Format Detection**: Automatic magic string detection at multiple known offsets
- **AVL Tree Traversal**: Proper parsing of Xbox 360's binary tree filesystem structure
- **File Extraction**: Single file or batch export with preserved directory structure
- **XEX Metadata**: Extract Media ID, Title ID, version, disc info from default.xex
- **GOD Package Support**: Extract files from Games on Demand packages
- **ISO Browser UI**: Tree view with file details, context menu extraction, search/filter

### 🌏 Text Encoding Module
- **4 Asian Encodings**: CP932 (Shift-JIS), CP936 (GBK), CP950 (Big5), CP949 (EUC-KR)
- **Auto-Detection**: BOM check → UTF-16 alternating pattern → UTF-8 validation → scoring-based legacy encoding
- **Performance Optimization**: O(1) hash map lookups (10,000x faster than linear search)
- **Lazy Initialization**: No startup penalty, thread-safe with QMutex
- **UI Integration**: Encoding dropdown + status bar in text viewer
- **Character Validation**: `supports(QChar)` API for input validation
- **Header Optimization**: 99.8% size reduction (1,383 KB → 3.4 KB) via header/impl split

### 🎨 Dark Mode Support
- **Automatic Theme Detection**: Follows system dark/light mode preference on startup
- **Manual Toggle**: Settings → Appearance menu with instant theme switching
- **Full UI Coverage**: All dialogs, windows, and widgets support both themes
- **Persistent Settings**: Theme preference saved across sessions
- **Platform Integration**: Uses Qt's StyleHints API for system theme detection

### 🔧 Core Features (Inherited & Enhanced)
- **FATX Filesystem**: Read/write Xbox 360 hard drives and USB devices
- **STFS Packages**: Browse and edit game saves, DLC, profiles (CON/LIVE/PIRS)
- **GPD Files**: Edit achievements, avatar awards, gamer profile settings
- **XDBF Database**: Parse and manipulate Xbox database files
- **SVOD Support**: Extract files from Secure Video On Demand packages
- **Avatar Assets**: View and manage avatar clothing and accessories
- **Account Files**: Parse and edit Xbox 360 account data
- **Cryptography**: Full Xbox-specific signature verification and rehashing

###  Bug Fixes & Improvements
- **Type Safety**: Resolved MSVC warnings with explicit static_cast<> in critical paths
- **Path Handling**: Fixed filesystem path conversions for Windows wide-character APIs
- **Memory Management**: Modern RAII patterns throughout codebase
- **Error Handling**: Improved exception safety and error reporting
- **UI Responsiveness**: Non-blocking operations for file extraction and parsing

### 🔮 Upcoming Features (Roadmap)
- **ISO ↔ GOD Conversion** (spec 004): Convert between disc images and Games on Demand packages
- **Enhanced FATX Operations** (spec 006): Copy/move with path preservation in FATX filesystems
- **Plugin System** (specs/PLUGINS.md): Extensible architecture for community contributions

### 📦 Supported Formats
- FATX (Xbox filesystem)
- STFS (game packages, profiles, saves)
- GPD (gamer profile data)
- XDBF (Xbox database files)
- ISO (disc images: GDF, XGD3, Redump)
- XEX (Xbox executables)
- GOD (Games on Demand packages)
- SVOD (Secure Video on Demand)
- YTGR (avatar asset packages)

### 🙏 Credits
Based on the original Velocity by Stevie Hetelekides (Hetelek) and Adam Spindler (Experiment5X).  
Complete modernization and rewrite with CMake, Qt 6, and C++20.
