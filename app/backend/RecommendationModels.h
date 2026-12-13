// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "RoleListModel.h"

#include <QPointer>
#include <QtQml/qqmlregistration.h>

class QJSEngine;
class QQmlEngine;

namespace dogear::app {

class AppContext;

/// QML singleton `Recommendations`: "For you" and "Up next in series" from
/// RecommendationService (ranked off the GUI thread; rows carry the book
/// roles, the catalogue roles and `reasonText`).
class RecommendationsBackend : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Recommendations)
    QML_SINGLETON
    Q_PROPERTY(QVariant forYou READ forYouVariant CONSTANT)
    Q_PROPERTY(QVariant upNextInSeries READ upNextVariant CONSTANT)
    Q_PROPERTY(bool personalised READ personalised NOTIFY changed)
    Q_PROPERTY(int status READ status NOTIFY changed)

public:
    explicit RecommendationsBackend(AppContext &context, QObject *parent = nullptr);
    static RecommendationsBackend *create(QQmlEngine *qmlEngine, QJSEngine *jsEngine);

    [[nodiscard]] RoleListModel *forYou() const { return m_forYou; }
    [[nodiscard]] RoleListModel *upNextInSeries() const { return m_upNext; }
    [[nodiscard]] QVariant forYouVariant() const
    {
        return QVariant::fromValue<QObject *>(m_forYou);
    }
    [[nodiscard]] QVariant upNextVariant() const
    {
        return QVariant::fromValue<QObject *>(m_upNext);
    }
    [[nodiscard]] bool personalised() const;
    [[nodiscard]] int status() const;

    Q_INVOKABLE void refresh();
    /// "Not interested": @p providerId empty for library books (bookKey is then "book:<id>").
    Q_INVOKABLE void dismiss(const QString &providerId, const QString &bookKey);

Q_SIGNALS:
    void changed();

private:
    void update();

    AppContext &m_context;
    RoleListModel *m_forYou;
    RoleListModel *m_upNext;
};

/// `SimilarBooks { bookId }` or `SimilarBooks { providerId; bookKey }`.
class SimilarBooks : public RoleListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(int bookId MEMBER m_bookId NOTIFY inputChanged)
    Q_PROPERTY(QString providerId MEMBER m_providerId NOTIFY inputChanged)
    Q_PROPERTY(QString bookKey MEMBER m_bookKey NOTIFY inputChanged)
    Q_PROPERTY(int status READ status NOTIFY statusChanged)

public:
    explicit SimilarBooks(QObject *parent = nullptr);
    [[nodiscard]] int status() const { return m_status; }
    /// Recomputes now (normally on input or recommendation changes).
    void rebuild();

Q_SIGNALS:
    void inputChanged();
    void statusChanged();

private:
    QPointer<AppContext> m_context;
    int m_bookId = 0;
    QString m_providerId;
    QString m_bookKey;
    int m_status = 0;
};

/// `SeriesDetails { seriesId }`: the series' library books in reading order,
/// how many are finished, its known length and the gaps (positions with no
/// local book; catalogue keys stay empty until a catalogue offers series).
class SeriesDetails : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(int seriesId MEMBER m_seriesId NOTIFY inputChanged)
    Q_PROPERTY(QString name MEMBER m_name NOTIFY detailsChanged)
    Q_PROPERTY(QString description MEMBER m_description NOTIFY detailsChanged)
    Q_PROPERTY(QVariant books READ booksVariant CONSTANT)
    Q_PROPERTY(int finishedCount MEMBER m_finishedCount NOTIFY detailsChanged)
    Q_PROPERTY(int totalCount MEMBER m_totalCount NOTIFY detailsChanged)
    Q_PROPERTY(QVariant links READ linksVariant CONSTANT)
    Q_PROPERTY(QVariant gaps MEMBER m_gaps NOTIFY detailsChanged)
    Q_PROPERTY(int status MEMBER m_status NOTIFY detailsChanged)

public:
    explicit SeriesDetails(QObject *parent = nullptr);
    [[nodiscard]] RoleListModel *books() const { return m_books; }
    [[nodiscard]] QVariant booksVariant() const { return QVariant::fromValue<QObject *>(m_books); }
    [[nodiscard]] QVariant linksVariant() const { return QVariant::fromValue<QObject *>(m_links); }
    void refresh();

Q_SIGNALS:
    void inputChanged();
    void detailsChanged();

private:
    QPointer<AppContext> m_context;
    int m_seriesId = 0;
    QString m_name, m_description;
    int m_finishedCount = 0, m_totalCount = 0, m_status = 0;
    QVariant m_gaps = QVariantList();
    RoleListModel *m_books;
    RoleListModel *m_links;
};

} // namespace dogear::app
