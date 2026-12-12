# UI ↔ backend contract (`import Dogear.Backend`)

The QML user interface talks to the rest of the application through one QML
module, **`Dogear.Backend`**, and nothing else. The module has two
interchangeable implementations with the same types, properties, methods,
signals and model roles:

| Implementation | Where | Used for |
|----------------|-------|----------|
| **Real** | C++ view models in `app/backend/` (`QML_ELEMENT` / `QML_SINGLETON`) | The shipped app |
| **Mock** | QML in `ui/mock/Dogear/Backend/` | UI development, QML tests, screenshots — no database, files or network |

This file is the source of truth for both. **Change the contract here first,
then in both implementations.** The UI must never depend on something only one
implementation provides.

## Conventions

1. **Singletons hold app-wide state** (`App`, `Settings`, `Library`,
   `Player`, `Catalog`, `Downloads`, `Recommendations`). **Instantiable
   types hold per-screen state** (`BookListModel`, `BookDetails`,
   `PersonDetails`, …): a page creates one, sets its input properties, and
   binds to its outputs. They are destroyed with the page.
2. Properties are read-only for QML unless marked *rw*. State changes are
   requested through methods; results arrive as property changes or signals.
   **No method blocks and none returns a result that takes I/O to compute.**
3. Lists are item models with the **named roles** documented below;
   delegates declare them as `required property`. All list models also
   expose `count`.
4. Anything asynchronous exposes `status` (`LoadStatus.Idle | Loading |
   Ready | Empty | Error`) and `errorText` (user-presentable, may be empty).
5. Times are milliseconds (`real`), sizes are bytes (`real`), timestamps are
   JavaScript `Date`. Ids are numbers; `0` means none. Catalogue items are
   identified by `providerId` (string) + `bookKey` (string).
6. `coverUrl` values can be assigned to `Image.source` directly and may be
   empty; the UI then draws a generated placeholder from the title.
7. Enumerations are named types (`ReadingStatus.Finished`), never strings or
   bare numbers.
8. All user-visible text produced by the backend is already localised.

## Enumerations

| Type | Values |
|------|--------|
| `LoadStatus` | `Idle, Loading, Ready, Empty, Error` |
| `ReadingStatus` | `NotStarted, InProgress, Finished` |
| `SourceKind` | `Folder, Archive, SingleFile, Stream` |
| `SleepMode` | `Off, Duration, EndOfChapter` |
| `DownloadState` | `None, Queued, Downloading, Paused, Verifying, Completed, Failed` |
| `LinkKind` | `Wikipedia, Wikidata, Website, X, Facebook, Instagram, YouTube, Mastodon, Goodreads, OpenLibrary, LibriVox, InternetArchive, ProjectGutenberg, TextSource, Other` |
| `FacetKind` | `Authors, Narrators, Series, Genres, Topics, AgeGroups, Languages, Tags` |
| `BookSort` | `Title, Author, DateAdded, LastPlayed, Duration, Progress, Series` |
| `NoticeKind` | `Info, Success, Warning, Error` |

## Shared role sets

**Book roles** (every model that lists local books):
`bookId, title, subtitle, authors` (display string)`, narrators, seriesName,
seriesSequence, coverUrl, durationMs, positionMs, progress` (0..1)`,
readingStatus, available` (false = files missing)`, sourceKind, isDownload,
addedAt, lastPlayedAt, remainingMs`.

**Catalogue book roles**: `providerId, bookKey, title, authors, coverUrl,
durationMs, language, year, summary, inLibrary, downloadState,
downloadProgress, reasonText` (only in recommendation lists).

**Link roles**: `kind` (`LinkKind`), `url`, `label`.

**Chapter roles**: `index, title, startMs, durationMs, isCurrent`.

**Bookmark roles**: `bookmarkId, positionMs, note, createdAt, chapterTitle,
isAutomatic`.

## Singletons

### `App`
| Member | Kind | Notes |
|--------|------|-------|
| `name, version` | string | |
| `platform` | string | `"android" \| "linux" \| "windows" \| "other"`; for *capabilities* prefer the flags below |
| `canPickFolders, hasSystemMediaControls` | bool | |
| `firstRun` | bool | True until `completeFirstRun()` |
| `notices` | model | Roles `noticeId, kind, text, actionLabel`; transient app-level messages (snackbars) |
| `openExternal(url)` | method | Opens a link in the system browser (OB-20/21) |
| `pickFolder(purpose)` | method | `purpose`: `"library" \| "export"`. Result via `folderPicked(purpose, url)`; uses the Storage Access Framework on Android |
| `pickImage()` | method | Result via `imagePicked(url)` (OB-12) |
| `dismissNotice(id), triggerNoticeAction(id), completeFirstRun()` | methods | |

### `Settings`
Schema-driven (ADR-015). The schema file is shared by both implementations.
| Member | Kind | Notes |
|--------|------|-------|
| `schema` | var | The parsed settings tree (categories → groups → settings) |
| `showAdvanced` | bool *rw* | |
| `value(key)`, `setValue(key, value)`, `reset(key)`, `resetAll()`, `isDefault(key)` | methods | |
| `changed(key, value)` | signal | |

Instantiable helper: **`Setting { key: "playback/skipForwardSeconds" }`**
with `value` (*rw*, notifies), `defaultValue`, `isDefault`. Use it for
bindings instead of calling `Settings.value()` in expressions.

### `Library`
| Member | Kind | Notes |
|--------|------|-------|
| `bookCount, isEmpty` | int, bool | |
| `scanning, scanProgress, scanStatusText` | bool, real (−1 = indeterminate), string | |
| `roots` | model | Roles `rootId, url, displayName, bookCount, lastScanAt, isDownloads, reachable` |
| `continueListening, recentlyAdded, recentlyFinished` | models | Book roles |
| `missingBooks` | model | Book roles; books whose files disappeared and await a decision (OB-10) |
| `missingPromptPending` | bool | True when the combined "these are gone" prompt should be shown |
| `addRoot(url), removeRoot(rootId), rescan(), cancelScan()` | methods | |
| `resolveMissing(bookIds, keepHistory)` | method | Empty list = all pending. Keeping is the default action in the UI |
| `markFinished(bookId), markUnfinished(bookId), restart(bookId)` | methods | (OB-5) |
| `removeBook(bookId, deleteHistory)` | method | Removes the *record*; never touches files |
| `setCover(bookId, imageUrl), resetCover(bookId)` | methods | (OB-12) |
| `updateBook(bookId, changes)` | method | `changes`: object with any of `title, subtitle, authors[], narrators[], seriesName, seriesSequence, genres[], topics[], ageGroup, language, year, description`. Fields set here become user-locked (OB-16) |
| `addTag(bookId, kind, name), removeTag(bookId, tagId)` | methods | |

Instantiable types:

* **`BookListModel`** — inputs (*rw*): `filterText, readingStatusFilter`
  (−1 = any)`, sort` (`BookSort`)`, descending, personId, seriesId, tagId,
  facetKind + facetValue, includeMissing`. Output: book roles, `count`,
  `status`.
* **`FacetModel`** — inputs: `kind` (`FacetKind`), `filterText`. Roles:
  `facetId, name, bookCount, coverUrl`.
* **`BookDetails`** — input: `bookId`. Outputs: every book role as a
  property, plus `description, language, publisher, year, sizeBytes,
  locationText, genres` (string list)`, topics, ageGroup, tags` (model:
  `tagId, kind, name`)`, authorsModel / narratorsModel` (roles `personId,
  name`)`, seriesId, chapters` (model)`, bookmarks` (model)`, links` (model)`,
  fieldSources` (object: field → human-readable source, e.g. "from file
  tags")`, timesFinished, startedAt, finishedAt, nextInSeries / previousInSeries`
  (objects with `available, bookId, providerId, bookKey, title, coverUrl,
  sequence, isLocal`)`, status`.
* **`PersonDetails`** — input: `personId`. Outputs: `name, biography,
  birthYear, deathYear, portraitUrl, links` (model)`, written` (book
  roles)`, narrated` (book roles)`, status`.
* **`SeriesDetails`** — input: `seriesId`. Outputs: `name, description,
  books` (book roles, ordered by sequence)`, finishedCount, totalCount,
  links, status`.

### `Player`
| Member | Kind | Notes |
|--------|------|-------|
| `hasBook, bookId, providerId, bookKey, isStream` | | What is loaded |
| `title, authors, narrators, coverUrl` | | |
| `playing, buffering, loading, errorText` | | |
| `positionMs, durationMs, progress, remainingMs` | | Book-global timeline; `remainingMs` is wall-clock at the current speed |
| `chapterCount, chapterIndex, chapterTitle, chapterPositionMs, chapterDurationMs` | | |
| `chapters, bookmarks` | models | |
| `speed` *rw*, `minSpeed, maxSpeed, pitchCorrected` | | |
| `volume` *rw* (0..1) | | |
| `skipForwardMs, skipBackMs` | | From settings; the UI labels its buttons with these |
| `sleepMode, sleepRemainingMs` | | |
| `canUndoSeek, undoSeekTargetMs` | | Offered briefly after a jump |
| `nextInSeries` | object | As in `BookDetails`; drives the end-of-book prompt (OB-17) |
| `playBook(bookId)`, `playCatalogBook(providerId, bookKey, sectionIndex)` | methods | Resume position is the backend's job |
| `play(), pause(), toggle(), stop()` | methods | |
| `seek(positionMs), skipForward(), skipBack(), skipBy(deltaMs)` | methods | |
| `nextChapter(), previousChapter(), goToChapter(index)` | methods | |
| `startSleepTimer(minutes), sleepAtEndOfChapter(), extendSleepTimer(minutes), cancelSleepTimer()` | methods | |
| `undoSeek()` | method | |
| `addBookmark(note), updateBookmark(id, note), removeBookmark(id), goToBookmark(id)` | methods | |
| `playNextInSeries()` | method | |
| `bookFinished(bookId), sleepTimerFired()` | signals | |

### `Catalog`
| Member | Kind | Notes |
|--------|------|-------|
| `providers` | model | Roles `providerId, name, summary, homepageUrl, canSearch, canStream, canDownload` |
| `online` | bool | |

Instantiable types:

* **`CatalogSearch`** — inputs: `providerId` (empty = all), `query,
  genre, author, language`. Outputs: catalogue book roles, `count,
  status, errorText, canFetchMore`; methods `fetchMore(), refresh()`.
* **`CatalogBrowse`** — inputs: `providerId, kind` (`"newest" | "popular" |
  "genre" | "author" | "language"`), `value`. Same outputs as `CatalogSearch`.
* **`CatalogGenres`** — input: `providerId`. Roles `name, bookCount`.
* **`CatalogBookDetails`** — inputs: `providerId, bookKey`. Outputs:
  `title, authorsModel` (roles `name, authorKey, links` as list of
  `{kind, url, label}`)`, readers` (string list)`, description, language,
  year, durationMs, sizeBytes, genres, coverUrl, sections` (model: `index,
  title, durationMs, reader`)`, links` (model; includes the book's
  Wikipedia page and text source — available **without downloading**,
  OB-22)`, inLibrary, libraryBookId, downloadState, downloadProgress,
  status, errorText`; methods `stream(sectionIndex), download(),
  cancelDownload()`.

### `Downloads`
| Member | Kind | Notes |
|--------|------|-------|
| `items` | model | Roles `downloadId, providerId, bookKey, bookId` (once in the library)`, title, authors, coverUrl, state, receivedBytes, totalBytes, progress, bytesPerSecond, errorText` |
| `activeCount, usedBytes, budgetBytes` | | |
| `pause(id), resume(id), cancel(id), retry(id), pauseAll(), resumeAll()` | methods | |
| `remove(id)` | method | Deletes the downloaded file from the app's store; listening history is kept |
| `exportTo(id, folderUrl)` | method | Byte-identical copy (OB-14); result via `exportFinished(id, ok, message)` |

### `Recommendations`
| Member | Kind | Notes |
|--------|------|-------|
| `forYou` | model | Catalogue book roles and/or local books (`bookId` > 0) with `reasonText` |
| `upNextInSeries` | model | Same roles |
| `personalised` | bool | False while there is too little history (cold start) |
| `status` | `LoadStatus` | |
| `refresh(), dismiss(providerId, bookKey)` | methods | |

Instantiable: **`SimilarBooks { bookId }`** / **`SimilarBooks { providerId; bookKey }`**
— catalogue book roles + `reasonText`.

## Change log
* v0 — initial contract by the architect. The UI team extends it as screens
  need more; every addition is recorded here.
