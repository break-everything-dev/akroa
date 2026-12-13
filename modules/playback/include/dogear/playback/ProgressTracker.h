// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Progress.h>
#include <dogear/core/Result.h>
#include <dogear/core/ports/Clock.h>
#include <dogear/core/ports/ProgressStore.h>
#include <dogear/playback/PlaybackConfig.h>

#include <QList>
#include <QObject>

#include <optional>

namespace dogear::playback {

/// A listening position in the three forms Progress stores.
struct PositionSample {
    qint64 positionMs = 0;      ///< On the book's global timeline.
    int trackIndex = 0;         ///< Track the position falls in…
    qint64 trackPositionMs = 0; ///< …and how far into it.
    QString trackFingerprint;   ///< Identity of that track; may be empty.

    friend bool operator==(const PositionSample &, const PositionSample &) = default;
};

/// Writes Progress and ListeningEvents for the book being played (OB-5).
///
/// The tracker is the only writer of listening state in the playback module
/// and is deliberately paranoid:
///  - it saves at a steady cadence while playing and at once on every event
///    that matters (stop, jump, track change, speed change, finish, flush);
///  - it writes nothing when nothing changed;
///  - a failed save keeps the state in memory, is reported through
///    saveFailed() and retried — the position is never dropped;
///  - a position can only change by a declared jump or by plausible playback:
///    a late tick that contradicts a jump is ignored, see playbackAdvanced().
///
/// PlayerController drives it; it can also be used on its own. Not
/// thread-safe: use it from the thread it lives in. Methods may be called
/// from slots connected to its own signals.
class ProgressTracker : public QObject
{
    Q_OBJECT

public:
    /// @p store and @p clock must outlive the tracker.
    ProgressTracker(ProgressStore &store, const Clock &clock, QObject *parent = nullptr);
    ~ProgressTracker() override;

    void setConfig(const PlaybackConfig &config);

    /// Switches to @p bookId: finishes and saves the previous book, then
    /// loads the stored progress. Returns nullopt for a never-opened book.
    /// On a store error nothing is tracked, so nothing can be overwritten.
    [[nodiscard]] Result<std::optional<Progress>> begin(BookId bookId);
    /// Closes the current book: ends the listening stretch and saves.
    void end();

    [[nodiscard]] bool isActive() const { return m_active; }
    /// The in-memory truth; equals the store after a successful flush().
    [[nodiscard]] const Progress &progress() const { return m_progress; }
    [[nodiscard]] bool hasUnsavedChanges() const;

    /// Sets the position without counting it as a change, e.g. after the
    /// stored position was re-resolved against a new file layout. Nothing is
    /// written until the listener actually does something.
    void rebase(const PositionSample &sample);
    /// A finished book is being listened to again from the top: once enough
    /// has been heard its status returns to InProgress (so finishing counts
    /// again) and a Restarted event is written.
    void armRelisten();

    /// Playback starts at @p sample with @p speed: opens a Played stretch.
    void playbackStarted(const PositionSample &sample, double speed);
    /// A position tick while playing. Returns false when the tick was
    /// rejected as implausible (it moves backwards, or further ahead than
    /// the time since the last tick allows): that is what a late tick from
    /// before a jump looks like. Persistent disagreement is accepted after a
    /// few ticks so that the tracker can never get stuck.
    bool playbackAdvanced(const PositionSample &sample);
    /// Playback stopped at @p sample: closes the stretch, saves at once.
    void playbackStopped(const PositionSample &sample);
    /// The position moved without being listened through. @p recordEvent
    /// writes a Seeked event (manual jumps); @p continuesPrevious extends
    /// the previous Seeked event instead of adding one (a burst of skips).
    void jumped(const PositionSample &to, bool recordEvent, bool continuesPrevious = false);
    /// Playback crossed into another track: saves at once.
    void trackChanged(const PositionSample &sample);
    /// @p storeForBook also remembers the speed in Progress::speed.
    void speedChanged(double speed, bool storeForBook);
    /// Marks the book finished. Returns false when it already was, so that a
    /// listen-through is counted exactly once. @p byListening distinguishes
    /// the Finished event from MarkedFinished.
    bool markFinished(bool byListening);
    /// Takes a finish back. When the finish happened in this session the
    /// finish count and date are restored as well.
    void markUnfinished();
    /// The listener restarted the book: moves to @p start and writes a
    /// Restarted event. History, finish count and furthest point are kept.
    void restarted(const PositionSample &start);

    /// Writes everything now (app suspend, shutdown). Safe to call anytime.
    Result<void> flush();
    /// Retries a failed save once the retry interval has passed. Called by
    /// the controller's housekeeping while nothing is playing.
    void retryIfDue();

Q_SIGNALS:
    void progressSaved(const dogear::Progress &progress);
    /// A save or event append failed. The state is kept and retried.
    void saveFailed(const dogear::Error &error);

private:
    struct Stretch {
        qint64 fromMs = 0;
        qint64 toMs = 0;
        double speed = 1.0;
        QDateTime startedAt;
    };

    void applyAdvance(const PositionSample &sample, const QDateTime &now);
    void noteListening(const QDateTime &now);
    void openStretch(const QDateTime &now);
    void closeStretch(const QDateTime &now);
    void closeSeek();
    void queueEvent(ListeningEventKind kind, qint64 fromMs, qint64 toMs, const QDateTime &now);
    void persistSoon();
    Result<void> persist();
    Result<void> writeOnce();

    ProgressStore &m_store;
    const Clock &m_clock;
    PlaybackConfig m_config;

    bool m_active = false;
    Progress m_progress;
    Progress m_saved;          ///< What the store holds (or would hold) for this book.
    QList<Progress> m_backlog; ///< Other books' progress whose last save failed.
    QList<ListeningEvent> m_pendingEvents;
    std::optional<ListeningEvent> m_openSeek;
    std::optional<Stretch> m_stretch;
    std::optional<Progress> m_beforeFinish;

    double m_speed = 1.0;
    QDateTime m_anchorAt; ///< When the position was last known for certain.
    int m_rejectedTicks = 0;
    qint64 m_sessionPlayedMs = 0;
    QDateTime m_sessionFirstPlayAt;
    bool m_relistenArmed = false;
    bool m_restartLogged = false;

    QDateTime m_lastAttemptAt;
    bool m_lastAttemptFailed = false;
    bool m_persisting = false;
    bool m_persistAgain = false;
};

} // namespace dogear::playback
