// SPDX-License-Identifier: MIT
#include "BookListModel.h"

#include "AppContext.h"
#include "Enums.h"
#include "Logging.h"
#include "SettingsStore.h"

#include <akroa/storage/BookRepository.h>
#include <akroa/storage/PersonRepository.h>
#include <akroa/storage/SeriesRepository.h>
#include <akroa/storage/TagRepository.h>

namespace akroa::app {

namespace {

const QString IgnoreArticlesKey = QStringLiteral("library/ignoreArticles");

storage::LibrarySort librarySort(int sort, bool hasSeries)
{
    using storage::LibrarySort;
    switch (sort) {
    case qmlenums::BookSort::Author:
        return LibrarySort::Author;
    case qmlenums::BookSort::DateAdded:
        return LibrarySort::AddedAt;
    case qmlenums::BookSort::LastPlayed:
        return LibrarySort::LastPlayed;
    case qmlenums::BookSort::Duration:
        return LibrarySort::Duration;
    case qmlenums::BookSort::Progress:
        return LibrarySort::Progress;
    case qmlenums::BookSort::Series:
        return hasSeries ? LibrarySort::SeriesSequence : LibrarySort::Title;
    default:
        return LibrarySort::Title;
    }
}

} // namespace

BookListModel::BookListModel(QObject *parent)
    : RoleListModel(bookRoleNames(), parent)
    , m_context(AppContext::current())
{
    connect(this, &BookListModel::inputChanged, this, [this]() {
        m_limit = PageSize;
        schedule();
    });
    if (m_context) {
        connect(m_context, &AppContext::libraryChanged, this, &BookListModel::schedule);
        connect(&m_context->settings(), &SettingsStore::changed, this, [this](const QString &key) {
            if (key == IgnoreArticlesKey)
                schedule();
        });
    }
    schedule();
}

void BookListModel::schedule()
{
    if (m_scheduled)
        return;
    m_scheduled = true;
    QMetaObject::invokeMethod(this, &BookListModel::rebuildNow, Qt::QueuedConnection);
}

void BookListModel::rebuildNow()
{
    m_scheduled = false;
    if (!m_context)
        return;
    storage::LibraryQuery query;
    query.text = m_filterText.trimmed();
    if (m_readingStatusFilter >= 0)
        query.status = static_cast<ReadingStatus>(m_readingStatusFilter);
    if (m_missingOnly)
        query.availability = Availability::Missing;
    else if (!m_includeMissing)
        query.availability = Availability::Present;
    query.person = PersonId(m_personId);
    query.series = SeriesId(m_seriesId);
    query.tag = TagId(m_tagId);
    query.sort = librarySort(m_sort, m_seriesId > 0);
    query.descending = m_descending;
    query.titleAsWritten = !m_context->settings().value(IgnoreArticlesKey).toBool();
    query.limit = m_limit;
    if (m_sourceFilter == 1)
        query.libraryRoot = m_context->downloadsRoot();
    const bool matchesSomething = applyFacet(query);
    // Filters storage cannot express are applied here, on the full result.
    const bool languageFacet =
        m_facetKind == qmlenums::FacetKind::Languages && !m_facetValue.isEmpty();
    const bool clientSide = languageFacet || m_sourceFilter == 0;
    if (clientSide)
        query.limit = -1;

    storage::BookRepository &books = m_context->books();
    auto entries = matchesSomething
        ? books.list(query)
        : Result<QList<storage::LibraryEntry>>(QList<storage::LibraryEntry>());
    if (!entries) {
        qCWarning(lcApp) << "Listing books failed:" << entries.error();
        m_status = qmlenums::LoadStatus::Error;
        Q_EMIT statusChanged();
        return;
    }
    QList<storage::LibraryEntry> found = std::move(entries).value();
    if (clientSide) {
        const LibraryRootId downloads = m_context->downloadsRoot();
        found.removeIf([&](const storage::LibraryEntry &e) {
            return (languageFacet
                    && e.book.language.compare(m_facetValue, Qt::CaseInsensitive) != 0)
                || (m_sourceFilter == 0 && e.book.libraryRootId == downloads);
        });
    }
    const int total = clientSide || !matchesSomething
        ? static_cast<int>(found.size())
        : books.count(query).valueOr(static_cast<int>(found.size()));
    if (clientSide && found.size() > m_limit)
        found.resize(m_limit);
    if (total != m_total) {
        m_total = total;
        Q_EMIT totalChanged();
    }
    setRows(bookRows(found, m_context->rowContext()));
    const int status = m_total > 0 ? qmlenums::LoadStatus::Ready : qmlenums::LoadStatus::Empty;
    if (status != m_status) {
        m_status = status;
        Q_EMIT statusChanged();
    }
}

bool BookListModel::applyFacet(storage::LibraryQuery &query) const
{
    namespace Facet = qmlenums::FacetKind;
    const QString value = m_facetValue.trimmed();
    if (value.isEmpty() || m_facetKind < 0)
        return true;
    bool isId = false;
    const qint64 id = value.toLongLong(&isId);
    storage::Database &db = m_context->database();
    switch (m_facetKind) {
    case Facet::Authors:
    case Facet::Narrators: {
        query.personRole =
            m_facetKind == Facet::Authors ? ContributorRole::Author : ContributorRole::Narrator;
        if (isId) {
            query.person = PersonId(id);
            return true;
        }
        const auto person = storage::PersonRepository(db).findByName(value);
        if (!person || !person.value())
            return false;
        query.person = person.value()->id;
        return true;
    }
    case Facet::Series:
        if (isId) {
            query.series = SeriesId(id);
            return true;
        }
        for (const storage::SeriesFacet &f :
             storage::SeriesRepository(db).listWithBookCounts().valueOr({})) {
            if (f.series.name.compare(value, Qt::CaseInsensitive) == 0) {
                query.series = f.series.id;
                return true;
            }
        }
        return false;
    case Facet::Genres:
    case Facet::Topics:
    case Facet::AgeGroups:
    case Facet::Tags: {
        if (isId) {
            query.tag = TagId(id);
            return true;
        }
        const TagKind kind = m_facetKind == Facet::Genres ? TagKind::Genre
            : m_facetKind == Facet::Topics                ? TagKind::Topic
            : m_facetKind == Facet::AgeGroups             ? TagKind::AgeGroup
                                                          : TagKind::Custom;
        for (const storage::TagFacet &f :
             storage::TagRepository(db).listWithBookCounts(kind).valueOr({})) {
            if (f.tag.name.compare(value, Qt::CaseInsensitive) == 0) {
                query.tag = f.tag.id;
                return true;
            }
        }
        return false;
    }
    default:
        return true; // Languages: filtered after the query
    }
}

bool BookListModel::canFetchMore(const QModelIndex &parent) const
{
    return !parent.isValid() && rowCount() < m_total && rowCount() >= m_limit;
}

void BookListModel::fetchMore(const QModelIndex &parent)
{
    if (!canFetchMore(parent))
        return;
    m_limit += PageSize;
    rebuildNow();
}

} // namespace akroa::app
