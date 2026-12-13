// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/MediaLocator.h>
#include <dogear/core/Result.h>

#include <QObject>
#include <QString>

namespace dogear::playback {

/// What happens to the voice when the playback rate is not 1.0.
enum class PitchHandling {
    Unknown,      ///< The engine cannot tell; the UI should not promise anything.
    Preserved,    ///< Time-stretching: faster speech, same voice.
    NotPreserved, ///< Resampling: faster speech sounds higher ("chipmunk").
};

/// What an engine can do. Queried, never assumed (ADR-009).
struct EngineCapabilities {
    QString name;         ///< For logs and bug reports, e.g. "qtmultimedia/ffmpeg".
    double minRate = 1.0; ///< Slowest supported playback rate.
    double maxRate = 1.0; ///< Fastest supported playback rate.
    PitchHandling pitch = PitchHandling::Unknown;
    bool readsFromDevice = false; ///< Can play MediaOpener::open() devices (archive entries).
    bool preparesNext = false;    ///< prepareNext() really pre-opens the following stream.

    friend bool operator==(const EngineCapabilities &, const EngineCapabilities &) = default;
};

enum class EngineState {
    Idle,    ///< Nothing loaded.
    Loading, ///< load() was called; the stream is not ready yet.
    Paused,  ///< Ready and holding its position.
    Playing, ///< Ready and advancing (or trying to: see isBuffering()).
    Ended,   ///< Played to the end of the stream; endOfStream() was emitted.
    Failed,  ///< errorOccurred() was emitted for the current stream.
};

struct LoadOptions {
    qint64 startPositionMs = 0; ///< Where in the stream to start.
    bool playWhenReady = false; ///< Start playing as soon as the stream is ready.
};

/// Plays **one stream** of audio. This is the seam between the player logic
/// and whatever decodes and outputs sound (ADR-009).
///
/// PlayerController turns a book of many files into one timeline on top of
/// this interface; an engine never knows about books, chapters or progress.
///
/// Contract every implementation must honour:
///  - All methods are asynchronous in effect and never block on I/O longer
///    than opening the stream requires. They may be called in any state and
///    from within a slot connected to one of the engine's own signals.
///  - load() replaces the current stream. After it returns, no signal is
///    emitted on behalf of the previous stream.
///  - play(), pause(), seek(), setRate() and setVolume() issued while the
///    stream is still loading are remembered and applied when it is ready.
///  - positionMs() is in stream time (not wall-clock time) and, after seek(),
///    reports the requested position immediately. While playing it never
///    moves backwards except through seek() or load().
///  - positionChanged() is emitted about four times per second while playing
///    and once after every seek, whatever the backend's own cadence is.
///  - Failures are reported through errorOccurred() exactly once per stream;
///    the state is then Failed until the next load() or stop().
///
/// Thread-confined: use from the thread the engine lives in.
class AudioEngine : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;
    ~AudioEngine() override;

    [[nodiscard]] virtual EngineCapabilities capabilities() const = 0;

    /// Opens @p locator and positions it according to @p options.
    virtual void load(const dogear::MediaLocator &locator, const LoadOptions &options) = 0;

    /// Optional hint: @p locator is the stream that will most likely be
    /// loaded next. Engines that can pre-open it make the following load()
    /// (near) gapless; the default implementation ignores the hint.
    virtual void prepareNext(const dogear::MediaLocator &locator);

    virtual void play() = 0;
    virtual void pause() = 0;
    /// Releases the stream and the audio device. State becomes Idle.
    virtual void stop() = 0;
    /// Moves to @p positionMs (clamped to the stream). Keeps playing/paused.
    virtual void seek(qint64 positionMs) = 0;
    /// Playback rate; clamped to capabilities(). Survives load().
    virtual void setRate(double rate) = 0;
    /// Linear gain, 0.0 – 1.0. Survives load().
    virtual void setVolume(double volume) = 0;

    [[nodiscard]] virtual EngineState state() const = 0;
    /// True while the engine wants to play but is waiting for data.
    [[nodiscard]] virtual bool isBuffering() const = 0;
    [[nodiscard]] virtual qint64 positionMs() const = 0;
    /// Real duration as reported by the decoder; 0 while unknown.
    [[nodiscard]] virtual qint64 durationMs() const = 0;
    [[nodiscard]] virtual double rate() const = 0;
    [[nodiscard]] virtual double volume() const = 0;

Q_SIGNALS:
    void stateChanged(dogear::playback::EngineState state);
    void positionChanged(qint64 positionMs);
    void durationChanged(qint64 durationMs);
    void bufferingChanged(bool buffering);
    /// The stream played to its end. State is Ended.
    void endOfStream();
    /// The stream cannot be opened, decoded or fetched. State is Failed.
    void errorOccurred(const dogear::Error &error);
};

} // namespace dogear::playback
