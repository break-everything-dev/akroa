// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QList>
#include <QString>
#include <QStringList>

namespace dogear::metadata {

/// One entry of a recursive directory or archive listing.
struct ListingEntry {
    QString relativePath; ///< '/'-separated, relative to the scanned root or archive root.
    qint64 sizeBytes = -1;
    bool isDirectory = false;
    bool isAudio = false;
    // Optional hints from tags, filled when the caller already has them.
    QString album;          ///< Album tag; empty = unknown.
    int chapterCount = -1;  ///< Embedded chapters; -1 = unknown.
    qint64 durationMs = -1; ///< -1 = unknown.
};

struct GroupingOptions {
    /// The listing is an archive's content (G7): audio at its root is one book.
    bool isArchive = false;
    /// The user opened the root folder as a book (G6).
    bool rootIsBook = false;
    /// Audio shorter than this is ignored when its duration is known (ms).
    qint64 minAudioDurationMs = 5000;
};

/// A set of files that make one book.
struct BookCandidate {
    QString rootPath; ///< Book folder ("" = the root), or the file of a single-file book.
    bool isSingleFile = false;
    QStringList audioFiles;  ///< Relative paths, natural order (disc folders in disc order).
    QStringList otherFiles;  ///< Images, sidecars ... belonging to this book.
    double confidence = 0.7; ///< G8: rule alone 0.7, agreeing tags 0.95, conflicting 0.4.
    bool needsReview = false;
    QString rule; ///< "G1" ... "G7", for logs and tests.
};

/// Decides which files form one book (research §2, rules G1–G8).
/// Pure, deterministic, thread-safe.
class BookGrouping
{
public:
    [[nodiscard]] static QList<BookCandidate> group(const QList<ListingEntry> &entries,
                                                    const GroupingOptions &options);
    [[nodiscard]] static QList<BookCandidate> group(const QList<ListingEntry> &entries);

    /// Hidden files, __MACOSX, Thumbs.db, partial downloads ...
    [[nodiscard]] static bool isIgnored(const QString &relativePath);

    /// By extension: mp3, m4b, m4a, flac, ogg, opus, wma, wav, mka ...
    [[nodiscard]] static bool isAudioFileName(const QString &name);
};

} // namespace dogear::metadata
