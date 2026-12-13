// SPDX-License-Identifier: GPL-3.0-or-later
#include "RecommendationModels.h"

#include "AppContext.h"
#include "BookRows.h"
#include "Enums.h"
#include "RecommendationService.h"

#include <dogear/recommend/Candidate.h>
#include <dogear/storage/BookRepository.h>

#include <QJSEngine>

using namespace Qt::StringLiterals;

namespace dogear::app {

namespace Load = qmlenums::LoadStatus;

// ---- Recommendations ---------------------------------------------------------------

RecommendationsBackend::RecommendationsBackend(AppContext &context, QObject *parent)
    : QObject(parent)
    , m_context(context)
    , m_forYou(new RoleListModel(RecommendationService::roleNames(), this))
    , m_upNext(new RoleListModel(RecommendationService::roleNames(), this))
{
    connect(&context.recommendations(), &RecommendationService::updated, this,
            &RecommendationsBackend::update);
    update();
}

RecommendationsBackend *RecommendationsBackend::create(QQmlEngine *, QJSEngine *)
{
    AppContext *context = AppContext::current();
    RecommendationsBackend *self = context ? context->recommendationsBackend() : nullptr;
    if (self)
        QJSEngine::setObjectOwnership(self, QJSEngine::CppOwnership);
    return self;
}

bool RecommendationsBackend::personalised() const
{
    return m_context.recommendations().personalised();
}

int RecommendationsBackend::status() const
{
    if (m_context.recommendations().isBusy() && m_forYou->count() == 0)
        return Load::Loading;
    return m_forYou->count() + m_upNext->count() > 0 ? Load::Ready : Load::Empty;
}

void RecommendationsBackend::update()
{
    m_forYou->setRows(m_context.recommendations().forYouRows());
    m_upNext->setRows(m_context.recommendations().upNextRows());
    Q_EMIT changed();
}

void RecommendationsBackend::refresh()
{
    m_context.recommendations().refresh();
}

void RecommendationsBackend::dismiss(const QString &providerId, const QString &bookKey)
{
    m_context.recommendations().dismiss(
        providerId.isEmpty() ? bookKey : recommend::externalKey(providerId, bookKey));
}

// ---- SimilarBooks -------------------------------------------------------------------

SimilarBooks::SimilarBooks(QObject *parent)
    : RoleListModel(RecommendationService::roleNames(), parent)
    , m_context(AppContext::current())
{
    connect(this, &SimilarBooks::inputChanged, this, &SimilarBooks::rebuild);
    if (m_context)
        connect(&m_context->recommendations(), &RecommendationService::updated, this,
                &SimilarBooks::rebuild);
}

void SimilarBooks::rebuild()
{
    if (!m_context)
        return;
    QString key;
    if (m_bookId > 0)
        key = recommend::localBookKey(BookId(m_bookId));
    else if (!m_bookKey.isEmpty())
        key = m_providerId.isEmpty() ? m_bookKey : recommend::externalKey(m_providerId, m_bookKey);
    setRows(key.isEmpty() ? QList<QVariantMap>() : m_context->recommendations().similarTo(key));
    m_status = key.isEmpty() ? Load::Idle : (count() > 0 ? Load::Ready : Load::Empty);
    Q_EMIT statusChanged();
}

// ---- SeriesDetails --------------------------------------------------------------------

SeriesDetails::SeriesDetails(QObject *parent)
    : QObject(parent)
    , m_context(AppContext::current())
    , m_books(new RoleListModel(bookRoleNames(), this))
    , m_links(new RoleListModel({"kind", "url", "label"}, this))
{
    connect(this, &SeriesDetails::inputChanged, this, &SeriesDetails::refresh);
    if (m_context)
        connect(m_context, &AppContext::libraryChanged, this, &SeriesDetails::refresh);
}

void SeriesDetails::refresh()
{
    if (!m_context || m_seriesId <= 0) {
        m_books->clear();
        m_status = Load::Idle;
        Q_EMIT detailsChanged();
        return;
    }
    const auto entries = m_context->books().booksInSeries(SeriesId(m_seriesId)).valueOr({});
    m_books->setRows(bookRows(entries, m_context->rowContext()));
    m_finishedCount = 0;
    m_name.clear();
    for (const storage::LibraryEntry &e : entries) {
        if (e.progress && e.progress->status == ReadingStatus::Finished)
            ++m_finishedCount;
        for (const SeriesMembership &m : e.book.series) {
            if (m.seriesId.value() == m_seriesId && m_name.isEmpty())
                m_name = m.name;
        }
    }
    m_totalCount = static_cast<int>(entries.size());
    QVariantList gaps;
    if (!entries.isEmpty()) {
        if (const auto info = m_context->recommendations().series(entries.first().book.id)) {
            m_totalCount = std::max(m_totalCount, info->navigation.highestNumber);
            for (int number : info->navigation.missingNumbers)
                gaps.append(QVariantMap{{u"sequence"_s, number},
                                        {u"title"_s, QString()},
                                        {u"providerId"_s, QString()},
                                        {u"bookKey"_s, QString()}});
        }
    }
    m_gaps = gaps;
    m_status = entries.isEmpty() ? Load::Empty : Load::Ready;
    Q_EMIT detailsChanged();
}

} // namespace dogear::app
