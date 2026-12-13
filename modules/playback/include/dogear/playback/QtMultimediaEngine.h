// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/ports/MediaOpener.h>
#include <dogear/playback/AudioEngine.h>

#include <QElapsedTimer>

#include <memory>
#include <optional>

class QAudioOutput;
class QIODevice;
class QMediaPlayer;
class QTimer;

namespace dogear::playback {

/// AudioEngine on Qt Multimedia's QMediaPlayer + QAudioOutput (ADR-009).
///
/// Streams are opened through the MediaOpener: by URL when
/// MediaOpener::directUrl() offers one (local files, HTTP), otherwise from
/// the QIODevice MediaOpener::open() returns (archive entries), which the
/// engine keeps alive exactly as long as the player uses it.
///
/// Backend quirks it hides (measured on Qt 6.4.2; see docs/handoff/playback.md):
///  - a rate set before the media is loaded is ignored, and on GStreamer a
///    rate is lost on every source change: the rate is re-applied each time
///    a stream becomes ready;
///  - the FFmpeg backend reports a failed open as an error followed by
///    "loaded" statuses, and a picture file as playable media with no audio:
///    both end in errorOccurred(), never in a stream that plays silence;
///  - position updates come at backend-specific cadences and can be stale
///    right after a seek: the engine reports a monotonic position four times
///    a second and ignores stale reports for a short while after a seek;
///  - Qt 6.4's FFmpeg backend crashes without an audio output device: load()
///    then fails with ErrorCode::Unsupported instead.
///
/// @p opener must outlive the engine. Thread-confined.
class QtMultimediaEngine final : public AudioEngine
{
    Q_OBJECT

public:
    explicit QtMultimediaEngine(const dogear::MediaOpener &opener, QObject *parent = nullptr);
    ~QtMultimediaEngine() override;

    /// The Qt Multimedia backend in use: "ffmpeg", "gstreamer", "android"...
    [[nodiscard]] static QString backendName();

    [[nodiscard]] EngineCapabilities capabilities() const override { return m_capabilities; }
    void load(const dogear::MediaLocator &locator, const LoadOptions &options) override;
    void play() override;
    void pause() override;
    void stop() override;
    void seek(qint64 positionMs) override;
    void setRate(double rate) override;
    void setVolume(double volume) override;
    [[nodiscard]] EngineState state() const override { return m_state; }
    [[nodiscard]] bool isBuffering() const override { return m_buffering; }
    [[nodiscard]] qint64 positionMs() const override { return m_positionMs; }
    [[nodiscard]] qint64 durationMs() const override { return m_durationMs; }
    [[nodiscard]] double rate() const override { return m_rate; }
    [[nodiscard]] double volume() const override { return m_volume; }

private:
    void onMediaStatus(int status);
    void onPlayerError(int error, const QString &message);
    void onPlayerDuration(qint64 durationMs);
    void onEndOfMedia(quint64 generation);
    void onTick();
    void onAudioCheck();
    void becomeReady(quint64 generation);
    void fail(quint64 generation, const dogear::Error &error);
    void failLater(quint64 generation, const dogear::Error &error);
    void releaseSource();
    void applyRateAfterLoad();
    void startSeekGuard(qint64 targetMs);
    void setState(EngineState state);
    void setBuffering(bool buffering);

    const dogear::MediaOpener &m_opener;
    // Declared before the player so that it is destroyed after it.
    std::unique_ptr<QIODevice> m_device;
    std::unique_ptr<QAudioOutput> m_output;
    std::unique_ptr<QMediaPlayer> m_player;
    std::unique_ptr<QTimer> m_ticker;
    std::unique_ptr<QTimer> m_audioCheck;
    EngineCapabilities m_capabilities;

    dogear::MediaLocator m_locator;
    quint64 m_generation = 0; ///< Bumped by every load()/stop(); stale callbacks compare it.
    bool m_releasing = false;
    bool m_ready = false;
    bool m_readyQueued = false;
    bool m_playWhenReady = false;
    std::optional<qint64> m_pendingSeekMs;
    std::optional<qint64> m_seekTargetMs;
    QElapsedTimer m_sinceSeek;

    EngineState m_state = EngineState::Idle;
    bool m_buffering = false;
    qint64 m_positionMs = 0;
    qint64 m_durationMs = 0;
    double m_rate = 1.0;
    double m_volume = 1.0;
};

} // namespace dogear::playback
