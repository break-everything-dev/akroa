// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QString>
#include <QStringList>

namespace dogear::metadata {

/// One audio file of a book, with whatever its tags say about position.
struct TrackInput {
    QString relativePath; ///< '/'-separated, relative to the book root.
    int discNumber = 0;   ///< From tags; 0 = unknown.
    int trackNumber = 0;  ///< From tags; 0 = unknown.
};

/// What decided the order (research §1.4, order of authority).
enum class OrderBasis {
    Playlist,        ///< A cue sheet / playlist naming every file once.
    Tags,            ///< Disc + track tags, consistent.
    FileNameNumbers, ///< The varying numeric column of the file names.
    NaturalSort,     ///< Natural sort of relative paths.
};

struct TrackOrder {
    QList<int> order; ///< Indices into the input, in play order.
    OrderBasis basis = OrderBasis::NaturalSort;
    bool needsReview = false; ///< Nothing was clean; the user should check.
};

/// Orders the audio files of one book. Pure, deterministic, thread-safe.
class TrackOrdering
{
public:
    /// @p playlist: file names (or relative paths) in play order from a cue
    /// sheet or playlist; used only when it covers every track exactly once.
    [[nodiscard]] static TrackOrder order(const QList<TrackInput> &tracks,
                                          const QStringList &playlist = {});

    /// Disc number from the path: a disc folder ("CD 2/…") or a file-name
    /// token ("Title CD2 - 01.mp3"); 0 when none.
    [[nodiscard]] static int discFromPath(const QString &relativePath);
};

} // namespace dogear::metadata
