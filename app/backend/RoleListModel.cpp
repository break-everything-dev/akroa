// SPDX-License-Identifier: GPL-3.0-or-later
#include "RoleListModel.h"

namespace dogear::app {

RoleListModel::RoleListModel(QList<QByteArray> roles, QObject *parent)
    : QAbstractListModel(parent)
    , m_roles(std::move(roles))
{
}

int RoleListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant RoleListModel::data(const QModelIndex &index, int role) const
{
    const int column = role - Qt::UserRole;
    if (!index.isValid() || index.row() >= count() || column < 0 || column >= m_roles.size())
        return {};
    return m_rows.at(index.row()).value(QString::fromLatin1(m_roles.at(column)));
}

QHash<int, QByteArray> RoleListModel::roleNames() const
{
    QHash<int, QByteArray> names;
    for (int i = 0; i < m_roles.size(); ++i)
        names.insert(Qt::UserRole + i, m_roles.at(i));
    return names;
}

void RoleListModel::setRows(const QList<QVariantMap> &rows)
{
    const QString key = m_roles.isEmpty() ? QString() : QString::fromLatin1(m_roles.first());
    const qsizetype common = std::min(rows.size(), m_rows.size());
    for (qsizetype i = 0; i < common; ++i) {
        if (rows.at(i).value(key) != m_rows.at(i).value(key)) {
            beginResetModel();
            const bool sizeChanged = rows.size() != m_rows.size();
            m_rows = rows;
            endResetModel();
            if (sizeChanged)
                Q_EMIT countChanged();
            return;
        }
    }
    for (qsizetype i = 0; i < common; ++i) {
        if (rows.at(i) != m_rows.at(i)) {
            m_rows[i] = rows.at(i);
            const QModelIndex at = index(static_cast<int>(i));
            Q_EMIT dataChanged(at, at);
        }
    }
    if (rows.size() > m_rows.size()) {
        beginInsertRows({}, static_cast<int>(m_rows.size()), static_cast<int>(rows.size() - 1));
        m_rows.append(rows.mid(m_rows.size()));
        endInsertRows();
        Q_EMIT countChanged();
    } else if (rows.size() < m_rows.size()) {
        beginRemoveRows({}, static_cast<int>(rows.size()), static_cast<int>(m_rows.size() - 1));
        m_rows.resize(rows.size());
        endRemoveRows();
        Q_EMIT countChanged();
    }
}

void RoleListModel::appendRow(const QVariantMap &row)
{
    QList<QVariantMap> rows = m_rows;
    rows.append(row);
    setRows(rows);
}

void RoleListModel::removeRowAt(int row)
{
    if (row < 0 || row >= count())
        return;
    beginRemoveRows({}, row, row);
    m_rows.removeAt(row);
    endRemoveRows();
    Q_EMIT countChanged();
}

QVariantMap RoleListModel::get(int row) const
{
    return row >= 0 && row < count() ? m_rows.at(row) : QVariantMap();
}

} // namespace dogear::app
