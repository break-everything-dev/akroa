// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/containers/ContainerMediaOpener.h>

#include "Logging.h"

#include <dogear/containers/ArchiveFormat.h>
#include <dogear/containers/ArchiveReader.h>

#include <QMutexLocker>

#include <algorithm>

namespace dogear::containers {

/// One remembered directory. An archive inside an archive is keyed by the
/// outer file plus the path of the inner archive.
struct ContainerMediaOpener::CachedDirectory {
    QUrl url;
    QString innerPath;
    qint64 sizeBytes = -1;
    QDateTime modified;
    std::shared_ptr<const ArchiveDirectory> directory;

    [[nodiscard]] bool isFor(const FileEntry &archive, const QString &inner) const
    {
        return url == archive.url && innerPath == inner;
    }
    [[nodiscard]] bool isCurrentFor(const FileEntry &archive) const
    {
        return sizeBytes == archive.sizeBytes && modified == archive.modified;
    }
};

ContainerMediaOpener::ContainerMediaOpener(const FileAccess &files, Config config)
    : m_files(files)
    , m_config(std::move(config))
{
}

ContainerMediaOpener::~ContainerMediaOpener() = default;

void ContainerMediaOpener::setConfig(Config config)
{
    const QMutexLocker locker(&m_mutex);
    m_config = std::move(config);
    m_cache.clear();
}

Config ContainerMediaOpener::config() const
{
    const QMutexLocker locker(&m_mutex);
    return m_config;
}

void ContainerMediaOpener::clearCache()
{
    const QMutexLocker locker(&m_mutex);
    m_cache.clear();
}

ContainerMediaOpener::CacheStatistics ContainerMediaOpener::cacheStatistics() const
{
    const QMutexLocker locker(&m_mutex);
    return m_statistics;
}

std::optional<QUrl> ContainerMediaOpener::directUrl(const MediaLocator &locator) const
{
    if (!locator.isValid() || locator.isArchiveEntry())
        return std::nullopt;
    const QMutexLocker locker(&m_mutex);
    if (!m_config.directUrlSchemes.contains(locator.container.scheme(), Qt::CaseInsensitive))
        return std::nullopt;
    return locator.container;
}

std::shared_ptr<const ArchiveDirectory>
ContainerMediaOpener::cachedDirectory(const FileEntry &archive, const QString &innerPath) const
{
    const QMutexLocker locker(&m_mutex);
    const auto found = std::find_if(m_cache.begin(), m_cache.end(),
                                    [&](const CachedDirectory &cached) {
                                        return cached.isFor(archive, innerPath);
                                    });
    if (found == m_cache.end())
        return nullptr;
    if (!found->isCurrentFor(archive)) {
        // The file was replaced or modified: everything known about it,
        // including archives nested in it, is stale.
        std::erase_if(m_cache,
                      [&](const CachedDirectory &cached) { return cached.url == archive.url; });
        return nullptr;
    }
    std::rotate(m_cache.begin(), found, found + 1); // Most recently used first.
    return m_cache.front().directory;
}

void ContainerMediaOpener::remember(const FileEntry &archive, const QString &innerPath,
                                    std::shared_ptr<const ArchiveDirectory> directory,
                                    int capacity) const
{
    const QMutexLocker locker(&m_mutex);
    std::erase_if(m_cache, [&](const CachedDirectory &cached) {
        return cached.isFor(archive, innerPath);
    });
    if (capacity <= 0)
        return;
    CachedDirectory cached;
    cached.url = archive.url;
    cached.innerPath = innerPath;
    cached.sizeBytes = archive.sizeBytes;
    cached.modified = archive.modified;
    cached.directory = std::move(directory);
    m_cache.insert(m_cache.begin(), std::move(cached));
    if (m_cache.size() > size_t(capacity))
        m_cache.resize(size_t(capacity));
}

void ContainerMediaOpener::forget(const FileEntry &archive, const QString &innerPath) const
{
    const QMutexLocker locker(&m_mutex);
    std::erase_if(m_cache, [&](const CachedDirectory &cached) {
        return cached.isFor(archive, innerPath);
    });
}

Result<ArchiveReader> ContainerMediaOpener::readerFor(std::unique_ptr<QIODevice> device,
                                                      const FileEntry &archive,
                                                      const QString &innerPath,
                                                      const Config &config) const
{
    const QString name = innerPath.isEmpty() ? archive.name : innerPath;
    if (std::shared_ptr<const ArchiveDirectory> directory = cachedDirectory(archive, innerPath)) {
        Result<ArchiveReader> attached
            = ArchiveReader::attach(std::move(device), std::move(directory), config);
        if (attached) {
            const QMutexLocker locker(&m_mutex);
            ++m_statistics.hits;
        } else {
            forget(archive, innerPath);
        }
        return attached;
    }

    Result<ArchiveReader> opened = ArchiveReader::open(std::move(device), config, name);
    if (opened) {
        remember(archive, innerPath, opened->directory(), config.directoryCacheCapacity);
        const QMutexLocker locker(&m_mutex);
        ++m_statistics.misses;
    }
    return opened;
}

Result<std::unique_ptr<QIODevice>> ContainerMediaOpener::open(const MediaLocator &locator) const
{
    if (!locator.isValid())
        return makeError(ErrorCode::InvalidArgument, QStringLiteral("Invalid media locator"));
    if (!m_files.canHandle(locator.container)) {
        if (locator.isRemote()) {
            return makeError(ErrorCode::Unsupported,
                             QStringLiteral("Remote media is opened by the audio engine; "
                                            "use directUrl()"));
        }
        return makeError(ErrorCode::Unsupported,
                         QStringLiteral("No file access for URL scheme '%1'")
                             .arg(locator.container.scheme()));
    }
    if (!locator.isArchiveEntry())
        return m_files.openRead(locator.container);

    const Config config = this->config();
    const Result<FileEntry> archive = m_files.stat(locator.container);
    if (!archive)
        return archive.error();

    // Walk into the archive, and from there into archives nested in it:
    // at each level the longest part of the remaining path that names a
    // file entry is opened.
    Result<std::unique_ptr<QIODevice>> device = m_files.openRead(locator.container);
    QString innerPath;                       // Path of the archive `device` is, within the file.
    QString remaining = locator.entryPath;   // What is still to be resolved inside it.
    for (int depth = 0; depth <= MaxNestingDepth; ++depth) {
        if (!device)
            return device.error();
        Result<ArchiveReader> reader
            = readerFor(std::move(device).value(), archive.value(), innerPath, config);
        if (!reader)
            return reader.error();
        if (reader->entry(remaining))
            return reader->openEntry(remaining);

        // Not an entry of this archive: maybe a path through a nested one.
        qsizetype split = remaining.lastIndexOf(QLatin1Char('/'));
        while (split > 0) {
            const QString head = remaining.left(split);
            const std::optional<ArchiveEntry> nested = reader->entry(head);
            if (nested && !nested->isDirectory && looksLikeArchive(head))
                break;
            split = remaining.lastIndexOf(QLatin1Char('/'), split - 1);
        }
        if (split <= 0)
            return makeError(ErrorCode::NotFound, QStringLiteral("No such entry in the archive"));

        const QString head = remaining.left(split);
        device = reader->openEntry(head);
        innerPath = innerPath.isEmpty() ? head : innerPath + QLatin1Char('/') + head;
        remaining = remaining.mid(split + 1);
    }
    return makeError(ErrorCode::Unsupported,
                     QStringLiteral("Archives are nested more than %1 levels deep")
                         .arg(MaxNestingDepth));
}

} // namespace dogear::containers
