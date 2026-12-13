// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/playback/ProgressTracker.h>

#include "Logging.h"

#include <algorithm>

namespace dogear::playback {

namespace {

/// A tick may lag this far behind the last one (jitter) without being stale.
constexpr qint64 BackwardToleranceMs = 1'000;
/// Playback may run ahead of the clock by this factor plus this constant
/// (bursty backends, coarse clocks) and still be believed.
constexpr double AdvanceSlack = 2.0;
constexpr qint64 AdvanceToleranceMs = 2'000;
/// After this many implausible ticks in a row the engine is believed after
/// all: two seconds at four ticks a second.
constexpr int MaxRejectedTicks = 8;

void applySample(Progress &progress, const PositionSample &sample)
{
    progress.positionMs = sample.positionMs;
    progress.trackIndex = sample.trackIndex;
    progress.trackPositionMs = sample.trackPositionMs;
    progress.trackFingerprint = sample.trackFingerprint;
}

} // namespace

ProgressTracker::ProgressTracker(ProgressStore &store, const Clock &clock, QObject *parent)
    : QObject(parent)
    , m_store(store)
    , m_clock(clock)
{
}

ProgressTracker::~ProgressTracker()
{
    end();
}

void ProgressTracker::setConfig(const PlaybackConfig &config)
{
    m_config = config;
}

Result<std::optional<Progress>> ProgressTracker::begin(BookId bookId)
{
    end();

    Result<std::optional<Progress>> loaded = m_store.load(bookId);
    if (!loaded)
        return loaded;

    m_progress = loaded.value().value_or(Progress{});
    m_progress.bookId = bookId;
    m_saved = m_progress;
    m_active = true;
    m_stretch.reset();
    m_openSeek.reset();
    m_beforeFinish.reset();
    m_speed = 1.0;
    m_anchorAt = m_clock.nowUtc();
    m_rejectedTicks = 0;
    m_sessionPlayedMs = 0;
    m_sessionFirstPlayAt = {};
    m_relistenArmed = false;
    m_restartLogged = false;
    return loaded;
}

void ProgressTracker::end()
{
    if (!m_active)
        return;
    closeStretch(m_clock.nowUtc());
    closeSeek();
    const Result<void> saved = persist();
    if (!saved && m_progress != m_saved) {
        // The store is down while the listener switches books. Keep the
        // outgoing book's state and write it with the next successful save.
        m_backlog.append(m_progress);
    }
    m_active = false;
}

bool ProgressTracker::hasUnsavedChanges() const
{
    return (m_active && m_progress != m_saved) || !m_pendingEvents.isEmpty()
        || !m_backlog.isEmpty();
}

void ProgressTracker::rebase(const PositionSample &sample)
{
    if (!m_active)
        return;
    applySample(m_progress, sample);
    applySample(m_saved, sample);
    m_anchorAt = m_clock.nowUtc();
}

void ProgressTracker::armRelisten()
{
    m_relistenArmed = m_active && m_progress.status == ReadingStatus::Finished;
}

void ProgressTracker::playbackStarted(const PositionSample &sample, double speed)
{
    if (!m_active)
        return;
    const QDateTime now = m_clock.nowUtc();
    closeStretch(now);
    applySample(m_progress, sample);
    m_speed = speed;
    openStretch(now);
    if (!m_sessionFirstPlayAt.isValid())
        m_sessionFirstPlayAt = now;
    if (!m_lastAttemptAt.isValid())
        m_lastAttemptAt = now;
}

bool ProgressTracker::playbackAdvanced(const PositionSample &sample)
{
    if (!m_active || !m_stretch)
        return false;

    const QDateTime now = m_clock.nowUtc();
    const qint64 delta = sample.positionMs - m_progress.positionMs;
    const qint64 elapsedMs = std::max<qint64>(0, m_anchorAt.msecsTo(now));
    const auto allowance =
        static_cast<qint64>(static_cast<double>(elapsedMs) * m_speed * AdvanceSlack)
        + AdvanceToleranceMs;

    if (delta < -BackwardToleranceMs || delta > allowance) {
        if (++m_rejectedTicks < MaxRejectedTicks)
            return false;
        // The engine keeps insisting: believe it, as an undeclared jump, so
        // that the saved position cannot stay wrong forever.
        qCWarning(lcPlayback) << "position jumped by" << delta << "ms without a seek; resyncing";
        m_rejectedTicks = 0;
        closeStretch(now);
        applySample(m_progress, sample);
        openStretch(now);
        persistSoon();
        return true;
    }

    m_rejectedTicks = 0;
    if (delta > 0)
        applyAdvance(sample, now);
    m_anchorAt = now;

    if (m_openSeek && m_openSeek->endedAt.msecsTo(now) > m_config.undoBurstWindowMs)
        closeSeek();

    const qint64 interval =
        m_lastAttemptFailed ? m_config.saveRetryIntervalMs : m_config.saveIntervalMs;
    if (hasUnsavedChanges() && m_lastAttemptAt.msecsTo(now) >= interval)
        persistSoon();
    return true;
}

void ProgressTracker::playbackStopped(const PositionSample &sample)
{
    if (!m_active)
        return;
    const QDateTime now = m_clock.nowUtc();
    if (m_stretch) {
        // The controller's final word on where playback stopped.
        if (sample.positionMs >= m_progress.positionMs)
            applyAdvance(sample, now);
        else
            applySample(m_progress, sample);
        closeStretch(now);
    }
    closeSeek();
    persistSoon();
}

void ProgressTracker::jumped(const PositionSample &to, bool recordEvent, bool continuesPrevious)
{
    if (!m_active)
        return;
    const QDateTime now = m_clock.nowUtc();
    const qint64 fromMs = m_progress.positionMs;
    const bool wasPlaying = m_stretch.has_value();
    closeStretch(now);

    if (recordEvent) {
        if (continuesPrevious && m_openSeek) {
            m_openSeek->toMs = to.positionMs;
            m_openSeek->endedAt = now;
        } else {
            closeSeek();
            ListeningEvent event;
            event.bookId = m_progress.bookId;
            event.kind = ListeningEventKind::Seeked;
            event.fromMs = fromMs;
            event.toMs = to.positionMs;
            event.speed = m_speed;
            event.startedAt = now;
            event.endedAt = now;
            m_openSeek = event;
        }
    }

    applySample(m_progress, to);
    if (wasPlaying)
        openStretch(now);
    m_anchorAt = now;
    m_rejectedTicks = 0;
    persistSoon();
}

void ProgressTracker::trackChanged(const PositionSample &sample)
{
    if (!m_active)
        return;
    const QDateTime now = m_clock.nowUtc();
    if (m_stretch && sample.positionMs >= m_progress.positionMs)
        applyAdvance(sample, now);
    else
        applySample(m_progress, sample);
    m_anchorAt = now;
    m_rejectedTicks = 0;
    persistSoon();
}

void ProgressTracker::speedChanged(double speed, bool storeForBook)
{
    if (!m_active)
        return;
    const QDateTime now = m_clock.nowUtc();
    // A Played event has one speed: a change of speed starts a new stretch.
    const bool wasPlaying = m_stretch.has_value();
    closeStretch(now);
    m_speed = speed;
    if (wasPlaying)
        openStretch(now);
    if (storeForBook)
        m_progress.speed = speed;
    persistSoon();
}

bool ProgressTracker::markFinished(bool byListening)
{
    if (!m_active || m_progress.status == ReadingStatus::Finished)
        return false;
    const QDateTime now = m_clock.nowUtc();
    m_beforeFinish = m_progress;
    m_progress.status = ReadingStatus::Finished;
    ++m_progress.timesFinished;
    m_progress.finishedAt = now;
    if (!m_progress.startedAt.isValid())
        m_progress.startedAt = m_sessionFirstPlayAt.isValid() ? m_sessionFirstPlayAt : now;
    m_relistenArmed = false;
    queueEvent(byListening ? ListeningEventKind::Finished : ListeningEventKind::MarkedFinished,
               m_progress.positionMs, m_progress.positionMs, now);
    persistSoon();
    return true;
}

void ProgressTracker::markUnfinished()
{
    if (!m_active || m_progress.status != ReadingStatus::Finished)
        return;
    const QDateTime now = m_clock.nowUtc();
    if (m_beforeFinish) {
        m_progress.status = m_beforeFinish->status;
        m_progress.timesFinished = m_beforeFinish->timesFinished;
        m_progress.finishedAt = m_beforeFinish->finishedAt;
        m_beforeFinish.reset();
    } else {
        // An older finish: we cannot know its details, so only the status changes.
        m_progress.status = ReadingStatus::InProgress;
    }
    queueEvent(ListeningEventKind::MarkedUnfinished, m_progress.positionMs, m_progress.positionMs,
               now);
    persistSoon();
}

void ProgressTracker::restarted(const PositionSample &start)
{
    if (!m_active)
        return;
    const QDateTime now = m_clock.nowUtc();
    const qint64 fromMs = m_progress.positionMs;
    const bool wasPlaying = m_stretch.has_value();
    closeStretch(now);
    closeSeek();
    applySample(m_progress, start);
    queueEvent(ListeningEventKind::Restarted, fromMs, start.positionMs, now);
    m_restartLogged = true;
    m_relistenArmed = m_progress.status == ReadingStatus::Finished;
    if (wasPlaying)
        openStretch(now);
    m_anchorAt = now;
    m_rejectedTicks = 0;
    persistSoon();
}

Result<void> ProgressTracker::flush()
{
    if (m_active) {
        const QDateTime now = m_clock.nowUtc();
        if (m_stretch) {
            // Write what was heard so far; keep listening in a new stretch.
            closeStretch(now);
            openStretch(now);
        }
        closeSeek();
    }
    return persist();
}

void ProgressTracker::retryIfDue()
{
    if (!m_lastAttemptFailed || !hasUnsavedChanges())
        return;
    if (m_lastAttemptAt.msecsTo(m_clock.nowUtc()) >= m_config.saveRetryIntervalMs)
        persistSoon();
}

void ProgressTracker::applyAdvance(const PositionSample &sample, const QDateTime &now)
{
    const qint64 delta = std::max<qint64>(0, sample.positionMs - m_progress.positionMs);
    applySample(m_progress, sample);
    m_progress.furthestPositionMs = std::max(m_progress.furthestPositionMs, sample.positionMs);
    if (m_stretch)
        m_stretch->toMs = sample.positionMs;
    m_sessionPlayedMs += delta;
    noteListening(now);
}

void ProgressTracker::noteListening(const QDateTime &now)
{
    // A stray tap is not listening: it neither starts a book nor moves it to
    // the top of "continue listening" (LR-RES-8, LR-RES-15).
    if (m_sessionPlayedMs < m_config.countsAsPlayedAfterMs)
        return;
    m_progress.lastPlayedAt = now;
    if (!m_progress.startedAt.isValid())
        m_progress.startedAt = m_sessionFirstPlayAt.isValid() ? m_sessionFirstPlayAt : now;
    if (m_progress.status == ReadingStatus::NotStarted) {
        m_progress.status = ReadingStatus::InProgress;
    } else if (m_progress.status == ReadingStatus::Finished && m_relistenArmed) {
        m_progress.status = ReadingStatus::InProgress;
        m_relistenArmed = false;
        if (!m_restartLogged) {
            queueEvent(ListeningEventKind::Restarted, m_saved.positionMs, 0, now);
            m_restartLogged = true;
        }
    }
}

void ProgressTracker::openStretch(const QDateTime &now)
{
    m_stretch = Stretch{m_progress.positionMs, m_progress.positionMs, m_speed, now};
    m_anchorAt = now;
    m_rejectedTicks = 0;
}

void ProgressTracker::closeStretch(const QDateTime &now)
{
    if (!m_stretch)
        return;
    const Stretch stretch = *m_stretch;
    m_stretch.reset();
    if (stretch.toMs == stretch.fromMs)
        return; // nothing was heard

    ListeningEvent event;
    event.bookId = m_progress.bookId;
    event.kind = ListeningEventKind::Played;
    event.fromMs = stretch.fromMs;
    event.toMs = stretch.toMs;
    event.speed = stretch.speed;
    event.startedAt = stretch.startedAt;
    event.endedAt = now;
    m_pendingEvents.append(event);
}

void ProgressTracker::closeSeek()
{
    if (!m_openSeek)
        return;
    m_pendingEvents.append(*m_openSeek);
    m_openSeek.reset();
}

void ProgressTracker::queueEvent(ListeningEventKind kind, qint64 fromMs, qint64 toMs,
                                 const QDateTime &now)
{
    ListeningEvent event;
    event.bookId = m_progress.bookId;
    event.kind = kind;
    event.fromMs = fromMs;
    event.toMs = toMs;
    event.speed = m_speed;
    event.startedAt = now;
    event.endedAt = now;
    m_pendingEvents.append(event);
}

void ProgressTracker::persistSoon()
{
    // Failures are reported through saveFailed() and retried.
    const Result<void> ignored = persist();
    Q_UNUSED(ignored)
}

Result<void> ProgressTracker::persist()
{
    if (m_persisting) {
        // Called from a slot connected to one of our signals: let the
        // running save pick the new state up instead of recursing.
        m_persistAgain = true;
        return ok();
    }
    m_persisting = true;
    Result<void> outcome = ok();
    do {
        m_persistAgain = false;
        outcome = writeOnce();
    } while (m_persistAgain && outcome.ok());
    m_persisting = false;
    return outcome;
}

Result<void> ProgressTracker::writeOnce()
{
    m_lastAttemptAt = m_clock.nowUtc();

    auto failed = [this](const Error &error) {
        m_lastAttemptFailed = true;
        qCWarning(lcPlayback) << "saving progress failed; will retry:" << error;
        Q_EMIT saveFailed(error);
        return Result<void>(error);
    };

    while (!m_backlog.isEmpty()) {
        const Result<void> saved = m_store.save(m_backlog.constFirst());
        if (!saved)
            return failed(saved.error());
        m_backlog.removeFirst();
    }

    bool savedCurrent = false;
    if (m_active && m_progress != m_saved) {
        const Progress snapshot = m_progress;
        const Result<void> saved = m_store.save(snapshot);
        if (!saved)
            return failed(saved.error());
        m_saved = snapshot;
        savedCurrent = true;
    }

    while (!m_pendingEvents.isEmpty()) {
        const Result<void> appended = m_store.appendEvent(m_pendingEvents.constFirst());
        if (!appended)
            return failed(appended.error());
        m_pendingEvents.removeFirst();
    }

    m_lastAttemptFailed = false;
    if (savedCurrent)
        Q_EMIT progressSaved(m_saved);
    return ok();
}

} // namespace dogear::playback
