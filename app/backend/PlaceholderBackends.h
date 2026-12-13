// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Placeholder implementations of the contract members whose modules are not
// wired yet (catalog, recommend, downloads, people/series pages, facets).
// Each has the contract's types, inputs and roles and reports no items
// (`status: LoadStatus.Empty`), so the UI's placeholder pages work. Kept in
// one header on purpose: each is replaced as a whole when its module lands.

#include "Enums.h"
#include "RoleListModel.h"

#include <QUrl>

class QJSEngine;
class QQmlEngine;

namespace dogear::app {

class AppContext;

/// Catalogue book roles (+ bookId for recommendation rows).
[[nodiscard]] QList<QByteArray> catalogBookRoleNames();

/// A list model with the contract's async status members and no rows.
class EmptyListModel : public RoleListModel
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int status READ status CONSTANT)
    Q_PROPERTY(QString errorText READ errorText CONSTANT)
    Q_PROPERTY(bool canFetchMore READ canFetch CONSTANT)

public:
    explicit EmptyListModel(QList<QByteArray> roles, QObject *parent = nullptr);
    [[nodiscard]] int status() const { return qmlenums::LoadStatus::Empty; }
    [[nodiscard]] QString errorText() const { return {}; }
    [[nodiscard]] bool canFetch() const { return false; }
    using RoleListModel::fetchMore;
    Q_INVOKABLE void fetchMore() { }
    Q_INVOKABLE void refresh() { }

Q_SIGNALS:
    void inputChanged();
};

class RecommendationsBackend : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Recommendations)
    QML_SINGLETON
    Q_PROPERTY(dogear::app::RoleListModel *forYou READ forYou CONSTANT)
    Q_PROPERTY(dogear::app::RoleListModel *upNextInSeries READ upNextInSeries CONSTANT)
    Q_PROPERTY(bool personalised READ personalised CONSTANT)
    Q_PROPERTY(int status READ status CONSTANT)

public:
    explicit RecommendationsBackend(QObject *parent = nullptr);
    static RecommendationsBackend *create(QQmlEngine *qmlEngine, QJSEngine *jsEngine);
    [[nodiscard]] RoleListModel *forYou() const { return m_forYou; }
    [[nodiscard]] RoleListModel *upNextInSeries() const { return m_upNext; }
    [[nodiscard]] bool personalised() const { return false; }
    [[nodiscard]] int status() const { return qmlenums::LoadStatus::Empty; }
    Q_INVOKABLE void refresh() { }
    Q_INVOKABLE void dismiss(const QString &providerId, const QString &bookKey);

private:
    RoleListModel *m_forYou;
    RoleListModel *m_upNext;
};

class CatalogBackend : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Catalog)
    QML_SINGLETON
    Q_PROPERTY(dogear::app::RoleListModel *providers READ providers CONSTANT)
    Q_PROPERTY(bool online READ online CONSTANT)

public:
    explicit CatalogBackend(QObject *parent = nullptr);
    static CatalogBackend *create(QQmlEngine *qmlEngine, QJSEngine *jsEngine);
    [[nodiscard]] RoleListModel *providers() const { return m_providers; }
    [[nodiscard]] bool online() const { return false; }

private:
    RoleListModel *m_providers;
};

class DownloadsBackend : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Downloads)
    QML_SINGLETON
    Q_PROPERTY(dogear::app::RoleListModel *items READ items CONSTANT)
    Q_PROPERTY(int activeCount READ activeCount CONSTANT)
    Q_PROPERTY(double usedBytes READ usedBytes CONSTANT)
    Q_PROPERTY(double budgetBytes READ budgetBytes NOTIFY budgetChanged)

public:
    explicit DownloadsBackend(AppContext &context, QObject *parent = nullptr);
    static DownloadsBackend *create(QQmlEngine *qmlEngine, QJSEngine *jsEngine);
    [[nodiscard]] RoleListModel *items() const { return m_items; }
    [[nodiscard]] int activeCount() const { return 0; }
    [[nodiscard]] double usedBytes() const { return 0; }
    [[nodiscard]] double budgetBytes() const;
    Q_INVOKABLE void pause(int) { }
    Q_INVOKABLE void resume(int) { }
    Q_INVOKABLE void cancel(int) { }
    Q_INVOKABLE void retry(int) { }
    Q_INVOKABLE void pauseAll() { }
    Q_INVOKABLE void resumeAll() { }
    Q_INVOKABLE void remove(int) { }
    Q_INVOKABLE void exportTo(int downloadId, const QUrl &folderUrl);

Q_SIGNALS:
    void budgetChanged();
    void exportFinished(int downloadId, bool ok, const QString &message);

private:
    AppContext &m_context;
    RoleListModel *m_items;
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

class CatalogSearch : public EmptyListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString providerId MEMBER m_providerId NOTIFY inputChanged)
    Q_PROPERTY(QString query MEMBER m_query NOTIFY inputChanged)
    Q_PROPERTY(QString genre MEMBER m_genre NOTIFY inputChanged)
    Q_PROPERTY(QString author MEMBER m_author NOTIFY inputChanged)
    Q_PROPERTY(QString language MEMBER m_language NOTIFY inputChanged)

public:
    explicit CatalogSearch(QObject *parent = nullptr);

private:
    QString m_providerId, m_query, m_genre, m_author, m_language;
};

class CatalogBrowse : public EmptyListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString providerId MEMBER m_providerId NOTIFY inputChanged)
    Q_PROPERTY(QString kind MEMBER m_kind NOTIFY inputChanged)
    Q_PROPERTY(QString value MEMBER m_value NOTIFY inputChanged)

public:
    explicit CatalogBrowse(QObject *parent = nullptr);

private:
    QString m_providerId, m_kind, m_value;
};

class CatalogGenres : public EmptyListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString providerId MEMBER m_providerId NOTIFY inputChanged)

public:
    explicit CatalogGenres(QObject *parent = nullptr);

private:
    QString m_providerId;
};

/// Shared shape of the detail-page placeholders: an id input, a status.
class PlaceholderDetails : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int status READ status CONSTANT)
    Q_PROPERTY(QString errorText READ errorText CONSTANT)
    Q_PROPERTY(dogear::app::RoleListModel *links READ links CONSTANT)

public:
    explicit PlaceholderDetails(QObject *parent = nullptr);
    [[nodiscard]] int status() const { return qmlenums::LoadStatus::Empty; }
    [[nodiscard]] QString errorText() const { return {}; }
    [[nodiscard]] RoleListModel *links() const { return m_links; }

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
    Q_PROPERTY(dogear::app::RoleListModel *written READ written CONSTANT)
    Q_PROPERTY(dogear::app::RoleListModel *narrated READ narrated CONSTANT)

public:
    explicit PersonDetails(QObject *parent = nullptr);
    [[nodiscard]] QString emptyText() const { return {}; }
    [[nodiscard]] int zero() const { return 0; }
    [[nodiscard]] QUrl noUrl() const { return {}; }
    [[nodiscard]] RoleListModel *written() const { return m_written; }
    [[nodiscard]] RoleListModel *narrated() const { return m_narrated; }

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
    Q_PROPERTY(dogear::app::RoleListModel *books READ books CONSTANT)
    Q_PROPERTY(int finishedCount READ zero CONSTANT)
    Q_PROPERTY(int totalCount READ zero CONSTANT)

public:
    explicit SeriesDetails(QObject *parent = nullptr);
    [[nodiscard]] QString emptyText() const { return {}; }
    [[nodiscard]] int zero() const { return 0; }
    [[nodiscard]] RoleListModel *books() const { return m_books; }

private:
    int m_seriesId = 0;
    RoleListModel *m_books;
};

class CatalogBookDetails : public PlaceholderDetails
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString providerId MEMBER m_providerId NOTIFY inputChanged)
    Q_PROPERTY(QString bookKey MEMBER m_bookKey NOTIFY inputChanged)
    Q_PROPERTY(QString title READ emptyText CONSTANT)
    Q_PROPERTY(dogear::app::RoleListModel *authorsModel READ authorsModel CONSTANT)
    Q_PROPERTY(QVariant readers READ emptyList CONSTANT)
    Q_PROPERTY(QString description READ emptyText CONSTANT)
    Q_PROPERTY(QString language READ emptyText CONSTANT)
    Q_PROPERTY(int year READ zero CONSTANT)
    Q_PROPERTY(double durationMs READ zeroReal CONSTANT)
    Q_PROPERTY(double sizeBytes READ zeroReal CONSTANT)
    Q_PROPERTY(QVariant genres READ emptyList CONSTANT)
    Q_PROPERTY(QUrl coverUrl READ noUrl CONSTANT)
    Q_PROPERTY(dogear::app::RoleListModel *sections READ sections CONSTANT)
    Q_PROPERTY(bool inLibrary READ no CONSTANT)
    Q_PROPERTY(int libraryBookId READ zero CONSTANT)
    Q_PROPERTY(int downloadState READ zero CONSTANT)
    Q_PROPERTY(double downloadProgress READ zeroReal CONSTANT)

public:
    explicit CatalogBookDetails(QObject *parent = nullptr);
    [[nodiscard]] QString emptyText() const { return {}; }
    [[nodiscard]] QVariant emptyList() const { return QStringList(); }
    [[nodiscard]] int zero() const { return 0; }
    [[nodiscard]] double zeroReal() const { return 0; }
    [[nodiscard]] bool no() const { return false; }
    [[nodiscard]] QUrl noUrl() const { return {}; }
    [[nodiscard]] RoleListModel *authorsModel() const { return m_authors; }
    [[nodiscard]] RoleListModel *sections() const { return m_sections; }
    Q_INVOKABLE void stream(int sectionIndex);
    Q_INVOKABLE void download();
    Q_INVOKABLE void cancelDownload() { }

private:
    QString m_providerId;
    QString m_bookKey;
    RoleListModel *m_authors;
    RoleListModel *m_sections;
};

} // namespace dogear::app
