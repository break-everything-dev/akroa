// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/catalog/CatalogTypes.h>
#include <dogear/core/Result.h>

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <functional>
#include <memory>

class QObject;

namespace dogear::catalog {

class HttpClient;

/// One entry of an IA item's `files` list. Every field but name is optional.
struct ArchiveFile {
    QString name;   ///< path inside the item; may contain '/'
    QString format; ///< "64Kbps MP3", "ZIP", "JPEG" ...
    QString source; ///< original / derivative / metadata
    qint64 sizeBytes = -1;
    QByteArray md5; ///< lower-case hex, may be empty
    QByteArray sha1;
    QByteArray crc32;
    qint64 durationMs = -1; ///< from `length`: "mm:ss" or decimal seconds
    QString track;
    QString original;
    bool isPrivate = false;
};

/// The parts of `archive.org/metadata/{id}` the catalogue uses.
struct ArchiveItem {
    QString identifier;
    QString title;
    QStringList creators;
    QStringList subjects; ///< "a; b" strings are split
    QStringList collections;
    QStringList languages;
    QString callNumber; ///< the LibriVox project id on LibriVox items
    qint64 lastUpdatedSecs = -1;
    bool isDownloadable = true; ///< false for dark / nodownload items
    QList<ArchiveFile> files;
};

/// Reads Internet Archive item metadata and picks the download artefact for
/// a LibriVox book (research §3.4–3.6). Thread-confined.
class InternetArchiveResolver final
{
public:
    using ItemCallback = std::function<void(const Result<ArchiveItem> &)>;
    static constexpr qint64 MinRequestIntervalMs = 250;

    /// @p http must outlive the resolver.
    explicit InternetArchiveResolver(
        HttpClient &http, QUrl archiveBase = QUrl(QStringLiteral("https://archive.org/")));
    ~InternetArchiveResolver();
    InternetArchiveResolver(const InternetArchiveResolver &) = delete;
    InternetArchiveResolver &operator=(const InternetArchiveResolver &) = delete;

    /// Fetches and parses the item. Same callback contract as
    /// CatalogProvider. A non-existent item fails with NotFound.
    RequestId fetchItem(const QString &identifier, QObject *context, ItemCallback done);
    void cancel(RequestId request);

    [[nodiscard]] static QUrl metadataUrl(const QUrl &archiveBase, const QString &identifier);
    [[nodiscard]] static QUrl downloadUrl(const QUrl &archiveBase, const QString &identifier,
                                          const QString &fileName);
    [[nodiscard]] static QUrl coverUrl(const QUrl &archiveBase, const QString &identifier);
    /// The identifier in a details / download / compress / metadata URL.
    [[nodiscard]] static QString identifierFromUrl(const QUrl &url);
    /// Tolerates large responses with many irrelevant formats, string-or-
    /// array fields, string-typed numbers and mixed `length` formats.
    [[nodiscard]] static Result<ArchiveItem> parseMetadata(const QByteArray &json);
    /// The on-the-fly ZIP (`/compress/...`): no size, no checksum,
    /// resumability unknown. Built from the identifier when @p compressUrl
    /// is empty.
    [[nodiscard]] static CatalogArtefact compressArtefact(const QUrl &archiveBase,
                                                          const QString &identifier,
                                                          const QUrl &compressUrl,
                                                          qint64 estimatedSizeBytes);
    /// Best first: the stored `<id>_64kb_mp3.zip` (size, MD5, resumable)
    /// when listed and downloadable, then @p fallback when it has a URL.
    [[nodiscard]] static QList<CatalogArtefact> bookArtefacts(const ArchiveItem &item,
                                                              const QUrl &archiveBase,
                                                              const CatalogArtefact &fallback);

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace dogear::catalog
