// SPDX-License-Identifier: GPL-3.0-or-later
#include "PlaceholderBackends.h"

#include "AppBackend.h"
#include "AppContext.h"
#include "SettingsStore.h"

#include <QJSEngine>

using namespace Qt::StringLiterals;

namespace dogear::app {

namespace {

constexpr double BytesPerGigabyte = 1e9;

template <typename T>
T *singleton(T *object)
{
    if (object)
        QJSEngine::setObjectOwnership(object, QJSEngine::CppOwnership);
    return object;
}

void notAvailable()
{
    if (AppContext *context = AppContext::current())
        context->appBackend()->post(qmlenums::NoticeKind::Info,
                                    AppBackend::tr("This is not available yet."));
}

} // namespace

QList<QByteArray> catalogBookRoleNames()
{
    return {"providerId", "bookKey",       "bookId",           "title",     "authors",
            "coverUrl",   "durationMs",    "language",         "year",      "summary",
            "inLibrary",  "downloadState", "downloadProgress", "reasonText"};
}

EmptyListModel::EmptyListModel(QList<QByteArray> roles, QObject *parent)
    : RoleListModel(std::move(roles), parent)
{
}

RecommendationsBackend::RecommendationsBackend(QObject *parent)
    : QObject(parent)
    , m_forYou(new RoleListModel(catalogBookRoleNames(), this))
    , m_upNext(new RoleListModel(catalogBookRoleNames(), this))
{
}

RecommendationsBackend *RecommendationsBackend::create(QQmlEngine *, QJSEngine *)
{
    AppContext *context = AppContext::current();
    return singleton(context ? context->recommendationsBackend() : nullptr);
}

void RecommendationsBackend::dismiss(const QString &, const QString &) { }

CatalogBackend::CatalogBackend(QObject *parent)
    : QObject(parent)
    , m_providers(new RoleListModel(
          {"providerId", "name", "summary", "homepageUrl", "canSearch", "canStream", "canDownload"},
          this))
{
}

CatalogBackend *CatalogBackend::create(QQmlEngine *, QJSEngine *)
{
    AppContext *context = AppContext::current();
    return singleton(context ? context->catalogBackend() : nullptr);
}

DownloadsBackend::DownloadsBackend(AppContext &context, QObject *parent)
    : QObject(parent)
    , m_context(context)
    , m_items(new RoleListModel({"downloadId", "providerId", "bookKey", "bookId", "title",
                                 "authors", "coverUrl", "state", "receivedBytes", "totalBytes",
                                 "progress", "bytesPerSecond", "errorText"},
                                this))
{
    connect(&context.settings(), &SettingsStore::changed, this, [this](const QString &key) {
        if (key == "downloads/storageBudgetGb"_L1)
            Q_EMIT budgetChanged();
    });
}

DownloadsBackend *DownloadsBackend::create(QQmlEngine *, QJSEngine *)
{
    AppContext *context = AppContext::current();
    return singleton(context ? context->downloadsBackend() : nullptr);
}

double DownloadsBackend::budgetBytes() const
{
    return m_context.settings().value(u"downloads/storageBudgetGb"_s).toDouble() * BytesPerGigabyte;
}

void DownloadsBackend::exportTo(int downloadId, const QUrl &)
{
    Q_EMIT exportFinished(downloadId, false, tr("Downloads are not available yet."));
}

FacetModel::FacetModel(QObject *parent)
    : EmptyListModel({"facetId", "name", "bookCount", "coverUrl"}, parent)
{
}

SimilarBooks::SimilarBooks(QObject *parent)
    : EmptyListModel(catalogBookRoleNames(), parent)
{
}

CatalogSearch::CatalogSearch(QObject *parent)
    : EmptyListModel(catalogBookRoleNames(), parent)
{
}

CatalogBrowse::CatalogBrowse(QObject *parent)
    : EmptyListModel(catalogBookRoleNames(), parent)
{
}

CatalogGenres::CatalogGenres(QObject *parent)
    : EmptyListModel({"name", "bookCount"}, parent)
{
}

PlaceholderDetails::PlaceholderDetails(QObject *parent)
    : QObject(parent)
    , m_links(new RoleListModel({"kind", "url", "label"}, this))
{
}

PersonDetails::PersonDetails(QObject *parent)
    : PlaceholderDetails(parent)
    , m_written(new RoleListModel(bookRoleNames(), this))
    , m_narrated(new RoleListModel(bookRoleNames(), this))
{
}

SeriesDetails::SeriesDetails(QObject *parent)
    : PlaceholderDetails(parent)
    , m_books(new RoleListModel(bookRoleNames(), this))
{
}

CatalogBookDetails::CatalogBookDetails(QObject *parent)
    : PlaceholderDetails(parent)
    , m_authors(new RoleListModel({"name", "authorKey", "links"}, this))
    , m_sections(new RoleListModel({"index", "title", "durationMs", "reader"}, this))
{
}

void CatalogBookDetails::stream(int)
{
    notAvailable();
}

void CatalogBookDetails::download()
{
    notAvailable();
}

} // namespace dogear::app
