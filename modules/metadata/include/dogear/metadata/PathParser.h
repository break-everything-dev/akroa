// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/metadata/Evidence.h>

#include <QList>
#include <QString>
#include <QStringList>

namespace dogear::metadata {

/// What a path says about a book. Values are as written (no re-casing);
/// "Last, First" authors are flipped.
struct PathInfo {
    QStringList authors;
    QString series;
    QString sequence; ///< Leading zeros stripped, decimals kept.
    QString title;
    QString subtitle;
    int year = 0;
    QStringList narrators;
    QString asin;
    QString isbn;
    int discNumber = 0; ///< From a trailing disc folder ("CD 2").
    bool abridged = false;
    /// Two readings were possible (e.g. "Title - Person Name"); other
    /// evidence should confirm.
    bool ambiguous = false;
    bool authorFromLayout = false; ///< Author came from an ancestor folder.
    bool seriesFromLayout = false; ///< Series came from an ancestor folder.

    friend bool operator==(const PathInfo &, const PathInfo &) = default;
};

/// Folder and file name parser (research §1.3, "Dogear path parser").
/// Pure and thread-safe.
class PathParser
{
public:
    /// @p relativePath is '/'-separated and relative to the scanned root; the
    /// last segment is the book (folder, single file or archive).
    [[nodiscard]] static PathInfo parse(const QString &relativePath);

    /// PathLayout evidence for what ancestors said and PathPattern evidence
    /// for the book segment; ambiguous results get confidence 0.8.
    [[nodiscard]] static QList<Evidence> toEvidence(const PathInfo &info,
                                                    const QString &locator = {});

    /// Disc number of a "CD 2" / "Disc 01" / "disk3" folder name; 0 otherwise.
    [[nodiscard]] static int discNumber(const QString &segment);

    /// "Audiobooks", "Downloads", single letters ... (dropped as ancestors).
    [[nodiscard]] static bool isGenericContainer(const QString &segment);
};

} // namespace dogear::metadata
