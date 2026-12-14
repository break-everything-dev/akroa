// SPDX-License-Identifier: MIT
#pragma once

// Small helpers shared by the JNI files of this module. Only compiled on
// Android. The Java side lives in android/src/io/github/break_everything_dev/
// dogear/platform/ (QT_ANDROID_PACKAGE_SOURCE_DIR).

#include <QJniEnvironment>
#include <QJniObject>
#include <QString>
#include <QStringList>

namespace dogear::platform::android {

inline constexpr char MediaBridgeClass[] =
    "io/github/break_everything_dev/dogear/platform/MediaBridge";
inline constexpr char SafClass[] = "io/github/break_everything_dev/dogear/platform/Saf";
inline constexpr char PickerActivityClass[] =
    "io/github/break_everything_dev/dogear/platform/PickerActivity";
inline constexpr char ConnectivityClass[] =
    "io/github/break_everything_dev/dogear/platform/Connectivity";

/// The Android Context Qt runs in (the activity).
[[nodiscard]] QJniObject androidContext();

/// Registers native methods on a Java class. Logs and returns false on failure.
bool registerNatives(const char *className, const JNINativeMethod *methods, int count);

/// Copies a Java string; null gives a null QString. Leaves the reference alone.
[[nodiscard]] QString toQString(JNIEnv *env, jstring string);

/// The elements of a Java String[] (null elements become null QStrings).
[[nodiscard]] QStringList toStringList(JNIEnv *env, jobjectArray array);

/// Clears and logs a pending Java exception. True when there was one.
bool clearException(QJniEnvironment &env, const char *what);

} // namespace dogear::platform::android
