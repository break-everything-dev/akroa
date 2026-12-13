// SPDX-License-Identifier: GPL-3.0-or-later
#include "PlaceholderBackends.h"

#include "AppContext.h"
#include "CatalogBooks.h"

#include <QJSEngine>

namespace dogear::app {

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
    RecommendationsBackend *self = context ? context->recommendationsBackend() : nullptr;
    if (self)
        QJSEngine::setObjectOwnership(self, QJSEngine::CppOwnership);
    return self;
}

void RecommendationsBackend::dismiss(const QString &, const QString &) { }

FacetModel::FacetModel(QObject *parent)
    : EmptyListModel({"facetId", "name", "bookCount", "coverUrl"}, parent)
{
}

SimilarBooks::SimilarBooks(QObject *parent)
    : EmptyListModel(catalogBookRoleNames(), parent)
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

} // namespace dogear::app
