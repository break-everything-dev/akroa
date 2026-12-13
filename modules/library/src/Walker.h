// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "BookSource.h"

#include <dogear/core/Book.h>
#include <dogear/library/ScanSummary.h>

#include <QHash>
#include <QList>
#include <QStringList>

#include <atomic>
#include <optional>

namespace dogear::metadata {
struct BookCandidate;
}

namespace dogear::library::detail {

/// An archive file found under a root, with its download manifest if any.
struct ArchiveItem {
    QString path; ///< Relative to the library root.
    FileEntry entry;
    std::optional<FileEntry> manifest;
};

/// A set of files that the grouping rules say form one book.
struct Candidate {
    BookSourceKind kind = BookSourceKind::Folder;
    QUrl rootUrl;               ///< Folder, single file or archive.
    QString bookDir;            ///< Book folder: root-relative, or inside the archive.
    QString pathForParser;      ///< Root-relative path whose last segment is the book.
    QString containerName;      ///< Folder, file or archive name.
    QList<CandidateFile> audio; ///< Grouping order.
    QList<CandidateFile> other; ///< Images and sidecars.
    std::optional<FileEntry> manifest;
    bool sharedFolder = false;
    QString locationKey;
    QString signature;

    /// @p path relative to the book folder.
    [[nodiscard]] QString relativeToBook(const QString &path) const;
};

/// Everything found under one root.
struct WalkResult {
    QList<Candidate> folderBooks;
    QList<ArchiveItem> archives;
    QList<ScanFailure> failures;
    QList<QUrl> failedDirectories; ///< Unlistable: books below them are not missing.
};

/// Lists @p rootUrl recursively through FileAccess (hidden files and
/// BookGrouping::isIgnored paths skipped, directories in @p excluded — other
/// library roots nested inside this one — not entered) and groups loose files
/// into candidate books.
[[nodiscard]] WalkResult walkRoot(const FileAccess &files, const QUrl &rootUrl,
                                  const QList<QUrl> &excluded, const std::atomic_bool &cancel);

/// Candidate books inside an opened archive.
[[nodiscard]] QList<Candidate> archiveCandidates(const ArchiveItem &item,
                                                 const containers::ArchiveReader &reader);

/// The scan signature of every book in @p item (archives change as a whole).
[[nodiscard]] QString archiveSignature(const ArchiveItem &item);

/// Location key of a stored book, equal to Candidate::locationKey of the
/// candidate at the same place.
[[nodiscard]] QString locationKeyFor(const Book &book, const QList<Track> &tracks);

/// Location key of a folder or single-file book (no tracks needed).
[[nodiscard]] QString locationKeyFor(const QUrl &rootUrl);

/// True when @p url is @p directory or below it.
[[nodiscard]] bool isUnder(const QUrl &url, const QUrl &directory);

} // namespace dogear::library::detail
