// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/catalog/CatalogTypes.h>
#include <dogear/core/Book.h>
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

struct LinkResolverConfig {
    /// ADR-018: Wikidata is a third party. Off until the user agreed once;
    /// while off every call fails at once with PermissionDenied.
    bool thirdPartyLookupsAllowed = false;
    /// Wikipedia languages in order of preference (UI language first, BCP-47
    /// or ISO 639). English is always tried last.
    QStringList languages{QStringLiteral("en")};
    QUrl wikidataBase{QStringLiteral("https://www.wikidata.org/")};
};

/// Links and identifiers found on one Wikidata entity.
struct EntityLinks {
    QString qid;
    QString label; ///< in the first preferred language that has one
    /// Encyclopaedia and catalogue links first, then social profiles
    /// (ADR-022). At most one link per kind.
    QList<Link> links;
    ExternalIds externalIds;
};

/// Author and book links from Wikidata (OB-20, OB-21, ADR-022).
///
/// Only from an identified entity: a QID, or an exact external identifier
/// (LibriVox author id P1899, Gutenberg ebook id P2034) that resolves to
/// exactly one entity. No name searching. Same callback contract as
/// CatalogProvider. Thread-confined.
class LinkResolver final
{
public:
    using LinksCallback = std::function<void(const Result<EntityLinks> &)>;
    static constexpr qint64 MinRequestIntervalMs = 500;

    /// @p http must outlive the resolver.
    explicit LinkResolver(HttpClient &http, LinkResolverConfig config = {});
    ~LinkResolver();
    LinkResolver(const LinkResolver &) = delete;
    LinkResolver &operator=(const LinkResolver &) = delete;

    void setConfig(LinkResolverConfig config);
    [[nodiscard]] const LinkResolverConfig &config() const;

    RequestId linksForEntity(const QString &qid, QObject *context, LinksCallback done);
    /// Via P1899. Zero matches: NotFound; several: Conflict (no link).
    RequestId linksForLibriVoxAuthor(const QString &librivoxAuthorId, QObject *context,
                                     LinksCallback done);
    /// Via P2034, for a book's Wikipedia page in the user's language.
    RequestId linksForGutenbergEbook(const QString &ebookId, QObject *context, LinksCallback done);
    void cancel(RequestId request);

    [[nodiscard]] static QUrl entityDataUrl(const QUrl &wikidataBase, const QString &qid);
    [[nodiscard]] static QUrl externalIdSearchUrl(const QUrl &wikidataBase, const QString &property,
                                                  const QString &value);
    /// The single QID of a `haswbstatement` search response.
    [[nodiscard]] static Result<QString> parseExternalIdSearch(const QByteArray &json);
    /// Builds links from `Special:EntityData/{qid}.json`. Deprecated
    /// statements and statements with an end time (P582) are skipped;
    /// preferred rank wins.
    [[nodiscard]] static Result<EntityLinks>
    linksFromEntityJson(const QByteArray &json, const QString &qid, const QStringList &languages);

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace dogear::catalog
