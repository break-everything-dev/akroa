# Handoff: `app/` (composition root, settings, real `Akroa.Backend`)

Build: `-DAKROA_MODULES="core;containers;storage;metadata;playback;catalog;recommend;library;ui;app"`.
Without `ui` the app library and its C++ tests still build (no `akroa` executable, no `tst_app_qml`).
Tests: `tst_app_settings`, `tst_app_backend`, `tst_app_catalog`, `tst_app_recommend` (label `multimedia`),
`tst_app_qml` (label `ui`: every route at two sizes, any QML warning fails; zero HTTP requests on local
screens). Tests never use the network: `AppContext::Options::http` takes the catalog `FakeHttpClient`.

## Object graph (`src/AppContext`, one per process, created before the QML engine)
```
AppContext ── SettingsStore (schema resource + QSettings)
           ── storage::Database (AppLocalDataLocation/akroa.sqlite, WAL, synchronous=NORMAL) + repositories
           ── catalog::NetworkPolicy (offline mode + known servers, ADR-030)
           ── CompositeFileAccess{LocalFileAccess} ── ContainerMediaOpener ── StreamGate (asks the policy)
           ── library::CoverStore (dataDir/covers) ── ModuleLibraryScanner → library::LibraryScanner
           ── platform::createMediaSession() ⇄ PlayerController ← QtMultimediaEngine; ProgressTracker → ProgressRepository
           ── catalog: GuardedHttpClient → LibriVoxProvider, LinkResolver, DownloadManager (dataDir/downloads,
           │           a managed library root "Downloads", ADR-011/017)
           ── RecommendationService (recommend: SeriesNavigator, ContentBasedRecommender, planAutoDownloads)
           └─ backends: App, Settings, Library, Player, Catalog, Downloads, Recommendations (QML singletons)
```
Singletons are the context's objects (`create()`, `CppOwnership`); instantiable types (`BookListModel`,
`BookDetails`, `FacetModel`, `PersonDetails`, `SeriesDetails`, `SimilarBooks`, `Setting`, catalogue
types) use `AppContext::current()`. Model properties are `var` (QVariant holding the model).

## Request flows
- `Library.markFinished(id)` → loaded? tracker : `ProgressRepository` → `notifyLibraryChanged()` (100 ms
  coalescing) → lists re-query and update rows in place. Undo goes into `App.notices`.
- Finished books (QA-3): start-up and selection load them **where they were** (the playback config's
  `finishedBookReopensAtStart` is false); `Player.play()` on a finished book reloads it as a re-listen
  from 0:00 with the old place one undo away.
- `App.pickFolder/pickImage`: `QFileDialog`, result from `accepted` + `selectedUrls()` (native and Qt's
  own dialog, QA-1) → `folderPicked` → UI → `Library.addRoot` (notice "Added …", scan).
- `Library.removeBook(id, false)` → `BookRepository::setBinned` (hidden, history kept, Undo; revived when
  the files are found again; purged after 30 days). `true` deletes record and history.
- Scans: `lastScanSummary` `{newCount, updatedCount, relocatedCount, missingCount, failedCount,
  failures[{name, reason}]}`; `scanFailed` only when something could not be read; notices only for
  changes or failures, never for "up to date" (QA-8/9). `rescanRoot(id)` scans one folder.
- Streaming / downloads: `Stream` record `catalog://<p>/<key>`; a finished download is scanned and the
  streamed record moves onto it (same id). `Downloads.remove` → `DownloadManager::remove` + rescan.
- Every network path asks `networkPolicy()`: catalogue and downloads (`GuardedHttpClient`), QML images
  (`ImageNetwork`, installed on the engine in `main.cpp`) and audio streams (`StreamGate`). Turning offline
  mode on also closes a stream that is open. A stream is requested only by `Player.play()`, not when the
  last book is restored.
- Series end-of-book (ADR-021) and recommendations: see `src/RecommendationService.*` (ranking on a
  worker). Catalogue candidates are fetched, at most three queries per start, only while
  `series/suggestionsFromLibriVox` is on (ADR-031); automatic downloads pick from those and estimate the
  archive's size from its length. LibriVox has no series data, so "next in series" is never downloaded.

## Roles and members added for the QA round (contract v3)
Book roles `offline` (root unreachable; `available` stays true), `formatText` ("MP3 · 3 files", "ZIP
archive · 2 MP3 files"), `locationHint` (folder/archive name). Roots role `offline`. `BookDetails`:
`offline`, `formatText`, `locationHint`, `canShowInFileManager`; `App.showInFileManager(url)` opens the
containing folder (desktop). `BookListModel`: facet filtering (name or `facetId`) for Authors, Narrators,
Series, Genres, Topics, AgeGroups, Tags (storage queries) and Languages (in memory), `sourceFilter`
(downloads root / not), `count` = all matching books (rows are still paged). `FacetModel` and
`PersonDetails` are real (storage facets; links via `LinkResolver` only with consent). `Player`:
`errorText` names part and file and says the place is saved, `errorCanSkip`, `skipFailedTrack()`.
`CatalogBookDetails`: `Error` + `errorText` offline, `retry()`, `sizeBytes = -1` (unknown before the
archive is fetched). Catalogue `language` input: LibriVox has no language filter, so results are filtered
in the app by their BCP 47 language (empty = device languages, `"*"` = any; unknown languages are kept).

## QA-10 (seek lands at 6896 ms): not the engine
It is the playback end guard: a seek never lands in the last 5 s, capped at a quarter of the book; the
fixture book is 9194 ms, so 9194 − 2298 = 6896. Reproduced exactly in
`tst_playercontroller::seeksNearTheEndOfAShortBookStopAtTheEndGuard`; GStreamer is not involved. Since a
finish needs ≥ 10 s heard after a jump, the guard could be limited to skips (product decision).

## Settings → config (only `src/ConfigMapping.cpp`)
Playback, catalogue (budget, concurrency, offline mode, author links), auto-download, series navigation,
what a scan leaves out, bedtime. A key in the schema that no code reads fails `tst_app_settings`.

## Start-up options (`akroa --help`, `app/main.cpp`)
For users: `--data-dir FOLDER` keeps database, covers, downloads, backups and settings (`Akroa.conf`) in one
folder; not on Android. Only with `AKROA_TEST_HOOKS` (dev and asan presets, CI's emulator test):
`--add-root`, `--scan`, `--load-book ID|first`, `--play`, `--seek MS`, `--route R`, `--size WxH`,
`--screenshot FILE`, `--settle MS`. `tst_app_startup` starts the program with them.

## Not done yet (honest)
- Unfinish after a re-listen across restarts returns to 0:00 (the old place is an in-session undo only);
  a stored position-before-finish would need a storage migration.
- Facet `coverUrl` is empty; person biography/portrait are filled only when stored.
- Series gaps carry sequence numbers only (no catalogue series data).
- Streaming not exercised against real servers. Android integration (SAF picker, suspend flush, insets,
  metering, media session): `docs/handoff/platform.md`.

## Changes in other modules (with tests), cumulative
playback: resume offset in unknown-length tracks; QA-10 test. catalog: `DownloadManager::remove`.
storage: binned books (`setBinned/listBinned/purgeBinned`). core: `BookTimeline::resolvePosition`, `strength()`.
