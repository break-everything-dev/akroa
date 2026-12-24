# UI ↔ backend contract (`import Akroa.Backend`)

The QML user interface talks to the rest of the application through one QML
module, **`Akroa.Backend`**, and nothing else. The module has two
interchangeable implementations with the same types, properties, methods,
signals and model roles:

| Implementation | Where | Used for |
|----------------|-------|----------|
| **Real** | C++ view models in `app/backend/` (`QML_ELEMENT` / `QML_SINGLETON`) | The shipped app |
| **Mock** | QML in `ui/mock/Akroa/Backend/` | UI development, QML tests, screenshots — no database, files or network |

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

**Chapter roles**: `index, title, startMs, durationMs, isCurrent, isPlayed` (ends before the position).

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
| `systemColorScheme` | string | `"light" \| "dark" \| "unknown"`; the OS appearance (QStyleHints on 6.5+, Android configuration, else palette) |
| `systemHighContrast, systemReducedMotion` | bool | OS accessibility preferences |
| `systemTextScale` | real | OS font scale (Android font scale; 1.0 on desktop) |
| `touchPrimary` | bool | Start-up hint that a touch screen is the main input (from `QInputDevice`, not the OS name); the UI then follows the input actually used |
| `insetTop, insetBottom, insetLeft, insetRight` | real | Safe-area insets in dp (status bar, gesture bar, cut-outs); Qt 6.4 has no SafeArea type |
| `windowState` | var | `{x, y, width, height, maximized}` saved last time, or `{}` (desktop) |
| `saveWindowState(state)` | method | Called by the UI when the window closes |
| `dismissNotice(id), triggerNoticeAction(id), completeFirstRun()` | methods | |

### `Settings`
Schema-driven (ADR-015). The schema file is shared by both implementations.
| Member | Kind | Notes |
|--------|------|-------|
| `schema` | var | The parsed settings tree (categories → groups → settings) |
| `showAdvanced` | bool *rw* | |
| `value(key)`, `setValue(key, value)`, `reset(key)`, `resetAll()`, `isDefault(key)` | methods | |
| `changed(key, value)` | signal | |
| `runAction(actionId)` | method | Runs a schema `action` (e.g. `library.rescan`, `data.backup`). Ids starting with `ui.` are handled by the UI (navigation) and never reach the backend |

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
  facetKind + facetValue, includeMissing, missingOnly` (only books whose files
  are missing)`. Output: book roles, `count`, `status`.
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
  sequence, isLocal`)`, hasCustomCover` (the user picked the cover; enables “Use the
  original cover”)`, status`.
* **`PersonDetails`** — input: `personId`. Outputs: `name, biography,
  birthYear, deathYear, portraitUrl, links` (model)`, written` (book
  roles)`, narrated` (book roles)`, status`.
* **`SeriesDetails`** — input: `seriesId`. Outputs: `name, description,
  books` (book roles, ordered by sequence)`, finishedCount, totalCount,
  links, gaps` (list of `{sequence, title, providerId, bookKey}` for books of the
  series not in the library; catalogue keys empty when no free source has one)`, status`.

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
| `sleepMode, sleepRemainingMs, sleepDurationMs` | | `sleepDurationMs`: the length the timer was set or extended to |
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
| `providers` | model | Roles `providerId, name, summary, homepageUrl, canSearch, canStream, canDownload, searchHint` (one localised line on how this provider's search matches, e.g. LibriVox: title beginnings and author surnames) |
| `online` | bool | |

Instantiable types:

* **`CatalogSearch`** — inputs: `providerId` (empty = all), `query,
  genre, author, language`. Outputs: catalogue book roles, `count,
  status, errorText, canFetchMore`; methods `fetchMore(), refresh()`.
* **`CatalogBrowse`** — inputs: `providerId, kind` (`"newest" | "popular" |
  "genre" | "author" | "language"`), `value`. Same outputs as `CatalogSearch`.
* **`CatalogGenres`** — input: `providerId`. Roles `name, bookCount`.
* **`CatalogBookDetails`** — inputs: `providerId, bookKey`. Outputs:
  `title, authorsModel` (roles `name, authorKey, personId` (local person or 0)`, links` as list of
  `{kind, url, label}`)`, readers` (string list)`, description, language,
  year, durationMs, sizeBytes, genres, coverUrl, sections` (model: `index,
  title, durationMs, reader`)`, links` (model; includes the book's
  Wikipedia page and text source — available **without downloading**,
  OB-22)`, inLibrary, libraryBookId, downloadState, downloadProgress,
  status, errorText`; methods `stream(sectionIndex), download(allowMetered),
  cancelDownload()`. `download(false)` on mobile data with “Wi-Fi only” on queues
  the book until an unmetered network (the UI asks first); `download(true)` starts now.

### `Downloads`
| Member | Kind | Notes |
|--------|------|-------|
| `items` | model | Roles `downloadId, providerId, bookKey, bookId` (once in the library)`, title, authors, coverUrl, state, receivedBytes, totalBytes, progress, bytesPerSecond, errorText, statusText` (localised one-liner such as “Waiting for Wi-Fi”, “In your library”) |
| `metered` | bool | The current connection is mobile data / metered |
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
* v1 — UI/UX lead (2026-12-13), implemented in the mock:
  * `App`: `systemColorScheme`, `systemHighContrast`, `systemReducedMotion`,
    `systemTextScale`, `touchPrimary`, `insetTop/Bottom/Left/Right`,
    `windowState`, `saveWindowState(state)` — themes follow the OS, insets
    replace SafeArea on 6.4, desktop window geometry is restored.
  * `Settings.runAction(actionId)`; `ui.*` action ids stay in the UI.
  * `BookListModel.missingOnly`; `BookDetails.hasCustomCover`;
    `Player.sleepDurationMs`; chapter role `isPlayed`.
  * Enumerations: the mock declares each as a QML type with `enum Value {…}`;
    the real backend should use `Q_NAMESPACE` + `QML_NAMED_ELEMENT(<Name>)` +
    `Q_ENUM_NS` so `ReadingStatus.Finished` resolves the same way.
  * Schema fields the settings UI reads beyond `SCHEMA.md`: `keywords`
    (search synonyms), `buttonText` (action button label), `confirm`
    (confirmation text for an action). `SCHEMA.md` should document them.
  * Mock-only (not contract): `MockScenario`, members starting with `_`.
* v2 — UI/UX lead (2026-12-13):
  * **Models**: every list is a C++ `QAbstractItemModel`; the UI uses only `count`,
    `rowCount()` and roles (never ListModel API such as `get()`). The mock now
    backs all lists with a C++ `MockListModel` (module `Akroa.MockSupport`) and
    declares model-valued properties as `var`, so `Akroa.Ui` is no longer
    compiled against `QQmlListModel`; `tst_models.qml` guards this.
  * `Catalog.providers` role `searchHint`; `CatalogBookDetails.download(allowMetered)`
    and authors role `personId`; `Downloads.metered`, items role `statusText`;
    `SeriesDetails.gaps`.
* v3 — fix round after the QA review (`docs/review/qa-report.md`), set by
  the PM so the backend and UI can change in parallel:
  * **Book roles**: `offline` (bool — the book's library folder is
    unreachable; distinct from `available == false`, QA-6), `formatText`
    (e.g. "MP3 · 3 files", "M4B · 1 file", "ZIP archive · 57 MP3 files"),
    `locationHint` (short folder or archive name, to tell copies apart, QA-18).
  * **`BookDetails`**: `formatText`, `sizeBytes` (already listed) filled for
    real, `canShowInFileManager` (bool); **`App.showInFileManager(url)`**.
  * **`Library`**: `rescanRoot(rootId)`; roots model gains roles `offline`
    (bool) and `bookCount` (filled); `lastScanSummary` (object:
    `{newCount, updatedCount, relocatedCount, missingCount, failedCount,
    failures: [{name, reason}]}`), `scanFailed(summary)` signal raised only
    when `failedCount > 0` (QA-8). Routine "up to date" results raise **no
    notice** (QA-9); notices are for results that changed something or need
    attention.
  * **`BookListModel`**: `facetKind` + `facetValue` filtering works for
    Authors, Narrators, Series, Genres, Languages, Tags (QA-5);
    `sourceFilter` (int: −1 any, 0 local only, 1 downloads only);
    `includeMissing` honoured; `count` reflects the filtered set (QA-21).
  * **`FacetModel`**: real, for every `FacetKind`.
  * **`PersonDetails`**: `written`/`narrated` list the person's books in the
    library (QA-4); `links` and `biography` filled when known (empty is fine).
  * **`Player`**: `errorText` names the file and says the place is saved
    ("Chapter 3 (03 - Chapter 3.mp3) could not be played. Your place is
    saved."), new `errorCanSkip` (bool) and `skipFailedTrack()` (QA-7).
  * **`CatalogBookDetails`**: when the request fails (offline), `status`
    is `Error` with `errorText` and `retry()`; `sizeBytes` is −1 when the
    size is not known before download — the UI shows "size unknown", never
    "0 MB" (QA-11).
  * **`CatalogSearch` / `CatalogBrowse`**: input `language` honoured
    (default: the device languages); the UI offers a language filter (QA-15).
* v3 notes from the UI (2026-12-13): implemented in the mock as written. The
  UI passes `CatalogSearch/CatalogBrowse.language` as `""` (the device's
  languages, the default) or `"*"` (all languages), otherwise a language
  name as catalogue rows report it. `App.showInFileManager(url)` receives a
  `file://` URL built from `BookDetails.locationText`; a `locationUrl`
  property on `BookDetails` would be cleaner (request, not required).
* Schema format (2026-12-13, UI-only, no backend change): a `choice` entry
  may carry `platforms` (offered only there, like a setting's `platforms`);
  `dependsOn` may use `notEquals` instead of `equals`. New theme choice
  `appearance/theme = "systemColors"` (Linux, Windows): the UI derives its
  colours from Qt's application palette (`SystemPalette`); `appearance/accent`
  is disabled, not reset, while it is chosen. `SettingsStore` already accepts
  the value (it validates against `choices`).
* v5 — `App.desktopPalette` (object, role → colour: window, windowText,
  base, alternateBase, text, placeholderText, button, buttonText, highlight,
  highlightedText, light, midlight, mid, dark), notifying on every
  application palette change. The System colours theme reads it instead of
  QML's `SystemPalette`, which on Qt 6.12 takes a new palette without
  notifying bindings. The mock serves the same shape from `MockPalette.roles`.
* v6 — `Recommendations.forYou` no longer repeats a book that is in
  `upNextInSeries`. Home shows both behind `series/suggestionsOnHome`; rows of
  `forYou` with a `providerId` are free catalogue books and appear only while
  `series/suggestionsFromLibriVox` is on (ADR-031). `CatalogBrowse` with an
  empty `value` for `kind: "author"` stays `Idle` and requests nothing: the
  person page sets it when its button is pressed. `privacy/onlineLookups`
  became the on/off setting `privacy/authorLinks`.
* v7 — `CatalogBookDetails.audioHost`: the server the audio and the download
  come from. `BookDetails.locationText` of a streamed book names that server
  instead of the internal `catalog://` address. New schema action
  `ui.networkUse` opens the "Network use" page.
* v8 — `Settings`: the schema lists only settings that work; `string` entries
  may carry `pattern`, and a refused text falls back to the stored value. New
  action `privacy.clearHistory`. `accessibility/announceChapters` is left out
  of the schema when Qt (< 6.8) cannot make a screen reader speak.
  `Router.openEditDetails` and the placeholder page are gone until the screen
  exists.
* v9 — `App.dataDirectory` (text, shown in Settings). New actions
  `data.restore` and `data.openFolder`; `data.backup` asks where to save. The
  results arrive as notices; a finished restore offers "Close Akroa".
* v10 — `App.systemHighContrast`, `systemReducedMotion` and `systemTextScale`
  are real (they were constants) and notify with `systemChanged` while the app
  runs. Contrast needs Qt 6.10 and motion Qt 6.12; on Linux the desktop
  portal answers with any Qt.
* v11 — `App.licences()` lists the components of this build (`name`,
  `licence`, `url`, `about`, `texts`: a list of `title` and `file`), and
  `App.licenceText(file)` gives the paragraphs of a text. New schema action
  `ui.licences` opens the "Licences" page.
