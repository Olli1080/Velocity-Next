# Handoff: Velocity-Next, Stand 2026-12-06

Zum Weitermachen auf einem anderen PC. Die Datei ist nur für den Umzug im Repo und kommt nach dem Umzug mit
`git rm HANDOFF.md` wieder heraus.

## Git-Stand

- Branch `master`, Remotes `origin` = Olli1080/Velocity-Next, `upstream` = Mordaur/Velocity-Next.
- Gepusht sind alle Commits dieser Sitzung, zuletzt `46df495` "Start the parser fuzzers in CI from generated
  seed inputs" und der Commit, der diese Datei hinzufügt. Der Workflow aus `46df495` ist vorher nie auf GitHub
  gelaufen, das **Ergebnis steht aus**:
  `gh run list --repo Olli1080/Velocity-Next --limit 4` (`gh` braucht immer `--repo`).
- **Nicht committet und bewusst nie committen:** deine URL-Änderungen Mordaur -> Olli1080 in
  `Velocity/about.cpp`, `Velocity/githubcommitsdialog.cpp` und `Velocity/mainwindow.cpp`. Sie sind in keinem
  Commit, also auf dem neuen PC nicht da. Neu anwenden, falls gewünscht:

  ```bash
  sed -i 's#Mordaur/Velocity-Next#Olli1080/Velocity-Next#g' Velocity/about.cpp Velocity/githubcommitsdialog.cpp Velocity/mainwindow.cpp
  ```

  `mainwindow.cpp` hat nur diese URL-Änderungen. Beim Committen die drei Dateien auslassen.

## Was in dieser Sitzung geschah (seit `75c4b52`)

- `3b28cf8` Fixes aus den Schreib-Fuzzern: FATX leere Datei löschen (Absturz), FATX Slot-Wiederverwendung,
  FATX Ersetzen durch kleinere Datei (Kette in freigegebene Cluster), STFS letzte Datei löschen. Dazu XDBF-Eintragsgrenzen
  in 64 Bit, Profil-Editor meldet Asset-Fehler und speichert Thumbnails, ISO-Dialog mit rohen Pfaden ohne Exception
  durch den Slot. Alle mit Regressionstests.
- `add99e6` Fuzz-Gerüst im Repo: acht Harnesses in `tests/fuzz/` (Header, STFS, ISO, FATX, GPD, Avatar und die
  Schreib-Fuzzer `stfs_write` und `fatx_write`), `mem:`-Modus in `FileIO` nur mit `BUILD_FUZZERS`
  (`XBOXINTERNALS_FUZZ_MEMFILES`, `XboxInternals/src/IO/FuzzMemoryFile.h`), CI-Schritte, `BUILD.md`.
- `1fce71e` Beschädigte FATX-Ketten: `FatxFileEntry::chainDamaged`, `FatxDamagedChainError`,
  `FatxDrive::RepairClusterChain`. Lesen und Löschen gehen weiter, Schreiben der Kette bricht ab, repariert wird
  nur nach Rückfrage im Device Viewer (`Velocity/fatxchainrepair.{h,cpp}`).
- `46df495` CI erzeugt Seeds (`fuzz_seedgen` schreibt jetzt auch STFS-Pakete, `make_test_pkg.py`,
  `make_test_iso.py`) und gibt sie den Parser-Fuzzern.

Stand der Tests: Windows 246 von 246, Linux/GCC 250 von 250, Clang-Fuzzer sauber. CI für `1fce71e` grün.

## Offen

1. Den Sanitizers-Lauf zu `46df495` prüfen (siehe oben). Schlägt er fehl, ist der erste Verdacht der neue
   Schritt "Generate seed inputs" (`python3`, `seeds_for`) oder die Laufzeit.
2. Die Reparatur-Rückfrage im Device Viewer ist nur gebaut, nicht von Hand ausprobiert. Es gibt keinen GUI-Test
   dafür. Die Tests erzeugen den Schaden künstlich (`tests/velocity/fatx_image_test.cpp`).
3. Löschen einer beschädigten Datei fragt nicht nach (es ändert nichts außer der Datei). Falls doch gewünscht:
   Rückfrage in `DeviceBrowserPresenter::deleteEntries`.
4. `avatar_fuzz` hat keine Seeds. `fatx_write_fuzz` ist mit etwa 15 Läufen/s langsam, weil
   `createFileEntry` das Verzeichnis bei jedem Anlegen neu einliest (quadratisch).

## Regeln des Nutzers

- Antworten auf Deutsch. Commit und Push nur auf Aufforderung. Commit-Nachrichten enden mit
  `Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>`.
- Nur Exceptions von `std::exception` werfen. Kein `using namespace` in Headern. Das `/utf-8`-Flag in
  `xbstore-cli/CMakeLists.txt` bleibt.
- WSL-Distros liegen pro Projekt in `<Projekt>\.dev\wsl` (`.dev/` ist gitignored), nie die globale Ubuntu-Distro.
- Downloads (auch `apt install`) nur mit ausdrücklicher Freigabe. Sicherheitseinstellungen sind seine: keine
  Virenscanner-Ausnahmen setzen. Sein Scanner hat eine frisch gebaute `fatx_write_fuzz.exe` einmal als
  "Cloud.Firestarter" in Quarantäne verschoben (vermutlich Fehlalarm). Die Fuzzer deshalb unter Linux laufen lassen.

## Einrichtung auf dem neuen PC

```bash
git clone https://github.com/Olli1080/Velocity-Next.git && cd Velocity-Next
git submodule update --init --recursive      # vcpkg
```

Bauen und testen: siehe `BUILD.md` (Presets `windows-msvc-release`, `linux-debug`, ...). Unter Windows mit MSVC:
`cmake --preset windows-msvc-release -DVELOCITY_SIDELOAD_QT=OFF -DCMAKE_PREFIX_PATH="<Qt>"`, dann
`cmake --build --preset windows-msvc-release` und `ctest --preset windows-msvc-release`.

**Linux in WSL, eine eigene Distro pro Projekt** in `<Projekt>\.dev\wsl` anlegen. Für die Fuzzer braucht sie
(`apt`, einmalig):

```bash
apt-get install -y --no-install-recommends clang libclang-rt-18-dev llvm-18
```

Fuzz-Build (Ninja scheitert mit Clang an `clang-scan-deps`, das in `clang-tools-18` steckt, deshalb Makefiles):

```bash
CC=clang CXX=clang++ cmake -S . -B build-fuzz -G "Unix Makefiles" \
  -DCMAKE_TOOLCHAIN_FILE=externals/vcpkg/scripts/buildsystems/vcpkg.cmake \
  -DVELOCITY_SIDELOAD_QT=OFF -DVELOCITY_VIDEO=OFF -DCMAKE_PREFIX_PATH=$HOME/Qt/6.12.0/gcc_64 \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_CXX_SCAN_FOR_MODULES=OFF \
  -DCMAKE_POLICY_DEFAULT_CMP0155=OLD -DCMAKE_CXX_FLAGS="-fsanitize=fuzzer-no-link" \
  -DSANITIZERS=address,undefined -DBUILD_FUZZERS=ON
cmake --build build-fuzz -j --target stfs_write_fuzz fatx_write_fuzz stfs_fuzz fatx_fuzz gpd_fuzz fuzz_seedgen
SEED_OUT=seeds ./build-fuzz/tests/fuzz_seedgen
ASAN_OPTIONS=detect_leaks=0 ./build-fuzz/tests/fatx_write_fuzz corpus/fatx_write -max_total_time=120 -max_len=4096
```

Die Werkzeug-Skripte aus dem Scratchpad dieser Sitzung (`b.sh`, `wsl_*.sh`) hängen an lokalen Pfaden und kommen
nicht mit. Die Befehle oben ersetzen sie.

## Fallen

- In Python-Heredocs und Bash-Heredocs gehen Backslashes in C++-Strings verloren (`"\n"`, `"Drive:\\Content"`).
  Code mit Backslashes mit dem Edit- oder Write-Werkzeug schreiben und danach mit `grep` prüfen.
- Arbeitskopie hat CRLF, das Repo LF. Die Git-Warnungen "LF will be replaced by CRLF" sind harmlos.
