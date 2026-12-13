# Project status

Maintained by the project manager. Honest by rule: "done" means built,
tested and committed; anything less says so.

_Last updated: 2026-12-13 (afternoon UTC)_

## Delivery plan

1. **Milestone 1 — an app that runs** (scan folders and archives, play,
   resume exactly, mark finished / restart, real UI on desktop): **done**.
2. **Milestone 2 — LibriVox** (browse, stream, download, export, links):
   **done** on desktop. Live servers are not reachable from the build
   sandbox, so streaming and downloading are tested against recorded
   responses only.
3. **Milestone 3 — depth** (recommendations, next in series, automatic
   downloads): **done**.
4. **Reviews**: an independent QA review ran the real app
   (`review/qa-report.md`); every P1 and P2 finding is fixed except those
   listed under "Open" below.
5. **Builds**: Linux, Windows and Android all build and test in CI
   (see below).

## Modules

| Module | State |
|--------|-------|
| `core`, `containers`, `storage`, `playback`, `metadata`, `library`, `catalog`, `recommend` | Done; each `docs/handoff/<module>.md` ends with its "not done yet" list |
| `ui` | Done: design system, six themes plus System colours, every contract screen except Edit details |
| `app` | Done: real backend for every contract type |
| `platform` | **Not started**: Android media session and foreground service (lock screen, notification, headset buttons, background playback), Storage Access Framework folder access, insets; Linux MPRIS; Windows media overlay |

## CI (GitHub Actions, every push to `main`)

| Job | What it proves |
|-----|----------------|
| Linux · Qt 6.4 (distro) | Full build with warnings as errors; all 52 test suites under ASan + UBSan; formatting |
| Linux · Qt 6.12 | Release build, tests, AppImage artefact |
| Windows · MSVC · Qt 6.12 | Release build, tests (no audio device), deployable zip artefact |
| Android · Qt 6.12 | arm64-v8a APK artefact (debug-signed), FFmpeg and SQLite verified inside |

## Open

* **Android platform integration** (above). Without it the APK runs and
  plays, but playback is not kept alive in the background and there are no
  lock-screen controls; folders are opened through Qt's own dialog rather
  than the Storage Access Framework. Needs a device test.
* Release signing (APK/AAB), armeabi-v7a, a Windows installer and icon.
* Edit details screen; facet choices are not remembered between launches.
* Streaming and downloading from the live LibriVox and Internet Archive
  servers have not been exercised from the sandbox.
* Seeking a position-before-finish across sessions after a re-listen has
  started (QA-3, partly fixed).

## Licence

MIT for Dogear's own code (ADR-013); third-party components are listed in
`NOTICE`.
