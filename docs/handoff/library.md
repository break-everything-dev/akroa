# Handoff: `akroa::library`

Folders, files and archives → books in the database, kept right over time (OB-1, OB-10–14, OB-16).
Headers `modules/library/include/akroa/library/`; tests `modules/library/tests` (`ctest -R tst_library`).

## API
```cpp
LibraryConfig cfg{.coverDirectory = dataDir + u"/covers"_s};   // + sample size, concurrency, evidence switches
CoverStore covers(files, *db, cfg);                              // thread-safe; app owns it
LibraryScanner scanner(files, *db, covers, cfg, &clock);         // GUI-thread object, scans on a worker
connect(&scanner, &LibraryScanner::finished, …);                 // ScanSummary: new/duplicates/updated/relocated/
connect(&scanner, &LibraryScanner::missingBooksFound, …);        //   revived/missing/unchanged/failed, failures,
scanner.start();                 // all enabled roots; ScanRequest{.roots, .force}   offlineRoots, missingBooks
scanner.cancel();                // finished() still comes, cancelled = true, nothing marked missing
covers.setUserCover(bookId, imageUrl);  covers.resetToAutomatic(bookId);  covers.collectGarbage(now);
Fingerprinter(64 * 1024).track(device);  Fingerprinter::book(trackFps);   // also used by "Locate…" later
```
Signals (`started`, `progressChanged(ScanProgress)`, `libraryChanged`, `missingBooksFound`, `finished`) are
emitted on the scanner's own thread. `start()` while running queues one merged request. `scanBlocking()` runs
on the caller's thread (tests/tools). Logging category `akroa.library`.

## Fingerprint format v1 (persistent; `Fingerprinter.h` is normative)
* Track `t1-` + 32 hex of SHA-256(u32le n, u64le L, samples). n = 64 KiB. Audio range skips ID3v2(+footer),
  FLAC metadata blocks, trailing ID3v1/APEv2; MP4 = first top-level `mdat` payload; other formats whole file.
  L ≤ 3n → whole range; else n bytes at begin, at begin + alignDown((spanEnd − begin − n)/2, 4096), at end − n.
  Reads are forward-only except one short tail step, so 7z/tar.gz entries need no re-decode.
* Book `b1-` + 32 hex of SHA-256 of the track fingerprints **sorted**, '\n'-joined (deviation from "in play
  order": order comes from tags/cue later and may change; identity must not).
* Tested equal: loose, stored ZIP, deflated ZIP, 7z, tar.gz; MP3/FLAC/M4B re-tag invariant. Ogg/Opus/WMA/WAV
  re-tags change it (caught by the partial/same-place rules below).

## Reconciliation (`src/ScanJob.cpp`, one mutex around every decision)
1. Same place (location key = folder/file URL, or archive URL + `#` + common dir / single entry) and same
   sizes+mtimes of all files (archives: archive + manifest size/mtime) → **unchanged**, nothing read.
2. Same place, changed: same book fingerprint, or ≥ 50 % shared tracks, or same file names → **update**
   in place (re-read, re-merge). Otherwise it is another book; the old record follows the rules below.
3. Exact fingerprint elsewhere: a Missing record → **revive**; a record whose place is provably gone (stat
   NotFound and its root reachable) → **relocate** (`BookRepository::relocate`, tracks mapped by fingerprint,
   no tag reads). Records under offline roots are never "gone".
4. Exact match still present → **duplicate**: a separate new record (no silent history merge), counted.
5. Partial overlap (`candidatesByTrackFingerprints`), shared ≥ `partialMatchThreshold` (0.5) × larger track
   list, record missing or gone → revive/relocate **and** re-read. Else **new**.
6. After all requested roots, if not cancelled: Present books of each *reachable scanned* root not seen →
   Missing, one batch. Spared: books below unlistable dirs, nested roots, unreadable/corrupt archives.
   Unreachable root → `setReachable(false)`, `offlineRoots`, nothing else changes (ADR-019).
New/changed books: tags of every file (durations, chapters), pictures from the first 2 files, book evidence
from first 4 + last; sidecars, path, LibriVox, `<file>.akroa.json` manifest (Catalog source, own small
parser) → `MetadataMerger` with stored provenance; locked fields restored again after merge; user cover
kept. Scan signatures live in `app_state` (`library.scanSignature.<bookId>`).

## Threading
Scan thread + `concurrency − 1` helpers (default 2 total) share items; storage per-thread connections.
FileAccess, Database, CoverStore must outlive the scanner; its destructor cancels and joins.

## App switch (replace `SimpleLibraryScanner`)
`class ModuleLibraryScanner final : public app::LibraryScanner` owning `library::LibraryScanner`:
`start()→start()`, `cancel()`, `isRunning()`; forward `started`, `libraryChanged`; `progressChanged(p)` →
`progressed(p.fraction(), tr("Scanning %1…").arg(p.rootName))`; `finished(s)` → app summary: rootsScanned =
scannedRoots.size(), rootsOffline = offlineRoots.size(), booksSeen = unchanged + changedBooks(), added =
newBooks, relocated = relocated + revived, updated, duplicates, newlyMissing = missing, unreadable = failed,
cancelled. Use `missingBooksFound` for the combined OB-10 prompt. AppContext owns a `CoverStore`
(`dataDir/covers`), runs `collectGarbage(now)` when idle, and after `resetToAutomatic` starts a scan of that root.

- `LibraryConfig::excludedFolderNames` / `openArchives` leave folders and archives out of a scan. Books already
  known there are spared, not marked missing; managed downloads ignore both.

## Not done yet
* LR-LIB-12: duplicates are separate records, not one book with two locations (needs storage support).
* LR-LIB-1 split/merge corrections, LR-LIB-15 exclusions, LR-MIS-7 incomplete books, LR-MIS-3 "Locate…" API.
* Lone file in a folder is a Folder book (BookGrouping); SingleFile kind is untested by fixtures.
* Manifest parser and LibriVox evidence are not exercised by a scan test; catalogue cover URLs not fetched.
* Full-content verification hash (ADR-007 "on demand"); stale `app_state` signature keys after deletes.
* Cover GC sees book covers only. ASan/UBSan not run. No 2,000-book performance run.

## Change requests
* storage: a `scan_signature` column (or bulk get) instead of per-book `app_state`; alternate book locations
  for LR-LIB-12; `findAllByFingerprint` (today: `candidatesByTrackFingerprints` + `find`).
* metadata: `EvidenceKind::CatalogManifest` (manifest rides on `LibriVox` kind with Catalog source).
* core: `FileEntry`-style `Track::modified` would let signatures live with tracks.
* Build: imported `ZLIB::ZLIB`/`LibArchive::LibArchive` are directory scoped; `modules/library/CMakeLists.txt`
  re-finds them so its test executables link. A GLOBAL import in containers would make that unnecessary.
