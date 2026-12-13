// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/catalog/LibriVoxProvider.h>

#include <dogear/catalog/HtmlText.h>
#include <dogear/catalog/InternetArchiveResolver.h>

#include "Completion.h"
#include "FetchQueue.h"
#include "Logging.h"
#include "Parse.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>

#include <algorithm>
#include <climits>

namespace dogear::catalog {

using namespace Qt::StringLiterals;

namespace {

constexpr QLatin1StringView AuthorPageBase{"https://librivox.org/author/"};
constexpr QLatin1StringView ArchiveDetailsBase{"https://archive.org/details/"};
constexpr QLatin1StringView DefaultArchiveBase{"https://archive.org/"};

using QueryItems = QList<std::pair<QString, QString>>;

QUrl endpoint(const LibriVoxConfig &config, const QString &name, QueryItems items)
{
    items.append({u"format"_s, u"json"_s});
    return parse::withQuery(config.apiBase.resolved(QUrl(name)), items);
}

CatalogAuthor parseAuthor(const QJsonObject &o)
{
    CatalogAuthor author;
    author.id = parse::text(o.value(u"id"_s)).trimmed();
    author.firstName = parse::text(o.value(u"first_name"_s)).trimmed();
    author.lastName = parse::text(o.value(u"last_name"_s)).trimmed();
    author.birthText = parse::text(o.value(u"dob"_s)).trimmed();
    author.deathText = parse::text(o.value(u"dod"_s)).trimmed();
    if (author.id.isEmpty())
        return author;
    author.externalIds.insert(QString(externalid::LibriVox), author.id);
    // "Various" is LibriVox's pseudo-author for collections: no page worth linking.
    const bool isVarious = author.firstName.isEmpty() && author.lastName == "Various"_L1;
    if (!isVarious)
        author.links.append(parse::makeLink(LinkKind::LibriVox, QUrl(AuthorPageBase + author.id)));
    return author;
}

QList<CatalogAuthor> parseAuthorList(const QJsonValue &value)
{
    QList<CatalogAuthor> authors;
    const QJsonArray array = value.toArray();
    for (const QJsonValue &entry : array)
        authors.append(parseAuthor(entry.toObject()));
    return authors;
}

QList<CatalogSection> parseSections(const QJsonArray &array)
{
    QList<CatalogSection> sections;
    for (const QJsonValue &value : array) {
        const QJsonObject o = value.toObject();
        CatalogSection section;
        section.id = parse::text(o.value(u"id"_s));
        section.number = static_cast<int>(parse::integer(o.value(u"section_number"_s), INT_MAX));
        section.title = parse::text(o.value(u"title"_s)).trimmed();
        section.streamUrl = parse::httpUrl(parse::text(o.value(u"listen_url"_s)));
        section.fileName = parse::lastPathSegment(section.streamUrl);
        section.language = parse::text(o.value(u"language"_s));
        const qint64 playSeconds = parse::integer(o.value(u"playtime"_s), 0);
        section.durationMs = playSeconds > 0 ? playSeconds * parse::MsPerSecond : -1;
        const QJsonArray readers = o.value(u"readers"_s).toArray();
        for (const QJsonValue &r : readers) {
            CatalogReader reader;
            reader.id = parse::text(r.toObject().value(u"reader_id"_s));
            reader.displayName = parse::text(r.toObject().value(u"display_name"_s)).trimmed();
            section.readers.append(reader);
        }
        sections.append(section);
    }
    // The server does not order sections (research §2.4).
    std::stable_sort(
        sections.begin(), sections.end(),
        [](const CatalogSection &a, const CatalogSection &b) { return a.number < b.number; });
    for (qsizetype i = 0; i < sections.size(); ++i) {
        sections[i].index = static_cast<int>(i);
        if (sections[i].number == INT_MAX)
            sections[i].number = static_cast<int>(i) + 1;
    }
    return sections;
}

QString gutenbergEbookId(const QUrl &url)
{
    static const QRegularExpression pattern(u"/(?:etext|ebooks)/(\\d+)"_s);
    if (!url.host().endsWith("gutenberg.org"_L1))
        return {};
    return pattern.match(url.path()).captured(1);
}

void addLinks(CatalogBook &book, const QUrl &projectUrl, const QUrl &textSource)
{
    if (projectUrl.isValid()) {
        // `url_project` is in practice the book's Wikipedia page (research §2.8).
        const bool wikipedia = projectUrl.host().endsWith(".wikipedia.org"_L1);
        book.links.append(
            parse::makeLink(wikipedia ? LinkKind::Wikipedia : LinkKind::Other, projectUrl));
    }
    if (book.pageUrl.isValid())
        book.links.append(parse::makeLink(LinkKind::LibriVox, book.pageUrl));
    if (!book.archiveIdentifier.isEmpty()) {
        book.links.append(parse::makeLink(LinkKind::InternetArchive,
                                          QUrl(ArchiveDetailsBase + book.archiveIdentifier)));
    }
    if (textSource.isValid()) {
        const bool gutenberg = textSource.host().endsWith("gutenberg.org"_L1);
        book.links.append(parse::makeLink(LinkKind::TextSource, textSource,
                                          gutenberg ? u"Project Gutenberg"_s : QString()));
    }
}

bool isPlayable(const CatalogBook &book, const QJsonObject &o)
{
    if (!book.wholeBookZipUrl.isValid() || !book.pageUrl.isValid() || book.durationMs <= 0)
        return false;
    if (!o.contains(u"sections"_s))
        return true;
    return std::any_of(book.sections.cbegin(), book.sections.cend(),
                       [](const CatalogSection &s) { return s.streamUrl.isValid(); });
}

} // namespace

struct LibriVoxProvider::Private {
    Private(HttpClient &http, LibriVoxConfig cfg)
        : config(std::move(cfg))
        , librivox(http, config.minRequestIntervalMs)
        , archive(http, InternetArchiveResolver::MinRequestIntervalMs)
    {
    }

    LibriVoxConfig config;
    FetchQueue librivox;
    FetchQueue archive;
};

LibriVoxProvider::LibriVoxProvider(HttpClient &http, LibriVoxConfig config)
    : d(std::make_unique<Private>(http, std::move(config)))
{
}

LibriVoxProvider::~LibriVoxProvider() = default;

QString LibriVoxProvider::id() const
{
    return providerid::LibriVox;
}

CatalogCapabilities LibriVoxProvider::capabilities() const
{
    using C = CatalogCapability;
    return C::TitlePrefixSearch | C::BrowseGenre | C::BrowseAuthor | C::BrowseNewest
        | C::TrackDurations | C::ReadersPerTrack | C::Streaming | C::WholeBookArchive | C::FileSizes
        | C::FileChecksums | C::ResumableDownload | C::BookReferenceLink | C::CoverArt;
}

Result<QUrl> LibriVoxProvider::searchUrl(const LibriVoxConfig &config, const CatalogQuery &query,
                                         int offset, int limit)
{
    const QString text = query.text.trimmed();
    QueryItems items;
    switch (query.kind) {
    case CatalogQuery::Kind::Title:
        items.append({u"title"_s, u"^"_s + text});
        break;
    case CatalogQuery::Kind::Author:
        items.append({u"author"_s, text});
        break;
    case CatalogQuery::Kind::Genre:
        items.append({u"genre"_s, text});
        break;
    case CatalogQuery::Kind::Newest:
        items.append({u"sort_order"_s, u"desc"_s});
        break;
    case CatalogQuery::Kind::Language:
    case CatalogQuery::Kind::FreeText:
        return makeError(ErrorCode::Unsupported,
                         u"LibriVox cannot search by language or free text"_s);
    }
    if (text.isEmpty() && query.kind != CatalogQuery::Kind::Newest)
        return makeError(ErrorCode::InvalidArgument, u"the search needs some text"_s);
    items.append({u"coverart"_s, u"1"_s});
    items.append({u"limit"_s, QString::number(std::clamp(limit, 1, MaxPageSize))});
    items.append({u"offset"_s, QString::number(std::max(offset, 0))});
    return endpoint(config, u"audiobooks"_s, items);
}

QUrl LibriVoxProvider::detailUrl(const LibriVoxConfig &config, const QString &bookId)
{
    return endpoint(
        config, u"audiobooks"_s,
        {{u"id"_s, bookId.trimmed()}, {u"extended"_s, u"1"_s}, {u"coverart"_s, u"1"_s}});
}

QUrl LibriVoxProvider::authorsUrl(const LibriVoxConfig &config, const QString &lastName)
{
    return endpoint(config, u"authors"_s, {{u"last_name"_s, lastName.trimmed()}});
}

Result<CatalogPage> LibriVoxProvider::parseBooksPage(const QByteArray &json, int httpStatus,
                                                     int offset, int limit)
{
    QJsonParseError error{};
    const QJsonDocument document = QJsonDocument::fromJson(json, &error);
    const bool isObject = error.error == QJsonParseError::NoError && document.isObject();
    const QJsonObject root = document.object();
    const QString serverError = root.value(u"error"_s).toString();

    if (httpStatus == parse::http::NotFound) {
        // The documented "nothing matched / past the end" answer: an empty page.
        if (isObject && !serverError.isEmpty())
            return CatalogPage{};
        return makeError(ErrorCode::Network, u"LibriVox answered HTTP 404"_s);
    }
    if (httpStatus == parse::http::BadRequest)
        return makeError(ErrorCode::InvalidArgument,
                         u"LibriVox rejected the query: "_s + serverError);
    if (httpStatus != parse::http::Ok)
        return makeError(ErrorCode::Network, u"LibriVox answered HTTP %1"_s.arg(httpStatus));
    if (!isObject || !root.contains(u"books"_s))
        return makeError(ErrorCode::Parse, u"unexpected LibriVox response"_s);

    const QJsonArray books = root.value(u"books"_s).toArray();
    CatalogPage page;
    for (const QJsonValue &value : books) {
        CatalogBook book = parseBook(value.toObject());
        if (book.isComplete && !book.id.isEmpty())
            page.books.append(std::move(book));
        else
            qCDebug(lcCatalog) << "skipping unfinished LibriVox project" << book.id;
    }
    // No total and no "next" marker: a short page is the last one.
    page.hasMore = limit > 0 && books.size() >= limit;
    if (page.hasMore)
        page.nextCursor = QString::number(offset + books.size());
    return page;
}

CatalogBook LibriVoxProvider::parseBook(const QJsonObject &o)
{
    CatalogBook book;
    book.provider = providerid::LibriVox;
    book.id = parse::text(o.value(u"id"_s)).trimmed();
    book.title = parse::text(o.value(u"title"_s)).trimmed();
    book.descriptionHtml = parse::text(o.value(u"description"_s));
    book.description = htmlToPlainText(book.descriptionHtml);
    book.language = parse::text(o.value(u"language"_s)).trimmed();
    const QString year = parse::text(o.value(u"copyright_year"_s)).trimmed();
    book.copyrightYear = year == "0"_L1 ? QString() : year;
    book.authors = parseAuthorList(o.value(u"authors"_s));
    book.translators = parseAuthorList(o.value(u"translators"_s));
    book.pageUrl = parse::httpUrl(parse::text(o.value(u"url_librivox"_s)));
    book.feedUrl = parse::httpUrl(parse::text(o.value(u"url_rss"_s)));
    book.wholeBookZipUrl = parse::httpUrl(parse::text(o.value(u"url_zip_file"_s)));
    book.sections = parseSections(o.value(u"sections"_s).toArray());
    const QJsonArray genres = o.value(u"genres"_s).toArray();
    for (const QJsonValue &genre : genres) {
        const QString name = parse::text(genre.toObject().value(u"name"_s)).trimmed();
        if (!name.isEmpty())
            book.genres.append(name);
    }

    const qint64 totalSeconds = parse::integer(o.value(u"totaltimesecs"_s), 0);
    book.durationMs = totalSeconds > 0
        ? totalSeconds * parse::MsPerSecond
        : parse::durationTextToMs(parse::text(o.value(u"totaltime"_s)));
    book.sectionCount = book.sections.isEmpty()
        ? static_cast<int>(parse::integer(o.value(u"num_sections"_s), -1))
        : static_cast<int>(book.sections.size());

    // The identifier is also recoverable from the ZIP or stream URLs (research §3.1).
    book.archiveIdentifier = InternetArchiveResolver::identifierFromUrl(
        parse::httpUrl(parse::text(o.value(u"url_iarchive"_s))));
    if (book.archiveIdentifier.isEmpty())
        book.archiveIdentifier = InternetArchiveResolver::identifierFromUrl(book.wholeBookZipUrl);
    if (book.archiveIdentifier.isEmpty() && !book.sections.isEmpty())
        book.archiveIdentifier =
            InternetArchiveResolver::identifierFromUrl(book.sections.first().streamUrl);

    book.coverUrl = parse::httpUrl(parse::text(o.value(u"coverart_jpg"_s)));
    book.coverThumbnailUrl = parse::httpUrl(parse::text(o.value(u"coverart_thumbnail"_s)));
    if (!book.archiveIdentifier.isEmpty()) {
        const QUrl fallback =
            InternetArchiveResolver::coverUrl(QUrl(DefaultArchiveBase), book.archiveIdentifier);
        if (!book.coverUrl.isValid())
            book.coverUrl = fallback;
        if (!book.coverThumbnailUrl.isValid())
            book.coverThumbnailUrl = fallback;
    }

    const QUrl textSource = parse::httpUrl(parse::text(o.value(u"url_text_source"_s)));
    addLinks(book, parse::httpUrl(parse::text(o.value(u"url_project"_s))), textSource);
    if (!book.id.isEmpty())
        book.externalIds.insert(QString(externalid::LibriVox), book.id);
    if (!book.archiveIdentifier.isEmpty())
        book.externalIds.insert(QString(externalid::InternetArchive), book.archiveIdentifier);
    const QString gutenberg = gutenbergEbookId(textSource);
    if (!gutenberg.isEmpty())
        book.externalIds.insert(QString(externalid::Gutenberg), gutenberg);

    book.isComplete = isPlayable(book, o);
    return book;
}

Result<QList<CatalogAuthor>> LibriVoxProvider::parseAuthors(const QByteArray &json, int httpStatus)
{
    if (httpStatus == parse::http::NotFound)
        return QList<CatalogAuthor>{};
    if (httpStatus != parse::http::Ok)
        return makeError(ErrorCode::Network, u"LibriVox answered HTTP %1"_s.arg(httpStatus));
    const Result<QJsonObject> root = parse::jsonObject(json);
    if (!root)
        return root.error();
    return parseAuthorList(root->value(u"authors"_s));
}

RequestId LibriVoxProvider::search(const CatalogQuery &query, QObject *context, PageCallback done)
{
    const RequestId id = FetchQueue::nextId();
    const Completion<CatalogPage> complete(context, std::move(done));
    const int limit = query.pageSize > 0 ? std::min(query.pageSize, MaxPageSize)
                                         : std::clamp(d->config.pageSize, 1, MaxPageSize);
    bool cursorOk = true;
    const int offset = query.cursor.isEmpty() ? 0 : query.cursor.toInt(&cursorOk);
    if (!cursorOk || offset < 0) {
        complete(makeError(ErrorCode::InvalidArgument, u"invalid page cursor"_s));
        return id;
    }
    const Result<QUrl> url = searchUrl(d->config, query, offset, limit);
    if (!url) {
        complete(url.error());
        return id;
    }
    HttpRequest request;
    request.url = url.value();
    const bool byGenre = query.kind == CatalogQuery::Kind::Genre;
    d->librivox.enqueue(id, request, [complete, offset, limit, byGenre](Result<HttpResponse> r) {
        if (!r) {
            complete(r.error());
            return;
        }
        // An unknown genre name makes the server fail with a database error.
        if (byGenre && r->statusCode >= parse::http::FirstServerError) {
            complete(makeError(ErrorCode::NotFound, u"LibriVox has no genre with that name"_s));
            return;
        }
        complete(parseBooksPage(r->body, r->statusCode, offset, limit));
    });
    return id;
}

RequestId LibriVoxProvider::bookDetail(const QString &bookId, QObject *context, BookCallback done)
{
    const RequestId id = FetchQueue::nextId();
    const Completion<CatalogBook> complete(context, std::move(done));
    static const QRegularExpression numeric(u"^\\d+$"_s);
    if (!numeric.match(bookId.trimmed()).hasMatch()) {
        complete(makeError(ErrorCode::InvalidArgument, u"LibriVox book ids are numbers"_s));
        return id;
    }
    HttpRequest request;
    request.url = detailUrl(d->config, bookId);
    d->librivox.enqueue(id, request, [complete](Result<HttpResponse> r) {
        if (!r) {
            complete(r.error());
            return;
        }
        const Result<CatalogPage> page = parseBooksPage(r->body, r->statusCode, 0, 1);
        if (!page) {
            complete(page.error());
            return;
        }
        if (page->books.isEmpty()) {
            complete(makeError(ErrorCode::NotFound, u"no finished LibriVox book with that id"_s));
            return;
        }
        complete(page->books.first());
    });
    return id;
}

RequestId LibriVoxProvider::downloadArtefacts(const CatalogBook &book, QObject *context,
                                              ArtefactsCallback done)
{
    const RequestId id = FetchQueue::nextId();
    const Completion<QList<CatalogArtefact>> complete(context, std::move(done));
    QString identifier = book.archiveIdentifier;
    if (identifier.isEmpty())
        identifier = InternetArchiveResolver::identifierFromUrl(book.wholeBookZipUrl);
    if (identifier.isEmpty()) {
        complete(makeError(ErrorCode::NotFound, u"this book has no Internet Archive item"_s));
        return id;
    }
    const qint64 estimate =
        book.durationMs > 0 ? book.durationMs / parse::MsPerSecond * ZipBytesPerSecondOfAudio : -1;
    const QUrl archiveBase = d->config.archiveBase;
    const CatalogArtefact fallback = InternetArchiveResolver::compressArtefact(
        archiveBase, identifier, book.wholeBookZipUrl, estimate);
    HttpRequest request;
    request.url = InternetArchiveResolver::metadataUrl(archiveBase, identifier);
    d->archive.enqueue(id, request, [complete, fallback, archiveBase](Result<HttpResponse> r) {
        const QList<CatalogArtefact> fallbackOnly{fallback};
        if (!r && r.error().code == ErrorCode::Cancelled) {
            complete(r.error());
            return;
        }
        if (!r || r->statusCode != parse::http::Ok) {
            qCWarning(lcCatalog) << "Internet Archive metadata unavailable; offering the "
                                    "on-the-fly ZIP only";
            complete(fallbackOnly);
            return;
        }
        const Result<ArchiveItem> item = InternetArchiveResolver::parseMetadata(r->body);
        if (!item && item.error().code == ErrorCode::NotFound) {
            complete(item.error());
            return;
        }
        if (!item) {
            qCWarning(lcCatalog) << "unreadable Internet Archive metadata:" << item.error();
            complete(fallbackOnly);
            return;
        }
        complete(InternetArchiveResolver::bookArtefacts(item.value(), archiveBase, fallback));
    });
    return id;
}

RequestId LibriVoxProvider::findAuthors(const QString &lastName, QObject *context,
                                        AuthorsCallback done)
{
    const RequestId id = FetchQueue::nextId();
    const Completion<QList<CatalogAuthor>> complete(context, std::move(done));
    if (lastName.trimmed().isEmpty()) {
        complete(makeError(ErrorCode::InvalidArgument, u"an author search needs a last name"_s));
        return id;
    }
    HttpRequest request;
    request.url = authorsUrl(d->config, lastName);
    d->librivox.enqueue(id, request, [complete](Result<HttpResponse> r) {
        if (!r) {
            complete(r.error());
            return;
        }
        complete(parseAuthors(r->body, r->statusCode));
    });
    return id;
}

void LibriVoxProvider::cancel(RequestId request)
{
    if (!d->librivox.cancel(request))
        d->archive.cancel(request);
}

} // namespace dogear::catalog
