// SPDX-License-Identifier: MIT
#include "AndroidMediaSession.h"

#include "../Logging.h"
#include "../MediaCommand.h"
#include "Jni.h"

#include <QMutex>
#include <QMutexLocker>

#include <iterator>

namespace dogear::platform::android {

namespace {

/// Covers go to the notification and lock screen; larger only costs memory.
constexpr int MaxCoverPixels = 512;

QMutex s_liveMutex;
AndroidMediaSession *s_live = nullptr; // guarded by s_liveMutex

/// MediaBridge.nativeCommand(int, long, double), on the Android main thread.
void JNICALL nativeCommand(JNIEnv *, jclass, jint command, jlong value, jdouble number)
{
    const QMutexLocker locker(&s_liveMutex);
    AndroidMediaSession *session = s_live;
    if (!session)
        return;
    // Queued: the session lives on the GUI thread. A queued call to an
    // object that is destroyed meanwhile is dropped with it.
    QMetaObject::invokeMethod(
        session,
        [session, command, value, number]() {
            dispatchMediaCommand(*session, int(command), qint64(value), double(number));
        },
        Qt::QueuedConnection);
}

bool registerSessionNatives()
{
    static const JNINativeMethod methods[] = {
        {"nativeCommand", "(IJD)V", reinterpret_cast<void *>(nativeCommand)},
    };
    return registerNatives(MediaBridgeClass, methods, int(std::size(methods)));
}

QJniObject javaString(const QString &text)
{
    return QJniObject::fromString(text);
}

} // namespace

AndroidMediaSession::AndroidMediaSession(QObject *parent)
    : MediaSession(parent)
{
    static const bool registered = registerSessionNatives();
    m_clock.start();
    {
        const QMutexLocker locker(&s_liveMutex);
        s_live = this;
    }
    if (!registered)
        return;
    QJniEnvironment env;
    QJniObject::callStaticMethod<void>(MediaBridgeClass, "start", "(Landroid/content/Context;)V",
                                       androidContext().object());
    clearException(env, "MediaBridge.start");
}

AndroidMediaSession::~AndroidMediaSession()
{
    {
        const QMutexLocker locker(&s_liveMutex);
        s_live = nullptr;
    }
    QJniEnvironment env;
    QJniObject::callStaticMethod<void>(MediaBridgeClass, "release", "()V");
    clearException(env, "MediaBridge.release");
}

void AndroidMediaSession::setNowPlaying(const NowPlaying &nowPlaying)
{
    m_streaming = nowPlaying.streaming;
    if (nowPlaying.cover.cacheKey() != m_coverKey) {
        m_coverKey = nowPlaying.cover.cacheKey();
        m_scaledCover = nowPlaying.cover.isNull()
            ? QImage()
            : nowPlaying.cover
                  .scaled(MaxCoverPixels, MaxCoverPixels, Qt::KeepAspectRatio,
                          Qt::SmoothTransformation)
                  .convertToFormat(QImage::Format_ARGB32); // = Java's ARGB int
    }

    QJniEnvironment env;
    jintArray pixels = nullptr;
    const int width = m_scaledCover.width();
    const int height = m_scaledCover.height();
    if (!m_scaledCover.isNull()) {
        const jsize count = jsize(width) * jsize(height);
        pixels = env->NewIntArray(count);
        if (pixels)
            env->SetIntArrayRegion(pixels, 0, count,
                                   reinterpret_cast<const jint *>(m_scaledCover.constBits()));
    }
    QJniObject::callStaticMethod<void>(
        MediaBridgeClass, "setMetadata",
        "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;JII[III)V",
        javaString(nowPlaying.title).object<jstring>(),
        javaString(nowPlaying.subtitle).object<jstring>(),
        javaString(nowPlaying.author).object<jstring>(),
        javaString(nowPlaying.narrator).object<jstring>(), jlong(nowPlaying.durationMs),
        jint(nowPlaying.chapterIndex), jint(nowPlaying.chapterCount), pixels,
        jint(pixels ? width : 0), jint(pixels ? height : 0));
    if (pixels)
        env->DeleteLocalRef(pixels);
    clearException(env, "MediaBridge.setMetadata");
}

void AndroidMediaSession::setPlaybackState(const PlaybackSnapshot &snapshot)
{
    if (!m_policy.shouldPublish(snapshot, m_clock.elapsed()))
        return;
    QJniEnvironment env;
    QJniObject::callStaticMethod<void>(MediaBridgeClass, "setState", "(ZZJDZ)V",
                                       jboolean(snapshot.playing), jboolean(snapshot.buffering),
                                       jlong(snapshot.positionMs), jdouble(snapshot.speed),
                                       jboolean(m_streaming));
    clearException(env, "MediaBridge.setState");
}

void AndroidMediaSession::clear()
{
    m_policy.reset();
    QJniEnvironment env;
    QJniObject::callStaticMethod<void>(MediaBridgeClass, "clear", "()V");
    clearException(env, "MediaBridge.clear");
}

} // namespace dogear::platform::android
