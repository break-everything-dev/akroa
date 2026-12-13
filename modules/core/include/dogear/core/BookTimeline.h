// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Book.h>
#include <dogear/core/Progress.h>

#include <QList>

namespace dogear {

/// A position expressed as "this far into that track".
struct TrackPosition {
    int trackIndex = 0;
    qint64 offsetMs = 0;

    friend bool operator==(const TrackPosition &, const TrackPosition &) = default;
};

/// Maps between a book's global timeline and its tracks.
///
/// A book is listened to as one continuous recording even when it is made of
/// many files (OB-1). All positions the rest of the app deals with (progress,
/// bookmarks, chapters, the seek bar) are global; only the audio engine needs
/// to know which file a position falls in.
///
/// Tracks with an unknown duration (0) are tolerated: they occupy no time on
/// the global timeline until their duration is learned and setTrackDuration()
/// is called.
class BookTimeline
{
public:
    BookTimeline() = default;
    explicit BookTimeline(const QList<Track> &tracks);

    [[nodiscard]] int trackCount() const { return static_cast<int>(m_durations.size()); }
    [[nodiscard]] bool isEmpty() const { return m_durations.isEmpty(); }
    [[nodiscard]] qint64 totalDurationMs() const { return m_total; }

    [[nodiscard]] qint64 trackDurationMs(int trackIndex) const;
    /// Global position at which @p trackIndex starts.
    [[nodiscard]] qint64 trackStartMs(int trackIndex) const;

    /// Updates one track's duration (e.g. once the decoder reports the real
    /// value) and shifts everything after it.
    void setTrackDuration(int trackIndex, qint64 durationMs);

    /// Global position -> track + offset. Positions are clamped to the book.
    /// The very end of the known timeline maps to the first track of unknown
    /// duration after it, if there is one (listening continues there; for a
    /// book whose durations are all unknown, 0:00 is the first track), and
    /// otherwise to the end of the last track.
    [[nodiscard]] TrackPosition toTrackPosition(qint64 globalMs) const;

    /// Track + offset -> global position. Out-of-range input is clamped.
    [[nodiscard]] qint64 toGlobalMs(TrackPosition position) const;
    [[nodiscard]] qint64 toGlobalMs(int trackIndex, qint64 offsetMs) const
    {
        return toGlobalMs(TrackPosition{trackIndex, offsetMs});
    }

    /// Works out where to resume from stored progress, tolerating a file
    /// layout that changed since the progress was saved:
    ///
    ///  1. if a track with the stored fingerprint exists, resume in that
    ///     track at the stored offset (survives files being added, removed
    ///     or re-ordered around it);
    ///  2. otherwise, if the stored (track, offset) pair is still in range
    ///     and agrees with the stored global position, use it;
    ///  3. otherwise fall back to the stored global position, clamped.
    ///
    /// @p trackFingerprints must be in track order; pass an empty list when
    /// fingerprints are not available.
    [[nodiscard]] qint64 resolve(const Progress &progress,
                                 const QStringList &trackFingerprints = {}) const;
    /// resolve() as track + offset. Unlike the global position, this keeps the
    /// stored offset in a track whose duration is still unknown (0): open that
    /// track at that offset, and once its duration is learned the global
    /// position is the track's start + offset. Prefer it for resuming.
    [[nodiscard]] TrackPosition resolvePosition(const Progress &progress,
                                                const QStringList &trackFingerprints = {}) const;

    /// One chapter per track, titled from the track. Used when a book has no
    /// better chapter information.
    [[nodiscard]] static QList<Chapter> chaptersFromTracks(const QList<Track> &tracks);

    /// Index of the chapter containing @p globalMs, or -1 when @p chapters
    /// is empty. Chapters must be sorted by start.
    [[nodiscard]] static int chapterIndexAt(const QList<Chapter> &chapters, qint64 globalMs);

private:
    void rebuildStarts();
    [[nodiscard]] TrackPosition keptOffset(int trackIndex, qint64 offsetMs) const;

    QList<qint64> m_durations;
    QList<qint64> m_starts;
    qint64 m_total = 0;
};

} // namespace dogear
