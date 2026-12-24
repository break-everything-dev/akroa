// SPDX-License-Identifier: MIT
#include <akroa/playback/PlayerController.h>

#include "Logging.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace akroa::playback {

namespace {

constexpr int HeartbeatIntervalMs = 1'000;
/// Engine positions this close to a seek target confirm the seek.
constexpr qint64 SeekToleranceMs = 1'000;
/// A tick that moves further than this was not listened to (an unannounced jump).
constexpr qint64 MaxHeardPerTickMs = 5'000;
/// "Heard since the last jump" for a book just opened: as far as we know its
/// stored position was reached by listening, so playing on to the end counts.
constexpr qint64 HeardBeforeOpening = std::numeric_limits<qint64>::max() / 4;
/// Speeds are kept to three decimals so that 0.05 steps compare equal.
constexpr double SpeedResolution = 1000.0;

Bookmark sleepMark(BookId bookId, qint64 positionMs, const QString &note, const QDateTime &now)
{
    Bookmark mark;
    mark.bookId = bookId;
    mark.positionMs = positionMs;
    mark.note = note;
    mark.kind = BookmarkKind::SleepTimer;
    mark.createdAt = now;
    return mark;
}

} // namespace

PlayerController::PlayerController(AudioEngine &engine, ProgressTracker &tracker,
                                   const Clock &clock, QObject *parent)
    : QObject(parent)
    , m_engine(engine)
    , m_tracker(tracker)
    , m_clock(clock)
{
    m_tracker.setConfig(m_config);
    m_heartbeat.setInterval(HeartbeatIntervalMs);
    connect(&m_heartbeat, &QTimer::timeout, this, &PlayerController::heartbeat);
    connect(&m_engine, &AudioEngine::positionChanged, this, &PlayerController::onEnginePosition);
    connect(&m_engine, &AudioEngine::durationChanged, this, &PlayerController::onEngineDuration);
    connect(&m_engine, &AudioEngine::stateChanged, this, [this](EngineState) { publishState(); });
    connect(&m_engine, &AudioEngine::bufferingChanged, this, [this](bool) { publishState(); });
    connect(&m_engine, &AudioEngine::endOfStream, this, &PlayerController::onEndOfStream);
    connect(&m_engine, &AudioEngine::errorOccurred, this, &PlayerController::onEngineError);
}

PlayerController::~PlayerController()
{
    unload();
}

void PlayerController::setConfig(const PlaybackConfig &config)
{
    m_config = config;
    m_tracker.setConfig(config);
    if (!m_hasBook)
        return;
    const double speed = bookSpeed(m_tracker.progress());
    if (speed != m_speed) {
        m_speed = speed;
        m_engine.setRate(speed);
        Q_EMIT speedChanged(speed);
        publishSnapshot();
    }
}

// --- loading ------------------------------------------------------------------

Result<void> PlayerController::load(const Book &book, const QList<Track> &tracks,
                                    const QList<Chapter> &chapters)
{
    if (!book.id.isValid())
        return makeError(ErrorCode::InvalidArgument, QStringLiteral("the book has no id"));
    if (tracks.isEmpty())
        return makeError(ErrorCode::InvalidArgument, tr("This book has no audio files."));

    unload();
    Result<std::optional<Progress>> stored = m_tracker.begin(book.id);
    if (!stored) {
        qCWarning(lcPlayback) << "cannot read the progress of book" << book.id << stored.error();
        return stored.error();
    }

    m_book = book;
    m_tracks = tracks;
    m_timeline = BookTimeline(tracks);
    m_fingerprints.clear();
    for (const Track &track : tracks)
        m_fingerprints.append(track.fingerprint);
    m_chaptersFromTracks = chapters.isEmpty();
    m_chapters = m_chaptersFromTracks ? BookTimeline::chaptersFromTracks(tracks) : chapters;
    m_hasBook = true;
    resetSession();

    const QDateTime now = m_clock.nowUtc();
    const Progress progress = stored.value().value_or(Progress{});
    // Track + offset first: in a track whose duration is still unknown the
    // global position cannot hold the offset, the track position can.
    const TrackPosition resumeAt = stored.value().has_value()
        ? m_timeline.resolvePosition(progress, m_fingerprints)
        : TrackPosition{};
    const qint64 resolved = m_timeline.toGlobalMs(resumeAt);
    qint64 start = resolved;
    m_pausedAt = progress.lastPlayedAt;
    m_heardSinceJumpMs = HeardBeforeOpening;
    if (progress.status == ReadingStatus::Finished && m_config.finishedBookReopensAtStart) {
        // A re-listen (LR-RES-12); the old position stays one undo away.
        if (start > 0)
            offerUndo(start, now);
        m_tracker.armRelisten();
        start = 0;
        m_pausedAt = {};
    }
    m_positionMs = start;
    m_tracker.rebase(sampleAt(start));
    m_speed = bookSpeed(progress);
    m_engine.setRate(m_speed);
    applyVolume();
    m_chapterIndex = BookTimeline::chapterIndexAt(m_chapters, start);
    m_heartbeat.start();

    const bool keepOffset = start == resolved && resumeAt.offsetMs > 0
        && m_timeline.trackDurationMs(resumeAt.trackIndex) <= 0;
    const TrackPosition target = keepOffset ? resumeAt : m_timeline.toTrackPosition(start);
    qCInfo(lcPlayback) << "opened book" << book.id << "at" << start << "ms in track"
                       << target.trackIndex;
    Q_EMIT bookChanged();
    Q_EMIT durationChanged(durationMs());
    Q_EMIT speedChanged(m_speed);
    Q_EMIT positionChanged(m_positionMs);
    Q_EMIT chapterChanged(m_chapterIndex);
    Q_EMIT nowPlayingChanged(nowPlaying());
    Q_EMIT undoChanged();
    Q_EMIT sleepTimerChanged();
    loadTrack(target.trackIndex, target.offsetMs, false);
    publishState();
    publishSnapshot();
    return ok();
}

void PlayerController::unload()
{
    if (!m_hasBook)
        return;
    pauseInternal(); // may finish the book (LR-RES-9: switched away near the end)
    m_engine.stop();
    m_tracker.end();
    m_heartbeat.stop();
    m_hasBook = false;
    resetSession();
    m_book = {};
    m_tracks.clear();
    m_chapters.clear();
    m_timeline = {};
    m_fingerprints.clear();
    applyVolume();
    Q_EMIT bookChanged();
    Q_EMIT undoChanged();
    Q_EMIT sleepTimerChanged();
    publishState();
}

void PlayerController::resetSession()
{
    m_trackIndex = -1;
    m_positionMs = 0;
    m_chapterIndex = -1;
    m_wantPlay = false;
    m_error.reset();
    m_failedTrack = -1;
    m_failedWhilePlaying = false;
    m_seekGuard.reset();
    m_unopened.reset();
    m_fadeFactor = 1.0;
    m_duckFactor = 1.0;
    m_heardSinceJumpMs = 0;
    m_heardSinceOpenMs = 0;
    m_pausedAt = {};
    m_seekedWhilePaused = false;
    m_lastResumeStartMs.reset();
    m_pendingMinRewindMs = 0;
    m_undo.reset();
    m_lastManualJumpAt = {};
    m_burstOriginMs.reset();
    m_history.clear();
    m_sleepMode = SleepMode::Off;
    m_sleepDurationMs = 0;
    m_sleepRemainingMs = 0;
    m_sleepChapterEndMs = 0;
    m_sleepSetAtPositionMs = 0;
    m_sleepCheckAt = {};
    m_fadeStartPositionMs.reset();
    m_lastSleep.reset();
    m_sleepRewindPending = false;
    m_resumeAfterInterruption = false;
    m_interruptedAt = {};
    m_ducked = false;
}

// --- state -----------------------------------------------------------------------

qint64 PlayerController::remainingMs() const
{
    return std::max<qint64>(0, durationMs() - m_positionMs);
}

qint64 PlayerController::remainingWallMs() const
{
    return std::llround(static_cast<double>(remainingMs()) / std::max(m_speed, 0.01));
}

Chapter PlayerController::currentChapter() const
{
    return m_chapters.value(m_chapterIndex);
}

qint64 PlayerController::chapterPositionMs() const
{
    return std::max<qint64>(0, m_positionMs - currentChapter().startMs);
}

qint64 PlayerController::chapterDurationMs() const
{
    return currentChapter().durationMs();
}

bool PlayerController::isBuffering() const
{
    return m_wantPlay && m_engine.isBuffering();
}

bool PlayerController::isLoading() const
{
    return m_hasBook && m_engine.state() == EngineState::Loading;
}

bool PlayerController::canSkipFailedTrack() const
{
    return m_error.has_value() && m_failedTrack >= 0 && m_failedTrack + 1 < m_tracks.size();
}

double PlayerController::minSpeed() const
{
    return std::max(m_config.minSpeed, m_engine.capabilities().minRate);
}

double PlayerController::maxSpeed() const
{
    return std::max(minSpeed(), std::min(m_config.maxSpeed, m_engine.capabilities().maxRate));
}

qint64 PlayerController::sleepRemainingMs() const
{
    switch (m_sleepMode) {
    case SleepMode::Off:
        return 0;
    case SleepMode::Duration:
        return std::max<qint64>(0, m_sleepRemainingMs);
    case SleepMode::EndOfChapter:
        return std::llround(
            static_cast<double>(std::max<qint64>(0, m_sleepChapterEndMs - m_positionMs))
            / std::max(m_speed, 0.01));
    }
    return 0;
}

bool PlayerController::canSleepAtEndOfChapter() const
{
    return m_hasBook && (!m_chaptersFromTracks || m_tracks.size() > 1);
}

NowPlaying PlayerController::nowPlaying() const
{
    NowPlaying now;
    if (!m_hasBook)
        return now;
    now.title = m_book.title;
    now.subtitle = currentChapter().title;
    now.author = m_book.authorNames().join(QStringLiteral(", "));
    now.narrator = m_book.narratorNames().join(QStringLiteral(", "));
    now.durationMs = durationMs();
    now.chapterIndex = m_chapterIndex;
    now.chapterCount = chapterCount();
    now.streaming = m_book.sourceKind == BookSourceKind::Stream;
    return now;
}

PlaybackSnapshot PlayerController::snapshot() const
{
    PlaybackSnapshot snapshot;
    snapshot.playing = m_wantPlay;
    snapshot.buffering = isBuffering();
    snapshot.positionMs = m_positionMs;
    snapshot.speed = m_speed;
    snapshot.canGoNext = m_hasBook && m_chapterIndex + 1 < m_chapters.size();
    snapshot.canGoPrevious = m_hasBook;
    return snapshot;
}

Result<void> PlayerController::flush()
{
    if (m_hasBook && m_wantPlay) {
        // Hand the tracker the controller's position; listening goes on.
        m_tracker.playbackStopped(sample());
        m_tracker.playbackStarted(sample(), m_speed);
    }
    return m_tracker.flush();
}

// --- transport ----------------------------------------------------------------------

void PlayerController::play()
{
    if (!m_hasBook || m_wantPlay)
        return;
    const QDateTime now = m_clock.nowUtc();
    m_resumeAfterInterruption = false;
    m_error.reset();
    m_failedTrack = -1;

    const qint64 from = m_positionMs;
    const ResumePlan plan = planResume(now);
    m_wantPlay = true;
    m_pausedAt = {};
    m_seekedWhilePaused = false;
    m_sleepCheckAt = now;
    if (plan.targetMs != from) {
        m_positionMs = plan.targetMs;
        m_tracker.jumped(sample(), false);
    }
    m_lastResumeStartMs = m_positionMs;
    if (plan.restartSleep) {
        if (plan.restartSleep->mode == SleepMode::EndOfChapter)
            sleepAtEndOfChapter();
        else
            startSleepTimer(plan.restartSleep->durationMs);
    }
    // The tracker hears about it first: a synchronous engine error then
    // closes the stretch it opened.
    m_tracker.playbackStarted(sample(), m_speed);
    positionEngine(m_timeline.toTrackPosition(m_positionMs), plan.targetMs != from);
    if (plan.targetMs != from) {
        updateChapter();
        Q_EMIT positionChanged(m_positionMs);
    }
    publishState();
    publishSnapshot();
}

void PlayerController::pause()
{
    m_resumeAfterInterruption = false;
    pauseInternal();
}

void PlayerController::toggle()
{
    if (m_wantPlay)
        pause();
    else
        play();
}

void PlayerController::stop()
{
    if (!m_hasBook)
        return;
    m_resumeAfterInterruption = false;
    pauseInternal();
    m_engine.stop();
    publishState();
}

void PlayerController::pauseInternal()
{
    if (!m_hasBook || !m_wantPlay)
        return;
    m_wantPlay = false;
    m_engine.pause();
    m_pausedAt = m_clock.nowUtc();
    m_seekedWhilePaused = false;
    m_tracker.playbackStopped(sample());
    finishIfCloseToTheEnd();
    publishState();
    publishSnapshot();
}

PlayerController::ResumePlan PlayerController::planResume(const QDateTime &now)
{
    const qint64 total = durationMs();
    if (total > 0 && m_positionMs >= total) {
        // Play at the very end starts a re-listen that can be undone (LR-RES-12).
        offerUndo(m_positionMs, now);
        m_tracker.armRelisten();
        m_lastSleep.reset();
        m_lastResumeStartMs.reset();
        return {0, std::nullopt};
    }

    if (m_lastSleep) {
        const FiredSleep fired = *m_lastSleep;
        m_lastSleep.reset();
        const bool withinWindow = fired.firedAt.msecsTo(now) <= m_config.sleepRestartWindowMs;
        if (!m_seekedWhilePaused && withinWindow) {
            // Fell asleep during the fade: back to where it began, same timer
            // again (LR-SLP-4).
            m_sleepRewindPending = false;
            return {fired.resumeAtMs, fired};
        }
    }

    if (m_seekedWhilePaused || !m_pausedAt.isValid()) {
        m_pendingMinRewindMs = 0;
        m_sleepRewindPending = false;
        return {m_positionMs, std::nullopt};
    }

    qint64 rewind =
        std::max(m_config.rewindForPauseMs(m_pausedAt.msecsTo(now)), m_pendingMinRewindMs);
    m_pendingMinRewindMs = 0;
    if (m_sleepRewindPending) {
        rewind += std::max<qint64>(0, m_config.sleepResumeRewindMs);
        m_sleepRewindPending = false;
    }
    qint64 target = std::max<qint64>(0, m_positionMs - rewind);
    if (m_config.rewindStaysInChapter)
        target = std::max(target, std::min(m_positionMs, currentChapter().startMs));
    // Repeated short listens must not walk backwards past the last resume (LR-RES-6).
    if (m_lastResumeStartMs && *m_lastResumeStartMs <= m_positionMs)
        target = std::max(target, *m_lastResumeStartMs);
    return {target, std::nullopt};
}

// --- jumps -------------------------------------------------------------------------

void PlayerController::seek(qint64 positionMs)
{
    // A deliberate seek lands exactly where the listener asked, even at the
    // very end. It cannot finish the book by itself: finishing needs ten
    // seconds heard after a jump. Only skips are kept off the end (below).
    if (m_hasBook)
        manualJump(std::clamp<qint64>(positionMs, 0, durationMs()));
}

void PlayerController::skipForward()
{
    skipBy(m_config.skipForwardMs);
}

void PlayerController::skipBack()
{
    skipBy(-m_config.skipBackMs);
}

void PlayerController::skipBy(qint64 deltaMs)
{
    if (m_hasBook)
        manualJump(clampSeekTarget(m_positionMs + deltaMs));
}

void PlayerController::nextChapter()
{
    if (m_hasBook && m_chapterIndex >= 0 && m_chapterIndex + 1 < m_chapters.size())
        manualJump(m_chapters.at(m_chapterIndex + 1).startMs);
}

void PlayerController::previousChapter()
{
    if (!m_hasBook || m_chapterIndex < 0 || m_chapterIndex >= m_chapters.size())
        return;
    const Chapter &chapter = m_chapters.at(m_chapterIndex);
    const bool restartCurrent = m_chapterIndex == 0
        || m_positionMs - chapter.startMs > m_config.previousChapterRestartThresholdMs;
    manualJump(restartCurrent ? chapter.startMs : m_chapters.at(m_chapterIndex - 1).startMs);
}

void PlayerController::goToChapter(int index)
{
    if (m_hasBook && index >= 0 && index < m_chapters.size())
        manualJump(m_chapters.at(index).startMs);
}

void PlayerController::undoSeek()
{
    if (!m_hasBook || !m_undo)
        return;
    const qint64 target = m_undo->targetMs;
    m_undo.reset();
    m_lastManualJumpAt = {};
    m_burstOriginMs.reset();
    m_heardSinceJumpMs = 0;
    m_lastResumeStartMs.reset();
    if (!m_wantPlay)
        m_seekedWhilePaused = true; // back to exactly there, no auto-rewind (LR-RES-7)
    Q_EMIT undoChanged();
    relocate(target, true, false);
}

void PlayerController::restart()
{
    if (!m_hasBook)
        return;
    const QDateTime now = m_clock.nowUtc();
    if (m_positionMs > 0)
        offerUndo(m_positionMs, now);
    m_heardSinceJumpMs = 0;
    m_lastResumeStartMs.reset();
    m_lastSleep.reset();
    if (!m_wantPlay)
        m_seekedWhilePaused = true;
    m_positionMs = 0;
    m_tracker.restarted(sample());
    m_error.reset();
    positionEngine(m_timeline.toTrackPosition(0), true);
    updateChapter();
    Q_EMIT positionChanged(m_positionMs);
    publishState();
    publishSnapshot();
}

void PlayerController::skipFailedTrack()
{
    if (!canSkipFailedTrack())
        return;
    const int next = m_failedTrack + 1;
    const bool resume = m_failedWhilePlaying;
    m_error.reset();
    m_failedTrack = -1;
    manualJump(m_timeline.trackStartMs(next));
    if (resume)
        play();
}

void PlayerController::manualJump(qint64 targetMs)
{
    const qint64 target = std::clamp<qint64>(targetMs, 0, durationMs());
    if (target == m_positionMs && !m_error)
        return;
    const bool burst = noteManualJump(m_positionMs, target, m_clock.nowUtc());
    m_heardSinceJumpMs = 0;
    m_lastResumeStartMs.reset();
    m_lastSleep.reset();
    if (!m_wantPlay)
        m_seekedWhilePaused = true;
    relocate(target, true, burst);
}

void PlayerController::relocate(qint64 targetMs, bool recordEvent, bool continuesBurst)
{
    m_positionMs = std::clamp<qint64>(targetMs, 0, durationMs());
    m_error.reset();
    m_failedTrack = -1;
    m_tracker.jumped(sample(), recordEvent, continuesBurst);
    positionEngine(m_timeline.toTrackPosition(m_positionMs), true);
    updateChapter();
    Q_EMIT positionChanged(m_positionMs);
    publishState();
    publishSnapshot();
}

bool PlayerController::noteManualJump(qint64 fromMs, qint64 toMs, const QDateTime &now)
{
    // Presses close together are one jump: one undo target, one history entry.
    const bool burst = m_burstOriginMs.has_value() && m_lastManualJumpAt.isValid()
        && m_lastManualJumpAt.msecsTo(now) <= m_config.undoBurstWindowMs;
    if (!burst)
        m_burstOriginMs = fromMs;
    m_lastManualJumpAt = now;
    if (std::abs(toMs - *m_burstOriginMs) >= m_config.undoMinJumpMs)
        offerUndo(*m_burstOriginMs, now);
    return burst;
}

void PlayerController::offerUndo(qint64 originMs, const QDateTime &now)
{
    m_undo = UndoOffer{originMs, now, 0};
    if (m_history.isEmpty() || m_history.constFirst().positionMs != originMs) {
        m_history.prepend(SeekHistoryEntry{originMs, now});
        while (m_history.size() > std::max(1, m_config.seekHistorySize))
            m_history.removeLast();
    }
    Q_EMIT undoChanged();
}

qint64 PlayerController::clampSeekTarget(qint64 targetMs) const
{
    // A skip never lands in the last few seconds: repeated taps on "forward"
    // must not run a book off its end before the listener can undo it.
    const qint64 total = durationMs();
    const qint64 upper = total - m_config.seekEndGuardForMs(total);
    qint64 target = targetMs;
    if (target > upper)
        target = std::max(upper, std::min(target, m_positionMs));
    return std::clamp<qint64>(target, 0, total);
}

// --- engine -------------------------------------------------------------------------

void PlayerController::loadTrack(int index, qint64 offsetMs, bool play)
{
    m_trackIndex = index;
    m_seekGuard.reset();
    m_unopened.reset();
    const MediaLocator locator = locatorFor(m_book, m_tracks.at(index));
    if (!play && locator.isRemote()) {
        // A stream is requested only when the listener plays it: opening the
        // app, choosing a book or moving around while paused stays offline.
        m_engine.stop();
        m_unopened = TrackPosition{index, offsetMs};
        return;
    }
    m_engine.load(locator, LoadOptions{offsetMs, play});
    if (m_trackIndex == index && index + 1 < m_tracks.size())
        m_engine.prepareNext(locatorFor(m_book, m_tracks.at(index + 1)));
}

void PlayerController::positionEngine(const TrackPosition &requested, bool seekNeeded)
{
    const EngineState state = m_engine.state();
    // The offset in a track of unknown length survives only in m_unopened.
    const TrackPosition target = !seekNeeded && m_unopened ? *m_unopened : requested;
    const bool reload = target.trackIndex != m_trackIndex || state == EngineState::Idle
        || state == EngineState::Ended || state == EngineState::Failed;
    if (reload) {
        loadTrack(target.trackIndex, target.offsetMs, m_wantPlay);
        return;
    }
    if (seekNeeded) {
        m_seekGuard = SeekGuard{target.offsetMs, m_clock.nowUtc()};
        m_engine.seek(target.offsetMs);
    }
    if (m_wantPlay && state != EngineState::Playing)
        m_engine.play();
    else if (!m_wantPlay && state == EngineState::Playing)
        m_engine.pause();
}

void PlayerController::onEnginePosition(qint64 trackPositionMs)
{
    if (!m_hasBook || m_trackIndex < 0)
        return;
    const QDateTime now = m_clock.nowUtc();
    if (m_seekGuard) {
        const qint64 since = std::max<qint64>(0, m_seekGuard->at.msecsTo(now));
        const qint64 lowest = m_seekGuard->offsetMs - SeekToleranceMs;
        const qint64 highest = m_seekGuard->offsetMs + SeekToleranceMs
            + static_cast<qint64>(static_cast<double>(since) * m_speed);
        const bool contradicts = trackPositionMs < lowest || trackPositionMs > highest;
        if (contradicts && since <= m_config.seekSettleMs)
            return; // a late tick from before the seek
        m_seekGuard.reset();
    }

    const qint64 global = m_timeline.toGlobalMs(m_trackIndex, trackPositionMs);
    if (m_wantPlay) {
        if (global <= m_positionMs) {
            onTime(now); // never backwards while playing
            return;
        }
        noteHeard(global - m_positionMs);
        m_positionMs = global;
        m_tracker.playbackAdvanced(sample());
    } else {
        if (global == m_positionMs)
            return;
        m_positionMs = global;
        m_tracker.jumped(sample(), false);
    }
    onTime(now);
    if (!m_hasBook)
        return;
    if (sleepChapterEndReached()) {
        fireSleepAtChapterEnd();
        return;
    }
    updateChapter();
    Q_EMIT positionChanged(m_positionMs);
}

void PlayerController::onEngineDuration(qint64 durationMs)
{
    if (m_hasBook && m_trackIndex >= 0 && durationMs > 0)
        learnTrackDuration(m_trackIndex, durationMs);
}

void PlayerController::onEndOfStream()
{
    if (!m_hasBook || m_trackIndex < 0)
        return;
    const qint64 real = m_engine.durationMs() > 0 ? m_engine.durationMs() : m_engine.positionMs();
    if (real > 0)
        learnTrackDuration(m_trackIndex, real);

    const qint64 endMs =
        m_timeline.trackStartMs(m_trackIndex) + m_timeline.trackDurationMs(m_trackIndex);
    if (endMs > m_positionMs) {
        if (m_wantPlay)
            noteHeard(endMs - m_positionMs);
        m_positionMs = endMs;
    }
    const int next = m_trackIndex + 1;
    if (next >= m_tracks.size()) {
        endOfBook();
        return;
    }

    if (sleepChapterEndReached())
        fireSleepTimer(); // pauses: the next track is opened but not started
    const PositionSample boundary{m_positionMs, next, 0, m_tracks.at(next).fingerprint};
    m_tracker.trackChanged(boundary);
    loadTrack(next, 0, m_wantPlay);
    updateChapter();
    Q_EMIT positionChanged(m_positionMs);
    publishSnapshot();
}

void PlayerController::onEngineError(const Error &error)
{
    if (!m_hasBook)
        return;
    // Stop right here. The position stays where the failing track starts or
    // where it was playing; it is never reset (LR-RES-3).
    m_error = error;
    m_failedTrack = m_trackIndex;
    m_failedWhilePlaying = m_wantPlay;
    m_seekGuard.reset();
    if (m_wantPlay) {
        m_wantPlay = false;
        m_pausedAt = m_clock.nowUtc();
        m_tracker.playbackStopped(sample());
    }
    qCWarning(lcPlayback) << "track" << m_trackIndex << "of book" << m_book.id
                          << "failed:" << error;
    Q_EMIT errorOccurred(error);
    publishState();
    publishSnapshot();
}

void PlayerController::learnTrackDuration(int index, qint64 durationMs)
{
    if (index < 0 || index >= m_tracks.size() || m_timeline.trackDurationMs(index) == durationMs)
        return;
    // Tag readers and decoders disagree by a few frames; the decoder wins.
    // Only later tracks move, so the current position keeps its value.
    const qint64 before = this->durationMs();
    m_timeline.setTrackDuration(index, durationMs);
    m_tracks[index].durationMs = durationMs;
    if (m_chaptersFromTracks) {
        m_chapters = BookTimeline::chaptersFromTracks(m_tracks);
        if (m_sleepMode == SleepMode::EndOfChapter)
            m_sleepChapterEndMs = currentChapter().endMs;
    }
    Q_EMIT trackDurationLearned(m_tracks.at(index).id, index, durationMs);
    if (this->durationMs() != before) {
        Q_EMIT durationChanged(this->durationMs());
        Q_EMIT nowPlayingChanged(nowPlaying());
    }
}

void PlayerController::noteHeard(qint64 deltaMs)
{
    if (deltaMs <= 0 || deltaMs > MaxHeardPerTickMs)
        return;
    m_heardSinceJumpMs += deltaMs;
    m_heardSinceOpenMs += deltaMs;
    if (m_undo)
        m_undo->heardMs += deltaMs;
}

// --- finishing ------------------------------------------------------------------------

void PlayerController::finishIfCloseToTheEnd()
{
    const qint64 total = durationMs();
    if (total <= 0)
        return;
    // End credits: stopping just before the end counts, if it was reached by
    // listening rather than by a jump or by reopening the book (LR-RES-9).
    const qint64 needed = m_config.finishedMinPlayedSinceJumpMs;
    const bool listened = m_heardSinceJumpMs >= needed && m_heardSinceOpenMs >= needed;
    if (listened && total - m_positionMs <= m_config.finishedThresholdForMs(total))
        finishBook();
}

void PlayerController::finishBook()
{
    if (m_tracker.markFinished(true)) {
        qCInfo(lcPlayback) << "finished book" << m_book.id;
        Q_EMIT bookFinished(m_book.id);
    }
}

void PlayerController::endOfBook()
{
    const bool wasPlaying = m_wantPlay;
    m_positionMs = std::max(m_positionMs, durationMs());
    m_wantPlay = false;
    m_pausedAt = m_clock.nowUtc();
    m_resumeAfterInterruption = false;
    clearSleepTimer(); // LR-RES-17
    m_tracker.playbackStopped(sample());
    m_engine.stop();
    if (wasPlaying && m_heardSinceJumpMs >= m_config.finishedMinPlayedSinceJumpMs)
        finishBook();
    else
        qCInfo(lcPlayback) << "reached the end right after a jump; not counted as finished";
    updateChapter();
    Q_EMIT positionChanged(m_positionMs);
    publishState();
    publishSnapshot();
}

// --- speed and volume ----------------------------------------------------------------

void PlayerController::setSpeed(double speed)
{
    const double clamped = clampSpeed(speed);
    if (clamped == m_speed)
        return;
    m_speed = clamped;
    m_engine.setRate(clamped);
    if (m_hasBook)
        m_tracker.speedChanged(clamped, m_config.perBookSpeed);
    Q_EMIT speedChanged(clamped);
    publishSnapshot();
}

double PlayerController::clampSpeed(double speed) const
{
    double wanted = std::isfinite(speed) ? speed : m_config.defaultSpeed;
    if (m_config.speedStep > 0.0)
        wanted = std::round(wanted / m_config.speedStep) * m_config.speedStep;
    wanted = std::round(wanted * SpeedResolution) / SpeedResolution;
    return std::clamp(wanted, minSpeed(), maxSpeed());
}

double PlayerController::bookSpeed(const Progress &progress) const
{
    const bool own = m_config.perBookSpeed && progress.speed > 0.0;
    return clampSpeed(own ? progress.speed : m_config.defaultSpeed);
}

void PlayerController::setVolume(double volume)
{
    const double clamped = std::isfinite(volume) ? std::clamp(volume, 0.0, 1.0) : m_volume;
    if (clamped == m_volume)
        return;
    m_volume = clamped;
    applyVolume();
    Q_EMIT volumeChanged(clamped);
}

void PlayerController::applyVolume()
{
    m_engine.setVolume(m_volume * m_fadeFactor * m_duckFactor);
}

// --- sleep timer -------------------------------------------------------------------------

void PlayerController::startSleepTimer(qint64 durationMs)
{
    if (!m_hasBook || durationMs <= 0)
        return;
    m_sleepMode = SleepMode::Duration;
    m_sleepDurationMs = durationMs;
    m_sleepRemainingMs = durationMs;
    m_sleepCheckAt = m_clock.nowUtc();
    m_sleepSetAtPositionMs = m_positionMs;
    m_lastSleep.reset();
    resetFade();
    Q_EMIT sleepTimerChanged();
}

void PlayerController::sleepAtEndOfChapter()
{
    if (!canSleepAtEndOfChapter())
        return;
    m_sleepMode = SleepMode::EndOfChapter;
    m_sleepChapterEndMs = currentChapter().endMs;
    m_sleepDurationMs = 0;
    m_sleepSetAtPositionMs = m_positionMs;
    m_lastSleep.reset();
    resetFade();
    Q_EMIT sleepTimerChanged();
}

void PlayerController::extendSleepTimer(qint64 extraMs)
{
    if (m_sleepMode == SleepMode::Off || extraMs <= 0)
        return;
    const qint64 remaining = sleepRemainingMs() + extraMs;
    m_sleepMode = SleepMode::Duration;
    m_sleepRemainingMs = remaining;
    m_sleepDurationMs = remaining;
    m_sleepCheckAt = m_clock.nowUtc();
    m_sleepSetAtPositionMs = m_positionMs;
    resetFade();
    Q_EMIT sleepTimerChanged();
}

void PlayerController::cancelSleepTimer()
{
    clearSleepTimer();
}

void PlayerController::clearSleepTimer()
{
    const bool wasActive = m_sleepMode != SleepMode::Off || m_lastSleep.has_value();
    m_sleepMode = SleepMode::Off;
    m_sleepRemainingMs = 0;
    m_lastSleep.reset();
    resetFade();
    if (wasActive)
        Q_EMIT sleepTimerChanged();
}

void PlayerController::tickSleepTimer(const QDateTime &now)
{
    if (m_sleepMode == SleepMode::Off)
        return;
    // The countdown is playing time (wall clock, independent of speed); it
    // holds while paused or buffering (LR-SLP-1).
    const bool running =
        m_wantPlay && m_engine.state() == EngineState::Playing && !m_engine.isBuffering();
    const qint64 before = sleepRemainingMs();
    if (m_sleepMode == SleepMode::Duration) {
        if (running && m_sleepCheckAt.isValid())
            m_sleepRemainingMs -= std::max<qint64>(0, m_sleepCheckAt.msecsTo(now));
        m_sleepCheckAt = now;
    }
    const qint64 remaining = sleepRemainingMs();
    if (running)
        updateFade(remaining);
    if (m_sleepMode == SleepMode::Duration && m_sleepRemainingMs <= 0 && running) {
        fireSleepTimer();
        return;
    }
    if (before / 1000 != remaining / 1000)
        Q_EMIT sleepTimerChanged();
}

void PlayerController::updateFade(qint64 remainingWallMs)
{
    const qint64 fadeMs = m_config.sleepFadeMs;
    if (fadeMs <= 0)
        return;
    if (remainingWallMs <= fadeMs && !m_fadeStartPositionMs)
        m_fadeStartPositionMs = m_positionMs;
    const double factor = remainingWallMs >= fadeMs
        ? 1.0
        : std::clamp(static_cast<double>(remainingWallMs) / static_cast<double>(fadeMs), 0.0, 1.0);
    if (factor != m_fadeFactor) {
        m_fadeFactor = factor;
        applyVolume();
    }
}

void PlayerController::resetFade()
{
    m_fadeStartPositionMs.reset();
    if (m_fadeFactor != 1.0) {
        m_fadeFactor = 1.0;
        applyVolume();
    }
}

bool PlayerController::sleepChapterEndReached() const
{
    return m_sleepMode == SleepMode::EndOfChapter && m_wantPlay
        && m_positionMs >= m_sleepChapterEndMs && m_sleepChapterEndMs < durationMs();
}

void PlayerController::fireSleepTimer()
{
    const QDateTime now = m_clock.nowUtc();
    const qint64 stoppedAt = m_positionMs;
    const qint64 setAt = m_sleepSetAtPositionMs;
    const FiredSleep fired{now, m_sleepMode, m_sleepDurationMs,
                           m_fadeStartPositionMs.value_or(stoppedAt)};
    m_sleepMode = SleepMode::Off;
    m_sleepRemainingMs = 0;
    m_fadeStartPositionMs.reset();
    pauseInternal();
    m_resumeAfterInterruption = false; // an alarm ending never undoes a sleep stop (LR-INT-14)
    // Paused now, so restoring the gain is inaudible; any later start is at 100 %.
    m_fadeFactor = 1.0;
    applyVolume();
    m_lastSleep = fired;
    m_sleepRewindPending = true;

    QList<Bookmark> marks{sleepMark(m_book.id, stoppedAt, tr("Sleep timer stopped here"), now)};
    if (setAt != stoppedAt)
        marks.append(sleepMark(m_book.id, setAt, tr("Sleep timer set here"), now));
    qCInfo(lcPlayback) << "sleep timer stopped book" << m_book.id << "at" << stoppedAt;
    Q_EMIT sleepTimerChanged();
    Q_EMIT sleepTimerFired(marks);
}

void PlayerController::fireSleepAtChapterEnd()
{
    // Leave the listener at the first moment of the next chapter (LR-SLP-6).
    const qint64 boundary = m_sleepChapterEndMs;
    m_positionMs = boundary;
    fireSleepTimer();
    m_tracker.jumped(sample(), false);
    positionEngine(m_timeline.toTrackPosition(boundary), true);
    updateChapter();
    Q_EMIT positionChanged(m_positionMs);
}

// --- interruptions -------------------------------------------------------------------------

void PlayerController::beginInterruption(bool canDuck)
{
    if (!m_hasBook)
        return;
    if (canDuck) {
        switch (m_config.duckPolicy) {
        case DuckPolicy::KeepPlaying:
            return;
        case DuckPolicy::LowerVolume:
            m_ducked = true;
            m_duckFactor = std::clamp(m_config.duckVolume, 0.0, 1.0);
            applyVolume();
            return;
        case DuckPolicy::Pause:
            break; // words spoken under a prompt are lost: pause (LR-INT-2)
        }
    }
    if (!m_wantPlay)
        return; // paused by the listener (or an earlier interruption): leave it
    pauseInternal();
    m_resumeAfterInterruption = true;
    m_interruptedAt = m_clock.nowUtc();
}

void PlayerController::endInterruption(bool shouldResume)
{
    if (m_ducked) {
        m_ducked = false;
        m_duckFactor = 1.0;
        applyVolume();
    }
    if (!m_hasBook || !m_resumeAfterInterruption)
        return;
    m_resumeAfterInterruption = false;
    const qint64 lastedMs = m_interruptedAt.msecsTo(m_clock.nowUtc());
    if (!shouldResume || !m_config.resumeAfterInterruption
        || lastedMs > m_config.maxInterruptionResumeMs) {
        return;
    }
    m_pendingMinRewindMs = m_config.minInterruptionRewindMs;
    play();
}

void PlayerController::audioBecomingNoisy()
{
    pause(); // never resumes by itself (LR-INT-4)
}

// --- housekeeping ---------------------------------------------------------------------------

void PlayerController::heartbeat()
{
    onTime(m_clock.nowUtc());
}

void PlayerController::onTime(const QDateTime &now)
{
    if (!m_hasBook)
        return;
    tickSleepTimer(now);
    const bool undoLapsed = m_undo
        && (m_undo->offeredAt.msecsTo(now) > m_config.undoOfferWallMs
            || m_undo->heardMs > m_config.undoOfferPlayedMs);
    if (undoLapsed) {
        m_undo.reset();
        Q_EMIT undoChanged();
    }
    m_tracker.retryIfDue();
}

PositionSample PlayerController::sampleAt(qint64 globalMs) const
{
    const TrackPosition position = m_timeline.toTrackPosition(globalMs);
    PositionSample sample{globalMs, position.trackIndex, position.offsetMs, {}};
    if (position.trackIndex >= 0 && position.trackIndex < m_tracks.size())
        sample.trackFingerprint = m_tracks.at(position.trackIndex).fingerprint;
    return sample;
}

void PlayerController::updateChapter()
{
    const int index = BookTimeline::chapterIndexAt(m_chapters, m_positionMs);
    if (index == m_chapterIndex)
        return;
    m_chapterIndex = index;
    Q_EMIT chapterChanged(index);
    Q_EMIT nowPlayingChanged(nowPlaying());
    publishSnapshot();
}

void PlayerController::publishState()
{
    const StateFlags flags{isPlaying(), isBuffering(), isLoading(), hasError()};
    if (flags == m_lastFlags)
        return;
    m_lastFlags = flags;
    Q_EMIT stateChanged();
    publishSnapshot();
}

void PlayerController::publishSnapshot()
{
    Q_EMIT snapshotChanged(snapshot());
}

} // namespace akroa::playback
