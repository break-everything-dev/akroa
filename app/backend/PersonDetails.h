// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "RoleListModel.h"

#include <QPointer>
#include <QUrl>

namespace dogear::app {

class AppContext;

/// Instantiable QML type `PersonDetails { personId }`: a person's books in
/// the library (`written`, `narrated`; book roles), what is known about them,
/// and links: stored ones, or resolved for a LibriVox author when the
/// listener allows online lookups (ADR-018, ADR-022).
class PersonDetails : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(int personId READ personId WRITE setPersonId NOTIFY inputChanged)
    Q_PROPERTY(QString name MEMBER m_name NOTIFY detailsChanged)
    Q_PROPERTY(QString biography MEMBER m_biography NOTIFY detailsChanged)
    Q_PROPERTY(int birthYear MEMBER m_birthYear NOTIFY detailsChanged)
    Q_PROPERTY(int deathYear MEMBER m_deathYear NOTIFY detailsChanged)
    Q_PROPERTY(QUrl portraitUrl MEMBER m_portraitUrl NOTIFY detailsChanged)
    Q_PROPERTY(QVariant links READ linksVariant CONSTANT)
    Q_PROPERTY(QVariant written READ writtenVariant CONSTANT)
    Q_PROPERTY(QVariant narrated READ narratedVariant CONSTANT)
    Q_PROPERTY(int status MEMBER m_status NOTIFY detailsChanged)

public:
    explicit PersonDetails(QObject *parent = nullptr);

    [[nodiscard]] int personId() const { return m_personId; }
    void setPersonId(int personId);
    [[nodiscard]] RoleListModel *written() const { return m_written; }
    [[nodiscard]] RoleListModel *narrated() const { return m_narrated; }
    [[nodiscard]] RoleListModel *links() const { return m_links; }
    [[nodiscard]] QVariant writtenVariant() const
    {
        return QVariant::fromValue<QObject *>(m_written);
    }
    [[nodiscard]] QVariant narratedVariant() const
    {
        return QVariant::fromValue<QObject *>(m_narrated);
    }
    [[nodiscard]] QVariant linksVariant() const { return QVariant::fromValue<QObject *>(m_links); }
    /// Reads everything now (normally on input or library changes).
    void refresh();

Q_SIGNALS:
    void inputChanged();
    void detailsChanged();

private:
    void resolveLinks(const QString &libriVoxId);

    QPointer<AppContext> m_context;
    int m_personId = 0;
    QString m_name, m_biography;
    int m_birthYear = 0, m_deathYear = 0, m_status = 0;
    QUrl m_portraitUrl;
    RoleListModel *m_written;
    RoleListModel *m_narrated;
    RoleListModel *m_links;
};

} // namespace dogear::app
