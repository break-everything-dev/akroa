// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/playback/QtMultimediaEngine.h>

#include "Logging.h"

#include <QAudioDevice>
#include <QAudioOutput>
#include <QIODevice>
#include <QMediaDevices>
#include <QMediaPlayer>
#include <QTimer>

#include <algorithm>

namespace dogear::playback {

namespace {

/// The AudioEngine contract: about four position updates a second.
constexpr int TickIntervalMs = 250;
/// A stream that is "loaded" but still has no audio track after this long
/// is not playable (a picture, a text file the backend accepted).
constexpr int NoAudioGraceMs = 1'000;
/// Backend positions contradicting a seek are ignored for at most this long…
constexpr qint64 SeekSettleMs = 1'500;
/// …and positions this close to the seek target confirm it.
constexpr qint64 SeekToleranceMs = 500;
constexpr double MinRate = 0.25;
constexpr double MaxRate = 4.0;
constexpr double NormalRate = 1.0;

ErrorCode codeFor(QMediaPlayer::Error error)
{
    switch (error) {
    case QMediaPlayer::ResourceError:
        return ErrorCode::Io;
    case QMediaPlayer::FormatError:
        return ErrorCode::Unsupported;
    case QMediaPlayer::NetworkError:
        return ErrorCode::Network;
    case QMediaPlayer::AccessDeniedError:
        return ErrorCode::PermissionDenied;
    case QMediaPlayer::NoError:
        break;
    }
    return ErrorCode::Unknown;
}

PitchHandling pitchHandlingOf(QMediaPlayer &player)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    switch (player.pitchCompensationAvailability()) {
    case QMediaPlayer::PitchCompensationAvailability::AlwaysOn:
        return PitchHandling::Preserved;
    case QMediaPlayer::PitchCompensationAvailability::Available:
        player.setPitchCompensation(true);
        return PitchHandling::Preserved;
    case QMediaPlayer::PitchCompensationAvailability::Unavailable:
        return PitchHandling::NotPreserved;
    }
    return PitchHandling::Unknown;
#elif QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    Q_UNUSED(player)
    // 6.9's FFmpeg backend always time-stretches; nothing is known of others.
    return QtMultimediaEngine::backendName() == QLatin1String("ffmpeg") ? PitchHandling::Preserved
                                                                        : PitchHandling::Unknown;
#else
    Q_UNUSED(player)
    // Measured on 6.4.2: GStreamer and FFmpeg both resample (2x = an octave up).
    return PitchHandling::NotPreserved;
#endif
}

/// Qt 6.4's FFmpeg backend (a technology preview) crashes in its audio
/// render thread when there is no output device at all.
bool lacksRequiredOutput()
{
#if QT_VERSION < QT_VERSION_CHECK(6, 5, 0)
    return QtMultimediaEngine::backendName() == QLatin1String("ffmpeg")
        && QMediaDevices::audioOutputs().isEmpty();
#else
    return false;
#endif
}

} // namespace

QtMultimediaEngine::QtMultimediaEngine(const MediaOpener &opener, QObject *parent)
    : AudioEngine(parent)
    , m_opener(opener)
    , m_output(std::make_unique<QAudioOutput>())
    , m_player(std::make_unique<QMediaPlayer>())
    , m_ticker(std::make_unique<QTimer>())
    , m_audioCheck(std::make_unique<QTimer>())
{
    m_player->setAudioOutput(m_output.get());

    m_capabilities.name = QStringLiteral("qtmultimedia/") + backendName();
    m_capabilities.minRate = MinRate;
    m_capabilities.maxRate = MaxRate;
    m_capabilities.pitch = pitchHandlingOf(*m_player);
    m_capabilities.readsFromDevice = true;
    m_capabilities.preparesNext = false;

    m_ticker->setInterval(TickIntervalMs);
    connect(m_ticker.get(), &QTimer::timeout, this, &QtMultimediaEngine::onTick);
    m_audioCheck->setSingleShot(true);
    m_audioCheck->setInterval(NoAudioGraceMs);
    connect(m_audioCheck.get(), &QTimer::timeout, this, &QtMultimediaEngine::onAudioCheck);

    connect(m_player.get(), &QMediaPlayer::mediaStatusChanged, this,
            [this](QMediaPlayer::MediaStatus status) { onMediaStatus(static_cast<int>(status)); });
    connect(m_player.get(), &QMediaPlayer::errorOccurred, this,
            [this](QMediaPlayer::Error error, const QString &message) {
                onPlayerError(static_cast<int>(error), message);
            });
    connect(m_player.get(), &QMediaPlayer::durationChanged, this,
            &QtMultimediaEngine::onPlayerDuration);
}

QtMultimediaEngine::~QtMultimediaEngine()
{
    ++m_generation;
    disconnect(m_player.get(), nullptr, this, nullptr);
    m_ticker->stop();
    m_audioCheck->stop();
    m_player->stop();
    m_player->setSource(QUrl());
    // The backend may read the device from its own threads until it is gone.
    m_player.reset();
    m_output.reset();
    m_device.reset();
}

QString QtMultimediaEngine::backendName()
{
    const QString requested = qEnvironmentVariable("QT_MEDIA_BACKEND");
    if (!requested.isEmpty())
        return requested;
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    return QStringLiteral("ffmpeg");
#elif defined(Q_OS_ANDROID)
    return QStringLiteral("android");
#elif defined(Q_OS_WIN)
    return QStringLiteral("windows");
#elif defined(Q_OS_DARWIN)
    return QStringLiteral("darwin");
#else
    return QStringLiteral("gstreamer");
#endif
}

void QtMultimediaEngine::load(const MediaLocator &locator, const LoadOptions &options)
{
    const quint64 generation = ++m_generation;
    releaseSource();
    m_locator = locator;
    m_ready = false;
    m_readyQueued = false;
    m_playWhenReady = options.playWhenReady;
    m_positionMs = std::max<qint64>(0, options.startPositionMs);
    m_pendingSeekMs = m_positionMs > 0 ? std::optional<qint64>(m_positionMs) : std::nullopt;
    m_seekTargetMs.reset();
    m_durationMs = 0;
    setBuffering(false);
    setState(EngineState::Loading);
    if (generation != m_generation)
        return; // a slot loaded something else meanwhile

    if (lacksRequiredOutput()) {
        failLater(generation,
                  makeError(ErrorCode::Unsupported, tr("No audio output device is available.")));
        return;
    }

    if (const std::optional<QUrl> url = m_opener.directUrl(locator)) {
        m_player->setSource(*url);
    } else {
        Result<std::unique_ptr<QIODevice>> device = m_opener.open(locator);
        if (!device) {
            failLater(generation, device.error());
            return;
        }
        m_device = std::move(device).value();
        // Only a format hint; a custom scheme keeps '#' and '?' in names harmless.
        QUrl hint;
        hint.setScheme(QStringLiteral("dogear"));
        hint.setPath(QLatin1Char('/') + locator.fileName());
        m_player->setSourceDevice(m_device.get(), hint);
    }
    // Preroll paused: both backends reach LoadedMedia this way, and what is
    // applied there (rate, position) reaches the pipeline on 6.4 GStreamer.
    if (generation == m_generation)
        m_player->pause();
}

void QtMultimediaEngine::play()
{
    switch (m_state) {
    case EngineState::Loading:
        m_playWhenReady = true;
        break;
    case EngineState::Paused:
        m_player->play();
        m_ticker->start();
        setState(EngineState::Playing);
        break;
    case EngineState::Ended: {
        const MediaLocator again = m_locator;
        load(again, LoadOptions{0, true});
        break;
    }
    case EngineState::Idle:
    case EngineState::Playing:
    case EngineState::Failed:
        break;
    }
}

void QtMultimediaEngine::pause()
{
    switch (m_state) {
    case EngineState::Loading:
        m_playWhenReady = false;
        break;
    case EngineState::Playing:
        m_player->pause();
        m_ticker->stop();
        setState(EngineState::Paused);
        break;
    case EngineState::Idle:
    case EngineState::Paused:
    case EngineState::Ended:
    case EngineState::Failed:
        break;
    }
}

void QtMultimediaEngine::stop()
{
    ++m_generation;
    releaseSource();
    m_locator = {};
    m_ready = false;
    m_readyQueued = false;
    m_playWhenReady = false;
    m_pendingSeekMs.reset();
    m_seekTargetMs.reset();
    m_positionMs = 0;
    m_durationMs = 0;
    setBuffering(false);
    setState(EngineState::Idle);
}

void QtMultimediaEngine::seek(qint64 positionMs)
{
    qint64 target = std::max<qint64>(0, positionMs);
    if (m_durationMs > 0)
        target = std::min(target, m_durationMs);

    switch (m_state) {
    case EngineState::Loading:
        m_pendingSeekMs = target;
        m_positionMs = target;
        break;
    case EngineState::Paused:
    case EngineState::Playing:
        m_player->setPosition(target);
        m_positionMs = target;
        startSeekGuard(target);
        Q_EMIT positionChanged(target);
        break;
    case EngineState::Ended: {
        // The backend has stopped; reopening is the one reliable way back.
        const MediaLocator again = m_locator;
        load(again, LoadOptions{target, false});
        break;
    }
    case EngineState::Idle:
    case EngineState::Failed:
        break;
    }
}

void QtMultimediaEngine::setRate(double rate)
{
    m_rate = std::clamp(rate, MinRate, MaxRate);
    if (m_ready && (m_state == EngineState::Paused || m_state == EngineState::Playing))
        m_player->setPlaybackRate(m_rate);
}

void QtMultimediaEngine::setVolume(double volume)
{
    m_volume = std::clamp(volume, 0.0, 1.0);
    m_output->setVolume(static_cast<float>(m_volume));
}

void QtMultimediaEngine::onMediaStatus(int rawStatus)
{
    if (m_releasing || m_state == EngineState::Idle || m_state == EngineState::Failed)
        return;
    const quint64 generation = m_generation;
    switch (static_cast<QMediaPlayer::MediaStatus>(rawStatus)) {
    case QMediaPlayer::LoadedMedia:
    case QMediaPlayer::BufferedMedia:
        // Queued: the backend may report this from inside setSource()/pause().
        if (m_state == EngineState::Loading && !m_readyQueued) {
            m_readyQueued = true;
            QMetaObject::invokeMethod(
                this, [this, generation] { becomeReady(generation); }, Qt::QueuedConnection);
        }
        setBuffering(false);
        break;
    case QMediaPlayer::BufferingMedia:
    case QMediaPlayer::StalledMedia:
        if (m_ready && m_state == EngineState::Playing)
            setBuffering(true);
        break;
    case QMediaPlayer::EndOfMedia:
        onEndOfMedia(generation);
        break;
    case QMediaPlayer::InvalidMedia:
        failLater(
            generation,
            makeError(ErrorCode::Unsupported, tr("Cannot play \"%1\".").arg(m_locator.fileName())));
        break;
    case QMediaPlayer::NoMedia:
    case QMediaPlayer::LoadingMedia:
        break;
    }
}

void QtMultimediaEngine::onPlayerError(int rawError, const QString &message)
{
    const auto error = static_cast<QMediaPlayer::Error>(rawError);
    if (m_releasing || m_state == EngineState::Idle || error == QMediaPlayer::NoError)
        return;
    failLater(
        m_generation,
        makeError(codeFor(error), tr("Cannot play \"%1\": %2").arg(m_locator.fileName(), message)));
}

void QtMultimediaEngine::onPlayerDuration(qint64 durationMs)
{
    // Before the stream is ready becomeReady() reports the duration.
    if (m_releasing || !m_ready || durationMs <= 0 || durationMs == m_durationMs)
        return;
    m_durationMs = durationMs;
    Q_EMIT durationChanged(durationMs);
}

void QtMultimediaEngine::onEndOfMedia(quint64 generation)
{
    if (generation != m_generation)
        return;
    m_ticker->stop();
    m_audioCheck->stop();
    if (!m_player->hasAudio() && m_player->duration() <= 0) {
        fail(generation,
             makeError(ErrorCode::Unsupported,
                       tr("\"%1\" contains no audio.").arg(m_locator.fileName())));
        return;
    }
    const qint64 end = m_player->duration() > 0 ? m_player->duration() : m_player->position();
    m_ready = true;
    m_positionMs = std::max(m_positionMs, end);
    Q_EMIT positionChanged(m_positionMs);
    if (generation != m_generation)
        return;
    setState(EngineState::Ended);
    if (generation != m_generation)
        return;
    Q_EMIT endOfStream();
}

void QtMultimediaEngine::onTick()
{
    if (m_state != EngineState::Playing)
        return;
    const qint64 reported = m_player->position();
    if (m_seekTargetMs) {
        const qint64 since = m_sinceSeek.elapsed();
        const auto ahead =
            static_cast<qint64>(static_cast<double>(since) * m_rate) + SeekToleranceMs;
        const bool stale =
            reported < *m_seekTargetMs - SeekToleranceMs || reported > *m_seekTargetMs + ahead;
        if (stale && since < SeekSettleMs) {
            Q_EMIT positionChanged(m_positionMs);
            return;
        }
        m_seekTargetMs.reset();
    }
    // Monotonic while playing: backends occasionally report a little less.
    m_positionMs = std::max(m_positionMs, reported);
    if (m_durationMs > 0)
        m_positionMs = std::min(m_positionMs, m_durationMs);
    Q_EMIT positionChanged(m_positionMs);
}

void QtMultimediaEngine::onAudioCheck()
{
    if (m_ready && m_state != EngineState::Failed && m_state != EngineState::Idle
        && !m_player->hasAudio()) {
        fail(m_generation,
             makeError(ErrorCode::Unsupported,
                       tr("\"%1\" contains no audio.").arg(m_locator.fileName())));
    }
}

void QtMultimediaEngine::becomeReady(quint64 generation)
{
    if (generation != m_generation || m_state != EngineState::Loading)
        return;
    m_ready = true;
    applyRateAfterLoad();
    m_output->setVolume(static_cast<float>(m_volume));
    if (m_pendingSeekMs) {
        m_player->setPosition(*m_pendingSeekMs);
        startSeekGuard(*m_pendingSeekMs);
        m_pendingSeekMs.reset();
    }
    const qint64 duration = m_player->duration();
    if (duration > 0 && duration != m_durationMs) {
        m_durationMs = duration;
        Q_EMIT durationChanged(duration);
        if (generation != m_generation)
            return;
    }
    if (!m_player->hasAudio())
        m_audioCheck->start();
    if (m_playWhenReady) {
        m_player->play();
        m_ticker->start();
        setState(EngineState::Playing);
    } else {
        setState(EngineState::Paused);
    }
    if (generation == m_generation)
        Q_EMIT positionChanged(m_positionMs);
}

void QtMultimediaEngine::fail(quint64 generation, const Error &error)
{
    if (generation != m_generation || m_state == EngineState::Failed
        || m_state == EngineState::Idle) {
        return;
    }
    m_ticker->stop();
    m_audioCheck->stop();
    m_ready = false;
    m_pendingSeekMs.reset();
    m_seekTargetMs.reset();
    setBuffering(false);
    qCWarning(lcPlayback) << "stream failed:" << error;
    setState(EngineState::Failed);
    if (generation == m_generation)
        Q_EMIT errorOccurred(error);
}

void QtMultimediaEngine::failLater(quint64 generation, const Error &error)
{
    // Never re-enter the caller of load()/play() with an error.
    QMetaObject::invokeMethod(
        this, [this, generation, error] { fail(generation, error); }, Qt::QueuedConnection);
}

void QtMultimediaEngine::releaseSource()
{
    m_ticker->stop();
    m_audioCheck->stop();
    m_releasing = true;
    if (!m_player->source().isEmpty() || m_player->sourceDevice() != nullptr)
        m_player->setSource(QUrl());
    m_releasing = false;
    m_device.reset();
}

void QtMultimediaEngine::applyRateAfterLoad()
{
    // Qt 6.4: a rate set while no stream was loaded is remembered but never
    // reaches the decoder, and setting the same value again does nothing.
    // Going through 1.0 forces the backend to apply it.
    if (m_rate != NormalRate)
        m_player->setPlaybackRate(NormalRate);
    m_player->setPlaybackRate(m_rate);
}

void QtMultimediaEngine::startSeekGuard(qint64 targetMs)
{
    m_seekTargetMs = targetMs;
    m_sinceSeek.start();
}

void QtMultimediaEngine::setState(EngineState state)
{
    if (m_state == state)
        return;
    m_state = state;
    Q_EMIT stateChanged(state);
}

void QtMultimediaEngine::setBuffering(bool buffering)
{
    if (m_buffering == buffering)
        return;
    m_buffering = buffering;
    Q_EMIT bufferingChanged(buffering);
}

} // namespace dogear::playback
