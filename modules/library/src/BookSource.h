// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/containers/ArchiveReader.h>
#include <dogear/core/ports/FileAccess.h>

#include <QByteArray>
#include <QDateTime>
#include <QIODevice>
#include <QString>
#include <QUrl>

#include <memory>

namespace dogear::library::detail {

/// One file of a candidate book.
struct CandidateFile {
    QString path; ///< Relative to the library root, or the entry path inside the archive.
    QUrl url;     ///< Loose files only; empty for archive entries.
    qint64 sizeBytes = -1;
    QDateTime modified;

    [[nodiscard]] QString name() const { return path.section(QLatin1Char('/'), -1); }
};

/// Opens the files of one book read-only: loose files through FileAccess,
/// archive entries through a shared ArchiveReader. Thread-safe.
class BookSource
{
public:
    explicit BookSource(const FileAccess &files);
    BookSource(const FileAccess &files, std::shared_ptr<const containers::ArchiveReader> archive);

    [[nodiscard]] Result<std::unique_ptr<QIODevice>> open(const CandidateFile &file) const;
    /// At most @p maxBytes; `InvalidArgument` when the file is larger.
    [[nodiscard]] Result<QByteArray> read(const CandidateFile &file, qint64 maxBytes) const;
    [[nodiscard]] const FileAccess &files() const { return m_files; }

private:
    const FileAccess &m_files;
    std::shared_ptr<const containers::ArchiveReader> m_archive;
};

} // namespace dogear::library::detail
