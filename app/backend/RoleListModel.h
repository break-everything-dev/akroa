// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

namespace dogear::app {

/// A list model of rows with named roles (docs/ui-backend-contract.md,
/// convention 3). Rows are QVariantMaps keyed by role name; missing roles
/// read as undefined.
///
/// setRows() keeps delegates alive where it can: rows whose key role (the
/// first role) is unchanged are updated in place, a grown or shrunk tail is
/// inserted or removed; only a reordering resets the model.
class RoleListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    explicit RoleListModel(QList<QByteArray> roles, QObject *parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    [[nodiscard]] int count() const { return static_cast<int>(m_rows.size()); }
    [[nodiscard]] const QList<QVariantMap> &rows() const { return m_rows; }
    void setRows(const QList<QVariantMap> &rows);
    void appendRow(const QVariantMap &row);
    void removeRowAt(int row);
    void clear() { setRows({}); }

    /// The row as a JavaScript object (like ListModel.get()).
    Q_INVOKABLE QVariantMap get(int row) const;

Q_SIGNALS:
    void countChanged();

private:
    QList<QByteArray> m_roles;
    QList<QVariantMap> m_rows;
};

} // namespace dogear::app
