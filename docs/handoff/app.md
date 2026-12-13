# Handoff: `app/` (composition root, settings, real `Dogear.Backend`)

Build: `-DDOGEAR_MODULES="core;containers;storage;metadata;playback;catalog;recommend;library;ui;app"`.
Without `ui` the app library and its C++ tests still build (no `dogear` executable, no `tst_app_qml`).
Tests: `tst_app_settings`, `tst_app_backend` + `tst_app_catalog` (label `multimedia`), `tst_app_qml`
(label `ui`: Main.qml on the real backend, every route at two sizes, any QML warning fails; and zero
HTTP requests while loading Home/Library/Book/Now Playing/Settings). Tests never use the network:
`AppContext::Options::http` takes the catalog module's `FakeHttpClient`.

## Object graph (`src/AppContext`, one per process, created before the QML engine)
```
AppContext ── SettingsStore (schema resource + QSettings)
           ── storage::Database (AppLocalDataLocation/dogear.sqlite, WAL, synchronous=NORMAL ADR-028) + repositories
           ── CompositeFileAccess{LocalFileAccess} ── ContainerMediaOpener
           ── library::CoverStore (dataDir/covers) ── ModuleLibraryScanner → library::LibraryScanner
           ── NullMediaSession ⇄ PlayerController ← QtMultimediaEngine; ProgressTracker → ProgressRepository
           ── catalog: HttpClient (Network or injected) → LibriVoxProvider, LinkResolver,
           │           DownloadManager (dataDir/downloads = managed library root "Downloads", ADR-011/017)
           └─ backends: App, Settings, Library, Player, Catalog, Downloads, Recommendations (QML singletons)
```
Destruction is explicit and reversed (views → catalog → scanner → player → tracker → engine → … → db).
Singletons are the context's objects (`static create()`, `CppOwnership`); instantiable types find it via
`AppContext::current()`. Model properties are declared `var` (QVariant holding the QAbstractListModel), as
the mock declares them, so Dogear.Ui's ahead-of-time code runs on both (the bytecode-only option is gone).

## A request from QML to the modules
`Library.markFinished(id)` → loaded book? `ProgressTracker::markFinished` + flush : `ProgressRepository`
→ `notifyLibraryChanged()` → coalesced 100 ms → `libraryChanged` → lists/`BookDetails` re-query and update
rows in place (`RoleListModel::setRows` diffs by key role). Undo goes into `App.notices`.
`Player.playCatalogBook(p, key, i)` → known record (`app_state catalogBook.<p>.<key>`)? load : fetch details
→ `ensureStreamBook()` saves a `Stream` record (`catalog://<p>/<key>`, one track per section with its
listen URL, Catalog provenance) → load → chapter i → play. Progress/bookmarks work like any book.
`CatalogBookDetails.download()` → `Downloads` → artefacts → `DownloadManager::enqueue` → finished → scan
of the Downloads root (manifest gives Catalog metadata) → `DownloadsBackend::attach()`: the scan's new
record is removed and the streamed record is relocated onto the downloaded archive (same id, position,
history; cover taken over). `exportTo` runs `Exporter` on a worker thread → `exportFinished`.

## Settings → config (only `src/ConfigMapping.cpp`)
Playback: skips, previous-chapter rule, default speed, speed scope, auto-rewind, interruption rewind,
finished threshold, sleep fade, play-extends-sleep, resume after calls, duck policy, keep-undo. Catalogue:
budget (`storageBudgetGb`), concurrency, allowedNow (offline mode stops; desktop is unmetered, so Wi-Fi-only
has nothing to stop), LinkResolver consent = `privacy/onlineLookups == on` and not offline (ADR-018).
Pushed live on `SettingsStore::changed`. `controls/nextPrevious` is applied in the media-session wiring.

## Threading
GUI thread: backends, player, catalogue callbacks, list queries (paged, a few ms). Library scans run on
the library module's workers; exports on their own `QThread`. Nothing blocks the GUI thread.

## Network (ADR-018)
No request at start-up or on local screens (tested). Requests happen only from catalogue types
(Discover/catalogue pages), streaming and downloads; author links only with consent.

## Debug command line (`dogear --help`)
`--data-dir D`, `--add-root PATH`, `--scan`, `--load-book ID|first`, `--seek MS`, `--route R`, `--size WxH`,
`--screenshot FILE` (after scan/load; exit 1 on any non-audio warning), `--settle MS`.
Shots: `build/app-shots/{home,library,book,now-playing}.png` (fixture copies, xvfb, gstreamer).

## Stubs (correct types, `status: Empty`, no items)
`Recommendations`, `FacetModel`, `PersonDetails`, `SeriesDetails` (incl. `gaps`), `SimilarBooks`,
`Player.nextInSeries`. `App`: high-contrast/reduced-motion/text-scale fixed, insets 0, no media controls.
`Downloads.metered` is always false; `download(allowMetered)` has no effect until the platform module
reports metered networks. Catalogue authors' `personId` is 0 (no local person matching yet).

## Not done yet (honest)
- Streaming playback was not exercised against real servers (no network here); the record, progress
  and the download hand-over are tested with the fake client. No catalogue cover fetching.
- `Downloads.remove()` of a finished file: needs `DownloadManager::remove()` (catalog request).
- `removeBook(id, keepHistory=true)` says "not available yet" (needs a binned state in storage).
- `PlayerController::load` still resolves a global position; `BookTimeline::resolvePosition()` (new)
  keeps the offset in a track of unknown length — playback should switch to it (request below).
- Facets ignored in `BookListModel`; CatalogGenres counts the genres of the newest 100 LibriVox books.
- Android: SAF picker, suspend flush, insets, metered detection. FFmpeg default untested here.

## Requests
- **playback**: in `PlayerController::load`, open `m_timeline.resolvePosition(progress, fps)` instead of
  `toTrackPosition(resolve(...))`, so a resume inside a track of unknown duration keeps its offset.
- **catalog**: `DownloadManager::remove(id)`; per-download "allow metered" (contract `download(allowMetered)`).
- **storage**: binned/hidden records; `setTrackDuration()` instead of load+save; find by external id.
- **library**: a `Locate…`/per-root force scan API is used as `start({root}, true)` after cover reset.
- Done in core this round: `BookTimeline` treats unknown-length tracks (0:00 of an all-unknown book is the
  first track; `resolvePosition()`), `int strength(MetadataSource)` (storage's copy removed).
