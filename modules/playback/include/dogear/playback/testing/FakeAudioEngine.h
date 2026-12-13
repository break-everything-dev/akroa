// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/playback/AudioEngine.h>

#include <QHash>
#include <QStringList>

#include <functional>

namespace dogear::playback::testing {

/// A scriptable AudioEngine for tests: nothing happens until the test says
/// so. Time only moves through advance(), so player logic can be tested
/// deterministically and without audio hardware.
///
///     FakeAudioEngine engine;
///     engine.setStreamDuration(locator, 60'000);
///     ...                       // the code under test calls load()/play()
///     engine.advance(5'000);    // five seconds of wall-clock time pass
///
/// Every command the code under test issues is recorded in journal().
class FakeAudioEngine final : public AudioEngine
{
    Q_OBJECT

public:
    explicit FakeAudioEngine(QObject *parent = nullptr);

    // --- scripting ---------------------------------------------------------
    void setCapabilities(const EngineCapabilities &capabilities);
    /// The duration the "decoder" reports for @p locator once it is loaded.
    void setStreamDuration(const dogear::MediaLocator &locator, qint64 durationMs);
    /// Duration of streams without their own entry; 0 = never reported.
    void setDefaultStreamDuration(qint64 durationMs);
    /// Loading @p locator fails with @p error.
    void setLoadError(const dogear::MediaLocator &locator, const dogear::Error &error);
    void clearLoadErrors();
    /// true (default): load() completes at once. false: call finishLoading().
    void setAutoReady(bool autoReady);
    void finishLoading();
    /// Lets @p wallMs of wall-clock time pass in 250 ms ticks. While playing
    /// the position moves by wallMs × rate and positionChanged() is emitted
    /// per tick; at the end of the stream endOfStream() is emitted.
    void advance(qint64 wallMs);
    /// Called before every tick with the wall time it covers; use it to keep
    /// a fake Clock in step with the engine.
    void setTickHook(std::function<void(qint64 wallMs)> hook);
    /// Emits positionChanged(@p positionMs) without moving the stream: a
    /// late tick from an asynchronous backend.
    void emitStalePosition(qint64 positionMs);
    void setBuffering(bool buffering);
    /// The current stream fails now (decode error, connection lost).
    void fail(const dogear::Error &error);

    // --- inspection --------------------------------------------------------
    /// One line per command: "load 01.mp3 @1500 play", "seek 2000", "play",
    /// "pause", "stop", "rate 1.50", "volume 0.50", "prepare 02.mp3".
    [[nodiscard]] const QStringList &journal() const { return m_journal; }
    void clearJournal() { m_journal.clear(); }
    [[nodiscard]] int loadCount() const { return m_loadCount; }
    [[nodiscard]] const dogear::MediaLocator &locator() const { return m_locator; }

    // --- AudioEngine -------------------------------------------------------
    [[nodiscard]] EngineCapabilities capabilities() const override { return m_capabilities; }
    void load(const dogear::MediaLocator &locator, const LoadOptions &options) override;
    void prepareNext(const dogear::MediaLocator &locator) override;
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
    void setState(EngineState state);

    EngineCapabilities m_capabilities;
    QHash<QString, qint64> m_durations;
    QHash<QString, dogear::Error> m_loadErrors;
    qint64 m_defaultDurationMs = 0;
    bool m_autoReady = true;
    std::function<void(qint64)> m_tickHook;

    QStringList m_journal;
    int m_loadCount = 0;
    dogear::MediaLocator m_locator;
    EngineState m_state = EngineState::Idle;
    bool m_playWhenReady = false;
    bool m_buffering = false;
    qint64 m_positionMs = 0;
    qint64 m_durationMs = 0;
    double m_rate = 1.0;
    double m_volume = 1.0;
};

} // namespace dogear::playback::testing
