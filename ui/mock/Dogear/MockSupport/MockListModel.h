// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

namespace dogear::mock {

// A QAbstractListModel whose rows are JavaScript objects. Every list the
// mock backend exposes is one of these, so the UI is exercised against the
// same kind of model the real backend provides (a C++ QAbstractListModel
// with named roles and `count`), never against QML's ListModel.
//
// Roles are learnt from the keys of the rows. The underscore methods are
// for the mock only; Dogear.Ui must use `count` and roles, nothing else.
class MockListModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    explicit MockListModel(QObject *parent = nullptr);

    [[nodiscard]] int count() const;
    [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void _clear();
    Q_INVOKABLE void _append(const QVariantMap &row);
    Q_INVOKABLE void _setRows(const QVariantList &rows);
    Q_INVOKABLE QVariantMap _get(int row) const;
    Q_INVOKABLE void _set(int row, const QString &role, const QVariant &value);
    Q_INVOKABLE void _remove(int row);

Q_SIGNALS:
    void countChanged();

private:
    // Adds roles for unknown keys; resets the model if any were new.
    void learnRoles(const QVariantList &rows);

    QList<QVariantMap> m_rows;
    QHash<int, QByteArray> m_roleNames;
    QHash<QString, int> m_roleIds;
};

} // namespace dogear::mock
