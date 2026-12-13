// SPDX-License-Identifier: GPL-3.0-or-later
#include "BookSource.h"

using namespace Qt::StringLiterals;

namespace dogear::library::detail {

BookSource::BookSource(const FileAccess &files)
    : m_files(files)
{
}

BookSource::BookSource(const FileAccess &files,
                       std::shared_ptr<const containers::ArchiveReader> archive)
    : m_files(files)
    , m_archive(std::move(archive))
{
}

Result<std::unique_ptr<QIODevice>> BookSource::open(const CandidateFile &file) const
{
    if (m_archive)
        return m_archive->openEntry(file.path);
    return m_files.openRead(file.url);
}

Result<QByteArray> BookSource::read(const CandidateFile &file, qint64 maxBytes) const
{
    if (file.sizeBytes > maxBytes)
        return makeError(ErrorCode::InvalidArgument, u"file too large"_s);
    auto device = open(file);
    if (!device)
        return device.error();
    QByteArray bytes = device.value()->read(maxBytes + 1);
    if (bytes.size() > maxBytes)
        return makeError(ErrorCode::InvalidArgument, u"file too large"_s);
    return bytes;
}

} // namespace dogear::library::detail
