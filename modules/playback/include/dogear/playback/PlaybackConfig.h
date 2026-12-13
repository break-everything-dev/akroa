// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QtGlobal>

namespace dogear::playback {

/// One row of the smart-rewind table: "after a pause of at least this long,
/// resume this much earlier".
struct SmartRewindStep {
    qint64 pausedAtLeastMs = 0;
    qint64 rewindMs = 0;

    friend bool operator==(const SmartRewindStep &, const SmartRewindStep &) = default;
};

enum class RewindMode {
    Off,   ///< Resume exactly where playback stopped.
    Fixed, ///< Always rewind by PlaybackConfig::fixedRewindMs.
    Smart, ///< Rewind by pause length; see PlaybackConfig::smartRewindSteps.
};

/// What to do when another app asks us to lower our volume for a moment
/// (navigation prompt, notification sound).
enum class DuckPolicy {
    Pause,       ///< Pause and resume afterwards: spoken words are not lost.
    LowerVolume, ///< Keep playing at PlaybackConfig::duckVolume.
    KeepPlaying, ///< Ignore the request.
};

/// Every tunable of the playback module. The module reads no settings: the
/// app maps its settings tree onto this struct and calls
/// PlayerController::setConfig(). Times are milliseconds.
///
/// Requirement ids (LR-…) refer to docs/product/listener-requirements.md.
struct PlaybackConfig {
    // --- transport -------------------------------------------------------
    qint64 skipForwardMs = 30'000; ///< LR-PLY-1.
    qint64 skipBackMs = 15'000;    ///< LR-PLY-1.
    /// "Previous chapter" restarts the current chapter when playback is
    /// further into it than this; otherwise it goes to the chapter before.
    qint64 previousChapterRestartThresholdMs = 3'000;
    /// A seek or skip never lands closer to the end of the book than this
    /// (capped at a quarter of the book), so a slip of the finger cannot end
    /// and finish a book before the listener can undo it.
    qint64 seekEndGuardMs = 5'000;

    // --- speed -----------------------------------------------------------
    double defaultSpeed = 1.0; ///< For books without their own speed (LR-RES-16).
    bool perBookSpeed = true;  ///< false: one speed for all books; nothing is stored per book.
    double minSpeed = 0.5;     ///< LR-PLY-2; further limited by the engine.
    double maxSpeed = 4.0;     ///< LR-PLY-2; further limited by the engine.
    double speedStep = 0.05;   ///< Speeds snap to this grid; 0 disables snapping.

    // --- resuming --------------------------------------------------------
    /// A finished book reopens at 0:00 as a re-listen (LR-RES-12). false:
    /// reopen where it was left (normally the very end).
    bool finishedBookReopensAtStart = true;
    RewindMode rewindMode = RewindMode::Smart;
    qint64 fixedRewindMs = 10'000;
    /// LR-RES-6. Pauses shorter than the first row rewind nothing.
    QList<SmartRewindStep> smartRewindSteps = {
        {10'000, 3'000},      // 10 s  .. 1 min  -> 3 s
        {60'000, 10'000},     // 1 min .. 10 min -> 10 s
        {600'000, 20'000},    // 10 min .. 1 h   -> 20 s
        {3'600'000, 30'000},  // 1 h   .. 1 day  -> 30 s
        {86'400'000, 60'000}, // more than a day -> 60 s
    };
    /// true: a rewind stops at the start of the current chapter. LR-RES-6
    /// asks for rewinds to cross chapter and file boundaries, so off.
    bool rewindStaysInChapter = false;

    // --- undo for jumps (LR-RES-7) ----------------------------------------
    qint64 undoMinJumpMs = 5'000;      ///< Shorter jumps are not worth an undo.
    qint64 undoBurstWindowMs = 3'000;  ///< Jumps closer together than this are one jump.
    qint64 undoOfferWallMs = 60'000;   ///< The offer lapses this long after the jump…
    qint64 undoOfferPlayedMs = 30'000; ///< …or once this much has been heard at the new place.
    int seekHistorySize = 20;

    // --- finishing (LR-RES-9) ----------------------------------------------
    /// Pausing, stopping or leaving a book with no more than this left counts
    /// as finishing it (end credits). 0 = only the very end counts.
    qint64 finishedThresholdMs = 60'000;
    /// …but never more than this share of the book, so that pausing a
    /// five-minute story a minute before its end does not finish it.
    double finishedThresholdMaxFraction = 0.10;
    /// A position reached by a jump only counts once this much has been
    /// heard since: a seek alone never finishes a book.
    qint64 finishedMinPlayedSinceJumpMs = 10'000;

    // --- progress ----------------------------------------------------------
    qint64 saveIntervalMs = 4'000;      ///< Cadence while playing (LR-RES-1: at most 5 s).
    qint64 saveRetryIntervalMs = 1'000; ///< Spacing of retries after a failed save.
    /// Listening shorter than this neither starts a book nor reorders
    /// "continue listening" (LR-RES-8, LR-RES-15).
    qint64 countsAsPlayedAfterMs = 10'000;

    // --- sleep timer ---------------------------------------------------------
    qint64 sleepFadeMs = 30'000; ///< Fade-out before a timed stop (LR-SLP-3); 0 = none.
    /// Play pressed this soon after the timer fired restarts the same timer
    /// from where the fade began (LR-SLP-4). 0 disables.
    qint64 sleepRestartWindowMs = 120'000;
    /// Extra rewind on the first resume after a sleep stop outside that
    /// window. 0 = the normal smart rewind only (LR-SLP-5).
    qint64 sleepResumeRewindMs = 0;

    // --- interruptions (LR-INT-1..4) -----------------------------------------
    bool resumeAfterInterruption = true;
    qint64 maxInterruptionResumeMs = 30 * 60'000; ///< Longer interruptions stay paused.
    qint64 minInterruptionRewindMs = 3'000;       ///< LR-INT-2.
    DuckPolicy duckPolicy = DuckPolicy::Pause;
    double duckVolume = 0.25; ///< Gain factor while ducked (DuckPolicy::LowerVolume).

    // --- robustness -------------------------------------------------------
    /// After a seek, engine positions that contradict it are ignored for at
    /// most this long (late ticks from an asynchronous backend).
    qint64 seekSettleMs = 2'000;

    /// Rewind to apply after a pause that lasted @p pausedMs, by rewindMode.
    [[nodiscard]] qint64 rewindForPauseMs(qint64 pausedMs) const;

    /// "Close enough to the end to count as finished" for a book of
    /// @p bookDurationMs: finishedThresholdMs capped by the fraction.
    [[nodiscard]] qint64 finishedThresholdForMs(qint64 bookDurationMs) const;

    /// Closest a manual seek may get to the end of a book of @p bookDurationMs.
    [[nodiscard]] qint64 seekEndGuardForMs(qint64 bookDurationMs) const;

    friend bool operator==(const PlaybackConfig &, const PlaybackConfig &) = default;
};

} // namespace dogear::playback
