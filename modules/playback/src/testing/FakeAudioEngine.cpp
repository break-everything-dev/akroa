// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/playback/testing/FakeAudioEngine.h>

#include <algorithm>
#include <cmath>

namespace dogear::playback::testing {

namespace {

/// Cadence the AudioEngine contract promises: four position updates a second.
constexpr qint64 TickMs = 250;

QString keyFor(const MediaLocator &locator)
{
    return locator.container.toString() + QLatin1Char('!') + locator.entryPath;
}

} // namespace

FakeAudioEngine::FakeAudioEngine(QObject *parent)
    : AudioEngine(parent)
{
    m_capabilities.name = QStringLiteral("fake");
    m_capabilities.minRate = 0.25;
    m_capabilities.maxRate = 4.0;
    m_capabilities.pitch = PitchHandling::Preserved;
    m_capabilities.readsFromDevice = true;
}

void FakeAudioEngine::setCapabilities(const EngineCapabilities &capabilities)
{
    m_capabilities = capabilities;
}

void FakeAudioEngine::setStreamDuration(const MediaLocator &locator, qint64 durationMs)
{
    m_durations.insert(keyFor(locator), durationMs);
}

void FakeAudioEngine::setDefaultStreamDuration(qint64 durationMs)
{
    m_defaultDurationMs = durationMs;
}

void FakeAudioEngine::setLoadError(const MediaLocator &locator, const Error &error)
{
    m_loadErrors.insert(keyFor(locator), error);
}

void FakeAudioEngine::clearLoadErrors()
{
    m_loadErrors.clear();
}

void FakeAudioEngine::setAutoReady(bool autoReady)
{
    m_autoReady = autoReady;
}

void FakeAudioEngine::finishLoading()
{
    if (m_state != EngineState::Loading)
        return;

    const QString key = keyFor(m_locator);
    const auto failure = m_loadErrors.constFind(key);
    if (failure != m_loadErrors.cend()) {
        fail(*failure);
        return;
    }

    const int load = m_loadCount;
    m_durationMs = m_durations.value(key, m_defaultDurationMs);
    if (m_durationMs > 0) {
        m_positionMs = std::min(m_positionMs, m_durationMs);
        Q_EMIT durationChanged(m_durationMs);
    }
    // A slot may have loaded something else in the meantime.
    if (load != m_loadCount || m_state != EngineState::Loading)
        return;
    setState(m_playWhenReady ? EngineState::Playing : EngineState::Paused);
}

void FakeAudioEngine::advance(qint64 wallMs)
{
    qint64 left = wallMs;
    while (left > 0) {
        const qint64 step = std::min(left, TickMs);
        left -= step;
        if (m_tickHook)
            m_tickHook(step);
        if (m_state != EngineState::Playing || m_buffering)
            continue;

        qint64 next = m_positionMs + std::llround(static_cast<double>(step) * m_rate);
        if (m_durationMs > 0)
            next = std::min(next, m_durationMs);
        m_positionMs = next;
        Q_EMIT positionChanged(m_positionMs);

        // Re-check: the slot may have paused, sought or loaded another stream.
        const bool ended =
            m_state == EngineState::Playing && m_durationMs > 0 && m_positionMs >= m_durationMs;
        if (ended) {
            setState(EngineState::Ended);
            Q_EMIT endOfStream();
        }
    }
}

void FakeAudioEngine::setTickHook(std::function<void(qint64)> hook)
{
    m_tickHook = std::move(hook);
}

void FakeAudioEngine::emitStalePosition(qint64 positionMs)
{
    Q_EMIT positionChanged(positionMs);
}

void FakeAudioEngine::setBuffering(bool buffering)
{
    if (m_buffering == buffering)
        return;
    m_buffering = buffering;
    Q_EMIT bufferingChanged(buffering);
}

void FakeAudioEngine::fail(const Error &error)
{
    if (m_state == EngineState::Idle || m_state == EngineState::Failed)
        return;
    m_buffering = false;
    setState(EngineState::Failed);
    Q_EMIT errorOccurred(error);
}

void FakeAudioEngine::load(const MediaLocator &locator, const LoadOptions &options)
{
    m_journal.append(QStringLiteral("load %1 @%2%3")
                         .arg(locator.fileName())
                         .arg(options.startPositionMs)
                         .arg(options.playWhenReady ? QStringLiteral(" play") : QString()));
    ++m_loadCount;
    m_locator = locator;
    m_playWhenReady = options.playWhenReady;
    m_positionMs = std::max<qint64>(0, options.startPositionMs);
    m_durationMs = 0;
    m_buffering = false;
    const int load = m_loadCount;
    setState(EngineState::Loading);
    if (m_autoReady && load == m_loadCount)
        finishLoading();
}

void FakeAudioEngine::prepareNext(const MediaLocator &locator)
{
    m_journal.append(QStringLiteral("prepare %1").arg(locator.fileName()));
}

void FakeAudioEngine::play()
{
    m_journal.append(QStringLiteral("play"));
    if (m_state == EngineState::Loading)
        m_playWhenReady = true;
    else if (m_state == EngineState::Paused)
        setState(EngineState::Playing);
}

void FakeAudioEngine::pause()
{
    m_journal.append(QStringLiteral("pause"));
    if (m_state == EngineState::Loading)
        m_playWhenReady = false;
    else if (m_state == EngineState::Playing)
        setState(EngineState::Paused);
}

void FakeAudioEngine::stop()
{
    m_journal.append(QStringLiteral("stop"));
    m_locator = {};
    m_positionMs = 0;
    m_durationMs = 0;
    m_buffering = false;
    m_playWhenReady = false;
    setState(EngineState::Idle);
}

void FakeAudioEngine::seek(qint64 positionMs)
{
    m_journal.append(QStringLiteral("seek %1").arg(positionMs));
    const qint64 target = std::max<qint64>(0, positionMs);
    switch (m_state) {
    case EngineState::Loading:
        m_positionMs = target;
        break;
    case EngineState::Paused:
    case EngineState::Playing:
        m_positionMs = m_durationMs > 0 ? std::min(target, m_durationMs) : target;
        Q_EMIT positionChanged(m_positionMs);
        break;
    case EngineState::Idle:
    case EngineState::Ended:
    case EngineState::Failed:
        break;
    }
}

void FakeAudioEngine::setRate(double rate)
{
    m_rate = std::clamp(rate, m_capabilities.minRate, m_capabilities.maxRate);
    m_journal.append(QStringLiteral("rate %1").arg(m_rate, 0, 'f', 2));
}

void FakeAudioEngine::setVolume(double volume)
{
    m_volume = std::clamp(volume, 0.0, 1.0);
    m_journal.append(QStringLiteral("volume %1").arg(m_volume, 0, 'f', 2));
}

void FakeAudioEngine::setState(EngineState state)
{
    if (m_state == state)
        return;
    m_state = state;
    Q_EMIT stateChanged(state);
}

} // namespace dogear::playback::testing
