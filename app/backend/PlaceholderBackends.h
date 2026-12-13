// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Placeholder implementations of the contract members whose data is not
// wired yet (people pages, facets). Each has the
// contract's types, inputs and roles and reports no items
// (`status: LoadStatus.Empty`), so the UI's placeholder pages work. Kept in
// one header on purpose: each is replaced as a whole when its data lands.

#include "Enums.h"
#include "RoleListModel.h"

#include <QUrl>

class QJSEngine;
class QQmlEngine;

namespace dogear::app {

/// A list model with the contract's async status members and no rows.
class EmptyListModel : public RoleListModel
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int status READ status CONSTANT)

public:
    explicit EmptyListModel(QList<QByteArray> roles, QObject *parent = nullptr);
    [[nodiscard]] int status() const { return qmlenums::LoadStatus::Empty; }

Q_SIGNALS:
    void inputChanged();
};

class FacetModel : public EmptyListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(int kind MEMBER m_kind NOTIFY inputChanged)
    Q_PROPERTY(QString filterText MEMBER m_filterText NOTIFY inputChanged)

public:
    explicit FacetModel(QObject *parent = nullptr);

private:
    int m_kind = 0;
    QString m_filterText;
};

/// Shared shape of the detail-page placeholders: an id input, a status.
class PlaceholderDetails : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int status READ status CONSTANT)
    Q_PROPERTY(QVariant links READ linksVariant CONSTANT)

public:
    explicit PlaceholderDetails(QObject *parent = nullptr);
    [[nodiscard]] int status() const { return qmlenums::LoadStatus::Empty; }
    [[nodiscard]] RoleListModel *links() const { return m_links; }
    [[nodiscard]] QVariant linksVariant() const { return QVariant::fromValue<QObject *>(links()); }

Q_SIGNALS:
    void inputChanged();

protected:
    RoleListModel *m_links;
};

class PersonDetails : public PlaceholderDetails
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(int personId MEMBER m_personId NOTIFY inputChanged)
    Q_PROPERTY(QString name READ emptyText CONSTANT)
    Q_PROPERTY(QString biography READ emptyText CONSTANT)
    Q_PROPERTY(int birthYear READ zero CONSTANT)
    Q_PROPERTY(int deathYear READ zero CONSTANT)
    Q_PROPERTY(QUrl portraitUrl READ noUrl CONSTANT)
    Q_PROPERTY(QVariant written READ writtenVariant CONSTANT)
    Q_PROPERTY(QVariant narrated READ narratedVariant CONSTANT)

public:
    explicit PersonDetails(QObject *parent = nullptr);
    [[nodiscard]] QString emptyText() const { return {}; }
    [[nodiscard]] int zero() const { return 0; }
    [[nodiscard]] QUrl noUrl() const { return {}; }
    [[nodiscard]] RoleListModel *written() const { return m_written; }
    [[nodiscard]] QVariant writtenVariant() const
    {
        return QVariant::fromValue<QObject *>(written());
    }
    [[nodiscard]] RoleListModel *narrated() const { return m_narrated; }
    [[nodiscard]] QVariant narratedVariant() const
    {
        return QVariant::fromValue<QObject *>(narrated());
    }

private:
    int m_personId = 0;
    RoleListModel *m_written;
    RoleListModel *m_narrated;
};

} // namespace dogear::app
