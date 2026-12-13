// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/containers/Config.h>
#include <dogear/core/ports/FileAccess.h>
#include <dogear/core/ports/MediaOpener.h>

#include <QMutex>

#include <memory>
#include <vector>

namespace dogear::containers {

class ArchiveReader;
struct ArchiveDirectory;

/// The MediaOpener of the application: plain files through FileAccess,
/// archive entries through ArchiveReader.
///
///     LocalFileAccess files;
///     ContainerMediaOpener opener(files, config);
///     if (auto url = opener.directUrl(locator))
///         player.setSource(*url);
///     else if (auto device = opener.open(locator))
///         player.setSourceDevice(device.value().get());   // keep the device alive
///
/// Parsed archive directories are cached (Config::directoryCacheCapacity,
/// least recently used first out), keyed by the archive's URL, size and
/// modification time, so playing track after track of one archive parses
/// it once. Every open() stats the archive; a changed size or time discards
/// the cached directory. The cache holds no open file handles.
///
/// An entry path may reach into an archive inside the archive:
/// `outer.zip` + `"discs/disc1.zip/01.mp3"`, up to MaxNestingDepth levels.
///
/// Thread-safe. The FileAccess must outlive this object.
class ContainerMediaOpener final : public MediaOpener
{
public:
    /// Archives inside archives are followed this many levels deep.
    static constexpr int MaxNestingDepth = 3;

    struct CacheStatistics {
        qint64 hits = 0;   ///< Archive opens served from a cached directory.
        qint64 misses = 0; ///< Archive opens that had to parse the directory.
    };

    explicit ContainerMediaOpener(const FileAccess &files, Config config = {});
    ~ContainerMediaOpener() override;

    /// Replaces the configuration (the app calls this when settings change)
    /// and empties the directory cache. Devices already open keep the
    /// configuration they were opened with.
    void setConfig(Config config);
    [[nodiscard]] Config config() const;

    /// The locator's URL when the audio engine can open it by itself: a
    /// plain file or stream whose scheme is in Config::directUrlSchemes.
    /// nullopt for archive entries and for every other scheme.
    [[nodiscard]] std::optional<QUrl> directUrl(const MediaLocator &locator) const override;

    /// A read-only, seekable device at position 0. For archive entries it is
    /// an ArchiveEntryDevice. Remote (http/https) locators are not opened
    /// here: they fail with ErrorCode::Unsupported; use directUrl().
    [[nodiscard]] Result<std::unique_ptr<QIODevice>>
    open(const MediaLocator &locator) const override;

    void clearCache();
    [[nodiscard]] CacheStatistics cacheStatistics() const;

private:
    struct CachedDirectory;

    [[nodiscard]] Result<ArchiveReader> readerFor(std::unique_ptr<QIODevice> device,
                                                  const FileEntry &archive,
                                                  const QString &innerPath,
                                                  const Config &config) const;
    [[nodiscard]] std::shared_ptr<const ArchiveDirectory>
    cachedDirectory(const FileEntry &archive, const QString &innerPath) const;
    void remember(const FileEntry &archive, const QString &innerPath,
                  std::shared_ptr<const ArchiveDirectory> directory, int capacity) const;
    void forget(const FileEntry &archive, const QString &innerPath) const;

    const FileAccess &m_files;
    mutable QMutex m_mutex;
    Config m_config;                                 // guarded by m_mutex
    mutable std::vector<CachedDirectory> m_cache;    // guarded by m_mutex, most recent first
    mutable CacheStatistics m_statistics;            // guarded by m_mutex
};

} // namespace dogear::containers
