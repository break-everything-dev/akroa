# Building Akroa

Akroa is a CMake project (C++20, Qt 6, QML). CI builds every platform below
on each pull request (`.github/workflows/ci.yml`); when this page and CI
disagree, CI is right.

| Platform | Qt | Compiler / toolchain | Dependencies | CI artefact |
|----------|----|----------------------|--------------|-------------|
| Linux (floor) | 6.4 (Ubuntu 24.04 packages) | GCC 13 | system | — (tests, ASan/UBSan) |
| Linux (release) | 6.12.1 | GCC 13 | pinned sources | `akroa-linux-x86_64-appimage` |
| Windows | 6.12.1 `win64_msvc2022_64` | MSVC (VS 2026 on the runner) | pinned sources | `akroa-windows-x64` |
| Android | 6.12.1 `android_arm64_v8a` | NDK r30, JDK 21 | pinned sources, NDK zlib | `akroa-android-arm64-v8a-apk` |
| Android (emulator test) | 6.12.1 `android_x86_64` | NDK r30, JDK 21 | pinned sources, NDK zlib | `akroa-android-emulator-smoke-test` (screenshots, logcat, dumpsys) |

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

`QT_ANDROID_DEPLOYMENT_TYPE=Debug` gives a debug-signed, installable APK with
optimised native code. Release signing (`QT_ANDROID_SIGN_APK`/`_AAB` with the
keystore from CI secrets) and an AAB for Play are still to do.

Install on a phone: enable *Developer options → USB debugging*, connect it, then

```sh
adb install -r akroa-android-arm64-v8a.apk     # -r keeps data when updating
adb logcat -s Akroa:* Qt:*                     # app output
```

An APK from a different CI run may be signed with a different debug key;
uninstall first if `adb install` reports `INSTALL_FAILED_UPDATE_INCOMPATIBLE`.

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

The `android-emulator` CI job builds an `x86_64` APK with
`-DAKROA_TEST_HOOKS=ON` and runs `tools/ci/android-smoke-test.sh` on an
API 35 `google_apis` emulator. The book it plays comes from
`tools/ci/make-smoke-media.sh` (needs ffmpeg). The same works locally against
any emulator or phone that `adb` sees:

```sh
tools/ci/make-smoke-media.sh /tmp/smoke-media
tools/ci/android-smoke-test.sh akroa-android-x86_64-test.apk /tmp/smoke-media /tmp/smoke-results
```

The hooks reach the app as Qt's `applicationArguments` intent extra, which Qt
honours only in debuggable APKs:
`adb shell "am start -n <pkg>/org.qtproject.qt.android.bindings.QtActivity --es applicationArguments '--add-root <dir> --load-book first --play'"`.
The emulator needs an audio device: do not start it with `-no-audio` (CI sets
`QEMU_AUDIO_DRV=none` instead).
