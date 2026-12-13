// SPDX-License-Identifier: GPL-3.0-or-later
#include "PlaceholderBackends.h"

#include "BookRows.h"

namespace dogear::app {

EmptyListModel::EmptyListModel(QList<QByteArray> roles, QObject *parent)
    : RoleListModel(std::move(roles), parent)
{
}

FacetModel::FacetModel(QObject *parent)
    : EmptyListModel({"facetId", "name", "bookCount", "coverUrl"}, parent)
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

} // namespace dogear::app
