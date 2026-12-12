// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Ids.h>

#include <QDateTime>
#include <QMetaType>
#include <QString>

namespace dogear {

enum class ReadingStatus {
    NotStarted,
    InProgress,
    Finished,
};

/// Everything needed to continue a book exactly where the listener left it
/// (OB-5). The position is stored twice: on the book's global timeline and as
/// (track, offset). If the file layout changes between sessions the pair that
/// still makes sense wins; see BookTimeline::resolve().
struct Progress {
    BookId bookId;

    qint64 positionMs = 0; ///< Position on the book's global timeline.
    int trackIndex = 0;
    qint64 trackPositionMs = 0;
    QString trackFingerprint; ///< Identity of the track the position is in.

    qint64 furthestPositionMs = 0; ///< High-water mark, survives rewinds.
    double speed = 0.0;            ///< Per-book speed; 0 means "use the default".
    ReadingStatus status = ReadingStatus::NotStarted;
    int timesFinished = 0;

    QDateTime startedAt;    ///< UTC; first time playback started.
    QDateTime lastPlayedAt; ///< UTC.
    QDateTime finishedAt;   ///< UTC; most recent completion.

    friend bool operator==(const Progress &, const Progress &) = default;
};

enum class BookmarkKind {
    User,
    SleepTimer, ///< Dropped automatically where the sleep timer stopped playback.
};

struct Bookmark {
    BookmarkId id;
    BookId bookId;
    qint64 positionMs = 0;
    QString note;
    BookmarkKind kind = BookmarkKind::User;
    QDateTime createdAt; ///< UTC.

    friend bool operator==(const Bookmark &, const Bookmark &) = default;
};

enum class ListeningEventKind {
    Played, ///< A continuous stretch of listening.
    Seeked, ///< A manual jump (kept so it can be undone and audited).
    Finished,
    Restarted,
    MarkedFinished,
    MarkedUnfinished,
};

/// Append-only listening history. It is never deleted when files disappear
/// unless the user asks for that (OB-10).
struct ListeningEvent {
    ListeningEventId id;
    BookId bookId;
    ListeningEventKind kind = ListeningEventKind::Played;
    qint64 fromMs = 0;
    qint64 toMs = 0;
    double speed = 1.0;
    QDateTime startedAt; ///< UTC.
    QDateTime endedAt;   ///< UTC.

    friend bool operator==(const ListeningEvent &, const ListeningEvent &) = default;
};

} // namespace dogear

Q_DECLARE_METATYPE(dogear::Progress)
Q_DECLARE_METATYPE(dogear::Bookmark)
