# Building Akroa

Akroa is a CMake project (C++20, Qt 6, QML). CI builds every platform below
on each pull request (`.github/workflows/ci.yml`); when this page and CI
disagree, CI is right.

| Platform | Qt | Compiler / toolchain | Dependencies | CI artefact |
|----------|----|----------------------|--------------|-------------|
| Linux (floor) | 6.4 (Ubuntu 24.04 packages) | GCC 13 | system | — (tests, ASan/UBSan) |
| Linux (release) | 6.12.1 | GCC 13 | pinned sources | `akroa-linux-x86_64-appimage` |
| Windows | 6.12.1 `win64_msvc2022_64` | MSVC (VS 2026 on the runner) | pinned sources | `akroa-windows-x64` |
| Android | 6.12.1 `android_arm64_v8a` | NDK r30, JDK 21 | pinned sources, NDK zlib | `akroa-android-arm64-v8a-apk`, or the same with `-temporary-key` (see [Signing](#signing)) |
| Android (emulator test) | 6.12.1 `android_x86_64` | NDK r30, JDK 21 | pinned sources, NDK zlib | `akroa-android-emulator-smoke-test` (pictures of the app, logcat, dumpsys; no APK) |

The actions CI uses are fixed by commit and the tools by version; the ones
that make the AppImage are checked by SHA-256 (`tools/ci/fetch-appimage-tools.sh`).

### Where a build came from

Every CI run lists its files with their SHA-256 and the commit in its summary
(*Actions › the run › Summary*). To check a file you downloaded:

```sh
sha256sum Akroa-x86_64.AppImage            # Windows: certutil -hashfile akroa.exe SHA256
```

GitHub also keeps a digest of each artefact as downloaded (the zip), with the
run and commit it belongs to:

```sh
gh api repos/break-everything-dev/akroa/actions/artifacts \
  --jq '.artifacts[] | [.name, .digest, .workflow_run.id, .workflow_run.head_sha] | @tsv'
```

## CMake options

| Option | Default | Meaning |
|--------|---------|---------|
| `AKROA_BUILD_TESTS` | `ON` | Unit and integration tests |
| `AKROA_WARNINGS_AS_ERRORS` | `OFF` (`ON` in the `dev` preset) | `-Werror` / `/WX` |
| `AKROA_SANITIZE` | empty | e.g. `address,undefined` (GCC/Clang) |
| `AKROA_MODULES` | `all` | Configure only some modules (see CONTRIBUTING.md) |
| `AKROA_USE_SYSTEM_DEPS` | `ON` on Linux, else `OFF` | Installed TagLib/libarchive/zlib instead of pinned sources |
| `AKROA_WITH_LIBARCHIVE` | `ON` | 7z/RAR/tar support; without it only ZIP is readable |
| `AKROA_DEPS_DOWNLOAD_DIR` | `<build>/_deps/downloads` | Where source tarballs are kept (CI caches it) |
| `AKROA_ANDROID_TARGET_SDK` | `37` | Android `targetSdkVersion` |
| `AKROA_TEST_HOOKS` | `OFF` (`ON` in the `dev` and `asan` presets) | Start-up options for development and device tests, such as `--route` and `--screenshot` (`akroa --help` lists them); never in a build that is shipped |

## Third-party libraries (ADR-025)

`cmake/AkroaDependencies.cmake` provides `TagLib::tag`, `LibArchive::LibArchive`
and `ZLIB::ZLIB` to the whole tree. With `AKROA_USE_SYSTEM_DEPS=ON` they come
from the system (TagLib ≥ 1.13 via its CMake package or pkg-config, libarchive
≥ 3.3, zlib). With `OFF` CMake downloads and builds, pinned by SHA-256:
TagLib 2.3.2, libarchive 3.8.11, xz (liblzma) 5.8.5 and, on Windows only,
zlib 1.4 (Linux has zlib, the Android NDK ships it). Offline builds: put the
tarballs in `AKROA_DEPS_DOWNLOAD_DIR`, or point
`FETCHCONTENT_SOURCE_DIR_<TAGLIB|LIBARCHIVE|XZ|ZLIB>` at unpacked sources.

Pinned libarchive reads ZIP, RAR v4/v5, 7z (LZMA/LZMA2/Deflate/PPMd), tar,
.tar.gz and .tar.xz everywhere. **On Windows and Android .tar.zst, .tar.bz2
and zipx with zstd/bzip2 are not readable** until zstd is vendored; on Linux
libarchive also uses the system's libzstd/libbz2 when present. A vendored
zlib is not linked into TagLib (compressed ID3v2 frames are not read on
Windows).

## Linux with the distribution's Qt (6.4 floor)

```sh
sudo apt install ninja-build cmake g++ qt6-base-dev qt6-declarative-dev \
  qt6-multimedia-dev qt6-svg-dev qt6-tools-dev libtag1-dev libarchive-dev zlib1g-dev
# plus the qml6-module-* runtime packages listed in .github/workflows/ci.yml
cmake --preset dev && cmake --build --preset dev && ctest --preset dev
```

## Linux with the release Qt (6.12)

Install Qt 6.12.1 for `linux_gcc_64` with the Qt Multimedia module (Qt online
installer, or `aqt install-qt linux desktop 6.12.1 linux_gcc_64 -m qtmultimedia`).
Qt 6.12's Multimedia needs `libva2 libva-drm2` at link time.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH=$HOME/Qt/6.12.1/gcc_64 -DAKROA_USE_SYSTEM_DEPS=OFF
cmake --build build
ctest --test-dir build -LE 'network|multimedia'   # multimedia tests need an audio device
```

The AppImage is made with linuxdeploy and its Qt plugin; see the
`linux-release-qt` job for the exact commands (`QML_SOURCES_PATHS=ui/Akroa`).

## Windows (MSVC)

Install Visual Studio 2022 or 2026 with the C++ workload, CMake ≥ 3.25, Ninja
and Qt 6.12.1 `win64_msvc2022_64` with Qt Multimedia. In a *x64 Native Tools*
prompt:

```bat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:\Qt\6.12.1\msvc2022_64
cmake --build build
ctest --test-dir build -LE "network|multimedia"
mkdir dist && copy build\akroa.exe dist\
rem qt_standard_project_setup() puts executables in the build root on Windows
C:\Qt\6.12.1\msvc2022_64\bin\windeployqt --release --qmldir ui\Akroa dist\akroa.exe
```

If you pass a build on, add the licences: `tools/ci/collect-licences.sh dist`
(in Git Bash). CI also leaves out what Akroa does not need; see the `windows`
job.

## Android

Needs JDK 21, the Android SDK with `platforms;android-37.0` and
`ndk;30.0.16248370` (the NDK Qt 6.12 is built with), Qt 6.12.1 for
`android_arm64_v8a` **and** the matching desktop Qt (host tools).

```sh
~/Qt/6.12.1/android_arm64_v8a/bin/qt-cmake -S . -B build-android -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DQT_HOST_PATH=$HOME/Qt/6.12.1/gcc_64 \
  -DANDROID_SDK_ROOT=$ANDROID_HOME -DANDROID_NDK_ROOT=$ANDROID_HOME/ndk/30.0.16248370 \
  -DQT_ANDROID_DEPLOYMENT_TYPE=Debug -DAKROA_BUILD_TESTS=OFF
cmake --build build-android --target akroa_make_apk
```

`QT_ANDROID_DEPLOYMENT_TYPE=Debug` gives a debug-signed APK with optimised
native code that can be installed at once: right for development, but a
debugger and `adb` can read the app's data. CI builds with `Release`, which
gives an unsigned APK, and signs it.

### Signing

`tools/ci/sign-apk.sh` aligns and signs the APK and fails if it is debuggable.
Android accepts an update only from the key that signed the installed app, so
the key has to stay the same. CI takes it from three repository secrets:

| Secret | Content |
|---|---|
| `ANDROID_KEYSTORE_BASE64` | the keystore file, `base64 -w0 akroa.p12` |
| `ANDROID_KEYSTORE_PASSWORD` | its password |
| `ANDROID_KEY_ALIAS` | the name of the key in it, `akroa` below |

Make the key once and keep a copy in a safe place; without it nobody can
update an installed Akroa:

```sh
keytool -genkeypair -keystore akroa.p12 -storetype PKCS12 -alias akroa \
  -keyalg RSA -keysize 3072 -validity 10950 -dname "CN=Akroa"
```

With the secrets in place, start a build with *Actions › CI › Run workflow*;
its APK is the first one signed with the key.

Without the secrets (as in a fork or a pull request from one) CI makes a key
for that one build, and the artefact's name ends in `-temporary-key`: to go
from or to such an APK, Akroa has to be removed first, with all its data. An
AAB for Google Play is not built yet.

### Install over USB

On the phone switch on *Developer options → USB debugging*, connect it, then

```sh
adb install -r akroa-android-arm64-v8a.apk     # -r keeps data when updating
adb logcat -s Akroa:* Qt:*                     # app output
```

`INSTALL_FAILED_UPDATE_INCOMPATIBLE` means that the installed app was signed
with another key. Back up in Akroa (*Settings › Backup & storage › Back up now*) to
a folder outside the app before you uninstall it: Android deletes the
library, the downloads and the weekly backups with it.

The Android packaging lives in `android/` (`QT_ANDROID_PACKAGE_SOURCE_DIR`):
- the manifest: package `AKROA_APP_ID`, minSdk 28, targetSdk 37, backup off,
  Qt's event loop kept running in the background (`android.app.background_running`).
  Permissions are INTERNET, ACCESS_NETWORK_STATE, FOREGROUND_SERVICE,
  FOREGROUND_SERVICE_MEDIA_PLAYBACK, POST_NOTIFICATIONS and WAKE_LOCK. Qt
  modules may not add their own; there is no storage permission (SAF only, ADR-027);
- `src/io/github/break_everything_dev/akroa/platform/*.java`: the media
  session bridge, the playback service, SAF and connectivity helpers and the
  folder-picker activity. They are framework APIs only, so Qt's Gradle template
  is used unchanged (ADR-029). Their C++ side is `modules/platform/src/android`;
- `res/`: launcher icons rendered from `packaging/icons/akroa.svg` by
  `packaging/icons/render.sh`, the notification icon and its texts.

Java changes compile only in the Android CI jobs (the sandbox and the desktop
build never see them).

### Emulator smoke test

The `android-emulator` CI job builds two `x86_64` APKs, one with
`-DAKROA_TEST_HOOKS=ON` and one like the release, and runs
`tools/ci/android-smoke-test.sh` on an API 35 `google_apis` emulator. The
first plays a book; the second is checked for what a released app must not
allow. Neither is uploaded. The book comes from
`tools/ci/make-smoke-media.sh` (needs ffmpeg). The same works locally against
any emulator or phone that `adb` sees:

```sh
tools/ci/make-smoke-media.sh /tmp/smoke-media
tools/ci/android-smoke-test.sh test-hooks.apk release.apk /tmp/smoke-media /tmp/smoke-results
```

The hooks reach the app as Qt's `applicationArguments` intent extra, which Qt
honours only in debuggable APKs:
`adb shell "am start -n <pkg>/org.qtproject.qt.android.bindings.QtActivity --es applicationArguments '--add-root <dir> --load-book first --play'"`.
The emulator needs an audio device: do not start it with `-no-audio` (CI sets
`QEMU_AUDIO_DRV=none` instead).
