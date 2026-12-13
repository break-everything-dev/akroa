// SPDX-License-Identifier: GPL-3.0-or-later
#include "BookListModel.h"

#include "AppContext.h"
#include "Enums.h"
#include "Logging.h"

#include <dogear/storage/BookRepository.h>

namespace dogear::app {

namespace {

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
    if (m_context)
        connect(m_context, &AppContext::libraryChanged, this, &BookListModel::schedule);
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
    query.limit = m_limit;

    storage::BookRepository &books = m_context->books();
    auto entries = books.list(query);
    if (!entries) {
        qCWarning(lcApp) << "Listing books failed:" << entries.error();
        m_status = qmlenums::LoadStatus::Error;
        Q_EMIT statusChanged();
        return;
    }
    m_total = books.count(query).valueOr(static_cast<int>(entries.value().size()));
    setRows(bookRows(entries.value(), m_context->rowContext()));
    const int status = count() > 0 ? qmlenums::LoadStatus::Ready : qmlenums::LoadStatus::Empty;
    if (status != m_status) {
        m_status = status;
        Q_EMIT statusChanged();
    }
}

bool BookListModel::canFetchMore(const QModelIndex &parent) const
{
    return !parent.isValid() && count() < m_total && count() >= m_limit;
}

void BookListModel::fetchMore(const QModelIndex &parent)
{
    if (!canFetchMore(parent))
        return;
    m_limit += PageSize;
    rebuildNow();
}

} // namespace dogear::app
