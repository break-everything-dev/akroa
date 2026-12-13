// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/containers/ArchiveReader.h>

#include "ArchiveDirectory.h"
#include "ByteSource.h"
#include "FormatDetection.h"
#include "LibarchiveBackend.h"
#include "Logging.h"
#include "ZipArchive.h"

namespace dogear::containers {

ArchiveReader::ArchiveReader(std::shared_ptr<ByteSource> source,
                             std::shared_ptr<const ArchiveDirectory> directory, Config config)
    : m_source(std::move(source))
    , m_directory(std::move(directory))
    , m_config(std::move(config))
{
}

Result<ArchiveReader> ArchiveReader::open(std::unique_ptr<QIODevice> device, const Config &config,
                                          const QString &fileNameHint)
{
    Result<std::shared_ptr<ByteSource>> source = ByteSource::adopt(std::move(device));
    if (!source)
        return source.error();

    const ArchiveFormat format = detectFormat(*source.value(), fileNameHint);
    if (format == ArchiveFormat::None) {
        if (looksLikeArchive(fileNameHint)) {
            return makeError(ErrorCode::Corrupt,
                             QStringLiteral("The file is named like an archive but its content "
                                            "is not one (damaged or incomplete?)"));
        }
        return makeError(ErrorCode::Unsupported, QStringLiteral("Not a recognised archive"));
    }
    if (!isFormatSupported(format)) {
        warnUnsupportedFormatOnce(format);
        return makeError(ErrorCode::Unsupported,
                         QStringLiteral("%1 archives cannot be read by this build")
                             .arg(formatName(format)));
    }

    Result<ArchiveDirectory> directory
        = format == ArchiveFormat::Zip
        ? zip::readDirectory(*source.value(), config)
        : libarchivebackend::readDirectory(*source.value(), format, config);
    if (!directory) {
        qCDebug(lcContainers) << "Cannot read" << format << "archive" << fileNameHint << ':'
                              << directory.error();
        return directory.error();
    }
    qCDebug(lcContainers) << "Opened" << format << "archive" << fileNameHint << "with"
                          << directory->entries.size() << "entries";
    return ArchiveReader(std::move(source).value(),
                         std::make_shared<const ArchiveDirectory>(std::move(directory).value()),
                         config);
}

Result<ArchiveReader> ArchiveReader::attach(std::unique_ptr<QIODevice> device,
                                            std::shared_ptr<const ArchiveDirectory> directory,
                                            const Config &config)
{
    if (!directory)
        return makeError(ErrorCode::InvalidArgument, QStringLiteral("No archive directory"));
    Result<std::shared_ptr<ByteSource>> source = ByteSource::adopt(std::move(device));
    if (!source)
        return source.error();
    if (source.value()->size() != directory->sourceSizeBytes) {
        return makeError(ErrorCode::Conflict,
                         QStringLiteral("The archive changed since its directory was read"));
    }
    return ArchiveReader(std::move(source).value(), std::move(directory), config);
}

ArchiveFormat ArchiveReader::format() const
{
    return m_directory->format;
}

const QList<ArchiveEntry> &ArchiveReader::entries() const
{
    return m_directory->entries;
}

int ArchiveReader::skippedEntryCount() const
{
    return m_directory->skippedEntries;
}

std::optional<ArchiveEntry> ArchiveReader::entry(const QString &path) const
{
    const auto found = m_directory->indexByPath.constFind(path);
    if (found == m_directory->indexByPath.cend())
        return std::nullopt;
    return m_directory->entries.at(found.value());
}

Result<std::unique_ptr<QIODevice>> ArchiveReader::openEntry(const QString &path) const
{
    const auto found = m_directory->indexByPath.constFind(path);
    if (found == m_directory->indexByPath.cend())
        return makeError(ErrorCode::NotFound, QStringLiteral("No such entry in the archive"));
    const int index = found.value();
    if (m_directory->entries.at(index).isDirectory) {
        return makeError(ErrorCode::InvalidArgument,
                         QStringLiteral("The entry is a directory"));
    }
    if (m_directory->format == ArchiveFormat::Zip)
        return zip::openEntry(m_source, *m_directory, index, m_config);
    return libarchivebackend::openEntry(m_source, *m_directory, index, m_config);
}

std::shared_ptr<const ArchiveDirectory> ArchiveReader::directory() const
{
    return m_directory;
}

} // namespace dogear::containers
