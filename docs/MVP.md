# Model-View-Presenter for the Velocity GUI

Status: steps 1 to 4 (the profile editor, the device viewer, the package
viewer, the game adder and the metadata dialog) are done.

## Why

The GUI (`Velocity/`, about 22,000 lines) keeps file-format logic, UI flow and
error reporting in the same dialog methods. The large dialogs touch
XboxInternals directly and show message boxes from deep inside their logic:

| File                  | Lines | `ui->` uses | XboxInternals calls | Message boxes |
|-----------------------|------:|------------:|--------------------:|--------------:|
| profileeditor.cpp     |  2184 |         265 |                 152 |            45 |
| deviceviewer.cpp      |  2133 |          80 |                 112 |            16 |
| packageviewer.cpp     |  1210 |          54 |                  32 |             – |
| gameadderdialog.cpp   |   939 |          95 |                  48 |            22 |
| metadata.cpp          |   684 |         146 |                   2 |            34 |

None of that can be tested without a running dialog. `discextractplan` is the
only precedent: Qt-free planning logic with its own tests.

The profile editor shows what this costs. Reading the achievement code turned
up, among others:

- Changing an achievement from "Unlocked Online" to "Unlocked Offline" never
  decrements the title's online counter.
- An error while updating an achievement skips `StopWriting()`.
- "Unlock All" adds the gamerscore to the dashboard but never the number of
  achievements.
- "Create Achievement" writes to a game GPD whose file is closed, and updates
  the title totals and the list even when creating the entry failed.
- Locking an achievement or award leaves the "x out of y unlocked" labels stale.

The first model tests against real GPD files then showed that no GPD setting
had been read correctly since v0.3.2 (see CHANGELOG, "GPD"): something no
amount of clicking through the dialog had pointed at.

## Layers

```
 View (QWidget, .ui)          Presenter (QtCore)            Model (no Qt)
 ───────────────────          ──────────────────            ─────────────
 implements IXxxView   ◄────  talks to IXxxView      ────►  operations on
 forwards user events  ────►  decides what to show,          XboxInternals types,
 formats text, images         when to ask, what to save      counters, flags, I/O
```

1. **Model** (`Velocity/core/<area>/`, no Qt). Domain operations on
   XboxInternals types, e.g. `SetAchievementState(dashboard, game, index,
   state, now)`. They keep every counter in step, take the current time as a
   parameter and throw instead of showing message boxes.
2. **Presenter** (`Velocity/core/<area>/`, QtCore only). The UI flow: what to
   load, what to show, when to ask, which file is dirty. It only knows an
   abstract view interface and an `IUserPrompt`.
3. **View**: the existing dialog. It implements the view interface, forwards
   events to the presenter and turns plain data into widgets (HTML labels,
   pixmaps, list items). A view includes no XboxInternals headers once its
   migration is finished.

### Rules

- View interfaces speak in intents (`showGameSummary(summary)`,
  `setAchievementState(row, state)`), not one setter per widget.
- Data passed to a view is plain structs with Qt value types (`QString`,
  `QDateTime`, `QByteArray`), never XboxInternals pointers.
- Message boxes, file dialogs and confirmations go through `IUserPrompt`
  (later `IFileDialogs`), so presenters stay testable.
- Network downloads (box art, award images) stay in the view for now; the
  presenter hands over the URL and gets the bytes back.
- Time comes in as a parameter (`time_t now`), never from a clock inside the
  model.

## Build

- `velocity_core`: static library in `Velocity/core/`, links `Qt6::Core` and
  `XboxInternals` only. `VelocityNext` links it.
- `velocity_tests`: GoogleTest executable in `tests/velocity/`, links
  `velocity_core`. Presenter tests use fake views; no `QApplication`, no
  display, so they run on every CI platform.
- Model tests work on real GPD files: a fixture writes an empty XDBF skeleton
  to a temp file and fills it through the XboxInternals API, then the test
  reopens the file to check what was written.

## Order

1. **Pilot: achievements and avatar awards in the profile editor.** Done.
   Model (`core/profile/`), `AchievementsPresenter`, `AvatarAwardsPresenter`,
   `IUserPrompt`, tests, and the bugs listed above fixed along the way.
   Loading and saving the profile stay in `ProfileEditor` for now, and so do
   the award asset download and "Extract Gpd".
2. **Rest of the profile editor.** Done. `ProfileSession` (no Qt) opens the
   package into its own temporary directory (Account, dashboard GPD, game
   GPDs, PEC and award GPDs), keeps the copies for the GPD upload, switches
   the console type, extracts GPDs and saves everything back in the old
   order (award GPDs into the PEC, PEC resigned and replaced only if signing
   worked, game GPDs, Account, dashboard GPD, profile resigned). Opening
   failures are `ProfileOpenError`s with the old message box texts.
   `Gamercard` reads and writes the front page's fields and `Regions` holds
   the region table. `ProfilePresenter` drives the front page through
   `IProfileView`; `IUserPrompt` gained `showWarning` and `showInformation`.
   The tests build real profile packages (`tests/velocity/profile_package`).
   Still in `ProfileEditor`: the award asset download (an
   `AvatarAssetDownloader` that builds an STFS package from the downloaded
   files and the award image on screen) and saving thumbnails.
3. **Device viewer (3a).** Done. The models in `core/device/` need no Qt
   widgets: `DriveContent` (drive name and space, folder listings, the files
   below a selection), `FatxPaths` (the path box), `FolderHistory` (the back
   button, as drive/folder locations instead of a "Drive Root" sentinel
   entry), `ContentLabels` (friendly names and covers read from title
   folders, data files and GPDs, cached per drive path) and `ContentNames`
   (moved from `Velocity/`). `DeviceBrowserPresenter` drives drives,
   partitions, folders, back, the path box, friendly names, the drive name,
   new folder, rename and delete through `IDeviceBrowserView`; online title
   names come in through `ITitleNameSource`. The tests run the real
   `FatxDrive` on a small dev-kit-layout image built in a temporary file
   (`tests/velocity/fatx_image`). Still in `DeviceViewer`: drive detection
   and the privileged helper, the transfer, property, backup/restore,
   partition and security dialogs, drag and drop and the navigation tree's
   widgets. "Open"/"Open As" went to the content opener (below).
   **Package viewer (3b).** Done. `core/package/`: `PackageContent` (the
   listing as a tree with package paths, what to extract for a selection or
   the whole package, the title IDs of a profile's GPDs), `PackageSummary`
   (the header fields, hex IDs) and `TextDecoding` (byte order marks, UTF-8
   or Latin-1, shared by the text and XML viewers). `PackagePresenter` shows
   the header and the tree through `IPackageView` and rehashes and resigns,
   removes and renames; after anything that changes the package the view
   asks it to reload, so the tree and the listing never go stale. The tests
   build real STFS packages (`tests/velocity/stfs_fixture`). Still in
   `PackageViewer`: extract, inject and replace (progress dialogs), the
   "Open In" menu and the metadata, properties and STFS tools
   dialogs.
4. **Game adder and metadata.** Done. `core/games/`: `GameCatalog` (the
   online listing without the games a profile has, GPD names, the tile
   address), `GameAdderSession` (no Qt widgets; adds downloaded games to the
   profile, the PEC and the dashboard GPD, which it works on as copies in a
   `TempDirectory` of its own, and finally writes them back, rehashes and
   resigns) and `GameAdderPresenter` (listing, filters, queue, the questions
   before replacing a game, progress, and adding the games once every
   download has reported). The view downloads the listing, the tiles and the
   GPDs (`GpdDownloader`) and hands the results to the presenter
   (`gameDownloaded`, `downloadFailed`). `core/package/MetadataForm` turns a header
   into text fields and back, checking all of them before it sets any;
   `MetadataPresenter` writes the header. The combo boxes get their entries
   from the model, with an "Unknown" entry for a value the lists don't know.
   Pure display dialogs (certificate, licensing data, …) are not worth
   migrating.
5. **Opening files.** Done. `core/content/ContentType` decides a file's type
   from its magic and name (`Content::Detect`, which `QtHelpers::GetFileIcon`
   stores in the tree items) and holds the size limits of the in-memory
   viewers and of video copies. `ContentOpener::OpenContent` (GUI) opens a
   type in its viewer for the device viewer, the package viewer, the disc
   image viewer and files dropped on the main window. Each of them only
   describes where the bytes come from (`ContentOpener::Source`: a reader,
   an optional write-back, whether the readers outlive the call); the four
   copies of the type switch, with their own extension lists, size checks
   and video code, are gone. The opener shows dialogs, so it stays outside
   `velocity_core`; the tests cover the detection and the limits.

Each step lands on its own and leaves the app working.

## Open questions

- The avatar award tab treats a last-played time of `0x67D6CA80` as "N/A",
  the achievement tab treats `0` that way. The pilot keeps both rules; the
  origin of the constant is unknown.
- `IProfileView` asks for the keyvault and the GPD save path itself
  (`keyVaultPath`, `askGpdSavePath`), and so does `IPackageView`
  (`keyVaultPath`). The other file dialogs of both viewers belong to
  transfers that stayed in the view; an `IFileDialogs` next to `IUserPrompt`
  is only worth it once a presenter needs more than these.
- Escape closes a `QDialog` through `reject()`, which skips `closeEvent`.
  The profile editor runs as an MDI subwindow, where that doesn't come up,
  but the device viewer should save explicitly instead of relying on
  `closeEvent`.
