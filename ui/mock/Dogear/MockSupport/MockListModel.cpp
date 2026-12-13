// SPDX-License-Identifier: GPL-3.0-or-later
#include "MockListModel.h"

namespace dogear::mock {

MockListModel::MockListModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int MockListModel::count() const
{
    return static_cast<int>(m_rows.size());
}

int MockListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

QVariant MockListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= count())
        return {};
    const auto name = m_roleNames.value(role);
    return m_rows.at(index.row()).value(QString::fromUtf8(name));
}

QHash<int, QByteArray> MockListModel::roleNames() const
{
    return m_roleNames;
}

void MockListModel::learnRoles(const QVariantList &rows)
{
    bool added = false;
    for (const QVariant &row : rows) {
        const QVariantMap map = row.toMap();
        for (auto it = map.cbegin(); it != map.cend(); ++it) {
            if (m_roleIds.contains(it.key()))
                continue;
            const int id = Qt::UserRole + 1 + static_cast<int>(m_roleIds.size());
            m_roleIds.insert(it.key(), id);
            m_roleNames.insert(id, it.key().toUtf8());
            added = true;
        }
    }
    if (added) {
        // Views read role names when they attach or on reset.
        beginResetModel();
        endResetModel();
    }
}

void MockListModel::_clear()
{
    if (m_rows.isEmpty())
        return;
    beginResetModel();
    m_rows.clear();
    endResetModel();
    Q_EMIT countChanged();
}

void MockListModel::_append(const QVariantMap &row)
{
    learnRoles({row});
    const int at = count();
    beginInsertRows({}, at, at);
    m_rows.append(row);
    endInsertRows();
    Q_EMIT countChanged();
}

void MockListModel::_setRows(const QVariantList &rows)
{
    learnRoles(rows);
    const int before = count();
    beginResetModel();
    m_rows.clear();
    m_rows.reserve(rows.size());
    for (const QVariant &row : rows)
        m_rows.append(row.toMap());
    endResetModel();
    if (before != count())
        Q_EMIT countChanged();
}

QVariantMap MockListModel::_get(int row) const
{
    return row >= 0 && row < count() ? m_rows.at(row) : QVariantMap{};
}

void MockListModel::_set(int row, const QString &role, const QVariant &value)
{
    if (row < 0 || row >= count())
        return;
    learnRoles({QVariantMap{{role, value}}});
    m_rows[row].insert(role, value);
    const QModelIndex at = index(row);
    Q_EMIT dataChanged(at, at, {m_roleIds.value(role)});
}

void MockListModel::_remove(int row)
{
    if (row < 0 || row >= count())
        return;
    beginRemoveRows({}, row, row);
    m_rows.removeAt(row);
    endRemoveRows();
    Q_EMIT countChanged();
}

} // namespace dogear::mock
