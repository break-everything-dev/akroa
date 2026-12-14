// SPDX-License-Identifier: MIT
#include "AndroidNetworkMonitor.h"

#include "../Logging.h"
#include "Jni.h"

#include <QMutex>
#include <QMutexLocker>

#include <iterator>

namespace dogear::platform::android {

namespace {

QMutex s_liveMutex;
AndroidNetworkMonitor *s_live = nullptr; // guarded by s_liveMutex

/// Connectivity.nativeMeteredChanged(boolean), on ConnectivityManager's thread.
void JNICALL nativeMeteredChanged(JNIEnv *, jclass, jboolean metered)
{
    const QMutexLocker locker(&s_liveMutex);
    AndroidNetworkMonitor *monitor = s_live;
    if (!monitor)
        return;
    const bool value = metered != JNI_FALSE;
    QMetaObject::invokeMethod(
        monitor, [monitor, value]() { monitor->report(value); }, Qt::QueuedConnection);
}

bool registerConnectivityNatives()
{
    static const JNINativeMethod methods[] = {
        {"nativeMeteredChanged", "(Z)V", reinterpret_cast<void *>(nativeMeteredChanged)},
    };
    return registerNatives(ConnectivityClass, methods, int(std::size(methods)));
}

} // namespace

AndroidNetworkMonitor::AndroidNetworkMonitor(QObject *parent)
    : NetworkMonitor(parent)
{
    static const bool registered = registerConnectivityNatives();
    if (!registered)
        return;
    {
        const QMutexLocker locker(&s_liveMutex);
        s_live = this;
    }
    QJniEnvironment env;
    const jboolean metered = QJniObject::callStaticMethod<jboolean>(
        ConnectivityClass, "start", "(Landroid/content/Context;)Z", androidContext().object());
    if (!clearException(env, "Connectivity.start"))
        setMetered(metered != JNI_FALSE);
    qCDebug(lcPlatform) << "Network metered:" << isMetered();
}

AndroidNetworkMonitor::~AndroidNetworkMonitor()
{
    {
        const QMutexLocker locker(&s_liveMutex);
        s_live = nullptr;
    }
    QJniEnvironment env;
    QJniObject::callStaticMethod<void>(ConnectivityClass, "stop", "()V");
    clearException(env, "Connectivity.stop");
}

} // namespace dogear::platform::android
