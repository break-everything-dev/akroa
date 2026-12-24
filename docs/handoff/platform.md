# Handoff: `modules/platform` (Android integration)

Builds alone: `-DAKROA_MODULES=platform` (desktop: factories + `tst_platform`). Android code
(`src/android/*.cpp`, `android/src/io/github/break_everything_dev/akroa/platform/*.java`) builds
only in the Android CI jobs. Decisions: ADR-026, ADR-027, **ADR-029** (framework `MediaSession`).

## Public API (`include/akroa/platform/`)
| | Android | Elsewhere |
|-|-|-|
| `createMediaSession()` | `AndroidMediaSession` ⇄ `MediaBridge.java` | `NullMediaSession` |
| `createDocumentFileAccess()` | `ContentFileAccess` (`content://`, read-only) | `nullptr` |
| `createFolderPicker()` | `AndroidFolderPicker` → `PickerActivity.java` | `nullptr` (app's dialog) |
| `createNetworkMonitor()` | `AndroidNetworkMonitor` ⇄ `Connectivity.java` | always unmetered |
| `DocumentExport` | new document in a picked tree (export, backup) | `Unsupported` |
| `SystemPreferences` | contrast and motion from Qt, text size from `Configuration.fontScale` | the same from Qt; Windows' `TextScaleFactor`; on Linux the settings portal (GNOME, Plasma) |
| `retainFolderAccess()` | releases every persisted grant not named | nothing to release |

App wiring (`AppContext::createModules/wire`): SAF access joins `CompositeFileAccess`, so the
scanner, metadata and archive code read SAF trees unchanged; `App.pickFolder("library")` = read
grant, `"export"`/`"backup"` = read+write, `pickFile("restore")` = one document. Grants are persisted by the
picker (a plain one ends with its activity) and given back by `AppContext::releaseUnusedAccess()` at start, when
a folder is removed and when an export or backup ends; library folders keep reading. `Downloads.metered` and the downloads gate (`wifiOnly`, "use mobile
data now" lasts until the network is unmetered) and auto-downloads (`NetworkKind`) follow the
monitor; `App.inset*` = `QWindow::safeAreaMargins()` (Qt ≥ 6.9 reports Android's system bars +
display cutout; Qt owns the decor-view insets listener, so we must not install our own);
`main.cpp` flushes the position on `ApplicationSuspended/Hidden`. `NowPlaying::streaming` (new)
drives the Wi-Fi lock.

## Threads and JNI boundaries
- C++ → Java: static calls from the GUI thread (`MediaBridge.setState/setMetadata/clear`,
  `PickerActivity.start`, `Connectivity.start`); each only posts to the Android main looper, so all
  Java state lives on the main thread. Covers cross as ARGB `int[]` (≤ 512 px, only on change).
- Java → C++: `nativeCommand`, `nativeFolderPicked`, `nativeMeteredChanged`, registered with
  `QJniEnvironment::registerNativeMethods` when the object is created. They look up the one live
  object under a mutex and `invokeMethod(…, QueuedConnection)` to the GUI thread.
- `SafDocuments` (scanner worker threads): one `ContentResolver.query` per directory (name, MIME,
  size, mtime of every child), `openFileDescriptor(…,"r").detachFd()` → `QFile::open(fd)`. Reads
  and seeks never cross JNI. A non-seekable descriptor is refused (`Unsupported`).
- Command numbers: `src/MediaCommand.h` = `MediaBridge.CMD_*` (unit-tested mapping).
- `SessionStatePolicy` sends the OS only what it cannot extrapolate: play/pause/buffering, speed,
  jumps > 2 s, any move while paused, and a refresh every 10 s while playing (logged by Java).

## Service and session lifecycle
- Book loaded → session metadata, session active (no notification yet).
- Playing → audio focus (`AUDIOFOCUS_GAIN`, `setWillPauseWhenDucked`), becoming-noisy receiver,
  `PARTIAL_WAKE_LOCK` (+ Wi-Fi lock when streaming), `startForegroundService` →
  `PlaybackService.startForeground(…, mediaPlayback)` with the `MediaStyle` notification.
  First play only: `POST_NOTIFICATIONS` request if Akroa is on screen (asked once, AR-11).
- Focus: transient loss / can-duck → `interruptionBegan` (the player pauses: spoken word), focus
  request kept; gain → `interruptionEnded(true)` (the player resumes only if the loss paused it);
  permanent loss → pause, never resume. Becoming noisy → `becomingNoisy` (pause for good).
- Paused → locks released, focus abandoned (unless interrupted); foreground kept 10 min, then
  `stopForeground(DETACH)` + `stopSelf` (notification dismissible). `clear()` removes everything.
- Keys: headset hook / play-pause = 1 press toggle, 2 skip forward, 3 skip back (400 ms window);
  play, pause, stop, seek, speed, fast-forward/rewind map 1:1; next/previous go to the app, which
  maps them to skip ±30/15 s or chapters (`controls/nextPrevious`, LR-INT-6).
- Swiping Akroa from Recents ends the process (Qt exits with its activity): position is saved
  every 4 s and on suspend.

## Verified on the emulator (CI job `Android · emulator smoke test`)
`tools/ci/android-smoke-test.sh`, API 35 `google_apis` x86_64 (Pixel 6), APK with
`AKROA_TEST_HOOKS` (`--add-root … --load-book first --play` via Qt's `applicationArguments`
extra, honoured only in debuggable APKs). Book: 2 × 4 min generated MP3s, pushed into the app's
external files dir; if the app's own scan finds nothing there, copied into its internal files dir
with `run-as` (`summary.txt` says which was used).
Assertions, from `dumpsys media_session`, `dumpsys activity services` and MediaBridge's logcat:
a) PLAYING and a foreground service with `types=0x00000002` (mediaPlayback); b) Home +
`KEYCODE_SLEEP`, 60 s: still PLAYING, the position advanced ~69 s (e.g. 14 343 → 83 698 ms);
c) screen off: media keys PAUSE/PLAY and a single PLAY_PAUSE press (toggle) via
`cmd media_session dispatch`, the path headset/Bluetooth keys take; screen on, Akroa behind the
launcher: `input keyevent KEYCODE_MEDIA_PAUSE`/`PLAY`; d) force-stop while playing, relaunch:
paused at the saved place (≤ 4 s back); e) no ANR, Java crash or native crash for the package;
f) an APK built like the release starts, refuses `run-as`, ignores `applicationArguments` and
follows the system's font size (130 %) and switched-off animations.
Reported: `POST_NOTIFICATIONS` asked after the first play; safe area 0 → top 49 / bottom 24–48 dp;
a double HEADSETHOOK press skips forward 30 s; playback goes on through 20 s of forced Doze.
Emulator quirks the script handles: media keys are ignored until setup is complete (set), and
`input keyevent` with the screen off works only when the keyguard window has focus (Android sends
injected keys to the focused window; one run had none), so it is reported, not asserted. Artefact `akroa-android-emulator-smoke-test`: pictures (first play, app, after
relaunch, released APK), logcat, dumpsys, `summary.txt`. A picture is taken only while Akroa is on the
screen, so the emulator's home screen and its apps are never in the results.

## Needs a real phone
Bluetooth (AVRCP next/previous, car head units), real headset multi-press timing, audio focus
against a call / navigation prompt / alarm, unplugging (becoming noisy), OEM battery managers
(Samsung, Xiaomi …) during long screen-off playback (LR-INT-8), SAF on SD cards and cloud
providers, export into a picked folder, the 10-minute pause timeout, Android 9–12 behaviour.

## Known limits
- No cold start from a media button or Android Auto (LR-RES-21): the C++ player lives in the
  activity process; there is no manifest media-button receiver (ADR-026).
- A SAF root's display name is the tree id ("primary:Audiobooks") until the picker returns a
  name; a revoked or moved tree reports `PermissionDenied` (books go offline, ADR-019).
- Media keys pressed while Akroa is on screen reach the activity (Qt) first; not checked whether
  Qt consumes them before the session sees them (the smoke test sends them in the background).
- Notification texts are English-only resources (`android/res/values/akroa_strings.xml`).
- Wi-Fi lock is a no-op from Android 14 (`WIFI_MODE_FULL_HIGH_PERF` deprecated).
