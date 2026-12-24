# Akroa architecture

Akroa is a Qt 6 / C++20 / QML audiobook reader for Android, Linux and
Windows. This document is the map: what the pieces are, which way the
dependencies point, and the rules every piece follows. Read it before changing
anything; update it in the same change when you alter a rule.

Objective ids (`OB-n`) refer to [`product/brief.md`](product/brief.md),
`LR-…` to [`product/listener-requirements.md`](product/listener-requirements.md).
Decisions and their reasons live in [`DECISIONS.md`](DECISIONS.md).

## 1. Shape of the system

```
                       ┌──────────────────────────────────────────┐
                       │  ui/   QML only (module Akroa.Ui)       │
                       │  design system · screens · navigation    │
                       └───────────────▲──────────────────────────┘
                                       │ QML API "Akroa.Backend"
                                       │ (docs/ui-backend-contract.md)
                       ┌───────────────┴──────────────────────────┐
                       │  app/  composition root, view models,    │
                       │        settings, policies (next-in-series│
                       │        auto-download …)                  │
                       └──▲──────▲──────▲──────▲──────▲──────▲────┘
                          │      │      │      │      │      │
      ┌───────────────────┘      │      │      │      │      └─────────────┐
      │                          │      │      │      │                    │
┌─────┴─────┐  ┌─────────┐  ┌────┴───┐ ┌┴──────┴┐ ┌───┴─────┐  ┌───────────┴┐
│ library   │  │ playback│  │catalog │ │recommend│ │platform │  │  (tests/   │
│ scan,     │  │ engine, │  │LibriVox│ │taste,   │ │Android, │  │integration)│
│ identity, │  │ player, │  │IA, down│ │series   │ │MPRIS,   │  └────────────┘
│ reconcile │  │ progress│  │-loads, │ │         │ │SMTC,SAF │
└─▲───▲───▲─┘  └────▲────┘  │ links  │ └────▲────┘ └────▲────┘
  │   │   │         │       └───▲────┘      │           │
┌─┴──┐┌┴───────┐┌───┴────┐      │           │           │
│con-││metadata││storage │      │           │           │
│tain││tags,   ││SQLite, │      │           │           │
│ers ││sidecars││repos   │      │           │           │
└─▲──┘└───▲────┘└───▲────┘      │           │           │
  └───────┴─────────┴───────────┴───────────┴───────────┘
                    core:  domain model + ports
```

Every box below `app` is a static library `akroa::<name>` under
`modules/<name>/`. Arrows are "may depend on". **There are no other edges.**

| Module | Depends on | Owns |
|--------|-----------|------|
| `core` | Qt Core/Gui | Domain types (`Book`, `Track`, `Chapter`, `Progress`, `Bookmark`, `Person`, `Series`, `Tag`, `MediaLocator`), `Result<T>`, `BookTimeline`, and the **ports**: `FileAccess`, `MediaOpener`, `ProgressStore`, `MediaSession`, `Clock`. |
| `containers` | core, libarchive, zlib | Read-only virtual file system. `LocalFileAccess`; archive detection and listing; **seekable `QIODevice` over an archive entry without unpacking** (OB-13); the `MediaOpener` implementation. |
| `storage` | core, Qt SQL | The SQLite database: schema, migrations, repositories. Implements `ProgressStore`. The only code that touches SQL. |
| `metadata` | core, TagLib | Evidence gathering for one book: embedded tags, chapters and pictures from a `QIODevice`; sidecar parsers; folder/file name parser; cover candidates; the confidence-scored **metadata merger** with per-field provenance (OB-16). No I/O policy, no database. |
| `playback` | core, Qt Multimedia | `AudioEngine` interface and its Qt Multimedia implementation; `PlayerController` (one book as one continuous timeline); progress tracking, smart rewind, seek history, sleep timer (OB-5, OB-6). |
| `catalog` | core, Qt Network | `CatalogProvider` interface; LibriVox and Internet Archive providers (OB-9, OB-15, OB-22); download manager (resume, verify, export; OB-14); link/identity enrichment from Wikidata, Wikipedia, Open Library (OB-20, OB-21). |
| `recommend` | core | `Recommender` interface with a content-based implementation (OB-19); series navigation: "next book" (OB-17). Pure logic, no I/O. |
| `platform` | core, Qt DBus / JNI / WinRT | `MediaSession` implementations (Android foreground service + MediaSession, MPRIS, SMTC); Android Storage Access Framework (`FileAccess` for `content://`, folder picker, export); wake/sleep inhibition; network metering. |
| `library` | core, containers, metadata, storage | Library scanning; content fingerprints and relocation-invariant identity (OB-11); grouping files into books (OB-1); missing-book detection (OB-10); cover store (OB-12). |
| `app` | everything | `main()`, object graph, the QML-facing backend singletons, the settings schema and store, cross-module policies. |
| `ui` | `Akroa.Backend` QML API only | All QML. Never includes C++ headers from modules. |

### Why this shape

* **Ports in `core`, implementations at the edges.** `playback` needs to open
  a track and save progress but must not know about ZIP files or SQL. It asks
  a `MediaOpener` and a `ProgressStore`. Tests inject fakes; the app injects
  `containers` and `storage`.
* **Leaf modules do not know each other.** `containers`, `storage`,
  `metadata`, `playback`, `catalog`, `recommend` and `platform` depend on
  `core` only. They can be built, tested and replaced independently:
  `cmake -S . -B build-x -DAKROA_MODULES="storage"`.
* **One writer per concern.** Only `storage` writes the database. Only
  `catalog` writes downloads. Only `library` writes the cover store. Nothing
  writes user media (see §4).

## 2. The domain in one page

* A **Book** is a unit of listening. Physically it is a folder of files, an
  archive, a single file, or a remote stream (`BookSourceKind`). The rest of
  the app does not care which.
* A book has ordered **Tracks** (files) and **Chapters**. Chapters live on the
  book's **global timeline**: `BookTimeline` maps global milliseconds to
  (track, offset) and back. Progress, bookmarks, the seek bar and chapter
  navigation are all global; only the audio engine thinks in files.
* **Progress** stores the position three ways (global, track + offset, track
  fingerprint) so resuming survives files being moved, added or re-ordered.
  `BookTimeline::resolve()` picks the one that still makes sense.
* **Identity is content, not location.** A book's `fingerprint` is derived
  from its audio bytes. Moving or renaming a book changes `rootUrl`, never the
  identity, so progress and history follow it (OB-11).
* **Missing is a state, not a deletion.** A book whose files are gone becomes
  `Availability::Missing`. Its history stays until the user says otherwise
  (OB-10); if identical files reappear anywhere, the same record is revived.
* **Metadata has provenance.** Each field remembers its `MetadataSource` and
  confidence. Stronger sources replace weaker ones; user edits lock the field.
* **Locations are URLs.** `file://`, `content://` (Android), `https://`. Never
  bare paths in domain types or the database.

## 3. Rules that hold everywhere

### Error handling
* No exceptions across module boundaries. Fallible functions return
  `Result<T>`; check it. A broken audio file, archive, network reply or
  database row must never crash the app: degrade and report.
* `Q_ASSERT` is for programmer errors only, never for bad input.

### Threading
* The GUI thread never blocks on disk, archive, network or database work
  that can exceed a few milliseconds.
* Long work (scanning, hashing, tag reading, downloads, catalogue requests)
  runs on worker threads or asynchronously; results come back through
  signals/queued calls as immutable values.
* `storage` gives each thread its own SQLite connection. Repositories are
  synchronous and may be called from any thread.
* Classes are thread-confined unless their header says "thread-safe".

### Ownership and lifetime
* `QObject`s are parent-owned or held by `std::unique_ptr`; no naked `new`
  without an owner on the same line. Interfaces are passed as references or
  non-owning pointers and must outlive their users; the composition root in
  `app` owns them.

### Configuration
* Modules do not read settings. Each exposes a plain `…Config` struct; `app`
  maps settings onto configs and pushes changes. This keeps modules testable
  and the settings tree (OB-8) defined in exactly one place:
  `app/settings/settings-schema.json`.

### Logging
* One `QLoggingCategory` per module, named `akroa.<module>` (declared in the
  module's `Logging.h`). No `qDebug()` without a category. Never log file
  contents, full user paths at info level, or anything personal.

## 4. The non-destructive guarantee (OB-14)

Akroa must be incapable of damaging a user's books. This is enforced by
structure, not by care:

1. `FileAccess` — the only way modules read user storage — has no write,
   rename or delete operations. Devices are opened read-only.
2. Archives are opened read-only and never extracted next to the original.
   Reading a compressed entry may use memory or a bounded, app-private
   scratch area; it never writes beside the source.
3. Everything Akroa writes goes to app-owned locations:

   | What | Where (`QStandardPaths`) |
   |------|--------------------------|
   | Database `akroa.sqlite` | `AppLocalDataLocation` |
   | Snapshots before a migration | `AppLocalDataLocation/snapshots` |
   | Cover store | `AppLocalDataLocation/covers` |
   | Downloads (played in place, exported on request) | `AppLocalDataLocation/downloads` |
   | Weekly backups, the database a restore replaced | `AppLocalDataLocation/backups` |
   | Compiled shaders (written by Qt) | `CacheLocation` |
   | Settings | `QSettings` default location |

   On Android all of these are in the app's private internal storage, which
   is deleted when the app is uninstalled. On the desktop `--data-dir` puts
   everything into one folder. The README lists the resulting paths; keep it
   in step.

4. Export copies a download to a place the user picks. It is byte-identical
   to the catalogue's file and verified by checksum where the catalogue
   provides one.
5. A test in `tests/integration` hashes a media tree before and after a full
   scan–play–rescan cycle and fails on any difference, including mtime.

## 5. Key flows

**Scan** (`library`): for each library root → walk with `FileAccess` →
group entries into candidate books (folder / archive / single file) → for
each candidate compute track fingerprints (sampled, cheap) → look the
fingerprint up in `storage`: *known at same place* → refresh; *known
elsewhere and the old place is gone* → relocate; *unknown* → gather evidence
with `metadata`, merge, insert. Afterwards every previously present book not
seen is marked missing and reported once, as a batch (OB-10).

**Play** (`playback`): `PlayerController::load(book, tracks, chapters)` builds
a `BookTimeline`, loads `Progress` from the `ProgressStore`, resolves the
resume position, applies smart rewind, and asks the `AudioEngine` to open the
right track through the `MediaOpener`. While playing, progress is saved on a
timer and at every state change that matters (pause, seek, track change,
sleep-timer stop, app suspend, shutdown). At the end of the last track the
book is marked finished and `bookFinished` is emitted; `app` decides what
comes next (OB-17).

**Discover → stream or download** (`catalog`): the UI searches through
`CatalogProvider`s. A result can be played immediately as a
`BookSourceKind::Stream` book (OB-22), or downloaded: the archive is fetched
into the downloads directory with resume support, verified, and then appears
in the library by the ordinary scan — as an archive book that is never
unpacked (OB-14).

## 6. Testing strategy

| Level | Where | What |
|-------|-------|------|
| Unit | `modules/<m>/tests` | Qt Test, one executable per class or behaviour. Fakes for ports. No network; fixtures from `tests/fixtures`. |
| Contract | `modules/<m>/tests` | Each port implementation is run against the same behavioural tests as its fake. |
| Integration | `tests/integration` | Real modules wired together on real fixture files: scan → play → relocate → rescan; non-destructive check. |
| UI | `ui/tests` | QML components load without warnings at phone, tablet and desktop sizes against the mock backend; screenshot tool for visual review. |
| CI | `.github/workflows` | Linux (min Qt and release Qt), Windows, Android builds; tests on desktop. |

Run everything: `cmake --preset dev && cmake --build --preset dev && ctest --preset dev`.

## 7. Supported Qt versions

The floor is **Qt 6.4** (Ubuntu 24.04 LTS's Qt) so the app builds against
distro packages; release builds use the newest Qt recommended in
`research/tech-notes.md`. Newer APIs are used behind `QT_VERSION_CHECK` and
must degrade gracefully. QML must load on 6.4: no `pragma ComponentBehavior`,
no `MultiEffect`, no Material 3-only properties.
