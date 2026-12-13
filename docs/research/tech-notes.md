# Dogear technical research notes

Researched 12–13 December 2026 for the architect. Every version number below was
looked up, not recalled. Each claim carries a marker for how it was established:

| Mark | Meaning |
|------|---------|
| **[S]** | Read in the upstream source at the cited release tag (GitHub mirrors `qt/qtbase`, `qt/qtmultimedia`, `qt/qtdeclarative`, `qt/qttools`, `qt/qt5`, `taglib/taglib`, `libarchive/libarchive`, `madler/zlib`) |
| **[D]** | Official documentation or vendor page fetched during this research (URL given) |
| **[L]** | Executed in this sandbox: Ubuntu 24.04.5, distro Qt 6.4.2, CMake 3.28.3, TagLib 1.13.1, libarchive 3.7.2, system FFmpeg 6.1.1, SQLite 3.45.1 |
| **[C]** | Measured by the coordinator in the same sandbox and passed to me |
| **[U]** | Unverified: from memory or inferred; treat as a hypothesis until a spike confirms it |

Pages I could **not** open (report these as gaps, do not assume their content):
`wiki.qt.io/QtReleasing`; the Qt bug tracker (`bugreports.qt.io` now redirects to
`qt-project.atlassian.net`, which was blocked); `download.qt.io` (blocked from the
sandbox, so package/module names for 6.12 could not be listed with `aqt list-qt`);
`developer.android.com/media/implement/surfaces/cars` and
`learn.microsoft.com/vcpkg/users/platforms/android` (fetch quota ran out).

Shorthand: "6.12" means Qt 6.12.1 unless stated; "6.4" means the distro Qt 6.4.2.

---

## A. Qt versions and Android toolchain

### 1. Latest Qt 6, LTS status, what to build releases with

**Answer.** Newest stable is **Qt 6.12.1** (24 Nov 2026). **6.12 is the current LTS**
(6.12.0 shipped 30 Sep 2026, maintained about five years, to 2031-09-30). The LTS
cadence changed after 6.8: every *fourth* minor is now LTS, so the sequence is
6.2 → 6.5 → 6.8 → **6.12** (6.11 is *not* LTS). Use **6.12.x (pin 6.12.1 today)** for
CI and releases.

| Line | Latest patch | Status |
|------|--------------|--------|
| 6.12 LTS | 6.12.1 (6.12.2 planned Jan 2027) | Supported to 2031-09-30 |
| 6.11 | 6.11.3 | Standard support to 2027-03-17 |
| 6.9, 6.10 | 6.9.3, 6.10.3 | Ended |
| 6.8 LTS | 6.8.9 (commercial) | Supported to 2029-10-08; open-source tags stop at **v6.8.3** |
| 6.5 LTS | 6.5.12 (commercial) | Ended (extended security maintenance only) |
| 6.4 | 6.4.3 | Ended; our floor only because Ubuntu 24.04 ships 6.4.2 |

**Evidence.**
- [D] https://doc.qt.io/qt-6/qt-releases.html (page is for 6.12): patch levels and
  support end dates above; rule "every third minor before 6.8, every fourth since";
  early LTS patch releases are public, later ones reach commercial customers first.
- [D] https://www.qt.io/blog/qt-6.12-released — dated 30 Sep 2026, LTS, ~5 years.
  https://www.qt.io/blog/qt-6.12.1-released — 24 Nov 2026, 500+ fixes, 6.12.2 in Jan 2027.
- [D] https://www.qt.io/development/qt-framework/release-cycle — "every 4th minor is LTS".
- [S] `git ls-remote --tags github.com/qt/qtmultimedia`: `v6.12.0`, `v6.12.1`, `v6.11.0–3`
  exist; the 6.8 series ends at `v6.8.3`.
- Discrepancy: the summary I obtained of the releases table flagged only 6.2/6.5/6.8
  as "LTS" in the name column while giving 6.12 a five-year end date; the release blog
  and release-cycle page both call 6.12 LTS explicitly. I treat 6.12 as LTS.

**Implication.**
- 6.12 is the only line that is simultaneously (a) open-source patched right now,
  (b) able to target the API level Google Play demands (Q2), (c) pitch-correct at
  speed (Q5). 6.8 LTS fails all three for an open-source project.
- Open-source 6.12 patch releases will stop at some point (6.8 stopped after .3).
  Plan to re-evaluate when 6.13 (spring 2027) ships; do not promise "we stay on LTS".
- Qt 6.12 itself needs **CMake ≥ 3.25** [D whatsnew612]; set
  `cmake_minimum_required(VERSION 3.25)` (the sandbox has 3.28.3 [L]).
- 6.12 is the last Qt to support Windows 10 [D supported-platforms].

### 2. Android toolchain for Qt 6.12 and the Play target-API rule

**Answer.**

| Item | Qt 6.12 value | Source |
|------|---------------|--------|
| Android versions | 9 (API 28) … 17 (API 37) | [D] supported-platforms |
| Default `minSdk` / `targetSdk` | 28 / **37** | [S] `androiddeployqt/main.cpp` |
| ABIs | arm64-v8a, armeabi-v7a, x86_64, x86 | [D] |
| NDK | **r30 (30.0.16248370)**, Clang 21 — use exactly the NDK Qt was built with | [D] |
| JDK | **21** (template compiles Java at source level 17) | [D], [S] `templates/build.gradle` |
| Gradle / AGP | **9.5.1 / 9.2.1** | [D] whatsnew612, [S] template |
| Bundled AndroidX | `androidx.core:core:1.17.0` | [S] template |
| 16 KB pages | Supported out of the box since 6.10 (also 6.9.3; 6.8.5/6.5.11 commercial only). Qt's Android FFmpeg is built with a 16 KB option | [D] android-15-and-16 blog, [S] `install-ffmpeg-android.sh` |
| Packages | APK, AAB, AAR; multi-ABI needs CMake | [D] |

Google Play: **since 31 Aug 2026 new apps and updates must target API 36+**; existing
apps must target 35+ to stay visible on newer devices; extensions ran to 1 Nov 2026.
16 KB page support has been mandatory for Android-15+ targets since 1 Nov 2025.

**Evidence.**
- [D] https://doc.qt.io/qt-6/supported-platforms.html (6.12) and
  https://doc.qt.io/qt-6/whatsnew612.html (Gradle 9.5.1, AGP 9.2.1, target 37, NDK r30).
- [D] https://developer.android.com/google/play/requirements/target-sdk (dates, levels).
- [D] https://developer.android.com/ndk/downloads — r30 is listed as the current LTS NDK.
- [D] https://www.qt.io/blog/android-15-and-16-support (16 KB per Qt line; minimum
  stays API 28 until roughly Qt 6.13).
- [D] https://developer.android.com/about/versions/16/behavior-changes-16 — for
  targets ≥ 36: edge-to-edge can no longer be opted out of; predictive back is on;
  on displays ≥ 600 dp wide **orientation/aspect/resizability locks are ignored**, and
  the temporary opt-out does not apply to apps targeting 37.
- [U] Next year's Play floor is presumably API 37 by Aug 2027 (one third-party
  headline says so; no primary source read).

**Implication.**
- Keep Qt's default `targetSdk 37`, `minSdk 28`. Nothing older than Qt 6.10 can ship
  a Play update today without commercial patches.
- **OB-3 is enforced by the platform**: on tablets the app cannot lock portrait. The
  UI must be genuinely adaptive on Android; test resizing/multi-window from day one.
- Pin the SDK pieces in CI: `platforms;android-37`, `ndk;30.0.16248370`, JDK 21.
  (`build-tools` revision to pair with AGP 9.2.1: [U], let AGP pull its default.)
- Ship arm64-v8a + armeabi-v7a (+ x86_64 for emulator CI). Each ABI needs its own Qt
  install; multi-ABI is driven by `QT_ANDROID_ABIS` / `QT_ANDROID_BUILD_ALL_ABIS`.

### 3. API differences 6.4 → 6.12 that affect us

**Answer (first the rule that removes most of the pain).** Android is only ever built
with 6.12, so **Android-only code (JNI, manifest, Gradle, SAF, service) never has to
compile on 6.4**. The 6.4 floor constrains *shared C++/QML/CMake* only.

| Feature | Since | On 6.4.2 | What to do |
|---------|-------|----------|------------|
| `qt_standard_project_setup(REQUIRES/SUPPORTS_UP_TO)` | 6.5 | Macro ignores the extra words silently [L] | Safe to write `REQUIRES 6.5` unconditionally; it only takes effect on ≥ 6.5 |
| QTP0001 (`:/qt/qml/` default prefix) | 6.5 | Not known | Always pass `RESOURCE_PREFIX /qt/qml` to `qt_add_qml_module`, **and** call `engine.addImportPath(u":/qt/qml"_s)` — 6.4.2's import path list lacks it [L] |
| QTP0004 (qmldir per sub-directory), QTP0005 (targets as QML deps) | 6.8 | n/a | Keep each QML module's files in one directory; pass module URIs, not targets, in `DEPENDENCIES` |
| QTP0006–0008 | 6.12 | n/a | Irrelevant (Wayland codegen, deploy scripts) |
| `QQmlApplicationEngine::loadFromModule` | 6.5 [S] | Missing | `engine.load(QUrl(u"qrc:/qt/qml/Dogear/Main.qml"_s))`, or guard |
| `pragma ComponentBehavior: Bound` | **6.4** [S doc table] | Works [L] | Use it everywhere, unguarded — ADR-002 lists it as off-limits; that entry can be dropped |
| `pragma FunctionSignatureBehavior`, `ValueTypeBehavior` | 6.5 | Missing | Do not write these pragmas |
| Typed function parameters, inline components, `required property`, `list<string>` | ≤ 6.4 | Work [L] | Use |
| `QtQuick.Effects` (`MultiEffect`) | 6.5 | "module not installed" [L] | Avoid in shared QML; see below |
| `Qt5Compat.GraphicalEffects` | 6.0 | Works [L] | Only fallback; extra module on every platform |
| Material 3 look; `Material.roundedScale`, `Material.containerStyle` | 6.5 [S] | Properties do not exist [L] | Moot under ADR-010 (own controls on `QtQuick.Templates`); confirms why that ADR is right |
| `FluentWinUI3` style | 6.8 [S] | Missing | Not needed (ADR-010) |
| `QtQuick.Controls.Native` import | 6.12 | Missing | Do not use |
| `Popup.popupType` | 6.8 | Missing [L] | Avoid |
| `SafeArea`, `QWindow::safeAreaMargins()`, `Qt.ExpandedClientAreaHint` | 6.9 [S] (works on Android from 6.9.2) | `SafeArea` → ReferenceError [L] | Wrap in our own C++ singleton, guarded (below) |
| `LayoutItemProxy`, `GridLayout.uniformCellWidths` | 6.6 [S] | Missing [L] | Avoid; use states/Loader for adaptive layouts |
| `FlexboxLayout`, `SearchField` | 6.10 | Missing | Avoid |
| QML `Settings` in `import QtCore` | 6.5 | `QtCore` module exists but has only `StandardPaths` [L] | Expose settings from C++ (`QSettings` behind our own type) |
| `Qt.styleHints.colorScheme` | 6.5 [U] | Evaluates to `undefined`, no error [L] | Read system theme in C++ with a guard; own theme object |
| `QPermission` / `qApp->requestPermission()` | 6.5 | Header absent [S] | Not needed: no storage/notification permission class exists anyway (Q10, Q11) |
| `QMediaPlayer::pitchCompensation*` | 6.10 | Missing [L] | Guard (Q5) |
| `QMediaPlayer::audioBufferOutput`, `QAudioBufferOutput` | 6.8 | Missing | Guard |
| `QPlaybackOptions` (network timeout, probe size) | 6.10 | Missing | Guard |
| `qt_add_translations` new signature, `I18N_TRANSLATED_LANGUAGES` | 6.7 | Old `qt_add_translations(target TS_FILES …)` only [L] | Old form still accepted on 6.12 (deprecated): use it, or wrap by `Qt6_VERSION` |
| Private modules need `find_package(Qt6 COMPONENTS CorePrivate)` | 6.10 [D whatsnew610] | Component does not exist | `if(Qt6_VERSION VERSION_GREATER_EQUAL 6.10)` around it |
| `qt_add_android_permission`, `QT_ANDROID_APP_NAME/ICON/COMPILE_SDK_VERSION` | 6.9 | n/a | Android-only, free to use |
| `QT_ANDROID_PACKAGE_NAME` | 6.8 | n/a | Free to use |
| `QJniArray` | 6.8 | n/a | Free to use (Android-only) |
| `QNativeInterface::QAndroidApplication::context()` | returns `QJniObject` in 6.12, `jobject` in 6.4 [S] | n/a | Assign to `QJniObject` — compiles either way |
| `QtAndroidPrivate::requestPermission(const QString&)` | present in 6.4.2 and 6.12.1 [S] | — | Usable for `POST_NOTIFICATIONS` (private API) |
| Android Back key | 6.12: unhandled Back backgrounds the app instead of quitting [D whatsnew612] | — | Good for playback; still handle Back for in-app navigation |

**Evidence.** [S] `qtdeclarative@v6.12.1` (`structure.qdoc` pragma table,
`qtp0001/4/5.qdoc`, `qquicksafearea.cpp`, `qquicklayoutitemproxy.cpp`, `qquickpopup.cpp`,
Material doc), `qtbase@v6.12.1` vs `@v6.4.2` (`Qt6CoreMacros.cmake`, `qpermissions.h`,
`qandroidextras_p.h`, `qcoreapplication_platform.h`, `cmake-properties.qdoc`),
`qttools@v6.12.1` (`cmake-macros.qdoc`). [L] Two probe programs built against 6.4.2
(`QQmlComponent::setData` on 23 snippets; `QQmlEngine::importPathList()`).
[D] https://doc.qt.io/qt-6/whatsnew612.html, https://doc.qt.io/qt-6.12/whatsnew610.html,
https://www.qt.io/blog/expanded-client-areas-and-safe-areas-in-qt-6.9,
https://planet.kde.org/volker-krause-2025-09-27-kde-android-news-september-2025
(SafeArea did not function on Android before 6.9.2).

**Implication.**
- Maintain one file `cmake/DogearQtCompat.cmake` and one header `QtCompat.h`; forbid
  `QT_VERSION_CHECK` anywhere else. The guard list is short: pitch compensation,
  audio buffer output, playback options, safe-area margins, colour scheme, CorePrivate.
- Safe areas: expose `Dogear.WindowInsets` (C++ `QML_SINGLETON`, four margins) that
  forwards `QWindow::safeAreaMargins()` under `#if QT_VERSION >= 6.9` and returns
  zeros otherwise. QML never mentions `SafeArea` directly. KDE Kirigami uses the same
  polyfill idea [D planet.kde.org].
- Effects: design v1 without blur/shadow effects (Material elevation is enough). If
  one is needed later, hide it in a single component chosen by Qt version.
- ADR-010 (own controls on `QtQuick.Templates`) already removes the Material 2→3
  drift. Still pin the *fallback* style to `Basic` on every platform
  (`QQuickStyle::setStyle("Basic")` before the engine loads): anything that pulls in
  stock Controls — notably the non-native fallback of `QtQuick.Dialogs` — otherwise
  takes the per-OS default (Android Material, Linux Fusion, Windows "Windows")
  [S styles doc].
- Run `qmllint` as a CI gate on the 6.12 job only (the 6.4 linter is older and noisier [U]).

---

## B. Audio

### 4. Qt Multimedia backends and codec coverage

**Answer.**

| Platform | 6.4.2 default | 6.5 → 6.12 default | Native backend status in 6.12 |
|----------|---------------|--------------|-------------------------------|
| Linux desktop | GStreamer | **FFmpeg** | GStreamer kept for embedded only |
| Windows | Windows Media Foundation | **FFmpeg** | WMF deprecated since 6.10 |
| Android | `android.media.MediaPlayer`/MediaCodec | **FFmpeg** | Deprecated since 6.8 |
| macOS/iOS | AVFoundation | FFmpeg | AVFoundation still selectable |

- Selection: environment variable **`QT_MEDIA_BACKEND`** = `ffmpeg` | `gstreamer` |
  `windows` | `android` | `darwin`, read once when the first multimedia object is
  created. Set it with `qputenv` at the top of `main()`.
- In 6.4 the FFmpeg backend exists but is a technology preview and is deliberately
  *not* preferred when a native plugin is present.
- Qt 6.12 ships **FFmpeg 9.0.2**, dynamically linked, LGPL-only feature set, with
  `avfilter` and `avdevice` disabled; the Android build adds `--enable-mediacodec
  --enable-jni --enable-openssl`. Deployment tools bundle it automatically everywhere
  except Linux/X11 desktop; on Android 6.12 also deploys OpenSSL when FFmpeg needs it.

Codec/container coverage (decode):

| Format | FFmpeg backend (6.12, all platforms incl. Android) | 6.4 GStreamer (dev box) | Android native backend |
|--------|---------------------------------------------------|-------------------------|------------------------|
| mp3; m4a/m4b AAC; flac; wav; ogg vorbis; opus | Yes | Plugin-dependent | Mostly yes |
| ALAC; wma; aiff; ape; wv (WavPack); mka; webm; ac3/eac3; amr/awb | Yes (FFmpeg native decoders; nothing is disabled in Qt's configure line) | Plugin-dependent | Patchy / device-dependent [U] |
| aax (Audible DRM) | No — out of scope | No | No |

**Evidence.**
- [D] https://doc.qt.io/qt-6/qtmultimedia-index.html (6.12.1): FFmpeg default except
  WebAssembly/embedded Linux; deprecations; FFmpeg 9.0.2; bundling rule; "prebuilt
  libraries include only permissively licensed features"; `QT_DEFAULT_MEDIA_BACKEND`
  build option. https://doc.qt.io/qt-6.4/qtmultimedia-index.html: native defaults, FFmpeg
  "technology preview".
- [S] `qplatformmediaintegration.cpp` @v6.4.2 ("prefer platform specific backend over
  ffmpeg until it becomes mature") and @v6.12.1 (`defaultBackend()` returns `ffmpeg`
  on Linux/Windows/Darwin/Android).
- [S] `qt5@v6.12.1/coin/provisioning/common/shared/ffmpeg_config_options.txt`:
  `--disable-programs --disable-doc --disable-debug --enable-network --disable-lzma
  --enable-pic --disable-vulkan --disable-v4l2-m2m --disable-decoder=truemotion1
  --disable-avdevice --disable-avfilter`; `install-ffmpeg-android.sh` adds the Android
  flags and a 4 KB/16 KB page-size switch; `ffmpeg-installation-utils.sh` pins 9.0.2.
- [L] On the dev box `QMediaFormat::supported*(Decode)` reports, with the default
  (GStreamer) backend, only AVI/Wave containers and MP3/AAC/AC3/Vorbis/Wave/WMA codecs;
  with `QT_MEDIA_BACKEND=ffmpeg` it adds Ogg, Matroska, MP4, FLAC, WebM, WMA, Opus,
  ALAC, EAC3. MP3, M4B and Opus files actually loaded and seeked under the 6.4.2
  FFmpeg backend.
- [S] The same `defaultBackend()` (FFmpeg first on Linux, Windows, Darwin **and
  Android**) is already present at v6.5.3, v6.6.3, v6.7.3 and v6.8.3: FFmpeg has been
  the default since the 6.5 series. (https://www.qt.io/blog/ffmpeg-android: enabled
  for Android in 6.5.2.)
- [U] The per-format "Yes" for 6.12 is inferred from the configure line plus FFmpeg's
  native decoder set; nothing was played on an Android device.
- [U] Whether the `qtmultimedia` archive that `aqtinstall` downloads for Android
  contains the FFmpeg `.so` files could not be checked (download.qt.io blocked).

**Implication.**
- **Decide: FFmpeg backend everywhere, never the native ones.** Set
  `QT_MEDIA_BACKEND=ffmpeg` explicitly (also on the 6.4 dev box, so developers test
  the same code path they ship, preview quality notwithstanding).
- `QMediaFormat` cannot even name APE/WavPack/AIFF/AMR, so it is useless as our
  capability oracle. Keep our own extension → format table and treat "player reached
  `LoadedMedia`" as the truth; record unplayable files per book instead of hiding them.
- First CI Android build must assert the APK contains `libavcodec`, `libavformat`,
  `libswresample`, `libssl`, `libcrypto` for each ABI (closes the [U] above).
- Linux desktop release artefacts must bundle Qt's FFmpeg libraries by hand (Q14).
  Distro builds use the distro's FFmpeg, whose codec set is the distro's choice.
- HTTPS streaming goes through FFmpeg's TLS, not Qt Network (Q6).

### 5. Playback speed and pitch

**Answer.** Pitch-preserving speed exists **only in the FFmpeg backend from Qt 6.9**,
and is controllable from **6.10**:

| Qt / backend | Behaviour when `playbackRate != 1` |
|--------------|-------------------------------------|
| FFmpeg ≤ 6.8.x (incl. 6.4 preview) | Resamples → **pitch shifts** ("chipmunk") |
| FFmpeg 6.9 | Time-stretch via bundled Signalsmith Stretch, always on, no API |
| FFmpeg ≥ 6.10 | Same, plus `pitchCompensation` (default true) and `pitchCompensationAvailability` = `Available` |
| GStreamer 6.12 | `AlwaysOn` |
| GStreamer 6.4 | No tempo element in the pipeline → pitch shifts [S, U]; a rate set before the media is loaded is ignored [C] |
| Android native (6.4 and 6.12) | Qt *deliberately* sets Android's pitch equal to the rate → pitch shifts |
| Windows WMF | `Unavailable` |

Rate range: the FFmpeg backend only clamps to ≥ 0; no upper bound in code. Quality at
extreme rates was not measured.

**Evidence.**
- [S] `qtmultimedia` tags: `qffmpegaudiorenderer.cpp` has no stretch code at v6.5.3 and
  v6.8.3, includes `signalsmith-stretch.h` at v6.9.0; `qmediaplayer.h` gains
  `pitchCompensation` at v6.10.0. v6.12.1: `QFFmpegMediaPlayer::pitchCompensationAvailability()`
  → `Available`; GStreamer → `AlwaysOn`; base class (Android native, WMF) → `Unavailable`.
  `QtAndroidMediaPlayer.java` (both tags): `playbackParams.setPitch(Math.abs(rate))`
  with a comment that this is for consistency with other backends.
  v6.4.2 `qffmpegdecoder.cpp`: output sample rate divided by the rate.
- [D] https://doc.qt.io/qt/qmediaplayer.html (6.12): both members "since 6.10";
  compensation raises CPU load. https://doc.qt.io/qt-6.12/whatsnew610.html.
  https://doc.qt.io/qt-6/qtmultimedia-attribution-signalsmith-stretch.html (MIT, v1.1.0).
- [D] https://bugs.kde.org/show_bug.cgi?id=508302 — KDE's podcast app shipped
  chipmunk audio when it fell back to the Qt Multimedia backend; a real-world example
  of this trap.
- Qt bug tracker entries on pitch compensation could not be opened; "known bugs" is
  therefore limited to what the source and the KDE report show.

**Implication.**
- This alone rules out Qt 6.8 LTS and both native backends for an audiobook app.
- `AudioEngine` exposes `capabilities().pitchPreservingRate` (true on ≥ 6.9 FFmpeg).
  On 6.4 dev builds speed change works but sounds wrong; show a one-line developer
  notice, do not build a workaround — releases are 6.12.
- Guard: `#if QT_VERSION >= QT_VERSION_CHECK(6,10,0)` → `setPitchCompensation(true)`
  and read the availability enum; 6.9 needs nothing; below 6.9 report "unavailable".
- Always (re)apply the rate after `LoadedMedia` and after every source change [C].
- UI range 0.5×–3.0× in 0.05 steps is a product choice; add a listening test at 2×/3×
  on a low-end phone to the audio test plan (CPU cost and artefacts are [U]).

### 6. `QMediaPlayer::setSourceDevice(QIODevice*, QUrl)`

**Answer.**
- Give it an **open, readable, non-sequential device with a correct `size()`**. A
  sequential device loads but has duration 0 and cannot seek.
- The second argument is only a hint (file name/extension for format detection). It
  was not needed for MP3/M4B/Opus/WAV in tests, but pass `QUrl("x.<ext>")` anyway.
- The player never owns the device. Clear the source before destroying the device.
- **The backend reads the device from its own threads**, not the thread that created
  it: in 6.12 the open/probe step runs on the global thread pool and demuxing runs on
  a dedicated `QThread`. The device must not rely on thread affinity, signals or an
  event loop, and must lock whatever it shares (e.g. one archive handle used by the
  scanner at the same time).
- It works on Android: for `content://` URLs Qt itself wraps a `QFile` and feeds it
  through this very path.
- Both 6.4.2 plugins (GStreamer and FFmpeg) play from a `QIODevice` [C]; I verified
  load + seek for the FFmpeg one [L].

HTTP(S): hand the URL to `setSource()`. In the FFmpeg backend the network I/O is
FFmpeg's own (`avformat_open_input`), not `QNetworkAccessManager`: Qt proxy settings,
cookies, cache and TLS configuration do not apply. Buffering feedback is coarse:
`bufferProgress` is 0, 0.25 (while `BufferingMedia`) or 1; the demuxer keeps about 4 s
(max 32 MB) queued; `StalledMedia`/`BufferingMedia` statuses are emitted. Seeking in a
remote MP3 works through HTTP Range: FFmpeg's HTTP client sends `Range: bytes=N-`,
honours `Accept-Ranges`, and follows up to 8 redirects [S]; it was not exercised
against a real server here. **Automatic reconnect is off by default in FFmpeg and Qt
does not switch it on** [S], so a dropped connection surfaces as a player error —
our engine must reopen at the last position. On Android Qt 6.12 supplies FFmpeg with
a CA bundle so `https://` verifies.

**Evidence.**
- [D] https://doc.qt.io/qt/qmediaplayer.html: device must be open and readable (macOS:
  seekable); URL optional, helps resolve MIME type; call returns before loading.
- [S] @v6.12.1 `qffmpegmediadataholder.cpp` (`loadMedia`: opens the device if closed,
  `seek(0)` for random-access devices, marks sequential ones unseekable, 32 KB AVIO
  buffer, passes the URL string as the name, network timeout from `QPlaybackOptions`,
  Android CA-bundle block referencing QTBUG-150720), `qffmpegioutils.cpp` (read/seek
  callbacks; `AVSEEK_SIZE` answered from `size()`), `qffmpegmediaplayer.cpp`
  (`QtConcurrent::run` for loading; `bufferProgress` constants with a "to be improved"
  note), `qffmpegplaybackengine.cpp` (one `QThread` per engine object class),
  `qffmpegdemuxer.cpp` (4 s / 32 MB limits), `qmediaplayer.cpp` (`content` scheme →
  `QFile` → stream). `FFmpeg@n9.0.2/libavformat/http.c` (`Range: bytes=`,
  `seekable` auto, `MAX_REDIRECTS 8`, `reconnect` default 0).
- [L] Qt 6.4.2 + `QT_MEDIA_BACKEND=ffmpeg`, custom `QIODevice` subclass: 20 s WAV, 30 s
  MP3, M4B (AAC) and Opus all reached `LoadedMedia` with the right duration and
  `setPosition(10000)` landed at 10 001 ms; the same device flagged sequential gave
  duration 0 and ignored the seek.
- [L] **Crash warning:** on 6.4.2 the FFmpeg backend **segfaults (exit 139)** when a
  `QAudioOutput` is attached and the machine has no audio device ("No audio device
  detected"). Without a `QAudioOutput` it runs. The GStreamer backend did nothing at
  all in my no-audio sandbox (inconclusive; see [C] for the positive result).

**Implication.**
- Architecture: one small pull-based abstraction, e.g. `ByteSource` (`size()`,
  `readAt(offset, buf, n)`, thread-safe), with implementations *local file*, *Android
  content fd*, *HTTP range (later)*; on top of it `ZipEntrySource` etc.; and one
  adapter `ByteSourceDevice : QIODevice` for Qt Multimedia, one `TagLib::IOStream`
  adapter, one libarchive callback adapter. Everything that reads audio bytes goes
  through it.
- Streaming v1: pass plain URLs to `setSource()` and accept FFmpeg's networking;
  treat a network error as "retry from saved position with back-off", because
  nothing below us reconnects. A
  Range-capable `HttpByteSource` (own thread + `QNetworkAccessManager`, blocking
  reads for the media thread) is the upgrade path when we need caching, resume or
  "play a remote zip"; design the interface so it can be added without touching the
  engine.
- Headless tests: never attach a real `QAudioOutput` unless an audio server exists;
  in CI start a dummy sink (PipeWire/PulseAudio null sink) or run engine tests
  output-less. Add this to `CONTRIBUTING.md`.
- Use `QPlaybackOptions::networkTimeout` on ≥ 6.10 (guarded).

### 7. Gapless transition between files of one book

**Answer.** `QMediaPlayer` cannot do sample-accurate gapless. Each `setSource` builds a
new playback engine and a new `QAudioSink`; expect an audible gap of tens to a few
hundred milliseconds [U for the number], plus the encoder padding inherent in MP3.
Realistic options, in order of cost:
1. **Accept the gap** (most audiobook file boundaries are chapter/track ends).
2. **Two players**: preload file N+1 in a second, paused `QMediaPlayer` while N plays,
   start it on `EndOfMedia` (or slightly before, using position). Cuts the gap to the
   sink start-up latency; not gapless; doubles decoder memory briefly.
3. Own decode pipeline (Q9): the only way to true gapless and cross-file skip-silence.

Do not concatenate files into one virtual device: it breaks for any container format
and corrupts duration/seek for raw MP3.

**Evidence.** [S] @v6.12.1 `qffmpegmediaplayer.cpp` (`m_playbackEngine =
std::make_unique<PlaybackEngine>` per media), `qffmpegaudiorenderer.cpp` (sink created
per renderer; sink reset on every seek). No gapless API exists in Qt 6 (the Qt 5
`QMediaGaplessPlaybackControl` has no successor) [U].

**Implication.** Specify "near-gapless (option 2) as a later enhancement behind the
`AudioEngine` interface; v1 ships option 1". The book-level position model
(book offset ↔ file index + file offset) must live *above* the engine so either
strategy fits.

### 8. Chapters

**Answer.** Qt Multimedia exposes **no chapter metadata in any version** (the string
"chapter" does not occur in `qtmultimedia/src` at v6.12.1 [S]). TagLib covers all four
sources, but MP4 and Matroska chapters only in new releases:

| Source | TagLib 1.13 (Ubuntu 24.04) | TagLib 2.3.x |
|--------|----------------------------|--------------|
| ID3v2 `CHAP`/`CTOC` (mp3) | Yes (`ChapterFrame`, `TableOfContentsFrame`) [L headers] | Yes |
| MP4 Nero `chpl` and QuickTime chapter track (m4b) | **No** | **Yes — since 2.3** (`MP4::File::neroChapters()`, `qtChapters()`) |
| Matroska chapters (mka) | No (no Matroska support at all) | Yes — Matroska since 2.2 |
| Ogg/Opus/FLAC `CHAPTERxx` Vorbis comments | Yes (ordinary comment fields; we parse the convention) | Yes |

**Evidence.** [S] `taglib@v2.3.2/CHANGELOG.md` ("2.3 (May 10, 2026): MP4: Support for
chapters (Nero and QuickTime)"; "2.2 (Feb 18, 2026): Support for Matroska (MKA, MKV)
and WebM"; 2.3.1 fixes for both), `taglib/mp4/mp4file.h`, `mp4chapter.h`
(`title()`, `startTime()`), `taglib/matroska/matroskachapter*.h`.

**Implication.** Least-dependency route: **build with TagLib ≥ 2.3.2 (vendored by
default, Q15/Q17)** and write no container parser of our own. When a packager builds
against system TagLib < 2.3, compile with `DOGEAR_HAVE_MP4_CHAPTERS=0` and degrade
(file-per-chapter books still work). Put chapter extraction behind one function
returning `{title, startMs}` so a hand-written `chpl` reader could be added later
without design change. Sidecar `.cue` files are a fifth source worth planning for [U].

### 9. Skip silence, volume boost, mono, equaliser

**Answer.** None of these is possible with Qt Multimedia's player alone:
- `QAudioOutput` offers device, volume (0–1) and mute, nothing else [S].
- `QAudioBufferOutput` (6.8+) only *taps* decoded PCM; it cannot alter what is played.
- **`QAudioDecoder` has no seek** — `start()`/`stop()` only, position is read-only [S].
  It cannot be the decoder of a seekable player.

So these features need our own pipeline: decode → DSP (gain, mono, EQ, silence
trimming, time-stretch) → `QAudioSink`. Ways to get the decoder:

| Route | Cost / risk |
|-------|-------------|
| A. Keep `QMediaPlayer` as demuxer/decoder with **only** a `QAudioBufferOutput`, do DSP + own time-stretch + `QAudioSink` ourselves (Qt ≥ 6.8) | Smallest; but pacing, A/V clock, rate handling in this mode are unproven — **needs a spike** [U] |
| B. Link FFmpeg (`libavformat`/`libavcodec`/`libswresample`) directly | Full control and true gapless; we then own packaging of FFmpeg on three platforms, a clock, buffering, device changes, error recovery. Order of several engineer-weeks plus ongoing upkeep [U] |
| C. Platform players (ExoPlayer on Android etc.) | Splits the engine per platform; contradicts the decided design |

**Evidence.** [S] @v6.12.1 `qaudiooutput.h`, `qaudiodecoder.h`, `qaudiobufferoutput.h`,
`qmediaplayer.cpp` docs for `audioBufferOutput` (buffers arrive roughly in step with
playback and are *not* rate-scaled).

**Implication for the `AudioEngine` interface (lock now, implement later).**
- Capability flags: `pitchPreservingRate`, `gapless`, `skipSilence`, `gainBoost`,
  `monoDownmix`, `equalizer`; UI hides what the engine lacks.
- Commands are asynchronous and idempotent (`load(source, startPos)`, `play`, `pause`,
  `seek`, `setRate`, `setGainDb`, `setMono`, …); state comes back as signals.
- The engine receives a `ByteSource`/device *factory*, never a path, so a second
  engine can open the same media.
- Positions are `qint64` milliseconds of *media time* (independent of rate).
- Nothing outside the engine may include `<QMediaPlayer>`.

---

## C. Android platform integration

### 10. Background playback

**Answer (recommended architecture).** Keep the C++ player in the normal Qt
(activity) process and add a **thin Java foreground service in the same process**
whose only jobs are to keep the process alive and to speak Android's media protocols:

```
QML UI ── PlaybackController (C++) ── AudioEngine (QMediaPlayer, FFmpeg backend)
                 ▲  JNI (native methods / QJniObject), same process
                 ▼
org.dogear.playback.PlaybackService  (Java, extends Media3 MediaSessionService)
   ├─ MediaSession + SimpleBasePlayer proxy → forwards play/pause/seek/skip to C++,
   │    mirrors state/metadata/position from C++  → MediaStyle notification,
   │    lock screen, Bluetooth/headset buttons, Wear, Assistant
   ├─ foreground type mediaPlayback
   ├─ audio focus (AudioManager.requestAudioFocus; pause on loss, never duck speech)
   ├─ ACTION_AUDIO_BECOMING_NOISY receiver → pause
   └─ PARTIAL_WAKE_LOCK while playing; WifiLock while streaming
```

Facts this rests on:
- **Qt Multimedia does none of the Android media plumbing**: no audio focus, no media
  session, no noisy-receiver, no wake lock [S grep of `qtmultimedia@v6.12.1`].
- **`android.app.background_running` defaults to false**: Qt blocks its event loops
  once the activity is stopped. It must be `true` or position saving, sleep timers and
  next-file transitions stop with the screen [S manifest doc, `QtLoader.java`]. Qt
  warns that drawing while suspended can crash — keep the scene idle in background.
- **`QtActivityBase.onDestroy()` calls `System.exit(0)`** [S]. If the user swipes the
  task away (or Android destroys the activity), the whole process — player and
  service included — ends. Playback therefore survives *screen off* and *leaving the
  foreground*, **not** task removal. That matches the brief; the only way to outlive
  the activity is a separate-process `QtService`.
- A foreground service of type `mediaPlayback` needs both `FOREGROUND_SERVICE` and
  `FOREGROUND_SERVICE_MEDIA_PLAYBACK`; it cannot be started from `BOOT_COMPLETED` on
  Android 15+ targets [D].
- Media-session notifications are exempt from the `POST_NOTIFICATIONS` runtime
  permission and a foreground service may start without it [D]. We still want the
  permission for "download finished" notices; `QPermission` has no notification class
  [S], so request it over JNI at a meaningful moment, not at first launch.
- A `MediaSession` accepts any `Player`; `SimpleBasePlayer` is the documented base
  for wrapping a non-ExoPlayer engine [D]. Automatic audio-focus handling is an
  ExoPlayer feature, so with a proxy player we do it ourselves [U].
- `MediaSessionService` posts and updates the MediaStyle notification itself and
  drops out of the foreground after ~10 minutes of pause [D].

Manifest additions (inside our package template):

```xml
<uses-permission android:name="android.permission.FOREGROUND_SERVICE"/>
<uses-permission android:name="android.permission.FOREGROUND_SERVICE_MEDIA_PLAYBACK"/>
<uses-permission android:name="android.permission.POST_NOTIFICATIONS"/>
<uses-permission android:name="android.permission.WAKE_LOCK"/>
<uses-permission android:name="android.permission.INTERNET"/>
<uses-permission android:name="android.permission.ACCESS_NETWORK_STATE"/>

<activity android:name="org.qtproject.qt.android.bindings.QtActivity" ... >
    <!-- keep Qt's own entries from the 6.12 template, then add: -->
    <meta-data android:name="android.app.background_running" android:value="true"/>
</activity>

<service android:name="org.dogear.playback.PlaybackService"
         android:foregroundServiceType="mediaPlayback"
         android:exported="true">
    <intent-filter>
        <action android:name="androidx.media3.session.MediaSessionService"/>
    </intent-filter>
</service>
<!-- only if we implement playback resumption: -->
<receiver android:name="androidx.media3.session.MediaButtonReceiver" android:exported="true">
    <intent-filter><action android:name="android.intent.action.MEDIA_BUTTON"/></intent-filter>
</receiver>
```

Gradle (`build.gradle` copied from Qt 6.12's template, plus two lines):

```gradle
dependencies {
    implementation fileTree(dir: 'libs', include: ['*.jar', '*.aar'])
    implementation 'androidx.core:core:1.17.0'            // from Qt's template
    implementation 'androidx.media3:media3-session:1.11.1'
    implementation 'androidx.media3:media3-common:1.11.1'  // SimpleBasePlayer
}
```

Adding Java and Gradle bits to a Qt CMake build:

```cmake
set_target_properties(dogear PROPERTIES
    QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android"
    QT_ANDROID_PACKAGE_NAME       "org.dogear.app"        # 6.8+
    QT_ANDROID_VERSION_NAME       "${PROJECT_VERSION}"
    QT_ANDROID_VERSION_CODE       "${DOGEAR_VERSION_CODE}")
# android/AndroidManifest.xml, android/build.gradle, android/res/…,
# android/src/org/dogear/playback/PlaybackService.java, …
```

`androiddeployqt` copies Qt's template into the build tree and then overlays that
directory, so any file we provide replaces Qt's. The mechanism is unchanged since
6.0; only the template content differs (6.4: AGP 7.2.1, no AndroidX; 6.12: AGP 9.2.1,
`namespace`, Kotlin source dirs, `androidx.core`). Consequence: **our `build.gradle`
and manifest are forks of the 6.12 template and must be re-diffed on every Qt bump.**

**Evidence.**
- [S] `qtbase@v6.12.1`: `src/android/templates/{AndroidManifest.xml,build.gradle}`,
  `android-manifest-file-configuration.qdoc`, `QtActivityBase.java`, `QtLoader.java`,
  `cmake-properties.qdoc` (`QT_ANDROID_PACKAGE_SOURCE_DIR`), `qpermissions.h`.
  `qtmultimedia@v6.12.1`: `src/multimedia/android/*` (AAudio stream, usage MEDIA).
- [D] https://developer.android.com/media/media3/session/background-playback
  (service declaration, automatic notification, 10-minute rule, `onTaskRemoved`),
  https://developer.android.com/develop/background-work/services/fgs/service-types,
  https://developer.android.com/media/media3/session/player (`SimpleBasePlayer`),
  https://developer.android.com/develop/ui/views/notifications/notification-permission,
  https://developer.android.com/jetpack/androidx/releases/media3 (stable **1.11.1**,
  10 Sep 2026; 1.12 is at rc01 and raises minSdk to 24),
  https://doc.qt.io/qt-6.12/android-services.html (same-process plain `Service` can
  call native code; separate-process `QtService` needs `android:process`, its own
  `lib_name`, and IPC; one Qt service per process).

**Alternatives considered.**
- *Separate-process `QtService` owning the engine* (UI talks to it via Qt Remote
  Objects/Binder). Survives task removal and can be cold-started by Android Auto or a
  headset button. Costs: second Qt runtime in memory, every player property crosses
  IPC, two processes on one SQLite file, harder debugging. Whether Qt Multimedia's
  FFmpeg backend behaves inside a `QAndroidService` is [U].
- *Framework `MediaSession` + hand-built notification, no Media3*: zero Gradle
  dependencies, ~300 lines more Java, no help with Auto/Wear conventions [U estimate].

**Android Auto.** Needs a browsable media library service that works while the app UI
is not running [U — the official page could not be fetched]. With the recommended
same-process design the C++ library is not loaded when Auto cold-starts the service,
so Auto is **not feasible in v1** without either the `QtService` variant or a
Java-side read of the database. Record it as a known consequence, not a surprise.

**Implication / decisions.**
1. Same-process Java `MediaSessionService` + `SimpleBasePlayer` proxy; engine stays in
   C++. Write it in Java (no Kotlin toolchain needed).
2. `PlaybackController` is the single owner of playback state and persistence and is
   already an asynchronous interface, so it can move into a `QtService` process later.
3. Start the service on the user's first Play (activity in foreground), stop it when
   playback has been paused long enough; never rely on background starts.
4. Persist position on every pause, seek, file change, focus loss, every ~10 s while
   playing, and in `onTaskRemoved`/`onDestroy` (the process is about to die).
5. A two-day spike must prove: proxy player drives the notification and lock screen;
   Bluetooth buttons reach C++; 30 min of screen-off playback on Android 14 and 16.

### 11. Storage Access Framework with Qt

**Answer.**
- **Picking a folder:** QML `FolderDialog` (QtQuick.Dialogs, present since 6.3, loads
  on 6.4.2 [L]) uses the native picker on Android. Qt's dialog helper fires
  `ACTION_OPEN_DOCUMENT_TREE` for directories and **already calls
  `takePersistableUriPermission`** on the result (read; read+write in save mode), in
  both 6.4.2 and 6.12.1 [S]. The result is a `content://…/tree/…` URI: store it.
- **Opening files:** `QFile("content://…")` works. 6.12 resolves the URI, calls
  `ContentResolver.openFileDescriptor` and hands the fd to the normal file engine, so
  `read`/`seek`/`size` behave like a real file *when the provider returns a seekable
  descriptor* (local storage does; cloud-backed providers may not [U]).
- **Listing:** `QDir`/`QDirIterator` on a tree URI works from 6.4.3/6.5 on, but each
  entry costs several Binder round-trips: the children query fetches only document
  IDs, and name, size, MIME type, flags and mtime are each a separate cursor query
  per file [S]. Thousands of files → tens of thousands of IPC calls. **Do not scan
  with `QDir`.**
- **Version split:** 6.4.2 has only a minimal content engine (open, size, exists,
  list names). The DocumentsContract-based rewrite landed in 6.4.3/6.5.0. Irrelevant
  for us because Android ships on 6.12.
- **Limits:** on Android 11+ the user cannot grant the storage root, the `Download`
  folder, or `Android/data`. A persisted grant dies if the folder is moved or
  deleted. `DISPLAY_NAME` is provider-defined; `SIZE` may be null. The number of
  persisted grants per app is capped [U: 512 on Android 11+, from memory] — persist
  tree grants only, one per library root.
- **`MANAGE_EXTERNAL_STORAGE`: not acceptable.** Play lists "media files access" as an
  invalid use of All-files access.

**Evidence.** [S] `qtbase` `qandroidplatformfiledialoghelper.cpp` @v6.4.2 and @v6.12.1;
`androidcontentfileengine.cpp` @v6.4.2 (202 lines), @v6.4.3/@v6.5.0 (826), @v6.12.1
(956: `open()`, `DocumentFile::listFiles()`, `Cursor::queryColumn` per attribute);
`qmediaplayer.cpp` (Qt's own use of `QFile` for content URLs).
[D] https://developer.android.com/training/data-storage/shared/documents-files,
https://support.google.com/googleplay/android-developer/answer/10467955,
https://doc.qt.io/qt-6.12/qstandardpaths.html (scoped storage: use the file dialog).

**Implication (how the C++ scanner, TagLib and libarchive read).**
- One Java helper class (`org.dogear.storage.Saf`), called over JNI:
  `listChildren(treeUri, documentId)` runs **one** `ContentResolver.query` per
  directory with projection `[document_id, _display_name, mime_type, _size,
  last_modified]` and returns the rows packed (parallel arrays); `openFd(uri)` returns
  `openFileDescriptor(uri,"r").detachFd()`.
- C++ `ContentFdSource : ByteSource` owns that fd and uses `pread()`; TagLib and
  libarchive read through the same adapters as on desktop. No JNI per read.
- Avoid the `/proc/self/fd/N` path trick; pass descriptors, never fake paths [U on
  how often re-opening fails, but the fd route makes the question moot].
- Identity for the library DB: `(treeUri, documentId)` as the Android "location",
  with size + mtime + content fingerprint for relocation invariance (OB-11).
- Detect non-seekable descriptors (`lseek` fails) and report "this storage provider
  cannot be streamed" instead of misbehaving.
- Desktop keeps plain paths; the scanner is written against an abstract
  `StorageTree` so both worlds share one implementation.
- Expect a first scan of several thousand files to take seconds, not milliseconds,
  even with batched queries: run it on a worker thread with progress and make it
  incremental (compare mtime/size before touching file contents).

### 12. App-private paths, backup, export

**Answer.**

| `QStandardPaths` | Linux | Windows | Android |
|------------------|-------|---------|---------|
| `AppDataLocation` | `~/.local/share/<APP>` | `C:/Users/<U>/AppData/Roaming/<APP>` | `<APPROOT>/files` |
| `AppLocalDataLocation` | same as above | `C:/Users/<U>/AppData/Local/<APP>` | `<APPROOT>/files` |
| `CacheLocation` | `~/.cache/<APP>` | `…/AppData/Local/<APP>/cache` | `<APPROOT>/cache` |
| `AppConfigLocation` | `~/.config/<APP>` | `…/AppData/Local/<APP>` | `<APPROOT>/files/settings` |
| `DownloadLocation` | `~/Downloads` | `C:/Users/<U>/Downloads` | not usable under scoped storage |

`<APP>` is `<organizationName>/<applicationName>` when an organisation name is set
(observed: `/root/.local/share/DogearOrg/Dogear`) [L].

Android Auto Backup: by default everything under `files/`, the databases directory,
shared preferences and the app's external files dir is backed up, **capped at 25 MB
per app**; cache and `getNoBackupFilesDir()` are excluded; exceeding the cap skips the
backup entirely. Rules are set with `android:dataExtractionRules` (API 31+) plus
`android:fullBackupContent` (older devices).

Export on Android: a `FileDialog` in save mode maps to `ACTION_CREATE_DOCUMENT`
[S dialog helper]; write the bytes through `QFile` on the returned content URI. The
picker never overwrites an existing name (it appends a number) [D].

**Evidence.** [D] https://doc.qt.io/qt-6.12/qstandardpaths.html,
https://developer.android.com/identity/data/autobackup,
https://developer.android.com/training/data-storage/shared/documents-files. [L] probe.

**Implication.**
- Database: `AppLocalDataLocation/dogear.db` (Windows: local, not roaming).
- Covers/thumbnails: `CacheLocation/covers` — regenerable; the OS may purge it.
- Downloaded books (ADR-017: persistent, not cache): desktop
  `AppLocalDataLocation/downloads`; Android the app-specific external files dir
  (`Android/data/<pkg>/files`, the second entry of
  `QStandardPaths::standardLocations(AppDataLocation)`, or `getExternalFilesDir(null)`
  over JNI) — an ordinary path, no permission, removed on uninstall. **That directory
  is inside Auto Backup's default set**, so a single downloaded book blows the 25 MB
  cap and silently disables backup of everything → **ship explicit backup rules that
  include only a database snapshot.**
- Do not let Android back up the live WAL database (it could copy the main file
  without its `-wal`). Write a consistent snapshot (`VACUUM INTO files/backup/dogear-backup.db`)
  when playback stops/app backgrounds and include only that file; restore it on first
  run if no database exists. This also gives desktop users an export format. [U: the
  snapshot-on-background timing needs a test; the design itself is standard.]
- Export (OB-14): stream-copy the cached archive to the chosen URI and verify the
  SHA-256 of what was written against the stored download hash.
- Set `QCoreApplication::setOrganizationName` deliberately (or leave it empty) before
  the first `QStandardPaths` call; changing it later moves every path.

---

## D. Desktop integration

### 13. MPRIS, sleep inhibition, Windows media controls

**Answer.**
- **MPRIS2:** implement directly with Qt D-Bus (two `QDBusAbstractAdaptor`s on
  `/org/mpris/MediaPlayer2`: `org.mpris.MediaPlayer2` and
  `org.mpris.MediaPlayer2.Player`, bus name `org.mpris.MediaPlayer2.dogear`, plus
  `PropertiesChanged` signals). It is a few hundred lines and avoids a dependency;
  I found no maintained, widely packaged Qt 6 MPRIS library to recommend [U — spec and
  library landscape from memory, not re-read].
- **Sleep inhibition (Linux):** while playing, ask the desktop portal
  (`org.freedesktop.portal.Inhibit`, suspend flag) and fall back to
  `org.freedesktop.login1.Manager.Inhibit("sleep", …)` outside sandboxes [U].
- **Windows SMTC:** a Win32 app obtains its `SystemMediaTransportControls` through
  `ISystemMediaTransportControlsInterop::GetForWindow(HWND)` (header
  `systemmediatransportcontrolsinterop.h`) and then uses the WinRT object via C++/WinRT.
  With **MSVC** the Windows SDK provides the projection headers. With **MinGW** it is
  possible but not turnkey: MSYS2 packages `cppwinrt` (3.0.260818.1, built Oct 2026),
  Qt's own MinGW kit does not.
- **Fallback keys (Windows):** handle `WM_APPCOMMAND` media commands in a native event
  filter (works while focused) [U]. Keep-awake: `SetThreadExecutionState` while
  playing [U].

**Evidence.** [D] https://learn.microsoft.com/en-us/windows/win32/api/systemmediatransportcontrolsinterop
(interface purpose only; the method page was not opened),
https://packages.msys2.org/packages/mingw-w64-ucrt-x86_64-cppwinrt,
https://doc.qt.io/qt-6/supported-platforms.html (MSVC 2022/2026, MinGW-w64 15.1).

**Implication.** One C++ interface `SystemMediaControls` (metadata, state, position,
command signals) with three back ends: MPRIS (Linux), SMTC (Windows, compiled only
under MSVC), Android (the Java session of Q10). **Windows releases are MSVC-only**;
MinGW stays a best-effort developer configuration without SMTC. Flatpak needs
`--own-name=org.mpris.MediaPlayer2.dogear` [U].

### 14. Packaging and distribution

**Answer.**
- **Linux:** produce an **AppImage in CI first** (linuxdeploy + linuxdeploy-plugin-qt;
  the plugin is alive — commits through Aug 2026 — and understands QML via
  `QML_SOURCES_PATHS`, extra modules/plugins via `EXTRA_QT_MODULES`,
  `EXTRA_PLATFORM_PLUGINS`). Add **Flatpak on the KDE runtime** as the long-term
  channel: a `qt6.12` runtime branch exists; KDE's policy keeps only the two newest Qt
  minors (≈ 10–12 months each), so the manifest needs a runtime bump about twice a
  year. Flatpak is less work per release once set up (Qt, portals, MPRIS, updates come
  with it) but costs a Flathub submission; AppImage is the least painful *to start*.
  Caveats: Qt's own Linux binaries need glibc ≥ 2.34 since 6.10; Qt's FFmpeg libraries
  are not auto-deployed on Linux desktop — copy them into the AppDir explicitly.
- **Windows:** `windeployqt --qmldir …` then **Inno Setup** for the installer (plus a
  portable zip). Qt Installer Framework is current at **4.11.0** (Mar 2026) but is
  heavier than we need. MSIX: `windeployqt --appx` is new in 6.12; treat as a later
  Store option. [U: no installer tool was test-driven.]
- **Android:** **AAB for Play**, **APK for GitHub releases/sideload**. Signing in CI:
  set `QT_ANDROID_SIGN_AAB`/`QT_ANDROID_SIGN_APK` and provide
  `QT_ANDROID_KEYSTORE_PATH`, `_ALIAS`, `_STORE_PASS`, `_KEY_PASS` as secrets (keystore
  stored base64 in a secret, decoded at job start). Use Play App Signing with a
  separate upload key [U].
- **F-Droid:** possible in principle (all dependencies are FLOSS; Media3/AndroidX come
  from Google Maven, which F-Droid trusts), but the main repo demands building from
  source with a free toolchain, and Qt's prebuilt Android binaries are not on its
  list of accepted binary sources — the recipe would have to **build Qt (and FFmpeg)
  from source**. Plan for a self-hosted F-Droid-compatible repo or plain APK releases
  first; treat main-repo inclusion as a later, sizeable task.

**Evidence.** [S] `linuxdeploy/linuxdeploy-plugin-qt` log and README; branch list of
`KDE/flatpak-kde-runtime` (`qt6.2 … qt6.12`); `androiddeployqt/main.cpp` and
`cmake-configure-variables.qdoc` (sign variables). [D]
https://community.kde.org/Policies/Flatpak_Runtime_Update_Policy,
https://doc.qt.io/qt-6.12/whatsnew610.html (glibc), https://doc.qt.io/qt-6/qtmultimedia-index.html
(FFmpeg deployment exception), https://doc.qt.io/qt-6/whatsnew612.html (`--appx`),
https://www.qt.io/blog/qt-online-installer-and-qt-installer-framework-4.11.0-released (title/date only),
https://www.f-droid.org/en/docs/Inclusion_Policy/. [U] Whether `org.kde.Platform//6.12`
is already published on Flathub (only the source branch was seen).

**Implication.** CI artefacts for v1: AppImage (x86_64), Windows zip + Inno installer
(x64, MSVC), Android APK + AAB (arm64-v8a, armeabi-v7a). Keep licence texts of Qt
(LGPL-3.0), FFmpeg (LGPL), TagLib, libarchive, zlib, Signalsmith, Media3 in an
in-app "Open-source licences" page — required by several of them.

---

## E. Dependencies and build

### 15. TagLib

**Answer.** Current release **2.3.2 (5 Sep 2026)**. Ubuntu 24.04 ships 1.13.1.

*API differences that matter for code compiled against both:*

| Topic | 1.13 | 2.x |
|-------|------|-----|
| Language level | C++98-ish | **C++17 required** |
| `IOStream` virtuals | `readBlock(unsigned long)`, `seek(long, Position)`, `long tell() const`, `long length()`, `insert(const ByteVector&, unsigned long, unsigned long)`, `removeBlock(unsigned long, unsigned long)`, `truncate(long)` | `readBlock(size_t)`, `seek(offset_t, Position)`, `offset_t tell() const`, `offset_t length()`, `insert(…, offset_t, size_t)`, `removeBlock(offset_t, size_t)`, `truncate(offset_t)` |
| Offsets on Windows | `long` = 32 bit → files > 2 GB break | `offset_t` = `long long` |
| Removed in 2.0 | — | `String::null`, `isNull()`, `ByteVector::null`, `TagLib::uint` etc., `MP4::Tag::itemListMap()` (use `itemMap()`), `FileRef::create()`, `taglib_config.h`, many deprecated overloads |
| Behaviour | multi-values joined by space | joined by `" / "`; `String` streams as UTF-8 |
| Pictures | per-format classes only | also unified `complexProperties("PICTURE")` |
| Formats | no Matroska, no MP4 chapters | Matroska (2.2), MP4 chapters (2.3), Shorten (2.1) |
| Thread safety | — | data races in shared caches fixed in **2.3.2** |
| Version macros | `TAGLIB_MAJOR_VERSION` etc. in `taglib.h` (both) | same |

*Consumption.* 2.x installs a CMake package exporting **`TagLib::tag`**
(`find_package(TagLib CONFIG)`). The Ubuntu 1.13.1 package ships **only
`taglib.pc`** — no CMake config [L] — so the fallback is
`pkg_check_modules(TAGLIB REQUIRED IMPORTED_TARGET taglib)`. With `FetchContent` the
project builds as a sub-directory (it uses `CMAKE_CURRENT_SOURCE_DIR`); it needs
**utfcpp** (git submodule `3rdparty/utfcpp`, or an installed package) and optionally
zlib (`WITH_ZLIB`, for compressed ID3v2 frames). Set `BUILD_SHARED_LIBS=OFF`,
`BUILD_BINDINGS=OFF`, `BUILD_EXAMPLES=OFF`, `BUILD_TESTING=OFF`; trim formats with
`WITH_MOD=OFF`, `WITH_DSF`, … if desired. In sub-directory mode the target is plain
`tag` — TagLib defines no alias [S] — so add `add_library(TagLib::tag ALIAS tag)`
ourselves to keep one spelling.

*Custom stream.* Subclass `TagLib::IOStream` over our `ByteSource`, read-only
(`readOnly()` → true, mutators no-ops). Absorb the signature split with three type
aliases under `#if TAGLIB_MAJOR_VERSION >= 2`. `name()` must return the entry's file
name **with extension** — `FileRef(IOStream*)` picks the parser from it before
sniffing content. `FileName` is `const char*` except on Windows, where it is a
wide-string wrapper class.

*Platforms.* 2.2 fixed building with NDK 29; upstream documents an Android build via
vcpkg triplets (`arm64-android`, `arm-android`, `x64-android`, `x86-android`). Plain
CMake with the NDK toolchain is expected to work [U — not built here].

*Licence.* Dual **LGPL-2.1 / MPL-1.1**. Dogear is MIT (ADR-013); we take TagLib
under the **MPL-1.1** option, which is file-level copyleft. Static
linking it into an MIT program is fine while TagLib's own files stay under the MPL
and their unmodified upstream source stays available; obligations reduce to shipping the licence text and stating the
TagLib version/source. [U — my reading, not legal advice.]

**Evidence.** [S] `taglib@v2.3.2`: `CHANGELOG.md`, `taglib/toolkit/tiostream.h`,
`taglib.h`, `CMakeLists.txt`, `INSTALL.md`, `README.md`, `fileref.cpp`, `.gitmodules`.
[L] `/usr/include/taglib/tiostream.h` (1.13.1), absence of a TagLib CMake package dir.

**Implication.** Vendor 2.3.2 by default on every platform (chapters, Matroska,
64-bit offsets on Windows, race fixes); keep a compile path for system TagLib ≥ 1.13
behind a small `TagLibCompat.h`. CI's 6.4/distro job builds against 1.13.1 to keep
that path honest. Scan with a thread pool only when TagLib ≥ 2.3.2; serialise on 1.x.

### 16. libarchive, and random access into ZIP

**Answer.** Current release **3.8.11 (30 Oct 2026)**; Ubuntu 24.04 has 3.7.2 [L].

*Readable formats:* zip (stored, deflate; zipx with bzip2/zstd/lzma/xz/ppmd8), 7z, RAR
v4 and v5 ("with some limitations"), tar family, cab, ISO 9660, LHA/LZH, cpio, ar,
xar, warc; filters gzip, bzip2, xz/lzma/lzip, zstd, lz4, lzop, compress.

*Extra libraries:* zlib (gzip, zip-deflate, 7z-deflate), liblzma (xz, most 7z),
libbz2, libzstd, liblz4 — each optional at configure time; RAR, CAB, LHA, ISO and
PPMd decoders are built in. xar needs an XML library (drop it). Keep `ENABLE_LZO=OFF`
(liblzo2 is GPL). Encrypted RAR is not handled [U].

*Random access:* **libarchive is a streaming reader.** `archive_seek_data()` is
implemented only for **RAR v4 entries stored without compression**; the RAR5 handler
returns "seeking unsupported"; zip, 7z and tar have no data-seek at all [S]. Jumping
to an *entry* is cheap in zip (central directory, needs the seek callback) and 7z;
inside a solid 7z/RAR block or a `.tar.gz` you must decompress everything before it.

*Reading from our device:* `archive_read_new()` → `archive_read_support_format_*` /
`_filter_*` → `archive_read_set_callback_data`, `_set_read_callback`,
`_set_skip_callback`, **`archive_read_set_seek_callback`** → `archive_read_open1()`.
The read callback returns a pointer into a buffer we own.

*Building:* CMake ≥ 3.17. For embedding: `ENABLE_TAR/CPIO/CAT/UNZIP=OFF`,
`ENABLE_TEST=OFF`, `ENABLE_OPENSSL/MBEDTLS/NETTLE=OFF`, `ENABLE_LIBXML2/EXPAT=OFF`,
`ENABLE_ICONV=OFF`, `ENABLE_ACL/XATTR=OFF`, `BUILD_SHARED_LIBS=OFF`. It carries
`contrib/android` (legacy ndk-build files); a CMake cross-build with the NDK
toolchain is expected to work [U — not built here]. System builds: CMake's bundled
`FindLibArchive` gives `LibArchive::LibArchive`; the distro also ships `libarchive.pc`.
*Licence:* BSD-2-Clause for the library (some files 3-clause / public domain) —
attribution only.

*ZIP, stored entries (no unpacking, zero cost):* read the end-of-central-directory
record (and the ZIP64 locator when sizes/offsets are `0xFFFFFFFF`), walk the central
directory, and for each entry take the local-header offset. The data begins at
`localHeaderOffset + 30 + nameLen + extraLen` where the two lengths are read **from
the local header** (they may differ from the central directory's). Compressed size =
uncompressed size. The entry is then just a byte window of the archive: a
`SubRangeSource` gives a perfectly seekable device.

*ZIP, deflated entries:* use the access-point index technique of zlib's
`examples/zran.c` (v1.7, shipped with zlib 1.4): one sequential inflate pass records,
every *span* bytes of output, the input bit position and the preceding 32 KB window;
a later seek re-primes inflate at the nearest point (`inflatePrime` +
`inflateSetDictionary`) and decodes forward. Cost ≈ 32 KB per access point (e.g. 1 MB
span on a 60 MB chapter → ~60 points, ~2 MB, compressible), plus one full pass that
can run lazily during first playback. Persist the index in the app cache keyed by
archive fingerprint + entry CRC so it is built once.

*Where zlib comes from:* Linux — system zlib (`find_package(ZLIB)`). Android — the NDK
sysroot provides `libz` as a stable system library; `find_package(ZLIB)` under the
NDK toolchain finds it [U — standard practice, not built here]. Windows — nothing is
provided by MSVC: vendor **zlib 1.4 (4 Nov 2026)**. Never link Qt's bundled copy: it
is private API (and since 6.10 private modules need explicit `find_package`). zlib
1.4 renamed its MSVC library files — link by target (`ZLIB::ZLIB`), never by name.

**Evidence.** [S] `libarchive@v3.8.11`: `NEWS`, `README.md` (format list), `archive.h`,
`archive_read_support_format_rar.c` (`archive_read_format_rar_seek_data`, store-only),
`…_rar5.c` (`rar5_seek_data` → unsupported), `CMakeLists.txt` options, `COPYING`.
`madler/zlib@v1.4`: `ChangeLog`, `examples/zran.h`. `qtbase@v6.12.1`
`src/3rdparty/zlib/qt_attribution.json` (bundles zlib 1.4). [U] ZIP header arithmetic
is from the PKWARE APPNOTE as I remember it; unit-test it against real LibriVox zips.

**Implication.**
- Two readers, one interface (`ArchiveReader`: list entries, open entry as
  `ByteSource`): our **native ZIP reader** (stored → window, deflate → zran index) is
  the fast path and covers LibriVox downloads; **libarchive** handles everything else.
- For non-ZIP compressed entries true random access is impossible; the source
  confirms ADR-008's premise. Its remedy (decode into memory or a bounded app-private
  scratch file) is the right one — there is no cheaper trick hiding in libarchive.
  Note the one free case: RAR v4 *stored* entries seek natively.
- Whether LibriVox/Internet-Archive zips store or deflate their MP3s is [U]; the
  design above handles both, but measure it — it decides how much the zran path matters.
- Minimum compression set to vendor on Android/Windows: zlib + liblzma (7z/xz) + zstd;
  bzip2 optional. Each is CMake-buildable; exact options [U].

### 17. Dependency management

**Answer.** **`FetchContent` with pinned releases, system-first** — not vcpkg, not Conan.

```cmake
option(DOGEAR_VENDOR_DEPS "Build TagLib/libarchive/zlib from pinned sources" ON)
include(FetchContent)
if(NOT DOGEAR_VENDOR_DEPS)
    set(FETCHCONTENT_TRY_FIND_PACKAGE_MODE ALWAYS)     # distro packagers
endif()
FetchContent_Declare(taglib
    URL https://github.com/taglib/taglib/archive/refs/tags/v2.3.2.tar.gz
    URL_HASH SHA256=<pin>            # tarball lacks the utfcpp submodule: declare utfcpp too
    FIND_PACKAGE_ARGS NAMES TagLib CONFIG)             # CMake ≥ 3.24
```

Why:
- Only three to six small, CMake-native C/C++ libraries are involved.
- Qt's Android builds configure the project once per ABI with Qt's toolchain file;
  `FetchContent` dependencies are simply rebuilt per ABI with the identical compiler,
  flags, API level and 16 KB linker settings. vcpkg would need one triplet install per
  ABI plus toolchain chain-loading against Qt's toolchain — extra moving parts in the
  highest-priority build. Conan adds a Python toolchain and profiles for the same gain.
- Linux packagers refuse vendored code: `-DDOGEAR_VENDOR_DEPS=OFF` makes every
  declaration resolve through `find_package` first; nothing is downloaded.
- F-Droid/offline builds: `URL` + `URL_HASH` pins are reproducible and can be
  pre-seeded (`FETCHCONTENT_SOURCE_DIR_<NAME>`, `FETCHCONTENT_FULLY_DISCONNECTED`).
- One zlib for everyone: declare zlib first with `OVERRIDE_FIND_PACKAGE` so TagLib's
  and libarchive's own `find_package(ZLIB)` resolve to the same target.

Cost to accept: dependency options leak into our cache (prefix/scoped `set(... CACHE
INTERNAL)` before each declare), first configure is slower (cache `_deps` in CI), and
we own version bumps (Dependabot does not watch CMake pins — add a monthly check).

**Evidence.** [S] the three projects' CMake files (above); TagLib `INSTALL.md` for the
vcpkg-on-Android alternative. [U] vcpkg's own Android page could not be fetched; the
comparison with vcpkg/Conan is engineering judgement, not a measured result.

### 18. CI on GitHub Actions

**Answer.**
- Qt installer action: **`jurplel/install-qt-action@v4`** (latest tag v4.5.0). Its
  defaults: `version: 6.8.3`, `aqtversion: ==3.3.*`, `py7zrversion: ==1.1.0`,
  `cache: false`. It wraps **aqtinstall 3.3.0** (released 2 Jun 2025 — still the
  newest). Inputs we use: `version`, `target` (`desktop`|`android`), `arch`, `modules`
  (space-separated, e.g. `qtmultimedia`), `cache: true`.
- Arch names from Qt 6.8 on: `linux_gcc_64`, `win64_msvc2022_64`,
  `android_arm64_v8a` (the action's Android default is `android_armv7` — always set
  it). For Android targets on Qt ≥ 6.7 the host is `all_os` automatically.
- Cross builds: the action passes `--autodesktop` to aqt (installs the matching host
  Qt) and exports **`QT_HOST_PATH`**; `QT_ROOT_DIR` points at the target Qt.
- Other actions (latest majors seen as tags): `actions/checkout@v7`,
  `actions/upload-artifact@v7`, `actions/cache@v6`, `actions/setup-java@v6`,
  `android-actions/setup-android@v4`, `ilammy/msvc-dev-cmd@v1`.
- Runners: `ubuntu-24.04` (pin it; it is our Qt 6.4.2 floor), `windows-2025`.
  `windows-latest` now carries VS 2026, which Qt 6.12 supports alongside 2022.

Verified in source: the `all_qmllint` target (6.4.2 and 6.12.1) and the global `apk`
target used below [S, L]. **Not verified:** that aqtinstall 3.3.0 can fetch Qt 6.12.1
and the exact module ids for 6.12 (download.qt.io unreachable here); none of the YAML
below was executed.
If aqt fails on 6.12, the action's `use-official: true` mode (Qt account e-mail and
password as secrets) is the fallback.

```yaml
name: ci
on: [push, pull_request]
env:
  QT_VERSION: '6.12.1'
jobs:
  linux-floor:                         # distro Qt 6.4.2 + TagLib 1.13 + libarchive 3.7
    runs-on: ubuntu-24.04
    steps:
      - uses: actions/checkout@v7
      - run: |
          sudo apt-get update
          sudo apt-get install -y ninja-build qt6-base-dev qt6-base-private-dev \
            qt6-declarative-dev qt6-declarative-private-dev qt6-multimedia-dev \
            qt6-tools-dev qt6-l10n-tools qt6-svg-dev \
            qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-layouts \
            qml6-module-qtquick-dialogs qml6-module-qtquick-templates qml6-module-qtquick-window \
            qml6-module-qtqml-models qml6-module-qtqml-workerscript qml6-module-qtmultimedia \
            qml6-module-qttest libtag1-dev libarchive-dev zlib1g-dev
      - run: cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DDOGEAR_VENDOR_DEPS=OFF
      - run: cmake --build build
      - run: ctest --test-dir build --output-on-failure
        env: { QT_QPA_PLATFORM: offscreen, QT_MEDIA_BACKEND: ffmpeg }

  linux-release:                       # newest Qt, sanitizers, qmllint gate
    runs-on: ubuntu-24.04
    steps:
      - uses: actions/checkout@v7
      - uses: jurplel/install-qt-action@v4
        with: { version: '${{ env.QT_VERSION }}', arch: linux_gcc_64, modules: qtmultimedia, cache: true }
      - run: sudo apt-get update && sudo apt-get install -y ninja-build
      - uses: actions/cache@v6
        with: { path: build/_deps, key: 'deps-linux-${{ hashFiles(''cmake/Dependencies.cmake'') }}' }
      - run: cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DDOGEAR_SANITIZE=address,undefined
      - run: cmake --build build && cmake --build build --target all_qmllint
      - run: ctest --test-dir build --output-on-failure
        env: { QT_QPA_PLATFORM: offscreen }

  windows:
    runs-on: windows-2025
    steps:
      - uses: actions/checkout@v7
      - uses: ilammy/msvc-dev-cmd@v1
      - uses: jurplel/install-qt-action@v4
        with: { version: '${{ env.QT_VERSION }}', arch: win64_msvc2022_64, modules: qtmultimedia, cache: true }
      - run: cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
      - run: cmake --build build
      - run: ctest --test-dir build --output-on-failure
        env: { QT_QPA_PLATFORM: offscreen }
      - run: cmake --install build --prefix stage   # install rules run windeployqt
      - uses: actions/upload-artifact@v7
        with: { name: dogear-windows-x64, path: stage }

  android:
    runs-on: ubuntu-24.04
    steps:
      - uses: actions/checkout@v7
      - uses: actions/setup-java@v6
        with: { distribution: temurin, java-version: '21' }
      - run: |                         # the runner image ships an SDK at $ANDROID_HOME
          yes | "$ANDROID_HOME/cmdline-tools/latest/bin/sdkmanager" \
            "platform-tools" "platforms;android-37" "ndk;30.0.16248370"
          sudo apt-get update && sudo apt-get install -y ninja-build
      - uses: jurplel/install-qt-action@v4
        with: { version: '${{ env.QT_VERSION }}', target: android, arch: android_arm64_v8a, modules: qtmultimedia, cache: true }
      - run: |
          "$QT_ROOT_DIR/bin/qt-cmake" -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
            -DQT_HOST_PATH="$QT_HOST_PATH" \
            -DANDROID_SDK_ROOT="$ANDROID_HOME" \
            -DANDROID_NDK_ROOT="$ANDROID_HOME/ndk/30.0.16248370"
          cmake --build build --target apk
      - uses: actions/upload-artifact@v7
        with: { name: dogear-android-arm64, path: 'build/**/*.apk' }
```

**Evidence.** [S] `install-qt-action@v4.5.0` (`action.yml`, `README.md`, `main.ts`:
`--autodesktop`, `QT_HOST_PATH`), `aqtinstall@v3.3.0` changelog, tag lists of the
listed actions. [D] https://docs.github.com/actions/reference/github-hosted-runners-reference
(labels, `windows-latest` → VS 2026 image), https://doc.qt.io/qt-6.12/get-and-install-qt-cli.html
(`qt.qt6.6121.win64_msvc2022_64`, `…linux_gcc_64`). [L] the apt package set above is
what is installed in the sandbox where 6.4.2 probes built and ran.

**Implication.** Four jobs from day one; the Android job is the canary for the two
[U] items (aqt with 6.12, FFmpeg in the APK). On the floor job force
`QT_MEDIA_BACKEND=ffmpeg` and avoid `QAudioOutput` in tests (Q6 crash). Release jobs
(AAB signing, AppImage, installer) run on tags only, with secrets.

---

## F. Code quality

### 19. QML practice

**Answer (rules to adopt; all compatible with 6.4 unless marked).**
- **Types, not context properties.** Every C++ type reaches QML through
  `QML_ELEMENT` / `QML_SINGLETON` / `QML_UNCREATABLE` inside a `qt_add_qml_module`
  (explicit `URI`, `VERSION`, `RESOURCE_PREFIX /qt/qml`). No `setContextProperty`,
  no `qmlRegisterType` calls. Application services are singletons or are injected as
  **required properties** of the root item.
- **Strict files:** `pragma ComponentBehavior: Bound` at the top of every file;
  delegates declare `required property`s (no implicit `model`/`index`); properties
  and function signatures are typed (`property int`, `function f(x: int): string`);
  no `var` where a type exists; ids are not accessed across component boundaries.
- **Lint as a gate:** `qmllint` via the generated `all_qmllint` target, zero warnings
  on the 6.12 job (unqualified access, missing types, unused imports). `qmlformat`
  for layout.
- **Structure:** one QML module per feature area; views are dumb; logic lives in C++
  view-models with `Q_PROPERTY … NOTIFY`, list data in `QAbstractListModel`s.
  `StackView` for phone navigation; `Loader` (optionally `asynchronous`) for heavy or
  rarely used panes and for swapping whole layouts; avoid `Loader` for small items.
- **Adaptive layout:** drive everything from the *window* width (and height), never
  from `Qt.platform.os`. Three size classes following Material guidance — compact
  (< 600), medium (600–839), expanded (≥ 840) logical pixels [U for exact numbers] —
  exposed by one C++/QML singleton. Phone: `StackView` + bottom bar; tablet/desktop:
  navigation rail + list/detail side by side. `LayoutItemProxy` would be ideal but is
  6.6+, so use two layouts in `Loader`s over shared view-models. Android ≥ 16 ignores
  orientation locks on large screens (Q2), so this is not optional.
- **Touch + mouse + keyboard together:** pointer handlers (`TapHandler`,
  `HoverHandler`, `DragHandler`, `WheelHandler`) instead of `MouseArea`; hover is
  decoration, never the only way to reach a function; targets ≥ 48 px logical;
  context actions reachable by long-press **and** right-click **and** a visible
  overflow button; every action has a `Shortcut`/`Action`; visible focus indication,
  sane `KeyNavigation`/tab order; Space = play/pause, arrows = skip, etc. on desktop.
- **Accessibility:** Qt Quick Controls carry roles already; every custom interactive
  item sets `Accessible.role`, `Accessible.name` (and `onPressAction`); sliders expose
  value text ("12 minutes of 40"). Back ends: TalkBack on Android (improved in 6.12),
  UI Automation on Windows, AT-SPI on Linux [D whatsnew612 for the 6.12 notes; depth of
  support per control is U — schedule a screen-reader pass per platform].
- **i18n:** all user text through `qsTr()` with `%1` placeholders and `%n` plurals; no
  string concatenation; `Locale`-aware time/duration formatting in C++. CMake: the old
  `qt_add_translations(<target> TS_FILES …)` form is the only one on 6.4 and still
  works (deprecated) on 6.12; the automatic `.ts` discovery
  (`I18N_TRANSLATED_LANGUAGES`) needs 6.7. Wrap the call in one function switching on
  `Qt6_VERSION`. Support RTL through `LayoutMirroring` from the start.

**Evidence.** [L] 6.4.2 probe: bound components, typed functions, inline components,
required properties, pointer handlers, `Accessible.*`, `FolderDialog` all load.
[S] `qttools@v6.12.1` `cmake-macros.qdoc`; 6.4.2 `Qt6LinguistToolsMacros.cmake`.
The style rules themselves restate Qt's published QML best-practice guidance from
memory [U]; the Qt documentation pages were not re-fetched.

### 20. C++ practice, tooling, SQLite

**Answer.**
- **Guidelines:** C++ Core Guidelines as the base; Qt conventions where they differ
  (QObject ownership via parent *or* `std::unique_ptr`, never both; `Q_DISABLE_COPY`;
  signals for notifications, not callbacks; implicit sharing means pass Qt value
  types by `const&`); KDE Frameworks style for naming/layout. Hard rules: no raw
  owning pointers, `[[nodiscard]]` on fallible returns, `std::expected`-style results
  instead of bool+out-param, no exceptions across Qt event handlers, `QStringLiteral`
  /`_L1`/`_s` literals; compile with `QT_NO_CAST_FROM_ASCII`, `QT_NO_CAST_TO_ASCII`,
  `QT_NO_KEYWORDS` (write `Q_SIGNALS`/`Q_SLOTS`/`Q_EMIT`), `QT_USE_QSTRINGBUILDER`,
  `QT_DISABLE_DEPRECATED_BEFORE=0x060400`.
- **`.clang-tidy` (pragmatic set):** `bugprone-*`, `performance-*`, `modernize-*`
  (minus `modernize-use-trailing-return-type`), `readability-*` (minus
  `identifier-length`, `magic-numbers`, `function-cognitive-complexity` relaxed),
  `cppcoreguidelines-*` (minus `owning-memory`, `pro-type-reinterpret-cast` in
  adapters, `avoid-magic-numbers`, `pro-bounds-*`), `misc-const-correctness`,
  `misc-include-cleaner` off (Qt headers confuse it), `clang-analyzer-*`. Exclude
  generated `moc_*`/`qrc_*`/`*_qmltyperegistrations.cpp` via `HeaderFilterRegex` and
  by not linting the autogen directory. Add **clazy** (level 1) for Qt-specific
  mistakes. Warnings-as-errors in CI only.
- **`.clang-format`:** `BasedOnStyle: WebKit` tuned to Qt's style (4 spaces, 100
  columns, braces on new line for functions/classes only, pointer bound to name) —
  i.e. start from Qt's own `_clang-format` and freeze it in the repo [U: file not
  re-read].
- **Warnings:** GCC/Clang `-Wall -Wextra -Wpedantic -Wshadow -Wconversion
  -Wsign-conversion -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual
  -Wnull-dereference -Wformat=2`; MSVC `/W4 /permissive- /utf-8`; `-Werror` / `/WX` in
  CI, never for third-party targets (mark vendored includes `SYSTEM`).
- **Sanitizers:** ASan+UBSan on the Linux 6.12 test job (distro and aqt Qt are not
  instrumented, so expect to need a small suppression file); TSan as a separate
  nightly job for scanner/engine threading tests; `-D_GLIBCXX_ASSERTIONS` in Debug.
- **Qt SQL / SQLite:**
  - Versions: Qt 6.12.1 bundles **SQLite 3.54.1**; Ubuntu's Qt links the system
    **3.45.1** [S, L]. Use only features ≤ 3.45 (`RETURNING`, `STRICT` tables,
    upsert, `VACUUM INTO` are all fine).
  - **One `QSqlDatabase` connection per thread**, named, created and used only on
    that thread; a single writer thread owning all writes keeps locking trivial.
  - Per connection, right after open: `PRAGMA journal_mode=WAL; PRAGMA
    foreign_keys=ON; PRAGMA synchronous=NORMAL; PRAGMA busy_timeout=5000;` (or the
    `QSQLITE_BUSY_TIMEOUT` connect option). Check the result of *every* `exec`.
  - **Migrations:** numbered, forward-only steps; each runs in one transaction that
    ends by setting `PRAGMA user_version`; refuse to open a database whose version is
    newer than the binary; back up (`VACUUM INTO`) before migrating.
  - **Crash safety of position writes (OB-5):** WAL + `synchronous=NORMAL` survives
    app crashes and kills without corruption; a power cut can lose the last few
    commits but not corrupt. That is acceptable if writes are small and frequent:
    one tiny `UPDATE` (upsert of `{book, position, timestamp}`) every ~10 s while
    playing and immediately on pause/seek/stop/background — about 360 small WAL
    appends per hour, negligible flash wear. Run `PRAGMA wal_checkpoint(TRUNCATE)`
    when playback stops/app backgrounds. If the owner wants zero loss on power cut,
    switch that one connection to `synchronous=FULL` (one fsync per write).
  - Wrap multi-statement writes in explicit transactions; prepared statements with
    bound values only; `PRAGMA quick_check` on startup after an unclean shutdown.

**Evidence.** [S] `qtbase@v6.12.1/src/3rdparty/sqlite/qt_attribution.json` (3.54.1),
`@v6.4.2` (3.39.2 bundled). [L] `ldd libqsqlite.so` → system `libsqlite3.so.0`
(3.45.1). The pragma semantics and tool check lists are standard practice restated
from memory [U]; none was benchmarked here.

---

## Decisions I recommend the architect locks

| # | Decision | Recommendation | Confidence | Fallback |
|---|----------|----------------|------------|----------|
| 1 | Release/CI Qt | **6.12.1** (LTS), re-evaluate at 6.13; floor stays 6.4.2 for Linux desktop only | High | 6.11.3 (supported to Mar 2027) |
| 2 | Android builds | Only with the release Qt; Android code is exempt from the 6.4 floor | High | — |
| 3 | Android toolchain | NDK r30 (30.0.16248370), JDK 21, Gradle 9.5.1/AGP 9.2.1 (from Qt), minSdk 28, targetSdk 37, ABIs arm64-v8a + armeabi-v7a (+x86_64 for CI) | High | targetSdk 36 if a 37 behaviour change blocks us |
| 4 | Media backend | Force `QT_MEDIA_BACKEND=ffmpeg` on all platforms and Qt versions; never use native backends | High | None worth having (natives are deprecated and pitch-shift) |
| 5 | Speed control | Rely on Qt ≥ 6.9 time-stretch; `pitchCompensation` API guarded for ≥ 6.10; capability flag for older Qt | High | Own DSP pipeline (decision 9) |
| 6 | Byte access | One thread-safe `ByteSource` abstraction with `QIODevice`, `TagLib::IOStream` and libarchive adapters; devices are random-access with exact `size()` | High | — |
| 7 | Streaming | v1: URL straight to `QMediaPlayer` (FFmpeg networking); later: own HTTP range `ByteSource` | Medium | Download-then-play only |
| 8 | File transitions | v1: plain sequential load (small gap); v2: pre-loaded second player | Medium | Own pipeline for true gapless |
| 9 | Extra audio features | Not in v1; lock an `AudioEngine` interface with capability flags, async commands, source factories; spike "QMediaPlayer + QAudioBufferOutput + own sink" before considering direct FFmpeg | Medium | Direct libav* engine |
| 10 | Chapters | TagLib ≥ 2.3.2 for ID3 CHAP, MP4 (Nero/QuickTime), Matroska, Vorbis comments; no own container parser | High | Feature-flag off with system TagLib < 2.3; later own `chpl` reader |
| 11 | Android playback | Engine in the activity process; same-process Java `MediaSessionService` (Media3 1.11.1) with `SimpleBasePlayer` proxy; `android.app.background_running=true`; manual audio focus, noisy receiver, wake/wifi locks | Medium (needs the spike) | Framework `MediaSession` without Media3; or separate-process `QtService` |
| 12 | Task-removal behaviour | Accept that swiping the app away ends playback (Qt exits the process); persist position aggressively | Medium | `QtService` process owning the engine |
| 13 | Android Auto | Out of scope for v1 (incompatible with decision 11 on cold start) | Medium | Revisit with the `QtService` variant |
| 14 | Android storage | SAF tree via Qt `FolderDialog` (grant persisted by Qt); scan through one batched-JNI helper; read via detached fds; never `QDir` on `content://`; no `MANAGE_EXTERNAL_STORAGE` | High | `QDir`/`QFile` on content URIs for a first prototype only |
| 15 | Data locations | DB in `AppLocalDataLocation`; covers in `CacheLocation`; downloads per ADR-017 (Android: app-specific external files); Android backup rules include only a DB snapshot, because downloads would exceed the 25 MB cap | High | Disable Android backup (`allowBackup=false`) |
| 16 | Archives | Confirm ADR-008: native ZIP reader (stored = byte window, deflate = zran index) + libarchive 3.8.x for the rest with bounded scratch for non-seekable formats | High (ZIP) / Medium (others) | libarchive only, with re-decompress on seek |
| 17 | Dependencies | `FetchContent`, pinned by URL+hash, system-first switch for packagers; vendor TagLib 2.3.2, libarchive 3.8.11, zlib 1.4 (Windows), xz, zstd | High | vcpkg manifest for Windows only |
| 18 | CI | GitHub Actions: `install-qt-action@v4` (aqt 3.3), four jobs (6.4 floor, Linux 6.12 + sanitizers + qmllint, Windows MSVC, Android APK) | Medium (aqt+6.12 unverified) | `use-official: true` installer mode, or a prebuilt container |
| 19 | Windows toolchain | MSVC 2022 only for releases (SMTC via C++/WinRT); MinGW best-effort without SMTC | High | — |
| 20 | Desktop media controls | Own MPRIS adaptors over Qt D-Bus; SMTC on Windows; one `SystemMediaControls` interface | Medium | Media keys only |
| 21 | Packaging | AppImage + Windows zip/Inno + Android APK/AAB in v1; Flatpak (KDE runtime 6.12) next; F-Droid main repo deferred | Medium | — |
| 22 | UI compatibility | Keep ADR-010 (Templates-based controls) and pin the fallback style to `Basic`; no `QtQuick.Effects`, `SafeArea`, `LayoutItemProxy`, `Popup.popupType`, QML `Settings` in shared QML; version guards only in `QtCompat.h` / `DogearQtCompat.cmake`; adaptive layout mandatory (Android ≥ 16 ignores orientation locks on tablets) | High | — |
| 23 | QML module setup | `RESOURCE_PREFIX /qt/qml` explicit + `addImportPath(":/qt/qml")` + `engine.load(qrc URL)`; `pragma ComponentBehavior: Bound`; qmllint gate on 6.12 | High | — |
| 24 | SQLite | WAL, `synchronous=NORMAL`, `foreign_keys=ON`, busy timeout, one connection per thread, single writer, `user_version` migrations, position upsert every ~10 s + on every state change | High | `synchronous=FULL` on the writer |
| 25 | Test audio | Engine tests run without `QAudioOutput` or with a dummy sink (6.4.2 FFmpeg backend segfaults with no audio device) | High | — |

### Open items to close with spikes (in priority order)
1. Android: proxy `SimpleBasePlayer` ↔ C++ engine, notification, Bluetooth keys, 30 min
   screen-off playback on Android 14 and 16 (decisions 11, 12).
2. CI: aqtinstall 3.3 installing Qt 6.12.1 for Android; APK contains FFmpeg + OpenSSL
   per ABI (decisions 4, 18).
3. Device test of the codec table on Android (Q4) and of 2×/3× speed quality (Q5).
4. HTTP: Range seeking and stall recovery of the FFmpeg backend against LibriVox /
   archive.org URLs (Q6).
5. Are LibriVox zips stored or deflated? (Q16) — one `unzip -v` on five downloads.
6. `QMediaPlayer` + `QAudioBufferOutput`-only mode as a decode front end (Q9).
