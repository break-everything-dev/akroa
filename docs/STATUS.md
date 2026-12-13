# Project status

Maintained by the project manager. Honest by rule: "done" means built,
tested and committed; anything less says so.

_Last updated: 2026-12-13 (afternoon UTC)_

## Delivery plan

The build hit the owner's usage limits twice with eight agents in parallel,
so work now runs in milestones with fewer agents at a time:

1. **Milestone 1 — an app that runs.** Scan folders and archives, play,
   resume exactly, mark finished / restart, with the real UI on desktop.
2. **Milestone 2 — LibriVox.** Browse, stream, download, export, links.
3. **Milestone 3 — depth.** Online metadata matching, recommendations,
   Android media session and storage, reviews, CI on all platforms.

## Where we are

| Stage | State |
|-------|-------|
| Toolchain, repository | Done |
| Discovery: listener panel, catalogue, metadata and Qt/Android research | Done — `docs/product/`, `docs/research/` |
| Architecture, `core` domain model, scaffold, decisions ADR-001..028 | Done |
| Wave 1 modules | In progress (table below) |
| Wave 2: `metadata`, `library`, `catalog`, `app`, remaining screens | Not started |
| Validation, reviews, CI | Not started |

## Modules

| Module | State |
|--------|-------|
| `core` | Done |
| `containers` | Done: local files, ZIP (stored and deflated, seekable), 7z/RAR/tar via libarchive, hostile-input limits. Not yet: scratch-file spill for huge solid archives |
| `storage` | Done: SQLite with crash-safe progress, all repositories, provenance, listener ids |
| `playback` | Done: engine, player controller, progress tracker, smart rewind, undo, sleep timer, interruptions. Not yet: gapless pre-loading, stream stall retry |
| `metadata` | Done: tags, sidecars, path parser, grouping, covers, LibriVox recognition, merger. Not yet: TagLib 2.x build verified |
| `catalog` | Done: LibriVox, Internet Archive, downloads with resume and MD5, byte-identical export, Wikidata links (opt-in). Not yet: free-text search |
| `recommend` | Partly done: taste profile. Not yet: recommenders, series navigation, auto-download planner |
| `ui` | Milestone done: design system, shell, Home, Library, Book details, Now Playing, Settings, mock backend. Not yet: Discover, Downloads, Person, Series, Edit screens |
| `library` | In progress |
| `app` (real backend, `main()`) | In progress |
| `platform` (Android service, SAF, MPRIS, SMTC) | Not started |

## Verified so far

* All committed modules build with warnings as errors and pass their tests
  under AddressSanitizer and UndefinedBehaviorSanitizer, locally and in
  GitHub Actions CI (Ubuntu 24.04, Qt 6.4).
* Headless audio playback works in the development sandbox on both the
  GStreamer and FFmpeg Qt Multimedia backends, from files and from a
  `QIODevice`, for mp3, m4a/m4b, ogg, opus, flac, wav, wma and mka fixtures.
* Headless UI rendering for screenshots works under Xvfb + llvmpipe.
* LibriVox and Internet Archive API shapes were checked against live
  responses (see `research/open-audiobook-sources.md`).

## Not yet verified anywhere

* Anything on Android or Windows (no builds have run there yet).
