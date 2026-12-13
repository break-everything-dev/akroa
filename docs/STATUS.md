# Project status

Maintained by the project manager. Honest by rule: "done" means built,
tested and committed; anything less says so.

_Last updated: 2026-12-13_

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
| `core` | Done: built, tested, committed |
| `containers` | Partly done, committed: local files, native ZIP with seekable stored entries, media opener. **Not yet:** seeking in deflated ZIP entries, 7z/RAR/tar via libarchive |
| `recommend` | Partly done, committed: taste profile. **Not yet:** recommenders, series navigation, auto-download planner |
| `storage` | In progress (not committed): database, migrations, progress and bookmarks |
| `playback` | In progress (not committed) |
| `ui` | In progress (not committed): design system, shell, core screens, mock backend |
| `metadata`, `library`, `catalog`, `platform`, `app` | Not started |

## Verified so far

* Qt 6.4.2 toolchain; `core`, `containers`, `recommend` compile with warnings
  as errors; 9 test suites pass.
* Headless audio playback works in the development sandbox on both the
  GStreamer and FFmpeg Qt Multimedia backends, from files and from a
  `QIODevice`, for mp3, m4a/m4b, ogg, opus, flac, wav, wma and mka fixtures.
* Headless UI rendering for screenshots works under Xvfb + llvmpipe.
* LibriVox and Internet Archive API shapes were checked against live
  responses (see `research/open-audiobook-sources.md`).

## Not yet verified anywhere

* Anything on Android or Windows (no builds have run there yet).
