// SPDX-License-Identifier: MIT
#pragma once

#include "../SessionStatePolicy.h"

#include <dogear/core/ports/MediaSession.h>

#include <QElapsedTimer>
#include <QImage>

namespace dogear::platform::android {

/// MediaSession on Android (ADR-026, ADR-029): the C++ half of
/// MediaBridge.java, which owns the framework MediaSession, the
/// mediaPlayback foreground service and its notification, audio focus, the
/// becoming-noisy receiver and the wake/Wi-Fi locks.
///
/// Threads: the slots run on the GUI thread and only post to Java (every
/// Java method hands its work to the Android main looper). Commands from
/// Android arrive on the Android main thread and are queued to this
/// object's thread before any signal is emitted. One instance per process.
class AndroidMediaSession final : public MediaSession
{
    Q_OBJECT

public:
    explicit AndroidMediaSession(QObject *parent = nullptr);
    ~AndroidMediaSession() override;

public Q_SLOTS:
    void setNowPlaying(const dogear::NowPlaying &nowPlaying) override;
    void setPlaybackState(const dogear::PlaybackSnapshot &snapshot) override;
    void clear() override;

private:
    SessionStatePolicy m_policy;
    QElapsedTimer m_clock;
    bool m_streaming = false;
    qint64 m_coverKey = 0;
    QImage m_scaledCover;
};

} // namespace dogear::platform::android
