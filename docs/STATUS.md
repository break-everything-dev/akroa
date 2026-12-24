# Project status

Maintained by the project manager. Honest by rule: "done" means built,
tested and committed; anything less says so.

_Last updated: 2026-12-24 (UTC)_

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
| `platform` | Android done (ADR-029): media session, foreground service, notification and lock-screen controls, audio focus, headphones unplugged, headset keys, Storage Access Framework folders and export, metered networks, edge-to-edge insets. Linux MPRIS and the Windows media overlay are not started |

## CI (GitHub Actions, every push to `main`)

| Job | What it proves |
|-----|----------------|
| Linux · Qt 6.4 (distro) | Full build with warnings as errors; all 57 test suites under ASan + UBSan; formatting |
| Linux · Qt 6.12 | Release build, tests, AppImage artefact, which is then started as on a computer without Qt |
| Windows · MSVC · Qt 6.12 | Release build, tests (no audio device), deployable zip artefact, whose program is then started |
| Android · Qt 6.12 | arm64-v8a release APK artefact, FFmpeg and SQLite verified inside, not debuggable |
| Android · emulator smoke test | x86_64 emulator (API 35): plays, keeps playing 60 s with the screen off, media keys, resumes the exact place after a force-stop, no crash or ANR; an APK like the release starts and ignores options from other apps |

## Open

* **Android on a real phone**: Bluetooth and car controls, headset
  multi-press timing, audio focus against calls and navigation, unplugging
  headphones, vendor battery savers and Android 9–12 need a device. The
  folder picker, `content://` folders and export are built but not yet
  exercised on the emulator. Android Auto and starting playback from a
  media button while the app is closed are out of scope (ADR-026).
* Android updates need a signing key that stays the same; CI uses one when
  the repository has it (`docs/BUILDING.md`, Signing). Not built: an AAB for
  Google Play, armeabi-v7a, a Windows installer and icon, signed Windows
  programs.
* The desktop builds have no menu entry of their own and the AppImage runs
  through XWayland on Wayland desktops (no Wayland plugin inside).
* Edit details screen (titles, people, series and genres are stored and can be
  edited by the backend already); facet choices are not remembered between
  launches.
* Settings that are planned but not built, and therefore not shown: volume
  boost, even loudness, mono, balance and skip silence (they need audio
  processing); shake to extend the sleep timer; books split by disc folder;
  playing a book while it downloads; what closing the window does while
  playing; clearing temporary files; exporting a diagnostic log; downloading
  the next book of a series (LibriVox does not list series).
* Streaming and downloading from the live LibriVox and Internet Archive
  servers have not been exercised from the sandbox.
* Seeking a position-before-finish across sessions after a re-listen has
  started (QA-3, partly fixed).

## Licence

MIT for Akroa's own code (ADR-013); third-party components are listed in
`NOTICE`.
