// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Book.h>
#include <dogear/core/Progress.h>
#include <dogear/recommend/Features.h>

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

namespace dogear::recommend {

/// What the listener did with one book. One record per book they touched.
struct ListeningRecord {
    QString key;         ///< Same key space as Candidate::key.
    QStringList aliases; ///< Other keys of the same book.
    BookFeatures features;

    ReadingStatus status = ReadingStatus::NotStarted;
    double fractionCompleted = 0.0; ///< Current position / duration, 0..1.
    qint64 furthestPositionMs = 0;  ///< High-water mark on the book's timeline.
    int timesFinished = 0;
    QDateTime lastPlayedAt;     ///< UTC; null when unknown.
    QDateTime finishedAt;       ///< UTC; most recent completion, null when never.
    qint64 totalListenedMs = 0; ///< Audio actually played, 0 when unknown.
    /// Given up near the beginning: a mild signal against the book's features.
    /// Set by makeListeningRecord() or by the app ("not for me").
    bool abandonedEarly = false;

    [[nodiscard]] bool isFinished() const
    {
        return timesFinished > 0 || status == ReadingStatus::Finished;
    }
    /// Furthest point reached as a fraction of the book, 0..1.
    [[nodiscard]] double furthestFraction() const;
    /// When the listener last did something with the book: the later of
    /// finishedAt and lastPlayedAt; null when neither is known.
    [[nodiscard]] QDateTime lastActivityAt() const;

    friend bool operator==(const ListeningRecord &, const ListeningRecord &) = default;
};

/// When an unfinished book counts as abandoned rather than paused.
struct AbandonmentRule {
    double maxFraction = 0.15; ///< Got no further than this fraction...
    int idleDays = 30;         ///< ...and has not been played for this long.
};

/// Audio played according to the history: the sum of all Played stretches.
[[nodiscard]] qint64 totalListenedMs(const QList<ListeningEvent> &events);

/// Builds the record of a library book from its progress.
/// @param totalListenedMs see totalListenedMs(); pass 0 when unknown.
/// @param now UTC; used only to decide whether the book was abandoned.
[[nodiscard]] ListeningRecord makeListeningRecord(const Book &book, const Progress &progress,
                                                  qint64 totalListenedMs, const QDateTime &now,
                                                  const AbandonmentRule &rule = {});

} // namespace dogear::recommend
