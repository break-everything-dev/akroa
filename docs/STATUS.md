# Project status

Maintained by the project manager. Honest by rule: "done" means built,
tested and committed; anything less says so.

_Last updated: 2026-12-13 (afternoon UTC)_

## Delivery plan

1. **Milestone 1 — an app that runs** (scan folders and archives, play,
   resume exactly, mark finished / restart, real UI on desktop): **done**.
2. **Milestone 2 — LibriVox** (browse, stream, download, export, links):
   **done** on desktop; live servers not reachable from the build sandbox,
   so streaming and downloading are tested against recorded responses only.
3. **Milestone 3 — depth** (recommendations, next in series, automatic
   downloads): **done**. Still open: Android and Windows platform
   integration, the independent reviews and the fixes they find.

## Modules

| Module | State |
|--------|-------|
| `core`, `containers`, `storage`, `playback`, `metadata`, `library`, `catalog`, `recommend` | Done; see each `docs/handoff/<module>.md` for its "not done yet" list |
| `ui` | Done: design system, every screen of the contract except Edit details, Library folders and the shortcut sheet |
| `app` | Done: real backend for every contract type; debug command-line options for testing |
| `platform` | **Not started**: Android media session + foreground service, Storage Access Framework, insets; Linux MPRIS; Windows SMTC |
| CI | Linux (Qt 6.4, sanitizers) green; Linux 6.12, Windows and Android builds in progress on branch `ci/platform-builds` |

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
