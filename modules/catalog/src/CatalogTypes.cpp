// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/catalog/CatalogTypes.h>

#include "Parse.h"

#include <QJsonArray>

#include <optional>

namespace dogear::catalog {

using namespace Qt::StringLiterals;

namespace {

struct LinkKindName {
    LinkKind kind;
    QLatin1StringView name;
};

constexpr LinkKindName LinkKindNames[] = {
    {LinkKind::Wikipedia, QLatin1StringView("wikipedia")},
    {LinkKind::Wikidata, QLatin1StringView("wikidata")},
    {LinkKind::Website, QLatin1StringView("website")},
    {LinkKind::X, QLatin1StringView("x")},
    {LinkKind::Facebook, QLatin1StringView("facebook")},
    {LinkKind::Instagram, QLatin1StringView("instagram")},
    {LinkKind::YouTube, QLatin1StringView("youtube")},
    {LinkKind::Mastodon, QLatin1StringView("mastodon")},
    {LinkKind::Goodreads, QLatin1StringView("goodreads")},
    {LinkKind::OpenLibrary, QLatin1StringView("openlibrary")},
    {LinkKind::LibriVox, QLatin1StringView("librivox")},
    {LinkKind::InternetArchive, QLatin1StringView("internetarchive")},
    {LinkKind::ProjectGutenberg, QLatin1StringView("gutenberg")},
    {LinkKind::TextSource, QLatin1StringView("textsource")},
    {LinkKind::Other, QLatin1StringView("other")},
};

QString linkKindName(LinkKind kind)
{
    for (const LinkKindName &entry : LinkKindNames) {
        if (entry.kind == kind)
            return entry.name;
    }
    return u"other"_s;
}

LinkKind linkKindFromName(const QString &name)
{
    for (const LinkKindName &entry : LinkKindNames) {
        if (entry.name == name)
            return entry.kind;
    }
    return LinkKind::Other;
}

QString urlText(const QUrl &url)
{
    return url.isValid() ? url.toString(QUrl::FullyEncoded) : QString();
}

QUrl urlFrom(const QJsonValue &value)
{
    const QString s = value.toString();
    return s.isEmpty() ? QUrl() : QUrl(s, QUrl::StrictMode);
}

QJsonObject idsToJson(const ExternalIds &ids)
{
    QJsonObject out;
    for (auto it = ids.cbegin(); it != ids.cend(); ++it)
        out.insert(it.key(), it.value());
    return out;
}

ExternalIds idsFromJson(const QJsonObject &json)
{
    ExternalIds ids;
    for (auto it = json.begin(); it != json.end(); ++it)
        ids.insert(it.key(), it.value().toString());
    return ids;
}

QJsonArray linksToJson(const QList<Link> &links)
{
    QJsonArray out;
    for (const Link &link : links) {
        out.append(QJsonObject{{u"kind"_s, linkKindName(link.kind)},
                               {u"url"_s, urlText(link.url)},
                               {u"label"_s, link.label}});
    }
    return out;
}

QList<Link> linksFromJson(const QJsonArray &json)
{
    QList<Link> links;
    for (const QJsonValue &value : json) {
        const QJsonObject o = value.toObject();
        links.append(parse::makeLink(linkKindFromName(o.value(u"kind"_s).toString()),
                                     urlFrom(o.value(u"url"_s)), o.value(u"label"_s).toString()));
    }
    return links;
}

QJsonArray authorsToJson(const QList<CatalogAuthor> &authors)
{
    QJsonArray out;
    for (const CatalogAuthor &a : authors) {
        out.append(QJsonObject{{u"id"_s, a.id},
                               {u"firstName"_s, a.firstName},
                               {u"lastName"_s, a.lastName},
                               {u"birth"_s, a.birthText},
                               {u"death"_s, a.deathText},
                               {u"externalIds"_s, idsToJson(a.externalIds)},
                               {u"links"_s, linksToJson(a.links)}});
    }
    return out;
}

QList<CatalogAuthor> authorsFromJson(const QJsonArray &json)
{
    QList<CatalogAuthor> authors;
    for (const QJsonValue &value : json) {
        const QJsonObject o = value.toObject();
        CatalogAuthor a;
        a.id = o.value(u"id"_s).toString();
        a.firstName = o.value(u"firstName"_s).toString();
        a.lastName = o.value(u"lastName"_s).toString();
        a.birthText = o.value(u"birth"_s).toString();
        a.deathText = o.value(u"death"_s).toString();
        a.externalIds = idsFromJson(o.value(u"externalIds"_s).toObject());
        a.links = linksFromJson(o.value(u"links"_s).toArray());
        authors.append(a);
    }
    return authors;
}

QJsonArray sectionsToJson(const QList<CatalogSection> &sections)
{
    QJsonArray out;
    for (const CatalogSection &s : sections) {
        QJsonArray readers;
        for (const CatalogReader &r : s.readers)
            readers.append(QJsonObject{{u"id"_s, r.id}, {u"name"_s, r.displayName}});
        out.append(QJsonObject{{u"index"_s, s.index},
                               {u"number"_s, s.number},
                               {u"id"_s, s.id},
                               {u"title"_s, s.title},
                               {u"durationMs"_s, QJsonValue(s.durationMs)},
                               {u"streamUrl"_s, urlText(s.streamUrl)},
                               {u"fileName"_s, s.fileName},
                               {u"language"_s, s.language},
                               {u"readers"_s, readers}});
    }
    return out;
}

QList<CatalogSection> sectionsFromJson(const QJsonArray &json)
{
    QList<CatalogSection> sections;
    for (const QJsonValue &value : json) {
        const QJsonObject o = value.toObject();
        CatalogSection s;
        s.index = o.value(u"index"_s).toInt();
        s.number = o.value(u"number"_s).toInt();
        s.id = o.value(u"id"_s).toString();
        s.title = o.value(u"title"_s).toString();
        s.durationMs = parse::integer(o.value(u"durationMs"_s), -1);
        s.streamUrl = urlFrom(o.value(u"streamUrl"_s));
        s.fileName = o.value(u"fileName"_s).toString();
        s.language = o.value(u"language"_s).toString();
        const QJsonArray readers = o.value(u"readers"_s).toArray();
        for (const QJsonValue &r : readers) {
            CatalogReader reader;
            reader.id = r.toObject().value(u"id"_s).toString();
            reader.displayName = r.toObject().value(u"name"_s).toString();
            s.readers.append(reader);
        }
        sections.append(s);
    }
    return sections;
}

QString knowledgeName(Knowledge k)
{
    switch (k) {
    case Knowledge::Yes:
        return u"yes"_s;
    case Knowledge::No:
        return u"no"_s;
    case Knowledge::Unknown:
        break;
    }
    return u"unknown"_s;
}

Knowledge knowledgeFromName(const QString &name)
{
    if (name == "yes"_L1)
        return Knowledge::Yes;
    if (name == "no"_L1)
        return Knowledge::No;
    return Knowledge::Unknown;
}

struct ArtefactKindName {
    CatalogArtefact::Kind kind;
    QLatin1StringView name;
};

constexpr ArtefactKindName ArtefactKindNames[] = {
    {CatalogArtefact::Kind::WholeBookZip, QLatin1StringView("zip")},
    {CatalogArtefact::Kind::Track, QLatin1StringView("track")},
    {CatalogArtefact::Kind::Audiobook, QLatin1StringView("audiobook")},
    {CatalogArtefact::Kind::Cover, QLatin1StringView("cover")},
};

} // namespace

QString CatalogAuthor::displayName() const
{
    const QString name = firstName.trimmed() + QLatin1Char(' ') + lastName.trimmed();
    return name.trimmed();
}

QJsonObject catalogBookToJson(const CatalogBook &book)
{
    return QJsonObject{
        {u"provider"_s, book.provider},
        {u"id"_s, book.id},
        {u"title"_s, book.title},
        {u"description"_s, book.description},
        {u"descriptionHtml"_s, book.descriptionHtml},
        {u"language"_s, book.language},
        {u"copyrightYear"_s, book.copyrightYear},
        {u"durationMs"_s, QJsonValue(book.durationMs)},
        {u"sectionCount"_s, book.sectionCount},
        {u"authors"_s, authorsToJson(book.authors)},
        {u"translators"_s, authorsToJson(book.translators)},
        {u"genres"_s, QJsonArray::fromStringList(book.genres)},
        {u"sections"_s, sectionsToJson(book.sections)},
        {u"pageUrl"_s, urlText(book.pageUrl)},
        {u"coverUrl"_s, urlText(book.coverUrl)},
        {u"coverThumbnailUrl"_s, urlText(book.coverThumbnailUrl)},
        {u"feedUrl"_s, urlText(book.feedUrl)},
        {u"wholeBookZipUrl"_s, urlText(book.wholeBookZipUrl)},
        {u"archiveIdentifier"_s, book.archiveIdentifier},
        {u"links"_s, linksToJson(book.links)},
        {u"externalIds"_s, idsToJson(book.externalIds)},
        {u"isComplete"_s, book.isComplete},
    };
}

Result<CatalogBook> catalogBookFromJson(const QJsonObject &json)
{
    CatalogBook book;
    book.provider = json.value(u"provider"_s).toString();
    book.id = json.value(u"id"_s).toString();
    if (book.provider.isEmpty() || book.id.isEmpty())
        return makeError(ErrorCode::Parse, u"book snapshot without provider or id"_s);
    book.title = json.value(u"title"_s).toString();
    book.description = json.value(u"description"_s).toString();
    book.descriptionHtml = json.value(u"descriptionHtml"_s).toString();
    book.language = json.value(u"language"_s).toString();
    book.copyrightYear = json.value(u"copyrightYear"_s).toString();
    book.durationMs = parse::integer(json.value(u"durationMs"_s), -1);
    book.sectionCount = static_cast<int>(parse::integer(json.value(u"sectionCount"_s), -1));
    book.authors = authorsFromJson(json.value(u"authors"_s).toArray());
    book.translators = authorsFromJson(json.value(u"translators"_s).toArray());
    book.genres = parse::textList(json.value(u"genres"_s));
    book.sections = sectionsFromJson(json.value(u"sections"_s).toArray());
    book.pageUrl = urlFrom(json.value(u"pageUrl"_s));
    book.coverUrl = urlFrom(json.value(u"coverUrl"_s));
    book.coverThumbnailUrl = urlFrom(json.value(u"coverThumbnailUrl"_s));
    book.feedUrl = urlFrom(json.value(u"feedUrl"_s));
    book.wholeBookZipUrl = urlFrom(json.value(u"wholeBookZipUrl"_s));
    book.archiveIdentifier = json.value(u"archiveIdentifier"_s).toString();
    book.links = linksFromJson(json.value(u"links"_s).toArray());
    book.externalIds = idsFromJson(json.value(u"externalIds"_s).toObject());
    book.isComplete = json.value(u"isComplete"_s).toBool(true);
    return book;
}

QJsonObject catalogArtefactToJson(const CatalogArtefact &artefact)
{
    QString kind = u"zip"_s;
    for (const ArtefactKindName &entry : ArtefactKindNames) {
        if (entry.kind == artefact.kind)
            kind = entry.name;
    }
    return QJsonObject{
        {u"kind"_s, kind},
        {u"url"_s, urlText(artefact.url)},
        {u"fileName"_s, artefact.fileName},
        {u"mimeType"_s, artefact.mimeType},
        {u"quality"_s, artefact.quality},
        {u"sizeBytes"_s, QJsonValue(artefact.sizeBytes)},
        {u"estimatedSizeBytes"_s, QJsonValue(artefact.estimatedSizeBytes)},
        {u"md5"_s, QString::fromLatin1(artefact.md5)},
        {u"sha1"_s, QString::fromLatin1(artefact.sha1)},
        {u"resumable"_s, knowledgeName(artefact.resumable)},
        {u"deterministic"_s, knowledgeName(artefact.deterministic)},
    };
}

Result<CatalogArtefact> catalogArtefactFromJson(const QJsonObject &json)
{
    CatalogArtefact artefact;
    artefact.url = urlFrom(json.value(u"url"_s));
    if (!artefact.url.isValid())
        return makeError(ErrorCode::Parse, u"artefact without a valid URL"_s);
    const QString kind = json.value(u"kind"_s).toString();
    for (const ArtefactKindName &entry : ArtefactKindNames) {
        if (entry.name == kind)
            artefact.kind = entry.kind;
    }
    artefact.fileName = json.value(u"fileName"_s).toString();
    artefact.mimeType = json.value(u"mimeType"_s).toString();
    artefact.quality = json.value(u"quality"_s).toString();
    artefact.sizeBytes = parse::integer(json.value(u"sizeBytes"_s), -1);
    artefact.estimatedSizeBytes = parse::integer(json.value(u"estimatedSizeBytes"_s), -1);
    artefact.md5 = json.value(u"md5"_s).toString().toLatin1();
    artefact.sha1 = json.value(u"sha1"_s).toString().toLatin1();
    artefact.resumable = knowledgeFromName(json.value(u"resumable"_s).toString());
    artefact.deterministic = knowledgeFromName(json.value(u"deterministic"_s).toString());
    return artefact;
}

} // namespace dogear::catalog
