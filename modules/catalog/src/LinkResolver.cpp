// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/catalog/LinkResolver.h>

#include "Completion.h"
#include "FetchQueue.h"
#include "Logging.h"
#include "Parse.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>

#include <algorithm>
#include <iterator>

namespace dogear::catalog {

using namespace Qt::StringLiterals;

namespace {

constexpr QLatin1StringView EndTimeProperty{"P582"};
constexpr QLatin1StringView MaxLagSeconds{"5"};
constexpr QLatin1StringView SearchLimit{"2"}; // two hits are enough to see ambiguity

/// A link built as prefix + value + suffix (research metadata §5.4 templates).
struct TemplateLink {
    QLatin1StringView property;
    LinkKind kind;
    QLatin1StringView prefix;
    QLatin1StringView suffix;
};

constexpr TemplateLink CatalogueTemplates[] = {
    {QLatin1StringView("P1899"), LinkKind::LibriVox,
     QLatin1StringView("https://librivox.org/author/"), QLatin1StringView("")},
    {QLatin1StringView("P2963"), LinkKind::Goodreads,
     QLatin1StringView("https://www.goodreads.com/author/show/"), QLatin1StringView("")},
    {QLatin1StringView("P1938"), LinkKind::ProjectGutenberg,
     QLatin1StringView("https://www.gutenberg.org/ebooks/author/"), QLatin1StringView("")},
    {QLatin1StringView("P2034"), LinkKind::ProjectGutenberg,
     QLatin1StringView("https://www.gutenberg.org/ebooks/"), QLatin1StringView("")},
};

constexpr TemplateLink SocialTemplates[] = {
    {QLatin1StringView("P2002"), LinkKind::X, QLatin1StringView("https://x.com/"),
     QLatin1StringView("")},
    {QLatin1StringView("P2013"), LinkKind::Facebook, QLatin1StringView("https://www.facebook.com/"),
     QLatin1StringView("")},
    {QLatin1StringView("P2003"), LinkKind::Instagram,
     QLatin1StringView("https://www.instagram.com/"), QLatin1StringView("/")},
    {QLatin1StringView("P2397"), LinkKind::YouTube,
     QLatin1StringView("https://www.youtube.com/channel/"), QLatin1StringView("")},
};

bool isQid(const QString &qid)
{
    static const QRegularExpression pattern(u"^Q[1-9]\\d*$"_s);
    return pattern.match(qid).hasMatch();
}

bool isPlainIdentifier(const QString &value)
{
    static const QRegularExpression pattern(u"^[A-Za-z0-9._-]{1,64}$"_s);
    return pattern.match(value).hasMatch();
}

Error optInError()
{
    return makeError(ErrorCode::PermissionDenied,
                     u"Wikidata lookups are off until the user allows third-party lookups"_s);
}

/// The value of the best statement: not deprecated, not ended (P582),
/// preferred rank first.
QString bestValue(const QJsonObject &claims, QLatin1StringView property)
{
    const QJsonArray statements = claims.value(property).toArray();
    QString normal;
    for (const QJsonValue &entry : statements) {
        const QJsonObject statement = entry.toObject();
        const QString rank = statement.value(u"rank"_s).toString();
        if (rank == "deprecated"_L1)
            continue;
        if (statement.value(u"qualifiers"_s).toObject().contains(EndTimeProperty))
            continue;
        const QJsonObject snak = statement.value(u"mainsnak"_s).toObject();
        if (snak.value(u"snaktype"_s).toString() != "value"_L1)
            continue;
        const QJsonValue value = snak.value(u"datavalue"_s).toObject().value(u"value"_s);
        const QString text = value.isString() ? value.toString().trimmed() : QString();
        if (text.isEmpty())
            continue;
        if (rank == "preferred"_L1)
            return text;
        if (normal.isEmpty())
            normal = text;
    }
    return normal;
}

QUrl templateUrl(const TemplateLink &t, const QString &value)
{
    const QString encoded = QString::fromLatin1(QUrl::toPercentEncoding(value));
    const QUrl url(t.prefix + encoded + t.suffix, QUrl::StrictMode);
    return url.isValid() ? url : QUrl();
}

QStringList languageChain(const QStringList &languages)
{
    QStringList chain;
    for (const QString &language : languages) {
        const QString full = language.trimmed().toLower().replace(u'_', u'-');
        if (full.isEmpty())
            continue;
        if (!chain.contains(full))
            chain.append(full);
        const QString primary = full.section(u'-', 0, 0);
        if (!chain.contains(primary))
            chain.append(primary);
    }
    if (!chain.contains("en"_L1))
        chain.append(u"en"_s);
    return chain;
}

QUrl wikipediaUrl(const QJsonObject &sitelinks, const QStringList &chain)
{
    static const QRegularExpression validLanguage(u"^[a-z]{2,3}(-[a-z0-9]+)*$"_s);
    for (const QString &language : chain) {
        if (!validLanguage.match(language).hasMatch())
            continue;
        QString site = language;
        site.replace(u'-', u'_');
        const QJsonObject link = sitelinks.value(site + u"wiki"_s).toObject();
        const QString title = link.value(u"title"_s).toString();
        if (title.isEmpty())
            continue;
        const QUrl given(link.value(u"url"_s).toString(), QUrl::StrictMode);
        if (given.isValid() && given.scheme() == "https"_L1
            && given.host().endsWith(".wikipedia.org"_L1))
            return given;
        QUrl built;
        built.setScheme(u"https"_s);
        built.setHost(language + u".wikipedia.org"_s);
        built.setPath(u"/wiki/"_s + QString(title).replace(u' ', u'_'), QUrl::DecodedMode);
        if (built.isValid())
            return built;
    }
    return {};
}

QUrl openLibraryUrl(const QString &value)
{
    QString kind;
    if (value.endsWith(u'A'))
        kind = u"authors"_s;
    else if (value.endsWith(u'W'))
        kind = u"works"_s;
    else if (value.endsWith(u'M'))
        kind = u"books"_s;
    if (kind.isEmpty() || !isPlainIdentifier(value))
        return {};
    return QUrl(u"https://openlibrary.org/"_s + kind + QLatin1Char('/') + value);
}

QUrl mastodonUrl(QString value)
{
    if (value.startsWith(u'@'))
        value.remove(0, 1);
    const QStringList parts = value.split(u'@');
    if (parts.size() != 2 || parts.at(0).isEmpty() || parts.at(1).isEmpty())
        return {};
    const QString user = QString::fromLatin1(QUrl::toPercentEncoding(parts.at(0)));
    const QUrl url(u"https://"_s + parts.at(1) + u"/@"_s + user, QUrl::StrictMode);
    if (!url.isValid() || url.host() != parts.at(1).toLower())
        return {};
    return url;
}

void appendTemplates(EntityLinks &out, const QJsonObject &claims, const TemplateLink *begin,
                     const TemplateLink *end)
{
    for (const TemplateLink *t = begin; t != end; ++t) {
        const QString value = bestValue(claims, t->property);
        if (value.isEmpty())
            continue;
        const bool alreadyHaveKind = std::any_of(out.links.cbegin(), out.links.cend(),
                                                 [t](const Link &l) { return l.kind == t->kind; });
        const QUrl url = templateUrl(*t, value);
        if (url.isValid() && !alreadyHaveKind)
            out.links.append(parse::makeLink(t->kind, url));
    }
}

} // namespace

struct LinkResolver::Private {
    Private(HttpClient &http, LinkResolverConfig cfg)
        : config(std::move(cfg))
        , queue(http, MinRequestIntervalMs)
    {
    }

    void fetchEntity(RequestId id, const QString &qid, const Completion<EntityLinks> &complete)
    {
        HttpRequest request;
        request.url = entityDataUrl(config.wikidataBase, qid);
        const QStringList languages = config.languages;
        queue.enqueue(id, request, [complete, qid, languages](Result<HttpResponse> r) {
            if (!r) {
                complete(r.error());
                return;
            }
            if (r->statusCode == parse::http::NotFound) {
                complete(makeError(ErrorCode::NotFound, u"no such Wikidata entity"_s));
                return;
            }
            if (r->statusCode != parse::http::Ok) {
                complete(makeError(ErrorCode::Network,
                                   u"Wikidata answered HTTP %1"_s.arg(r->statusCode)));
                return;
            }
            complete(linksFromEntityJson(r->body, qid, languages));
        });
    }

    RequestId viaExternalId(const QString &property, const QString &value, QObject *context,
                            LinksCallback done)
    {
        const RequestId id = FetchQueue::nextId();
        const Completion<EntityLinks> complete(context, std::move(done));
        if (!config.thirdPartyLookupsAllowed) {
            complete(optInError());
            return id;
        }
        if (!isPlainIdentifier(value.trimmed())) {
            complete(makeError(ErrorCode::InvalidArgument, u"not an identifier"_s));
            return id;
        }
        HttpRequest request;
        request.url = externalIdSearchUrl(config.wikidataBase, property, value.trimmed());
        queue.enqueue(id, request, [this, id, complete](Result<HttpResponse> r) {
            if (!r) {
                complete(r.error());
                return;
            }
            if (r->statusCode != parse::http::Ok) {
                complete(makeError(ErrorCode::Network,
                                   u"Wikidata answered HTTP %1"_s.arg(r->statusCode)));
                return;
            }
            const Result<QString> qid = parseExternalIdSearch(r->body);
            if (!qid) {
                complete(qid.error());
                return;
            }
            fetchEntity(id, qid.value(), complete); // same id: still cancellable
        });
        return id;
    }

    LinkResolverConfig config;
    FetchQueue queue;
};

LinkResolver::LinkResolver(HttpClient &http, LinkResolverConfig config)
    : d(std::make_unique<Private>(http, std::move(config)))
{
}

LinkResolver::~LinkResolver() = default;

void LinkResolver::setConfig(LinkResolverConfig config)
{
    d->config = std::move(config);
}

const LinkResolverConfig &LinkResolver::config() const
{
    return d->config;
}

RequestId LinkResolver::linksForEntity(const QString &qid, QObject *context, LinksCallback done)
{
    const RequestId id = FetchQueue::nextId();
    const Completion<EntityLinks> complete(context, std::move(done));
    if (!d->config.thirdPartyLookupsAllowed) {
        complete(optInError());
        return id;
    }
    if (!isQid(qid.trimmed())) {
        complete(makeError(ErrorCode::InvalidArgument, u"not a Wikidata item id"_s));
        return id;
    }
    d->fetchEntity(id, qid.trimmed(), complete);
    return id;
}

RequestId LinkResolver::linksForLibriVoxAuthor(const QString &librivoxAuthorId, QObject *context,
                                               LinksCallback done)
{
    return d->viaExternalId(u"P1899"_s, librivoxAuthorId, context, std::move(done));
}

RequestId LinkResolver::linksForGutenbergEbook(const QString &ebookId, QObject *context,
                                               LinksCallback done)
{
    return d->viaExternalId(u"P2034"_s, ebookId, context, std::move(done));
}

void LinkResolver::cancel(RequestId request)
{
    d->queue.cancel(request);
}

QUrl LinkResolver::entityDataUrl(const QUrl &wikidataBase, const QString &qid)
{
    return wikidataBase.resolved(QUrl(u"wiki/Special:EntityData/"_s + qid + u".json"_s));
}

QUrl LinkResolver::externalIdSearchUrl(const QUrl &wikidataBase, const QString &property,
                                       const QString &value)
{
    return parse::withQuery(
        wikidataBase.resolved(QUrl(u"w/api.php"_s)),
        {{u"action"_s, u"query"_s},
         {u"list"_s, u"search"_s},
         {u"srsearch"_s, u"haswbstatement:"_s + property + QLatin1Char('=') + value},
         {u"srnamespace"_s, u"0"_s},
         {u"srlimit"_s, QString(SearchLimit)},
         {u"format"_s, u"json"_s},
         {u"maxlag"_s, QString(MaxLagSeconds)}});
}

Result<QString> LinkResolver::parseExternalIdSearch(const QByteArray &json)
{
    const Result<QJsonObject> root = parse::jsonObject(json);
    if (!root)
        return root.error();
    if (root->contains(u"error"_s)) {
        const QString code = root->value(u"error"_s).toObject().value(u"code"_s).toString();
        return makeError(ErrorCode::Network, u"Wikidata refused the lookup: "_s + code);
    }
    const QJsonArray hits = root->value(u"query"_s).toObject().value(u"search"_s).toArray();
    if (hits.isEmpty())
        return makeError(ErrorCode::NotFound, u"no Wikidata entity has that identifier"_s);
    if (hits.size() > 1)
        return makeError(ErrorCode::Conflict, u"several Wikidata entities share that identifier"_s);
    const QString qid = hits.first().toObject().value(u"title"_s).toString();
    if (!isQid(qid))
        return makeError(ErrorCode::Parse, u"unexpected Wikidata search result"_s);
    return qid;
}

Result<EntityLinks> LinkResolver::linksFromEntityJson(const QByteArray &json, const QString &qid,
                                                      const QStringList &languages)
{
    const Result<QJsonObject> root = parse::jsonObject(json);
    if (!root)
        return root.error();
    const QJsonObject entities = root->value(u"entities"_s).toObject();
    if (entities.isEmpty())
        return makeError(ErrorCode::NotFound, u"no such Wikidata entity"_s);
    // A redirected id answers with the target's key.
    QJsonObject entity = entities.value(qid).toObject();
    if (entity.isEmpty())
        entity = entities.begin().value().toObject();
    if (entity.contains(u"missing"_s))
        return makeError(ErrorCode::NotFound, u"no such Wikidata entity"_s);

    EntityLinks out;
    out.qid = entity.value(u"id"_s).toString(qid);
    const QStringList chain = languageChain(languages);
    const QJsonObject labels = entity.value(u"labels"_s).toObject();
    for (const QString &language : chain) {
        out.label = labels.value(language).toObject().value(u"value"_s).toString();
        if (!out.label.isEmpty())
            break;
    }
    const QJsonObject claims = entity.value(u"claims"_s).toObject();

    const QUrl wikipedia = wikipediaUrl(entity.value(u"sitelinks"_s).toObject(), chain);
    if (wikipedia.isValid())
        out.links.append(parse::makeLink(LinkKind::Wikipedia, wikipedia));
    out.links.append(
        parse::makeLink(LinkKind::Wikidata, QUrl(u"https://www.wikidata.org/wiki/"_s + out.qid)));
    const QUrl website(bestValue(claims, QLatin1StringView("P856")), QUrl::StrictMode);
    if (website.isValid() && (website.scheme() == "https"_L1 || website.scheme() == "http"_L1))
        out.links.append(parse::makeLink(LinkKind::Website, website));

    appendTemplates(out, claims, std::begin(CatalogueTemplates),
                    std::begin(CatalogueTemplates) + 1);
    const QString openLibrary = bestValue(claims, QLatin1StringView("P648"));
    const QUrl openLibraryLink = openLibraryUrl(openLibrary);
    if (openLibraryLink.isValid())
        out.links.append(parse::makeLink(LinkKind::OpenLibrary, openLibraryLink));
    appendTemplates(out, claims, std::begin(CatalogueTemplates) + 1, std::end(CatalogueTemplates));
    appendTemplates(out, claims, std::begin(SocialTemplates), std::end(SocialTemplates));
    const QUrl mastodon = mastodonUrl(bestValue(claims, QLatin1StringView("P4033")));
    if (mastodon.isValid())
        out.links.append(parse::makeLink(LinkKind::Mastodon, mastodon));

    out.externalIds.insert(QString(externalid::Wikidata), out.qid);
    const QString librivox = bestValue(claims, QLatin1StringView("P1899"));
    if (!librivox.isEmpty())
        out.externalIds.insert(QString(externalid::LibriVox), librivox);
    if (openLibraryLink.isValid())
        out.externalIds.insert(QString(externalid::OpenLibrary), openLibrary);
    const QString gutenberg = bestValue(claims, QLatin1StringView("P2034"));
    if (!gutenberg.isEmpty())
        out.externalIds.insert(QString(externalid::Gutenberg), gutenberg);
    return out;
}

} // namespace dogear::catalog
