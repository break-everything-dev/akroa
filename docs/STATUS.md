# Project status

Maintained by the project manager. Honest by rule: "done" means built,
tested and committed; anything less says so.

_Last updated: 2026-12-13_

## Where we are

| Stage | State |
|-------|-------|
| 1. Toolchain, repository | Done |
| 2. Discovery (listener panel, catalogue, metadata and Qt/Android research) | Listener requirements done; three research notes being written |
| 3. Architecture, domain model (`core`), scaffold | Done — `core` builds warning-free, 4 test suites pass |
| 4. Wave 1: independent modules | In progress (see table) |
| 5. Wave 2: library scanning, app integration, remaining screens | Not started |
| 6. Validation and debugging on real media | Not started |
| 7. Visual review, listener acceptance, code review | Not started |
| 8. CI on Linux, Windows, Android | Not started |

## Modules

| Module | Owner (agent role) | State |
|--------|--------------------|-------|
| `core` | Architect | Built, tested, committed |
| `storage` | Data engineer | In progress |
| `containers` | Storage-formats engineer | In progress |
| `playback` | Playback engineer | In progress |
| `recommend` | Recommendations engineer | In progress |
| `ui` (design system, shell, core screens, mock backend) | UI/UX lead | In progress |
| `metadata` | Metadata engineer | Waiting for `research/metadata-identification.md` |
| `catalog` | Catalogue engineer | Waiting for `research/open-audiobook-sources.md` |
| `platform` (Android service, MPRIS, SMTC, SAF) + CI | Platform engineer | Waiting for `research/tech-notes.md` |
| `library` | Library engineer | Wave 2 (needs containers, metadata, storage) |
| `app` (composition root, real backend) | Integration engineer | Wave 2 |
| `ui` remaining screens (Discover, Downloads, Person, Series, Edit) | Second UI engineer | Wave 2 |

## Verified so far

* Qt 6.4.2 toolchain; `core` compiles with warnings as errors; unit tests pass.
* Headless audio playback works in the development sandbox on both the
  GStreamer and FFmpeg Qt Multimedia backends, from files and from a
  `QIODevice`, for mp3, m4a/m4b, ogg, opus, flac, wav, wma and mka fixtures.
* Headless UI rendering for screenshots works under Xvfb + llvmpipe.

## Not yet verified anywhere

* Anything on Android or Windows (no builds have run there yet).
