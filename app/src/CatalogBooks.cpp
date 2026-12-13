// SPDX-License-Identifier: GPL-3.0-or-later
#include "CatalogBooks.h"

#include "AppContext.h"
#include "DownloadsBackend.h"

#include <dogear/core/Metadata.h>
#include <dogear/core/Text.h>
#include <dogear/storage/AppStateRepository.h>
#include <dogear/storage/BookRepository.h>

using namespace Qt::StringLiterals;

namespace dogear::app {

namespace {

constexpr double CatalogConfidence = 0.9;

QString recordKey(const QString &provider, const QString &bookId)
{
    return u"catalogBook.%1.%2"_s.arg(provider, bookId);
}

QString authorNames(const catalog::CatalogBook &book)
{
    QStringList names;
    for (const catalog::CatalogAuthor &a : book.authors)
        names.append(a.displayName());
    return names.join(u", "_s);
}

} // namespace

QList<QByteArray> catalogBookRoleNames()
{
    return {"providerId", "bookKey",       "bookId",           "title",     "authors",
            "coverUrl",   "durationMs",    "language",         "year",      "summary",
            "inLibrary",  "downloadState", "downloadProgress", "reasonText"};
}

QVariantMap catalogRow(AppContext &context, const catalog::CatalogBook &book)
{
    const auto record = catalogBookRecord(context, book.provider, book.id);
    const auto download = context.downloadsBackend()->stateFor(book.provider, book.id);
    return {
        {u"providerId"_s, book.provider},
        {u"bookKey"_s, book.id},
        {u"bookId"_s, record ? static_cast<int>(record->value()) : 0},
        {u"title"_s, book.title},
        {u"authors"_s, authorNames(book)},
        {u"coverUrl"_s, book.coverThumbnailUrl.isEmpty() ? book.coverUrl : book.coverThumbnailUrl},
        {u"durationMs"_s, static_cast<double>(std::max<qint64>(0, book.durationMs))},
        {u"language"_s, book.language},
        {u"year"_s, book.copyrightYear.toInt()},
        {u"summary"_s, book.description},
        {u"inLibrary"_s, record.has_value()},
        {u"downloadState"_s, download.first},
        {u"downloadProgress"_s, download.second},
        {u"reasonText"_s, QString()}};
}

QUrl streamRootUrl(const QString &provider, const QString &bookId)
{
    QUrl url;
    url.setScheme(u"catalog"_s);
    url.setHost(provider);
    url.setPath(u"/"_s + bookId);
    return url;
}

std::optional<BookId> catalogBookRecord(AppContext &context, const QString &provider,
                                        const QString &bookId)
{
    const auto stored = context.appState().value(recordKey(provider, bookId));
    if (!stored || !stored.value())
        return std::nullopt;
    const BookId id(stored.value()->toLongLong());
    if (!context.books().find(id))
        return std::nullopt; // the record was deleted since
    return id;
}

void rememberCatalogBookRecord(AppContext &context, const QString &provider, const QString &bookId,
                               BookId record)
{
    (void)context.appState().set(recordKey(provider, bookId), record.value());
}

Result<BookId> ensureStreamBook(AppContext &context, const catalog::CatalogBook &book)
{
    if (const auto known = catalogBookRecord(context, book.provider, book.id))
        return *known;
    if (book.sections.isEmpty())
        return makeError(ErrorCode::InvalidArgument, u"catalogue book without sections"_s);

    storage::BookRecord r;
    Book &b = r.book;
    b.title = book.title;
    b.sortTitle = text::sortKey(book.title);
    b.description = book.description;
    b.year = book.copyrightYear.toInt();
    b.sourceKind = BookSourceKind::Stream;
    b.rootUrl = streamRootUrl(book.provider, book.id);
    b.fingerprint = u"stream-%1-%2"_s.arg(book.provider, book.id);
    b.addedAt = context.clock().nowUtc();
    b.externalIds = book.externalIds;
    b.externalIds.insert(book.provider, book.id);
    b.links = book.links;
    for (const catalog::CatalogAuthor &a : book.authors)
        b.contributors.append(Contributor{PersonId{}, a.displayName(), ContributorRole::Author});
    for (const QString &genre : book.genres)
        b.tags.append(Tag{TagId{}, TagKind::Genre, genre});
    QStringList readers;
    for (const catalog::CatalogSection &s : book.sections) {
        Track t;
        t.relativePath = s.fileName.isEmpty() ? s.streamUrl.fileName() : s.fileName;
        t.url = s.streamUrl;
        t.title = s.title;
        t.durationMs = std::max<qint64>(0, s.durationMs);
        t.fingerprint = u"stream-%1-%2-%3"_s.arg(book.provider, book.id, s.id);
        b.durationMs += t.durationMs;
        r.tracks.append(t);
        for (const catalog::CatalogReader &reader : s.readers) {
            if (!readers.contains(reader.displayName))
                readers.append(reader.displayName);
        }
    }
    for (const QString &reader : std::as_const(readers))
        b.contributors.append(Contributor{PersonId{}, reader, ContributorRole::Narrator});
    for (const QLatin1StringView f : {field::Title, field::Authors, field::Narrators,
                                      field::Description, field::Genres, field::Links})
        r.provenance.append(FieldProvenance{f, MetadataSource::Catalog, CatalogConfidence, false});
    auto saved = context.books().save(r);
    if (!saved)
        return saved.error();
    const BookId id = saved.value().book.id;
    rememberCatalogBookRecord(context, book.provider, book.id, id);
    context.notifyLibraryChanged();
    return id;
}

} // namespace dogear::app
