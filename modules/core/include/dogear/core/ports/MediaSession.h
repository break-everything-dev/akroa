// SPDX-License-Identifier: MIT
#pragma once

#include <QImage>
#include <QObject>
#include <QString>

namespace dogear {

/// What the operating system shows for the current book (lock screen,
/// notification, MPRIS applet, Windows media overlay).
struct NowPlaying {
    QString title;    ///< Book title.
    QString subtitle; ///< Chapter title.
    QString author;
    QString narrator;
    QImage cover; ///< May be null.
    qint64 durationMs = 0;
    int chapterIndex = -1;
    int chapterCount = 0;
    /// The audio comes over the network (keep Wi-Fi awake while playing).
    bool streaming = false;
};

struct PlaybackSnapshot {
    bool playing = false;
    bool buffering = false;
    qint64 positionMs = 0;
    double speed = 1.0;
    bool canGoNext = false;
    bool canGoPrevious = false;
};

/// Bridge to the platform's media controls. The player pushes state in
/// through the slots; the platform reports what the user did (headset
/// button, lock-screen control, media key) through the signals.
///
/// Implemented per platform: Android MediaSession + foreground service,
/// Linux MPRIS, Windows System Media Transport Controls. A no-op
/// implementation is used elsewhere and in tests.
class MediaSession : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;
    ~MediaSession() override;

public Q_SLOTS:
    virtual void setNowPlaying(const dogear::NowPlaying &nowPlaying) = 0;
    virtual void setPlaybackState(const dogear::PlaybackSnapshot &snapshot) = 0;
    /// Playback ended or the player was closed: remove notifications/controls.
    virtual void clear() = 0;

Q_SIGNALS:
    void playRequested();
    void pauseRequested();
    void togglePlayPauseRequested();
    void stopRequested();
    void nextRequested();
    void previousRequested();
    void skipForwardRequested();
    void skipBackwardRequested();
    void seekRequested(qint64 positionMs);
    void speedRequested(double speed);
    /// The audio route went away (headphones unplugged, Bluetooth lost).
    void becomingNoisy();
    /// Another app took or returned audio focus.
    void interruptionBegan(bool canDuck);
    void interruptionEnded(bool shouldResume);
};

/// Does nothing. For platforms without media controls and for tests.
class NullMediaSession final : public MediaSession
{
    Q_OBJECT

public:
    using MediaSession::MediaSession;

public Q_SLOTS:
    void setNowPlaying(const dogear::NowPlaying &) override { }
    void setPlaybackState(const dogear::PlaybackSnapshot &) override { }
    void clear() override { }
};

} // namespace dogear

Q_DECLARE_METATYPE(dogear::NowPlaying)
Q_DECLARE_METATYPE(dogear::PlaybackSnapshot)
