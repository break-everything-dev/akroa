// SPDX-License-Identifier: MIT
#include "Jni.h"

#include "../Logging.h"

#include <QCoreApplication>
#include <QtCore/qcoreapplication_platform.h>

namespace dogear::platform::android {

QJniObject androidContext()
{
    return QNativeInterface::QAndroidApplication::context();
}

bool registerNatives(const char *className, const JNINativeMethod *methods, int count)
{
    QJniEnvironment env;
    if (env.registerNativeMethods(className, methods, count))
        return true;
    clearException(env, className);
    qCCritical(lcPlatform) << "Could not register native methods of" << className;
    return false;
}

QString toQString(JNIEnv *env, jstring string)
{
    if (!string)
        return {};
    const jsize length = env->GetStringLength(string);
    const jchar *chars = env->GetStringChars(string, nullptr);
    if (!chars)
        return {};
    QString out(reinterpret_cast<const QChar *>(chars), length);
    env->ReleaseStringChars(string, chars);
    return out;
}

QStringList toStringList(JNIEnv *env, jobjectArray array)
{
    QStringList out;
    if (!array)
        return out;
    const jsize count = env->GetArrayLength(array);
    out.reserve(count);
    for (jsize i = 0; i < count; ++i) {
        auto element = static_cast<jstring>(env->GetObjectArrayElement(array, i));
        out.append(toQString(env, element));
        if (element)
            env->DeleteLocalRef(element);
    }
    return out;
}

bool clearException(QJniEnvironment &env, const char *what)
{
    if (!env.checkAndClearExceptions(QJniEnvironment::OutputMode::Verbose))
        return false;
    qCWarning(lcPlatform) << "Java exception in" << what;
    return true;
}

} // namespace dogear::platform::android
