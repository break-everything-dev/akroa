// SPDX-License-Identifier: MIT
#pragma once

#include <akroa/core/Book.h>
#include <akroa/core/BookTimeline.h>
#include <akroa/core/Progress.h>
#include <akroa/core/Result.h>
#include <akroa/core/ports/Clock.h>
#include <akroa/core/ports/MediaSession.h>
#include <akroa/playback/AudioEngine.h>
#include <akroa/playback/PlaybackConfig.h>
#include <akroa/playback/ProgressTracker.h>

#include <QDateTime>
#include <QList>
#include <QObject>
#include <QTimer>

#include <optional>

namespace akroa::playback {

enum class SleepMode {
    Off,
    Duration,     ///< Stops after an amount of playing (wall-clock) time.
    EndOfChapter, ///< Stops at the end of the current chapter.
};

/// A place the listener jumped away from (LR-RES-7).
struct SeekHistoryEntry {
    qint64 positionMs = 0;
    QDateTime at; ///< UTC.

    friend bool operator==(const SeekHistoryEntry &, const SeekHistoryEntry &) = default;
};

/// Plays one book as one continuous recording, however many files it has.
///
/// Everything the controller exposes is on the book's global timeline
/// (BookTimeline); only the AudioEngine thinks in files. The controller:
///  - resumes where the listener left off (OB-5), tolerant of a changed file
///    layout, with smart rewind applied when playback resumes;
///  - moves from file to file without visible jumps, learning real track
///    durations from the decoder (trackDurationLearned());
///  - finishes a book exactly once (bookFinished()), by listening to the end
///    or by stopping within PlaybackConfig::finishedThresholdMs of it — a
///    seek alone never finishes a book;
///  - offers an undo for every jump, a sleep timer, interruption handling,
///    and never loses the position on errors.
///
/// "Playing" means the listener wants to hear the book: it stays true while
/// a track loads or buffers. Progress is written through the ProgressTracker.
///
/// @p engine, @p tracker and @p clock must outlive the controller.
/// Thread-confined: use it from the thread it lives in (the GUI thread).
class PlayerController : public QObject
{
    Q_OBJECT

public:
    PlayerController(AudioEngine &engine, ProgressTracker &tracker, const Clock &clock,
                     QObject *parent = nullptr);
    ~PlayerController() override;

    /// Applies new settings at once (speed, rewind, sleep fade …).
    void setConfig(const PlaybackConfig &config);
    [[nodiscard]] const PlaybackConfig &config() const { return m_config; }

    /// Opens @p book at its stored position, paused. @p tracks must be in
    /// listening order; with no @p chapters there is one per track. Fails
    /// (and leaves nothing loaded) when the stored progress cannot be read,
    /// so that a broken store can never cause the position to be overwritten.
    /// Remote tracks are not requested before play().
    Result<void> load(const akroa::Book &book, const QList<akroa::Track> &tracks,
                      const QList<akroa::Chapter> &chapters = {});
    /// Saves and closes the current book.
    void unload();

    // --- the book ------------------------------------------------------------
    [[nodiscard]] bool hasBook() const { return m_hasBook; }
    [[nodiscard]] const akroa::Book &book() const { return m_book; }
    [[nodiscard]] const QList<akroa::Track> &tracks() const { return m_tracks; }
    [[nodiscard]] const QList<akroa::Chapter> &chapters() const { return m_chapters; }

    // --- position (book-global, ms) -------------------------------------------
    [[nodiscard]] qint64 positionMs() const { return m_positionMs; }
    [[nodiscard]] qint64 durationMs() const { return m_timeline.totalDurationMs(); }
    [[nodiscard]] qint64 remainingMs() const;
    /// Remaining time at the current speed (what a listener waits).
    [[nodiscard]] qint64 remainingWallMs() const;
    [[nodiscard]] int trackIndex() const { return m_trackIndex; }
    [[nodiscard]] int chapterIndex() const { return m_chapterIndex; }
    [[nodiscard]] int chapterCount() const { return static_cast<int>(m_chapters.size()); }
    [[nodiscard]] akroa::Chapter currentChapter() const;
    [[nodiscard]] qint64 chapterPositionMs() const;
    [[nodiscard]] qint64 chapterDurationMs() const;

    // --- state ---------------------------------------------------------------
    [[nodiscard]] bool isPlaying() const { return m_wantPlay; }
    [[nodiscard]] bool isBuffering() const;
    [[nodiscard]] bool isLoading() const;
    [[nodiscard]] bool hasError() const { return m_error.has_value(); }
    [[nodiscard]] akroa::Error error() const { return m_error.value_or(akroa::Error{}); }
    /// After a track failed: whether there is a next track to try.
    [[nodiscard]] bool canSkipFailedTrack() const;

    [[nodiscard]] double speed() const { return m_speed; }
    [[nodiscard]] double minSpeed() const;
    [[nodiscard]] double maxSpeed() const;
    /// Whether speech keeps its pitch at speeds other than 1.0 (UI warning).
    [[nodiscard]] PitchHandling pitchHandling() const { return m_engine.capabilities().pitch; }
    /// The listener's volume, 0..1 (fades and ducking are not included).
    [[nodiscard]] double volume() const { return m_volume; }

    [[nodiscard]] bool canUndoSeek() const { return m_undo.has_value(); }
    /// Where undoSeek() goes, or -1.
    [[nodiscard]] qint64 undoSeekTargetMs() const { return m_undo ? m_undo->targetMs : -1; }
    /// Places jumped away from in this session, newest first.
    [[nodiscard]] const QList<SeekHistoryEntry> &seekHistory() const { return m_history; }

    [[nodiscard]] SleepMode sleepMode() const { return m_sleepMode; }
    /// Wall-clock time until the sleep timer stops playback; 0 when off.
    [[nodiscard]] qint64 sleepRemainingMs() const;
    /// False for a single-file book without chapters (LR-SLP-6).
    [[nodiscard]] bool canSleepAtEndOfChapter() const;

    [[nodiscard]] akroa::NowPlaying nowPlaying() const;
    [[nodiscard]] akroa::PlaybackSnapshot snapshot() const;

    /// Writes progress now. Call on app suspend and shutdown.
    Result<void> flush();

public Q_SLOTS:
    void play();
    /// A pause by the listener: also cancels any pending interruption resume.
    void pause();
    void toggle();
    /// Pauses and releases the audio device and file; play() reopens them.
    void stop();

    void seek(qint64 positionMs);
    void skipForward();
    void skipBack();
    void skipBy(qint64 deltaMs);
    void nextChapter();
    /// Restarts the current chapter, or goes to the previous one when
    /// playback is within previousChapterRestartThresholdMs of its start.
    void previousChapter();
    void goToChapter(int index);
    void undoSeek();
    /// Back to 0:00 keeping history, finish count and bookmarks (LR-RES-12).
    void restart();
    /// After a track failed: continue at the start of the next track.
    void skipFailedTrack();

    void setSpeed(double speed);
    void setVolume(double volume);

    void startSleepTimer(qint64 durationMs);
    void sleepAtEndOfChapter();
    void extendSleepTimer(qint64 extraMs);
    void cancelSleepTimer();

    /// Wire to MediaSession::interruptionBegan / interruptionEnded / becomingNoisy.
    void beginInterruption(bool canDuck);
    void endInterruption(bool shouldResume);
    void audioBecomingNoisy();

    /// Housekeeping (sleep countdown while no position ticks arrive, undo
    /// expiry, save retries). Runs every second by itself; tests call it.
    void heartbeat();

Q_SIGNALS:
    void bookChanged();
    /// playing / buffering / loading / error changed.
    void stateChanged();
    void positionChanged(qint64 positionMs);
    void durationChanged(qint64 durationMs);
    void chapterChanged(int chapterIndex);
    void speedChanged(double speed);
    void volumeChanged(double volume);
    void undoChanged();
    void sleepTimerChanged();
    /// The sleep timer paused playback. @p bookmarks are automatic
    /// SleepTimer bookmarks for the app to store: where playback stopped and,
    /// when different, where the timer was set (LR-SLP-5).
    void sleepTimerFired(const QList<akroa::Bookmark> &bookmarks);
    void bookFinished(akroa::BookId bookId);
    void errorOccurred(const akroa::Error &error);
    /// The decoder reported a track duration different from the stored one;
    /// the library may persist it.
    void trackDurationLearned(akroa::TrackId trackId, int trackIndex, qint64 durationMs);
    /// For MediaSession::setNowPlaying(): book or chapter changed.
    void nowPlayingChanged(const akroa::NowPlaying &nowPlaying);
    /// For MediaSession::setPlaybackState(): emitted on state changes and
    /// jumps, not on every position tick.
    void snapshotChanged(const akroa::PlaybackSnapshot &snapshot);

private:
    struct SeekGuard {
        qint64 offsetMs = 0;
        QDateTime at;
    };
    struct UndoOffer {
        qint64 targetMs = 0;
        QDateTime offeredAt;
        qint64 heardMs = 0;
    };
    struct FiredSleep {
        QDateTime firedAt;
        SleepMode mode = SleepMode::Off;
        qint64 durationMs = 0;
        qint64 resumeAtMs = 0; ///< Where the fade began.
    };
    struct ResumePlan {
        qint64 targetMs = 0;
        std::optional<FiredSleep> restartSleep;
    };
    struct StateFlags {
        bool playing = false;
        bool buffering = false;
        bool loading = false;
        bool error = false;

        friend bool operator==(const StateFlags &, const StateFlags &) = default;
    };

    void onEnginePosition(qint64 trackPositionMs);
    void onEngineDuration(qint64 durationMs);
    void onEndOfStream();
    void onEngineError(const akroa::Error &error);
    void onTime(const QDateTime &now);

    void resetSession();
    void loadTrack(int index, qint64 offsetMs, bool play);
    void positionEngine(const akroa::TrackPosition &requested, bool seekNeeded);
    void relocate(qint64 targetMs, bool recordEvent, bool continuesBurst);
    void manualJump(qint64 targetMs);
    [[nodiscard]] bool noteManualJump(qint64 fromMs, qint64 toMs, const QDateTime &now);
    void offerUndo(qint64 originMs, const QDateTime &now);
    [[nodiscard]] qint64 clampSeekTarget(qint64 targetMs) const;
    [[nodiscard]] ResumePlan planResume(const QDateTime &now);
    void pauseInternal();
    void noteHeard(qint64 deltaMs);
    void finishIfCloseToTheEnd();
    void finishBook();
    void endOfBook();
    void learnTrackDuration(int index, qint64 durationMs);

    void tickSleepTimer(const QDateTime &now);
    void updateFade(qint64 remainingWallMs);
    void resetFade();
    void clearSleepTimer();
    void fireSleepTimer();
    void fireSleepAtChapterEnd();
    [[nodiscard]] bool sleepChapterEndReached() const;

    [[nodiscard]] double clampSpeed(double speed) const;
    [[nodiscard]] double bookSpeed(const akroa::Progress &progress) const;
    void applyVolume();
    [[nodiscard]] PositionSample sampleAt(qint64 globalMs) const;
    [[nodiscard]] PositionSample sample() const { return sampleAt(m_positionMs); }
    void updateChapter();
    void publishState();
    void publishSnapshot();

    AudioEngine &m_engine;
    ProgressTracker &m_tracker;
    const Clock &m_clock;
    PlaybackConfig m_config;
    QTimer m_heartbeat;

    bool m_hasBook = false;
    akroa::Book m_book;
    QList<akroa::Track> m_tracks;
    QList<akroa::Chapter> m_chapters;
    bool m_chaptersFromTracks = true;
    BookTimeline m_timeline;
    QStringList m_fingerprints;

    int m_trackIndex = -1; ///< Track the engine has (or last had) loaded.
    qint64 m_positionMs = 0;
    int m_chapterIndex = -1;
    bool m_wantPlay = false;
    std::optional<akroa::Error> m_error;
    int m_failedTrack = -1;
    bool m_failedWhilePlaying = false;
    std::optional<SeekGuard> m_seekGuard;
    /// Where a remote track will be opened once play is pressed.
    std::optional<akroa::TrackPosition> m_unopened;
    double m_speed = 1.0;
    double m_volume = 1.0;
    double m_fadeFactor = 1.0;
    double m_duckFactor = 1.0;

    qint64 m_heardSinceJumpMs = 0;
    qint64 m_heardSinceOpenMs = 0;
    QDateTime m_pausedAt;
    bool m_seekedWhilePaused = false;
    std::optional<qint64> m_lastResumeStartMs;
    qint64 m_pendingMinRewindMs = 0;

    std::optional<UndoOffer> m_undo;
    QDateTime m_lastManualJumpAt;
    std::optional<qint64> m_burstOriginMs;
    QList<SeekHistoryEntry> m_history;

    SleepMode m_sleepMode = SleepMode::Off;
    qint64 m_sleepDurationMs = 0;
    qint64 m_sleepRemainingMs = 0;
    qint64 m_sleepChapterEndMs = 0;
    qint64 m_sleepSetAtPositionMs = 0;
    QDateTime m_sleepCheckAt;
    std::optional<qint64> m_fadeStartPositionMs;
    std::optional<FiredSleep> m_lastSleep;
    bool m_sleepRewindPending = false;

    bool m_resumeAfterInterruption = false;
    QDateTime m_interruptedAt;
    bool m_ducked = false;

    StateFlags m_lastFlags;
};

} // namespace akroa::playback
