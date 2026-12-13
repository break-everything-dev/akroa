// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Placeholder implementations of the contract members whose data is not
// wired yet (recommend module, people/series pages, facets). Each has the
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

class RecommendationsBackend : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Recommendations)
    QML_SINGLETON
    Q_PROPERTY(QVariant forYou READ forYouVariant CONSTANT)
    Q_PROPERTY(QVariant upNextInSeries READ upNextInSeriesVariant CONSTANT)
    Q_PROPERTY(bool personalised READ personalised CONSTANT)
    Q_PROPERTY(int status READ status CONSTANT)

public:
    explicit RecommendationsBackend(QObject *parent = nullptr);
    static RecommendationsBackend *create(QQmlEngine *qmlEngine, QJSEngine *jsEngine);
    [[nodiscard]] RoleListModel *forYou() const { return m_forYou; }
    [[nodiscard]] QVariant forYouVariant() const
    {
        return QVariant::fromValue<QObject *>(forYou());
    }
    [[nodiscard]] RoleListModel *upNextInSeries() const { return m_upNext; }
    [[nodiscard]] QVariant upNextInSeriesVariant() const
    {
        return QVariant::fromValue<QObject *>(upNextInSeries());
    }
    [[nodiscard]] bool personalised() const { return false; }
    [[nodiscard]] int status() const { return qmlenums::LoadStatus::Empty; }
    Q_INVOKABLE void refresh() { }
    Q_INVOKABLE void dismiss(const QString &providerId, const QString &bookKey);

private:
    RoleListModel *m_forYou;
    RoleListModel *m_upNext;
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

class SimilarBooks : public EmptyListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(int bookId MEMBER m_bookId NOTIFY inputChanged)
    Q_PROPERTY(QString providerId MEMBER m_providerId NOTIFY inputChanged)
    Q_PROPERTY(QString bookKey MEMBER m_bookKey NOTIFY inputChanged)

public:
    explicit SimilarBooks(QObject *parent = nullptr);

private:
    int m_bookId = 0;
    QString m_providerId;
    QString m_bookKey;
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

class SeriesDetails : public PlaceholderDetails
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(int seriesId MEMBER m_seriesId NOTIFY inputChanged)
    Q_PROPERTY(QString name READ emptyText CONSTANT)
    Q_PROPERTY(QString description READ emptyText CONSTANT)
    Q_PROPERTY(QVariant books READ booksVariant CONSTANT)
    Q_PROPERTY(int finishedCount READ zero CONSTANT)
    Q_PROPERTY(int totalCount READ zero CONSTANT)
    Q_PROPERTY(QVariant gaps READ gaps CONSTANT)

public:
    explicit SeriesDetails(QObject *parent = nullptr);
    [[nodiscard]] QString emptyText() const { return {}; }
    [[nodiscard]] int zero() const { return 0; }
    [[nodiscard]] RoleListModel *books() const { return m_books; }
    [[nodiscard]] QVariant booksVariant() const { return QVariant::fromValue<QObject *>(books()); }
    [[nodiscard]] QVariant gaps() const { return QVariantList(); }

private:
    int m_seriesId = 0;
    RoleListModel *m_books;
};

} // namespace dogear::app
