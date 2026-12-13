// SPDX-License-Identifier: GPL-3.0-or-later
#include "CatalogModels.h"

#include "AppContext.h"
#include "CatalogBackend.h"
#include "CatalogBooks.h"
#include "DownloadsBackend.h"
#include "Enums.h"
#include "PlayerBackend.h"
#include "RecommendationService.h"

#include <dogear/catalog/CatalogProvider.h>
#include <dogear/catalog/LibriVoxProvider.h>
#include <dogear/catalog/LinkResolver.h>

#include <QMap>

using namespace Qt::StringLiterals;

namespace dogear::app {

namespace Load = qmlenums::LoadStatus;

namespace {

catalog::CatalogQuery makeQuery(catalog::CatalogQuery::Kind kind, const QString &text = {})
{
    catalog::CatalogQuery q;
    q.kind = kind;
    q.text = text;
    return q;
}

} // namespace

// ---- CatalogListModel ----------------------------------------------------------

CatalogListModel::CatalogListModel(QList<QByteArray> roles, QObject *parent)
    : RoleListModel(std::move(roles), parent)
    , m_context(AppContext::current())
{
    connect(this, &CatalogListModel::inputChanged, this, &CatalogListModel::schedule);
    schedule();
}

void CatalogListModel::schedule()
{
    if (m_scheduled)
        return;
    m_scheduled = true;
    QMetaObject::invokeMethod(this, [this]() { run(false); }, Qt::QueuedConnection);
}

void CatalogListModel::refresh()
{
    run(false);
}

void CatalogListModel::fetchMore()
{
    if (m_hasMore && m_status != Load::Loading)
        run(true);
}

bool CatalogListModel::canFetchMore(const QModelIndex &parent) const
{
    return !parent.isValid() && m_hasMore && m_status != Load::Loading;
}

void CatalogListModel::fetchMore(const QModelIndex &parent)
{
    if (canFetchMore(parent))
        run(true);
}

void CatalogListModel::setStatus(int status, const QString &errorText)
{
    m_status = status;
    m_errorText = errorText;
    Q_EMIT statusChanged();
}

void CatalogListModel::run(bool more)
{
    m_scheduled = false;
    if (!m_context)
        return;
    catalog::CatalogProvider *provider = m_context->catalogBackend()->provider(providerId());
    if (provider && m_request != 0)
        provider->cancel(m_request);
    m_request = 0;
    std::optional<catalog::CatalogQuery> q = query();
    if (!more) {
        m_books.clear();
        m_cursor.clear();
        m_hasMore = false;
        clear();
    }
    if (!q || !provider) {
        setStatus(provider ? Load::Idle : Load::Error,
                  provider ? QString() : tr("This catalogue is not available."));
        return;
    }
    if (!m_context->catalogBackend()->online()) {
        setStatus(Load::Error, tr("Dogear is in offline mode."));
        return;
    }
    m_context->recommendations().allowCatalogue(); // the listener opened the catalogue
    q->cursor = more ? m_cursor : QString();
    setStatus(Load::Loading);
    const catalog::RequestId id =
        provider->search(*q, this, [this](const Result<catalog::CatalogPage> &page) {
            if (!page) {
                if (page.error().code != ErrorCode::Cancelled)
                    setStatus(Load::Error, CatalogBackend::errorText(page.error()));
                return;
            }
            m_request = 0;
            m_books.append(page.value().books);
            m_cursor = page.value().nextCursor;
            m_hasMore = pages() && page.value().hasMore;
            setRows(rowsFor(m_books));
            setStatus(count() > 0 ? Load::Ready : Load::Empty);
        });
    m_request = id;
}

QList<QVariantMap> CatalogListModel::rowsFor(const QList<catalog::CatalogBook> &books)
{
    // LibriVox cannot filter by language: done here, on the results (QA-15).
    const QString input = languageInput().trimmed();
    const QStringList wanted = input == "*"_L1 ? QStringList()
        : input.isEmpty()                      ? deviceLanguages()
                                               : QStringList{input.toLower()};
    QList<QVariantMap> rows;
    for (const catalog::CatalogBook &book : books) {
        const QString language = bcp47FromLanguageName(book.language);
        if (!wanted.isEmpty() && !language.isEmpty() && !wanted.contains(language))
            continue;
        rows.append(catalogRow(*m_context, book));
    }
    return rows;
}

// ---- CatalogSearch / CatalogBrowse / CatalogGenres ---------------------------

CatalogSearch::CatalogSearch(QObject *parent)
    : CatalogListModel(catalogBookRoleNames(), parent)
{
}

std::optional<catalog::CatalogQuery> CatalogSearch::query() const
{
    using Kind = catalog::CatalogQuery::Kind;
    catalog::CatalogQuery q;
    if (!m_author.trimmed().isEmpty())
        q = makeQuery(Kind::Author, m_author.trimmed());
    else if (!m_genre.trimmed().isEmpty())
        q = makeQuery(Kind::Genre, m_genre.trimmed());
    else if (!m_query.trimmed().isEmpty())
        q = makeQuery(Kind::Title, m_query.trimmed());
    else
        return std::nullopt;
    return q;
}

CatalogBrowse::CatalogBrowse(QObject *parent)
    : CatalogListModel(catalogBookRoleNames(), parent)
{
}

std::optional<catalog::CatalogQuery> CatalogBrowse::query() const
{
    using Kind = catalog::CatalogQuery::Kind;
    if (m_kind == "genre"_L1 && !m_value.isEmpty())
        return makeQuery(Kind::Genre, m_value);
    if (m_kind == "author"_L1 && !m_value.isEmpty())
        return makeQuery(Kind::Author, m_value);
    if (m_kind == "language"_L1)
        return makeQuery(Kind::Newest); // filtered by language on the results
    if (m_kind == "newest"_L1 || m_kind == "popular"_L1)
        return makeQuery(Kind::Newest);
    return std::nullopt;
}

CatalogGenres::CatalogGenres(QObject *parent)
    : CatalogListModel({"name", "bookCount"}, parent)
{
}

std::optional<catalog::CatalogQuery> CatalogGenres::query() const
{
    catalog::CatalogQuery q = makeQuery(catalog::CatalogQuery::Kind::Newest);
    q.pageSize = catalog::LibriVoxProvider::MaxPageSize / 5;
    return q;
}

QList<QVariantMap> CatalogGenres::rowsFor(const QList<catalog::CatalogBook> &books)
{
    QMap<QString, int> counts;
    for (const catalog::CatalogBook &book : books) {
        for (const QString &genre : book.genres)
            ++counts[genre];
    }
    QList<QVariantMap> rows;
    for (auto it = counts.constBegin(); it != counts.constEnd(); ++it)
        rows.append({{u"name"_s, it.key()}, {u"bookCount"_s, it.value()}});
    return rows;
}

// ---- CatalogBookDetails ---------------------------------------------------------

CatalogBookDetails::CatalogBookDetails(QObject *parent)
    : QObject(parent)
    , m_context(AppContext::current())
    , m_authors(new RoleListModel({"name", "authorKey", "personId", "links"}, this))
    , m_sections(new RoleListModel({"index", "title", "durationMs", "reader"}, this))
    , m_links(new RoleListModel({"kind", "url", "label"}, this))
{
    if (!m_context)
        return;
    connect(m_context, &AppContext::libraryChanged, this, &CatalogBookDetails::refreshLibraryState);
    connect(m_context->downloadsBackend(), &DownloadsBackend::changed, this,
            &CatalogBookDetails::refreshLibraryState);
}

void CatalogBookDetails::setProviderId(const QString &id)
{
    if (id == m_providerId)
        return;
    m_providerId = id;
    Q_EMIT inputChanged();
    schedule();
}

void CatalogBookDetails::setBookKey(const QString &key)
{
    if (key == m_bookKey)
        return;
    m_bookKey = key;
    Q_EMIT inputChanged();
    schedule();
}

void CatalogBookDetails::schedule()
{
    if (m_scheduled)
        return;
    m_scheduled = true;
    QMetaObject::invokeMethod(this, &CatalogBookDetails::load, Qt::QueuedConnection);
}

void CatalogBookDetails::load()
{
    m_scheduled = false;
    m_book.reset();
    if (!m_context || m_bookKey.isEmpty()) {
        m_status = Load::Idle;
        Q_EMIT detailsChanged();
        return;
    }
    m_status = Load::Loading;
    Q_EMIT detailsChanged();
    m_context->recommendations().allowCatalogue();
    const QString provider = m_providerId, key = m_bookKey;
    m_context->catalogBackend()->fetchBook(
        provider, key, this, [this, provider, key](const Result<catalog::CatalogBook> &book) {
            if (provider != m_providerId || key != m_bookKey)
                return; // the inputs changed meanwhile
            if (!book) {
                m_status = Load::Error;
                m_errorText = CatalogBackend::errorText(book.error());
                Q_EMIT detailsChanged();
                return;
            }
            fill(book.value());
        });
}

void CatalogBookDetails::fill(const catalog::CatalogBook &book)
{
    m_book = book;
    m_title = book.title;
    m_description = book.description;
    m_language = book.language;
    m_year = book.copyrightYear.toInt();
    m_durationMs = double(std::max<qint64>(0, book.durationMs));
    m_sizeBytes = -1; // not known before the archive is fetched (QA-11)
    m_genres = book.genres;
    m_coverUrl = book.coverUrl;
    m_errorText.clear();

    QStringList readers;
    QList<QVariantMap> sections;
    for (const catalog::CatalogSection &s : book.sections) {
        QStringList names;
        for (const catalog::CatalogReader &r : s.readers) {
            names.append(r.displayName);
            if (!readers.contains(r.displayName))
                readers.append(r.displayName);
        }
        sections.append({{u"index"_s, s.index},
                         {u"title"_s, s.title},
                         {u"durationMs"_s, double(std::max<qint64>(0, s.durationMs))},
                         {u"reader"_s, names.join(u", "_s)}});
    }
    m_readers = readers;
    m_sections->setRows(sections);

    QList<QVariantMap> links;
    for (const Link &l : book.links)
        links.append({{u"kind"_s, static_cast<int>(l.kind)},
                      {u"url"_s, l.url.toString()},
                      {u"label"_s, l.label}});
    m_links->setRows(links);

    QList<QVariantMap> authors;
    for (const catalog::CatalogAuthor &a : book.authors)
        authors.append({{u"name"_s, a.displayName()},
                        {u"authorKey"_s, a.id},
                        {u"personId"_s, 0}, // matching local people: library module, later
                        {u"links"_s, QVariantList()}});
    m_authors->setRows(authors);
    m_status = Load::Ready;
    refreshLibraryState();
    resolveAuthorLinks(book);
}

void CatalogBookDetails::refreshLibraryState()
{
    if (!m_context || !m_book)
        return;
    const auto record = catalogBookRecord(*m_context, m_book->provider, m_book->id);
    const auto download = m_context->downloadsBackend()->stateFor(m_book->provider, m_book->id);
    m_inLibrary = record.has_value();
    m_libraryBookId = record ? static_cast<int>(record->value()) : 0;
    m_downloadState = download.first;
    m_downloadProgress = download.second;
    Q_EMIT detailsChanged();
}

void CatalogBookDetails::resolveAuthorLinks(const catalog::CatalogBook &book)
{
    catalog::LinkResolver &resolver = m_context->links();
    if (!resolver.config().thirdPartyLookupsAllowed)
        return; // ADR-018: no third-party lookups without consent
    for (int i = 0; i < book.authors.size(); ++i) {
        const QString authorId = book.authors.at(i).id;
        if (authorId.isEmpty())
            continue;
        resolver.linksForLibriVoxAuthor(
            authorId, this, [this, i, authorId](const Result<catalog::EntityLinks> &found) {
                if (!found || i >= m_authors->count()
                    || m_authors->rows().at(i).value(u"authorKey"_s).toString() != authorId)
                    return;
                QVariantList links;
                for (const Link &l : found.value().links)
                    links.append(QVariantMap{{u"kind"_s, static_cast<int>(l.kind)},
                                             {u"url"_s, l.url.toString()},
                                             {u"label"_s, l.label}});
                QList<QVariantMap> rows = m_authors->rows();
                rows[i].insert(u"links"_s, links);
                m_authors->setRows(rows);
            });
    }
}

void CatalogBookDetails::stream(int sectionIndex)
{
    if (m_context && !m_bookKey.isEmpty())
        m_context->playerBackend()->playCatalogBook(m_providerId, m_bookKey, sectionIndex);
}

void CatalogBookDetails::download(bool allowMetered)
{
    if (m_context && m_book)
        m_context->downloadsBackend()->download(*m_book, allowMetered);
}

void CatalogBookDetails::retry()
{
    load();
}

void CatalogBookDetails::cancelDownload()
{
    if (m_context && m_book)
        m_context->downloadsBackend()->cancelFor(m_book->provider, m_book->id);
}

} // namespace dogear::app
