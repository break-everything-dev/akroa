# Handoff: `app/` (composition root, settings, real `Dogear.Backend`)

Build: `-DDOGEAR_MODULES="core;containers;storage;playback;recommend;ui;app"` (library excluded).
Tests: `tst_app_settings`, `tst_app_backend` (label `multimedia`, real GStreamer playback),
`tst_app_qml` (label `ui`: Main.qml on the real backend, every route, two sizes, any QML warning fails).

## Object graph (`src/AppContext`, one per process, created before the QML engine)
```
AppContext ── SettingsStore (schema resource + QSettings)
           ── storage::Database (AppLocalDataLocation/dogear.sqlite, WAL, synchronous=NORMAL ADR-028)
           │    └ Book/Progress/Bookmark/LibraryRoot/AppState/Provenance repositories
           ── CompositeFileAccess{LocalFileAccess} ── ContainerMediaOpener
           ── NullMediaSession (platform module replaces it) ⇄ PlayerController (wiring as playback handoff)
           ── QtMultimediaEngine ← PlayerController → ProgressTracker → ProgressRepository
           ── LibraryScanner (SimpleLibraryScanner, interim)
           └─ backends: App, Settings, Library, Player, Recommendations, Catalog, Downloads (QML singletons)
```
Destruction is explicit and reversed (views → scanner thread → player → tracker → engine → … → db).
QML singletons are the context's objects, handed out by `static create()` with `CppOwnership`;
instantiable types (`BookListModel`, `BookDetails`, `Setting`, placeholders) find it via `AppContext::current()`.

## A request from QML to the modules
`Library.markFinished(id)` → `LibraryBackend` → loaded book? `ProgressTracker::markFinished` + flush
(never around the player) : `ProgressRepository::markFinished` → `AppContext::notifyLibraryChanged()`
→ coalesced 100 ms → `libraryChanged` → every list model/`BookDetails` re-queries and updates rows in
place (`RoleListModel::setRows` diffs by key role; only reorders reset). Notices with Undo go to `App.notices`.
`Player.*` maps 1:1 onto `PlayerController`; its 4 Hz position ticks are the publish cadence.

## Settings → config (only `src/ConfigMapping.cpp`)
skip fwd/back, previousChapterRestarts, defaultSpeed, speedScope→perBookSpeed, autoRewind/fixedRewind,
rewindAfterInterruption, finishedThreshold, sleep fade, playButtonExtends→sleepRestartWindow,
resumeAfterCalls, onNavigationPrompt→duckPolicy, keepUndoUntilDismissed. Pushed live to player+tracker on
`SettingsStore::changed`. `controls/nextPrevious` is applied in the media-session wiring. Theme/text
values reach the UI through `Setting {}`. Invalid writes are refused (warning `dogear.app`).

## Threading
GUI thread: backends, player, settings, list queries (paged, a few ms; move to a worker if a big
library shows it). Scanner: one `QThread` per scan (own SQLite connection, closed with the thread),
results back by queued calls; cancel is cooperative; the destructor cancels and joins.

## Debug command line (`dogear --help`)
`--data-dir D`, `--add-root PATH` (adds + scans), `--scan`, `--load-book ID|first`, `--seek MS`,
`--route home|library|player|book:ID|settings…`, `--size WxH`, `--screenshot FILE` (after scan/load,
exit 1 on any non-audio warning), `--settle MS`. Example (shots in `build/app-shots/`):
`QT_MEDIA_BACKEND=gstreamer HOME=/tmp/h xvfb-run -a -s "-screen 0 1440x900x24" dogear --add-root ~/books --route library --screenshot l.png`

## Interim scanner → `library` module
`LibraryScanner` (src/LibraryScanner.h) is the seam: `start/cancel/isRunning`, signals `started,
progressed(fraction, text), libraryChanged, finished(ScanSummary)`. `SimpleLibraryScanner`: folder with
audio = one book, archive with audio = one book, title = name, natural order, sampled SHA-1 fingerprints
(`app1:` prefix), reconcile by fingerprint (same place / relocate / update / insert / missing; offline
roots only marked unreachable; identical copies in one scan = one book). Replace it by implementing
`LibraryScanner` in `library` and swapping one line in `AppContext::createModules()`. The library module
should then also fill track durations, covers (cover store), tags, series and the facet queries.
Until then `PlayerBackend` gives zero-length tracks a size-based provisional duration at load
(BookTimeline maps 0:00 of an all-zero book to its end and finished it at once); decoder values replace
it and only real values are stored (`trackDurationLearned` → `BookRepository::save`).

## Stubs (correct types, `status: Empty`, no items)
`Recommendations` (forYou, upNextInSeries), `Catalog`, `Downloads` (budget from settings),
`FacetModel`, `PersonDetails`, `SeriesDetails`, `SimilarBooks`, `CatalogSearch/Browse/Genres/BookDetails`
(all in `backend/PlaceholderBackends.*`), `Player.nextInSeries`/`playNextInSeries`, `playCatalogBook`
(notice). `App`: system high-contrast/reduced-motion/text-scale fixed, insets 0, no media controls.

## Not done yet (honest)
- `removeBook(id, keepHistory=true)` posts "not available yet": storage has no binned/hidden state.
- `BookListModel.facetKind/facetValue` ignored; Series sort without a series falls back to Title.
- No cover discovery; `setCover` copies the picked image into `AppLocalData/covers` (interim
  writer of the cover store, which belongs to `library`). Old custom covers are not cleaned up.
- Android: no SAF picker (`canPickFolders` false), no suspend flush hook, no insets; Widgets-based
  `QFileDialog` pickers on desktop only. FFmpeg default not exercised here (no audio device).
- Phone `--route player` shows the mini-player, not the full layer (timing of the route at start-up).
- Scheduled backups, restore, clear cache, export log, clear history: actions not implemented.

## Requests
- **UI**: `Dogear.Ui` is compiled against the mock's types; AOT code expects `QQmlListModel*` and throws
  TypeError on the real models. `app/CMakeLists.txt` sets `--only-bytecode` on `dogear_ui`
  (`DOGEAR_UI_BYTECODE_ONLY`, default ON). Fix at the source: declare mock models with a type both
  backends satisfy (or build the UI byte-code only), then drop the option. Also: Now Playing shows
  "Title, by" when authors are empty (interim scanner books have none).
- **core**: playback request 1 (`BookTimeline` and zero-length tracks) would remove the provisional
  durations. **storage**: a "remove but keep history" (binned) operation; `setTrackDuration(bookId, index, ms)`
  instead of load+save of the whole record.
- Contract: no UI QML changed; `SCHEMA.md` now documents `keywords`, `buttonText`, `confirm`.
