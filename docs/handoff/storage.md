# Handoff: `modules/storage`

SQLite persistence for Dogear (ADR-005). The only module with SQL; public headers do not include QtSql.
Tests: `modules/storage/tests`; `tst_storage_scale` (`slow`) runs 2,000 books, `DOGEAR_STORAGE_SCALE_BOOKS=20000`
for full size: title page 7 ms, search 2 ms, author page 14 ms, by person 78 ms (Debug, this VM).

## API at a glance (`#include <dogear/storage/...>`)
Everything returns `Result<T>`. Repositories are stateless, **thread-safe** and take a `Database &`.
Progress, bookmarks and history repositories take an optional `ListenerId` (default 1, ADR-020).

```cpp
auto db = Database::open({.filePath = dataDir + "/dogear.sqlite"});   // Corrupt / Unsupported / Io
ProgressRepository progress(*db.value());           // implements dogear::ProgressStore
progress.save(p);  progress.load(bookId);  progress.appendEvent(e);
progress.markFinished({a, b}, now);  progress.markUnfinished({a}, now);  auto c = progress.restart(a, now);  // c.before = undo
BookmarkRepository(*db).add(bm);  /* update, remove, find, listForBook */
HistoryRepository(*db).listForBook(id);  /* listRecent(n), listBetween(from, to) */
BookRepository books(*db);
auto rec = books.save(record);                      // BookRecord = book + tracks + chapters + provenance
books.list({.text = u"austen"_s, .status = ReadingStatus::InProgress, .limit = 50});
books.continueListening(20);  books.recentlyAdded(20);  books.recentlyFinished(20);
books.booksInSeries(seriesId);  books.booksByPerson(personId, ContributorRole::Narrator);
books.findByFingerprint(fp);  books.relocate(id, location);  books.setAvailability(ids, Availability::Missing);
books.listMissing();  books.removeWithHistory(id);  books.candidatesByTrackFingerprints(trackFps);
LibraryRootRepository(*db).setReachable(rootId, false, now);   // offline != missing (ADR-019)
PersonRepository(*db).upsertByName(person);  SeriesRepository(*db).listWithBookCounts();  TagRepository(*db).upsert(kind, name);
ProvenanceRepository(*db).set(bookId, {u"title"_s, MetadataSource::Sidecar, 0.9, false});  // Conflict if weaker/locked
AppStateRepository(*db).set(appstate::LastPlayedBook, qint64(id.value()));
db.value()->transaction([&]() -> Result<void> { ...; return ok(); });   // nests via savepoints
db.value()->snapshotTo(path);  db.value()->checkpoint();  db.value()->checkIntegrity();
```

## Schema (version 1, `src/SchemaV1.cpp`)
`library_roots` (+`reachable`, `last_seen_at`) · `books` (all `Book` fields + `sort_key`, `author_sort_key`,
`search_text`, `binned_at`) · `tracks` · `chapters` · `people` (+`name_key` unique) · `person_aliases` ·
`book_contributors` · `series` · `book_series` (`sequence` text + `sequence_sort` REAL) · `tags` (unique
kind+name_key) · `book_tags` · `{book,person,series}_external_ids` · `{book,person,series}_links` ·
`book_field_provenance` · `progress` (PK listener+book; `status_before_finish`, `finished_at_before_finish`,
`set_aside`) · `bookmarks` · `listening_events` · `app_state` (typed key/value).
Times are UTC epoch ms, URLs `QUrl::FullyEncoded`, enums stored as pinned codes (`src/Codes.h`).
Deleting a book cascades to everything hanging off it; deleting a root sets `books.library_root_id` NULL.
Search: accent/case-folded `search_text` + `LIKE` (no FTS dependency). Book ids never reused (AUTOINCREMENT).

## Durability and pragmas (why)
* `journal_mode=WAL`: readers never block the progress writer; commits are appends.
* `synchronous=NORMAL` (default since ADR-028, `DatabaseConfig::synchronous`): a process kill loses
  nothing (the crash-safety test kills the writer with SIGKILL); an OS crash or power cut may lose the
  last few seconds but never corrupts. FULL (fsync every commit) is available: 0.32 ms/save on Linux
  CI but ~54 ms on the Windows runner, too slow for a save every few seconds on the GUI thread.
* `foreign_keys=ON`, `busy_timeout=5000`, `temp_store=MEMORY`, `journal_size_limit=8 MiB`.
* Write transactions first take the Database's in-process writer lock (writers queue fairly instead of
  racing SQLite's busy handler, which on slow disks once refused a save), then `BEGIN IMMEDIATE`; the
  busy timeout still covers other processes.
* Startup: `quick_check`. A file that is corrupt or not ours (`application_id` "DGER") is renamed to
  `<file>.corrupt-<UTC stamp>` (plus -wal/-shm) and `Corrupt` is returned with
  `OpenReport::quarantinedPath`; never deleted. A newer `user_version` returns `Unsupported` untouched.
* Proven by `tst_storage_crashsafety`: a helper saves in a loop and is SIGKILLed at 5 points; the DB
  reopens, passes `integrity_check` + `foreign_key_check`, and holds every acknowledged position.

## Threading
One QSQLITE connection per thread, named `dogear-<db#>-<thread>`, opened on first use, closed when the
thread exits (thread_local hook) or when the `Database` is destroyed. Never share a `Transaction` across
threads. Keep write transactions short: the player's save waits behind them. `Database` must outlive
repositories and no call may be in flight when it is destroyed.

## Adding a migration
1. Write `Result<void> migrateToV2(Session &)` in a new `src/SchemaV2.cpp`; never edit `SchemaV1.cpp`.
2. Append `Migration{2, "what"_L1, &migrateToV2, /*foreignKeysOff*/ false}` in `src/Migrations.cpp`.
   Each migration runs in one transaction with the `user_version` bump; table rebuilds set `foreignKeysOff`.
3. `tst_storage_migrations` automatically checks "old DB + migrations == fresh DB"; add a data test by
   copying `dataSurvivesAFutureMigration` (open at v1 with `DatabaseAccess::open(config, plan)`).
4. The app should pass `preMigrationSnapshotDirectory` so a verified copy is taken before migrating.

## Not done yet (honest list)
* Merging two people (`person_aliases` table exists and is honoured by lookups; no merge operation).
* History aggregates (time per book/author/genre, finish counts) and compaction of `Played` events.
* Scheduled snapshots are app policy; the mechanism (`snapshotTo`, pre-migration snapshot) exists.
* Records bin with 30-day restore (LR-MIS-5): `books.binned_at` column exists, unused.
* Position history for undo (LR-RES-7) is not stored; Seeked events can carry it if the player appends them.
* `BookRepository::save` stores scalar values as given; it protects provenance locks, but the metadata
  merger must call `ProvenanceRepository::canSet()` before overwriting a user-edited value.
* ASan/UBSan run not done by me (coordinator runs `build/agent-storage-asan`).
* `author_sort_key` is computed at book save; renaming a person does not refresh it until the book is saved.

## Requests for `core`
* `ReadingStatus`/`Progress` has no "set aside" (LR-RES-11); stored as `progress.set_aside`, exposed via
  `ProgressRepository::setAside()` and `LibraryEntry::setAside`. Consider `Progress::setAside`.
* `Availability` lacks offline (ADR-019); handled at root level (`LibraryRootRepository::status`,
  `LibraryEntry::offline`). Fine as is; a third state would simplify UI code.
* `Track::index`/`Chapter::index` duplicate list position; storage renumbers them to the list order.
* `MetadataSource` strength is implied by enum order only; an explicit `strength()` in core would let
  `metadata` and `storage` share one definition (storage has its own in `src/BookStore.cpp`).
