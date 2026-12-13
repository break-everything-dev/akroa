// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/catalog/CatalogProvider.h>

#include <QJsonObject>
#include <QUrl>

#include <functional>
#include <memory>

namespace dogear::catalog {

class HttpClient;

struct LibriVoxConfig {
    QUrl apiBase{QStringLiteral("https://librivox.org/api/feed/")};
    QUrl archiveBase{QStringLiteral("https://archive.org/")};
    /// Books per page when the query does not say (API default 50, max 500).
    int pageSize = 50;
    /// Spacing between LibriVox API requests. LibriVox is run by volunteers
    /// and asks clients to be gentle (research §2.13).
    qint64 minRequestIntervalMs = 1000;
};

/// LibriVox catalogue (OB-9, OB-22), with the Internet Archive item behind
/// each book used for checksummed downloads (research §4.2 "composite").
///
/// Search: title prefix ("^" search), exact author last name, exact genre
/// name, newest (by project id). Language and free-text search are not
/// offered by the API. Unfinished projects are filtered out. HTTP 429 and
/// Retry-After are honoured. See CatalogProvider for the async contract.
class LibriVoxProvider final : public CatalogProvider
{
public:
    static constexpr int MaxPageSize = 500;
    /// LibriVox's own rule of thumb for 64 kbps ZIP size (research §2.7).
    static constexpr qint64 ZipBytesPerSecondOfAudio = 8000;

    /// @p http must outlive the provider.
    explicit LibriVoxProvider(HttpClient &http, LibriVoxConfig config = {});
    ~LibriVoxProvider() override;
    LibriVoxProvider(const LibriVoxProvider &) = delete;
    LibriVoxProvider &operator=(const LibriVoxProvider &) = delete;

    [[nodiscard]] QString id() const override;
    [[nodiscard]] CatalogCapabilities capabilities() const override;
    RequestId search(const CatalogQuery &query, QObject *context, PageCallback done) override;
    RequestId bookDetail(const QString &bookId, QObject *context, BookCallback done) override;
    /// Best first: the stored, checksummed `<id>_64kb_mp3.zip` when the IA
    /// item has one, then LibriVox's on-the-fly ZIP (size and checksum
    /// unknown). If IA metadata cannot be fetched only the latter is offered.
    RequestId downloadArtefacts(const CatalogBook &book, QObject *context,
                                ArtefactsCallback done) override;
    void cancel(RequestId request) override;

    using AuthorsCallback = std::function<void(const Result<QList<CatalogAuthor>> &)>;
    /// LibriVox authors with exactly this last name.
    RequestId findAuthors(const QString &lastName, QObject *context, AuthorsCallback done);

    // Pure functions: public for tests and for parsing cached responses.

    /// Unsupported for Language and FreeText; InvalidArgument for empty text.
    [[nodiscard]] static Result<QUrl> searchUrl(const LibriVoxConfig &config,
                                                const CatalogQuery &query, int offset, int limit);
    [[nodiscard]] static QUrl detailUrl(const LibriVoxConfig &config, const QString &bookId);
    [[nodiscard]] static QUrl authorsUrl(const LibriVoxConfig &config, const QString &lastName);
    /// A page of an `audiobooks` response. 404 with an error body is an
    /// empty last page; fewer books than @p limit means the end.
    [[nodiscard]] static Result<CatalogPage> parseBooksPage(const QByteArray &json, int httpStatus,
                                                            int offset, int limit);
    [[nodiscard]] static CatalogBook parseBook(const QJsonObject &object);
    [[nodiscard]] static Result<QList<CatalogAuthor>> parseAuthors(const QByteArray &json,
                                                                   int httpStatus);

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace dogear::catalog
