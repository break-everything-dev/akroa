// SPDX-License-Identifier: MIT
#include "AndroidFolderPicker.h"

#include "../ContentUrls.h"
#include "../Logging.h"
#include "Jni.h"

#include <QMutex>
#include <QMutexLocker>

#include <iterator>

namespace akroa::platform::android {

namespace {

QMutex s_liveMutex;
AndroidFolderPicker *s_live = nullptr; // guarded by s_liveMutex

/// PickerActivity.nativeFolderPicked(int, String), on the Android main thread.
void JNICALL nativeFolderPicked(JNIEnv *env, jclass, jint request, jstring uri)
{
    const QString picked = toQString(env, uri);
    const QMutexLocker locker(&s_liveMutex);
    AndroidFolderPicker *picker = s_live;
    if (!picker)
        return;
    QMetaObject::invokeMethod(
        picker, [picker, request, picked]() { picker->finish(int(request), picked); },
        Qt::QueuedConnection);
}

bool registerPickerNatives()
{
    static const JNINativeMethod methods[] = {
        {"nativeFolderPicked", "(ILjava/lang/String;)V",
         reinterpret_cast<void *>(nativeFolderPicked)},
    };
    return registerNatives(PickerActivityClass, methods, int(std::size(methods)));
}

} // namespace

AndroidFolderPicker::AndroidFolderPicker(QObject *parent)
    : FolderPicker(parent)
{
    const QMutexLocker locker(&s_liveMutex);
    s_live = this;
}

AndroidFolderPicker::~AndroidFolderPicker()
{
    const QMutexLocker locker(&s_liveMutex);
    s_live = nullptr;
}

void AndroidFolderPicker::pick(const QString &purpose, Access access)
{
    start(purpose, access == Access::ReadWrite, false);
}

void AndroidFolderPicker::pickFile(const QString &purpose)
{
    start(purpose, false, true);
}

void AndroidFolderPicker::start(const QString &purpose, bool writable, bool file)
{
    static const bool registered = registerPickerNatives();
    if (!registered) {
        Q_EMIT cancelled(purpose);
        return;
    }
    const int request = m_nextRequest++;
    m_pending.insert(request, purpose);
    QJniEnvironment env;
    QJniObject::callStaticMethod<void>(PickerActivityClass, "start",
                                       "(Landroid/content/Context;IZZ)V", androidContext().object(),
                                       jint(request), jboolean(writable), jboolean(file));
    if (clearException(env, "PickerActivity.start"))
        finish(request, {});
}

void AndroidFolderPicker::finish(int request, const QString &uri)
{
    const auto pending = m_pending.constFind(request);
    if (pending == m_pending.cend())
        return;
    const QString purpose = *pending;
    m_pending.erase(pending);
    const QUrl folder = fromAndroidUri(uri);
    if (uri.isEmpty() || !folder.isValid()) {
        Q_EMIT cancelled(purpose);
        return;
    }
    qCDebug(lcPlatform) << "Location picked for" << purpose;
    Q_EMIT picked(purpose, folder);
}

} // namespace akroa::platform::android
