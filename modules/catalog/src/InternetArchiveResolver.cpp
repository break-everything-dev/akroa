// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/catalog/InternetArchiveResolver.h>

#include "Completion.h"
#include "FetchQueue.h"
#include "Logging.h"
#include "Parse.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>

namespace dogear::catalog {

using namespace Qt::StringLiterals;

namespace {

constexpr QLatin1StringView StoredZipSuffix{"_64kb_mp3.zip"};
constexpr QLatin1StringView ZipMimeType{"application/zip"};
constexpr QLatin1StringView Quality64kbps{"64kbps MP3"};

QString encodedSegment(const QString &segment)
{
    return QString::fromLatin1(QUrl::toPercentEncoding(segment));
}

QStringList splitSubjects(const QStringList &raw)
{
    QStringList out;
    for (const QString &entry : raw) {
        const QStringList parts = entry.split(u';', Qt::SkipEmptyParts);
        for (const QString &part : parts) {
            const QString subject = part.trimmed();
            if (!subject.isEmpty())
                out.append(subject);
        }
    }
    return out;
}

ArchiveFile parseFile(const QJsonObject &o)
{
    ArchiveFile file;
    file.name = parse::text(o.value(u"name"_s));
    file.format = parse::text(o.value(u"format"_s));
    file.source = parse::text(o.value(u"source"_s));
    file.sizeBytes = parse::integer(o.value(u"size"_s), -1);
    file.md5 = parse::text(o.value(u"md5"_s)).trimmed().toLower().toLatin1();
    file.sha1 = parse::text(o.value(u"sha1"_s)).trimmed().toLower().toLatin1();
    file.crc32 = parse::text(o.value(u"crc32"_s)).trimmed().toLower().toLatin1();
    file.durationMs = parse::durationTextToMs(parse::text(o.value(u"length"_s)));
    file.track = parse::text(o.value(u"track"_s));
    file.original = parse::text(o.value(u"original"_s));
    file.isPrivate = parse::truthy(o.value(u"private"_s));
    return file;
}

} // namespace

struct InternetArchiveResolver::Private {
    Private(HttpClient &http, QUrl base)
        : archiveBase(std::move(base))
        , queue(http, MinRequestIntervalMs)
    {
    }

    QUrl archiveBase;
    FetchQueue queue;
};

InternetArchiveResolver::InternetArchiveResolver(HttpClient &http, QUrl archiveBase)
    : d(std::make_unique<Private>(http, std::move(archiveBase)))
{
}

InternetArchiveResolver::~InternetArchiveResolver() = default;

RequestId InternetArchiveResolver::fetchItem(const QString &identifier, QObject *context,
                                             ItemCallback done)
{
    const RequestId id = FetchQueue::nextId();
    const Completion<ArchiveItem> complete(context, std::move(done));
    if (identifier.trimmed().isEmpty()) {
        complete(makeError(ErrorCode::InvalidArgument, u"empty Internet Archive identifier"_s));
        return id;
    }
    HttpRequest request;
    request.url = metadataUrl(d->archiveBase, identifier);
    d->queue.enqueue(id, request, [complete](Result<HttpResponse> response) {
        if (!response) {
            complete(response.error());
            return;
        }
        if (response->statusCode != parse::http::Ok) {
            complete(makeError(ErrorCode::Network,
                               u"Internet Archive answered HTTP %1"_s.arg(response->statusCode)));
            return;
        }
        complete(parseMetadata(response->body));
    });
    return id;
}

void InternetArchiveResolver::cancel(RequestId request)
{
    d->queue.cancel(request);
}

QUrl InternetArchiveResolver::metadataUrl(const QUrl &archiveBase, const QString &identifier)
{
    return archiveBase.resolved(QUrl(u"metadata/"_s + encodedSegment(identifier.trimmed())));
}

QUrl InternetArchiveResolver::downloadUrl(const QUrl &archiveBase, const QString &identifier,
                                          const QString &fileName)
{
    const QString path = QString::fromLatin1(QUrl::toPercentEncoding(fileName, "/"));
    return archiveBase.resolved(
        QUrl(u"download/"_s + encodedSegment(identifier) + QLatin1Char('/') + path));
}

QUrl InternetArchiveResolver::coverUrl(const QUrl &archiveBase, const QString &identifier)
{
    return archiveBase.resolved(QUrl(u"services/img/"_s + encodedSegment(identifier)));
}

QString InternetArchiveResolver::identifierFromUrl(const QUrl &url)
{
    if (!url.isValid() || !url.host().endsWith("archive.org"_L1))
        return {};
    const QStringList segments =
        url.path(QUrl::FullyDecoded).split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (qsizetype i = 0; i + 1 < segments.size(); ++i) {
        const QString &s = segments.at(i);
        if (s == "details"_L1 || s == "download"_L1 || s == "compress"_L1 || s == "metadata"_L1)
            return segments.at(i + 1);
    }
    return {};
}

Result<ArchiveItem> InternetArchiveResolver::parseMetadata(const QByteArray &json)
{
    QJsonParseError error{};
    const QJsonDocument document = QJsonDocument::fromJson(json, &error);
    if (error.error != QJsonParseError::NoError)
        return makeError(ErrorCode::Parse, u"invalid Internet Archive metadata"_s);
    // A missing item is answered with 200 and an empty array.
    if (!document.isObject() || !document.object().contains(u"metadata"_s))
        return makeError(ErrorCode::NotFound, u"no such Internet Archive item"_s);

    const QJsonObject root = document.object();
    const QJsonObject metadata = root.value(u"metadata"_s).toObject();
    ArchiveItem item;
    item.identifier = parse::textList(metadata.value(u"identifier"_s)).value(0);
    item.title = parse::textList(metadata.value(u"title"_s)).value(0);
    item.creators = parse::textList(metadata.value(u"creator"_s));
    item.subjects = splitSubjects(parse::textList(metadata.value(u"subject"_s)));
    item.collections = parse::textList(metadata.value(u"collection"_s));
    item.languages = parse::textList(metadata.value(u"language"_s));
    item.callNumber = parse::textList(metadata.value(u"call_number"_s)).value(0);
    item.lastUpdatedSecs = parse::integer(root.value(u"item_last_updated"_s), -1);
    item.isDownloadable =
        !parse::truthy(root.value(u"is_dark"_s)) && !parse::truthy(root.value(u"nodownload"_s));
    const QJsonArray files = root.value(u"files"_s).toArray();
    item.files.reserve(files.size());
    for (const QJsonValue &value : files) {
        ArchiveFile file = parseFile(value.toObject());
        if (!file.name.isEmpty())
            item.files.append(std::move(file));
    }
    return item;
}

CatalogArtefact InternetArchiveResolver::compressArtefact(const QUrl &archiveBase,
                                                          const QString &identifier,
                                                          const QUrl &compressUrl,
                                                          qint64 estimatedSizeBytes)
{
    CatalogArtefact artefact;
    artefact.kind = CatalogArtefact::Kind::WholeBookZip;
    artefact.url = compressUrl;
    if (!artefact.url.isValid() && !identifier.isEmpty()) {
        const QString id = encodedSegment(identifier);
        artefact.url = archiveBase.resolved(
            QUrl(u"compress/"_s + id + u"/formats=64KBPS%20MP3&file=/"_s + id + u".zip"_s,
                 QUrl::StrictMode));
    }
    artefact.fileName = identifier + u".zip"_s;
    artefact.mimeType = ZipMimeType;
    artefact.quality = Quality64kbps;
    artefact.estimatedSizeBytes = estimatedSizeBytes;
    artefact.resumable = Knowledge::Unknown;
    artefact.deterministic = Knowledge::Unknown;
    return artefact;
}

QList<CatalogArtefact> InternetArchiveResolver::bookArtefacts(const ArchiveItem &item,
                                                              const QUrl &archiveBase,
                                                              const CatalogArtefact &fallback)
{
    QList<CatalogArtefact> artefacts;
    const QString storedName = item.identifier + StoredZipSuffix;
    for (const ArchiveFile &file : item.files) {
        if (!item.isDownloadable || item.identifier.isEmpty())
            break;
        if (file.name != storedName || file.isPrivate || file.sizeBytes <= 0)
            continue;
        CatalogArtefact stored;
        stored.kind = CatalogArtefact::Kind::WholeBookZip;
        stored.url = downloadUrl(archiveBase, item.identifier, file.name);
        stored.fileName = file.name;
        stored.mimeType = ZipMimeType;
        stored.quality = Quality64kbps;
        stored.sizeBytes = file.sizeBytes;
        stored.md5 = file.md5;
        stored.sha1 = file.sha1;
        stored.resumable = Knowledge::Yes;
        stored.deterministic = Knowledge::Yes;
        artefacts.append(stored);
        break;
    }
    if (fallback.url.isValid())
        artefacts.append(fallback);
    return artefacts;
}

} // namespace dogear::catalog
