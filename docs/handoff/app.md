# Handoff: `app/` (composition root, settings, real `Dogear.Backend`)

Build: `-DDOGEAR_MODULES="core;containers;storage;metadata;playback;catalog;recommend;library;ui;app"`.
Without `ui` the app library and its C++ tests still build (no `dogear` executable, no `tst_app_qml`).
Tests: `tst_app_settings`, `tst_app_backend`, `tst_app_catalog`, `tst_app_recommend` (label `multimedia`),
`tst_app_qml` (label `ui`: every route at two sizes, any QML warning fails; zero HTTP requests on local
screens). Tests never use the network: `AppContext::Options::http` takes the catalog `FakeHttpClient`.

## Object graph (`src/AppContext`, one per process, created before the QML engine)
```
AppContext ── SettingsStore (schema resource + QSettings)
           ── storage::Database (AppLocalDataLocation/dogear.sqlite, WAL, synchronous=NORMAL) + repositories
           ── CompositeFileAccess{LocalFileAccess} ── ContainerMediaOpener
           ── library::CoverStore (dataDir/covers) ── ModuleLibraryScanner → library::LibraryScanner
           ── NullMediaSession ⇄ PlayerController ← QtMultimediaEngine; ProgressTracker → ProgressRepository
           ── catalog: HttpClient → LibriVoxProvider, LinkResolver, DownloadManager (dataDir/downloads,
           │           a managed library root "Downloads", ADR-011/017)
           ── RecommendationService (recommend: SeriesNavigator, ContentBasedRecommender, planAutoDownloads)
           └─ backends: App, Settings, Library, Player, Catalog, Downloads, Recommendations (QML singletons)
```
Destruction is explicit and reversed (views → service → catalogue → scanner → player → … → db).
Singletons are the context's objects (`create()`, `CppOwnership`); instantiable types use
`AppContext::current()`. Model properties are `var` (QVariant holding the model), as the mock declares them.

## Request flows
- `Library.markFinished(id)` → loaded? tracker : `ProgressRepository` → `notifyLibraryChanged()` (100 ms
  coalescing) → lists re-query and update rows in place. Undo goes into `App.notices`.
- `Library.removeBook(id, false)` → `BookRepository::setBinned` (hidden, history kept, Undo; revived by
  `relocate`/`setAvailability(Present)` when its files are found again; purged after 30 days at start-up).
- `Player.playCatalogBook` → `Stream` record (`catalog://<p>/<key>`) → load → chapter → play. A finished
  download of it is scanned and `DownloadsBackend::attach()` moves the record onto the archive (same id).
  `Downloads.remove` → `DownloadManager::remove` (our file + manifest only) → rescan marks it missing.
- End of book: `PlayerController::bookFinished` → `RecommendationService::series(id, {sleep timer ran,
  autoplayed in a row})` → `AutoplayNext` starts the next local book, `OfferNext` posts "Up next … / Play".
- Recommendations: worker thread builds history (`makeListeningRecord` + events), taste profile, local
  unstarted candidates and cached catalogue candidates → `ContentBasedRecommender` → rows on the GUI thread
  (book roles + catalogue roles + `reasonText`). Refresh: start-up, scans, library changes (2 s debounce),
  finishes, dismiss. Catalogue candidates (`suggestCatalogQueries` → LibriVox Author/Genre/Newest, max 3
  queries per session) only after the listener opened a catalogue page or set online lookups "on".
  Dismissed keys, the auto-download keys and declined keys live in `app_state`.
- Auto-download: `planAutoDownloads` after progress saves (≤ every 30 s) and finishes; plan executed via
  `Downloads.download`. LibriVox sizes are unknown before download, so recommended books never qualify
  (the planner never fetches unknown sizes); series books are mostly local. Off by default.

## Settings → config (only `src/ConfigMapping.cpp`)
Playback (skips, rewind, speed scope, finish threshold, sleep, interruptions, undo); catalogue (budget,
concurrency, offline mode, link consent); auto-download (`downloads/auto*`, new: `autoSeriesAhead`,
`autoSuggestionCount`, `autoBudgetGb`); series (`series/offerNext`, `autoplayNext`, new: `autoplayStopAfter`,
`includeNovellas`). Action `recommend.resetDismissed` works.

## Threading and network
GUI thread: backends, player, catalogue callbacks, list queries. Workers: library scans, recommendation
ranking, exports. No request at start-up or on local screens (tested twice); a fresh install fetches no
recommendations until allowed (tested).

## Debug command line (`dogear --help`)
`--data-dir`, `--add-root`, `--scan`, `--load-book ID|first`, `--seek MS`, `--route R`, `--size WxH`,
`--screenshot FILE`, `--settle MS`. Shots: `build/app-shots/`.

## Stubs
`FacetModel`, `PersonDetails` (empty). `App`: accessibility/text-scale fixed, insets 0, no media controls.
`Downloads.metered` false; `download(allowMetered)` has no effect until metered networks are known.

## Not done yet (honest)
- Series gaps carry sequence numbers only: LibriVox has no series data to fill catalogue keys.
- Per-series autoplay (`EndOfBookState::seriesAutoplay`) not stored; "because you listened to" shelves
  not exposed (no contract member). Catalogue candidates are kept per session only.
- Automatic downloads' used bytes are not tracked (0 passed to the planner).
- Streaming not exercised against real servers; no catalogue cover fetching.
- Android: SAF picker, suspend flush, insets, metered detection. FFmpeg default untested here.

## Changes made in other modules this round (each with tests)
- playback: `PlayerController::load` opens `BookTimeline::resolvePosition()` when the resume track's
  duration is unknown (`resumesAtTheOffsetInATrackOfUnknownDuration`).
- catalog: `DownloadManager::remove(id)` / `removeFinishedFile(url)` (only a regular file in the download
  directory with our manifest; test `removeDeletesOnlyTheFinishedFileAndItsManifest`).
- storage: `setBinned/listBinned/purgeBinned`; `relocate`/`setAvailability(Present)` unbin;
  `findByFingerprint` finds binned records last; a saved position > 0 is stored as InProgress (`tst_storage_bin`).

## Requests
- **playback/product**: a saved position now means InProgress immediately (coordinator decision);
  LR-RES-8's "10 s before a book counts as started" now applies to `lastPlayedAt` ordering only.
- **catalog**: sizes for LibriVox archives before download (IA metadata) would enable auto-downloads.
- **library**: books of a binned record still appear in `missingBooksFound` if their files vanish.
