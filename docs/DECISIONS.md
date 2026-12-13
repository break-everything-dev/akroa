# Decision log

Short architecture decision records. Newest at the bottom. A decision is
changed by adding a new record that supersedes the old one, not by editing
history.

Format: **Context** — what forced a choice. **Decision**. **Consequences** —
what it costs and what to watch.

---

## ADR-001 — C++20 with Qt Quick (QML), not Widgets or Qt for Python
**Context.** The app must be Qt based, Android first, and adapt from phone
portrait to laptop widescreen with touch and pointer input (OB-3, OB-4).
**Decision.** C++20 for logic, Qt Quick/QML for the interface, CMake build.
**Consequences.** One codebase for all three platforms with first-class
Android tooling. Widgets would not be touch-friendly; Qt for Python's Android
deployment is not mature enough to make Android the lead platform.

## ADR-002 — Qt 6.4 is the minimum; releases use a newer Qt
**Context.** Ubuntu 24.04 LTS ships Qt 6.4.2; Linux users and packagers
expect to build against distro Qt. Android and Windows packages need a much
newer Qt (target-API rules, multimedia fixes, pitch-preserving speed).
**Decision.** The code builds and passes tests on Qt 6.4. CI and release
builds use the version recommended in `research/tech-notes.md`. Newer API is
used only behind `QT_VERSION_CHECK` with a fallback.
**Consequences.** Some conveniences (`loadFromModule`, `MultiEffect`,
`pragma ComponentBehavior`, Material 3) are off-limits or guarded. Revisit
when Ubuntu 26.04's Qt becomes the common floor.

## ADR-003 — Static library per module; ports in `core`
**Context.** "Maintainable by whoever comes next" needs boundaries a compiler
enforces.
**Decision.** Each concern is a static library under `modules/`. Leaf modules
depend only on `core`, which holds the domain model and abstract ports.
`app` is the single composition root.
**Consequences.** Modules are testable in isolation with fakes and can be
built alone. Cross-module needs must go through a port or through `app`.

## ADR-004 — `Result<T>` instead of exceptions
**Context.** Qt code does not use exceptions; Android NDK and Qt builds vary
in exception support; `std::expected` needs C++23 on all three toolchains.
**Decision.** A small `akroa::Result<T>` (value or `Error{code, message}`).
**Consequences.** Call sites are explicit about failure. Can be swapped for
`std::expected` later with a mechanical change.

## ADR-005 — One SQLite database, owned by `storage`
**Context.** Progress must survive crashes (OB-5); history must outlive files
(OB-10); the library needs relational queries (tags, series, people).
**Decision.** All persistent state except user settings lives in one SQLite
file accessed through Qt SQL, in WAL mode, with versioned migrations. Only
`storage` contains SQL.
**Consequences.** Atomic, crash-safe updates and a single file to back up.
Schema changes always come with a migration and a migration test.

## ADR-006 — Locations are URLs
**Context.** Android's Storage Access Framework hands out `content://` URIs,
not paths; catalogue books are `https://`.
**Decision.** `QUrl` in the domain model, ports and database. Archive members
are addressed by (archive URL, entry path) via `MediaLocator`.
**Consequences.** One code path for local, Android and remote media. Never
call `toLocalFile()` outside `containers`/`platform`.

## ADR-007 — Identity is a sampled content fingerprint
**Context.** The scan must be relocation invariant (OB-11) but hashing every
byte of a large library on first scan is unacceptable, especially on phones.
**Decision.** A track's fingerprint hashes its size plus fixed-size samples
from the start, middle and end of the audio bytes; a book's fingerprint
combines its tracks'. Fingerprints are computed over entry *contents*, so a
book has the same identity inside or outside an archive where random access
is cheap. A full-content hash is available for verification on demand.
**Consequences.** Moves and renames are recognised with three small reads per
file. Tag-only edits to the first/last sample window change the fingerprint;
the reconciler therefore also matches on partial track overlap.

## ADR-008 — Archives are played in place
**Context.** OB-13/OB-14: archives are books; nothing is unpacked or modified.
**Decision.** `containers` exposes archive entries as seekable read-only
`QIODevice`s. ZIP entries are read natively (stored: direct offset;
deflated: inflate with a seek index). Other formats go through libarchive.
Where a format cannot seek, data is decoded into memory or a bounded
app-private scratch file — never beside the source.
**Consequences.** ZIP (what LibriVox ships) is the fast path. Solid 7z/RAR
archives cost memory or scratch space when seeking backwards; the limit is a
setting.

## ADR-009 — Qt Multimedia behind an `AudioEngine` interface
**Context.** Qt Multimedia covers all three platforms but its backends differ
in codec coverage and pitch handling, and features like skip-silence need a
custom pipeline.
**Decision.** `playback` talks to an `AudioEngine` interface. The default
implementation wraps `QMediaPlayer`. Capabilities (pitch-corrected speed,
supported rates) are queried, not assumed.
**Consequences.** A different engine (own FFmpeg pipeline, platform player)
can be added without touching the player logic.

## ADR-010 — Own design system on Qt Quick Templates
**Context.** OB-3, OB-7, OB-8: one modern look across phone, tablet and
desktop, themeable, identical on Qt 6.4 and newer.
**Decision.** Controls are built on `QtQuick.Templates` and styled from
design tokens in a `Theme` singleton; no dependency on the Material/Universal
styles, whose look changes between Qt versions.
**Consequences.** More QML to own, but full control over theming and density
and no visual drift between Qt versions.

## ADR-011 — Downloads are a managed library root
**Context.** OB-9, OB-14: downloads are played as-is and can be exported
byte-identical.
**Decision.** `catalog` downloads the catalogue's archive into the app's
downloads directory with a small sidecar manifest recording its origin. The
directory is a library root like any other, so a download becomes a book
through the normal scan, with exact metadata from the manifest.
**Consequences.** No special "downloaded book" code path in playback or the
library. Export is a verified file copy.

## ADR-012 — Qt Test
**Decision.** Qt Test for C++ and QML tests: ships with Qt on every platform,
no extra dependency, good signal/event-loop support.

## ADR-013 — Licence: MIT
**Context.** A permissive licence keeps the code easy to reuse. Qt (LGPL), TagLib (LGPL/MPL), FFmpeg
(LGPL builds), libarchive (BSD), zlib and SQLite all allow an MIT application.
**Decision.** MIT for all of Akroa's own code. Releases ship the third-party notices and keep the LGPL libraries replaceable (dynamic linking; TagLib may instead be used under the MPL). Qt's GPL-only modules (Graphs, HTTP Server, Network Authorization, Quick 3D, Virtual Keyboard and others) are not needed today. One may still be adopted when it adds real value: record it in a new ADR; Akroa's own code stays MIT, and builds that include the module are then distributed under GPLv3 terms. Qt's build tools (moc, rcc, qmlcachegen) carry the Qt GPL exception, so their generated code is unrestricted.
The licence is the `LICENSE` file plus an SPDX header in every source file.

## ADR-014 — Name and application id
**Decision.** The app is called **Akroa**, from the ancient Greek *akróasis*:
a listening, or a work read aloud to an audience. Application id
`io.github.break_everything_dev.akroa`. Both are set once in
`cmake/AkroaOptions.cmake`. The folded corner used in the icon and on covers
means "partway through", like the corner of a page.

## ADR-015 — Settings are schema driven
**Context.** OB-8 asks for hierarchical settings that stay simple for new
users and extensible for experienced ones.
**Decision.** One JSON schema (`app/settings/settings-schema.json`) declares
the tree: categories → groups → settings with type, default, range, and a
basic/advanced flag. The settings UI is generated from it; modules receive
plain config structs.
**Consequences.** Adding a setting is one schema entry plus the code that
uses it. No hand-built settings pages to keep in sync.

---

*ADR-016 to ADR-022 accept the listener panel's recommendations
(`product/listener-requirements.md` §8–§9).*

## ADR-016 — "Finished" is absolute, never a percentage
**Decision.** A book is finished when playback reaches the end, or when the
listener stops within 60 s of the end (configurable 0–10 min, to cover end
credits). Never a percentage of the length. Always undoable; a finished book
stays in the history with its re-listen count.

## ADR-017 — Downloads live in persistent app storage, not an evictable cache
**Context.** OB-14 says "cache", but Android may clear cache directories.
**Decision.** Downloads go to app-private *persistent* storage (Android:
app-specific external files), with an optional user-chosen location. A book
whose download is still running can be played by streaming it from the
catalogue; playback switches to the local archive once it is complete (the
position is global, so nothing is lost). Reading a partially downloaded
archive progressively is a later optimisation.
**Consequences.** Export stays a byte-identical copy of the provider's file.

## ADR-018 — Private by default
**Decision.** No accounts, no telemetry, no server of ours. Network is used
only for what the user asked for: browsing/streaming/downloading from a
catalogue. Third-party lookups to identify local books or fetch covers are
off until the user agrees once, in plain language. Books that came from a
catalogue use that catalogue's details without asking. Automatic downloads
are off by default and never run on metered connections unless allowed.

## ADR-019 — Offline storage is not deletion
**Decision.** A library root that cannot be reached (unmounted disk, removed
SD card, NAS away) marks its books *offline*, not missing, and never raises
the OB-10 prompt. Only books absent from a reachable root are reported, once
per scan, as one non-modal batch.

## ADR-020 — A listener id on every progress, bookmark and history row
**Decision.** Storage records a listener id (default listener 1) with
progress, bookmarks and listening events from schema version 1, so profiles
for shared devices can be added later without a migration of history. No
profile UI in v1.

## ADR-021 — End of a book in a series: offer, do not autoplay
**Decision.** "Next book in series" (OB-17) is offered at the end of a book
and on the book page; starting it automatically is a setting that is off by
default and never applies while a sleep timer is running.

## ADR-022 — Links come from identified records only
**Decision.** Author and book links (OB-20, OB-21) are shown only when they
come from an identified record (the catalogue entry, or a Wikidata item
matched with confidence). Encyclopaedia and catalogue links come first;
social profiles are shown when the identified record has them. No links from
loose name searches: a wrong-person link is worse than none.
