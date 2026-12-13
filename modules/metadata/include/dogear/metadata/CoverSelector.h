// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/metadata/FileTags.h>

#include <QList>
#include <QString>
#include <QStringList>

namespace dogear::metadata {

/// An image file found in or below the book's folder.
struct ImageFile {
    QString relativePath; ///< Relative to the book folder.
    qint64 sizeBytes = -1;
    int widthPx = 0; ///< 0 = unknown
    int heightPx = 0;
};

/// A picture embedded in one of the book's audio files.
struct EmbeddedCover {
    int fileIndex = 0;    ///< Index into CoverQuery::audioFiles (play order).
    int pictureIndex = 0; ///< Index into FileTags::pictures.
    int pictureType = EmbeddedPicture::Untyped;
    int widthPx = 0;
    int heightPx = 0;
    qint64 sizeBytes = -1;
};

struct CoverQuery {
    QString folderName;     ///< Name of the book folder (for "<folder name>.jpg").
    QStringList audioFiles; ///< Relative to the book folder, play order.
    /// Single-file book, or a folder shared with other books: only per-file
    /// sidecars count; folder-level images belong to the container.
    bool sharedFolder = false;
    QList<ImageFile> images;
    QList<EmbeddedCover> embedded;
    QString declaredCover; ///< Cover named by a sidecar (OPF guide), relative.
};

struct CoverCandidate {
    enum class Kind { SidecarFile, Embedded };
    Kind kind = Kind::SidecarFile;
    QString relativePath; ///< Sidecar files.
    int fileIndex = -1;   ///< Embedded pictures.
    int pictureIndex = -1;
    int step = 0; ///< Precedence step of research §3 (2 = per-file sidecar … 5 = elsewhere).
    QString reason;

    friend bool operator==(const CoverCandidate &, const CoverCandidate &) = default;
};

/// Ranks cover candidates by the recommended precedence (research §3).
/// User-chosen covers and online covers are outside this module.
class CoverSelector
{
public:
    /// Best first; empty when nothing qualifies.
    [[nodiscard]] static QList<CoverCandidate> rank(const CoverQuery &query);

    /// EmbeddedCover entries for the files' pictures (files in play order).
    [[nodiscard]] static QList<EmbeddedCover> embeddedCovers(const QList<FileTags> &files);

    /// jpg, jpeg, png, webp, gif, bmp, tbn
    [[nodiscard]] static bool isImageFileName(const QString &name);
};

} // namespace dogear::metadata
