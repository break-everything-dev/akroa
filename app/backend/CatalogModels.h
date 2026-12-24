// SPDX-License-Identifier: MIT
#pragma once

#include "RoleListModel.h"

#include <akroa/catalog/CatalogTypes.h>

#include <QPointer>
#include <QUrl>

#include <optional>

namespace akroa::app {

class AppContext;

/// Base of the catalogue lists: runs the query its inputs describe (on the
/// next event-loop turn after they change), pages with fetchMore(), and
/// exposes the contract's `status`, `errorText` and `canFetchMore`.
class CatalogListModel : public RoleListModel
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY statusChanged)
    Q_PROPERTY(bool canFetchMore READ hasMore NOTIFY statusChanged)

public:
    [[nodiscard]] int status() const { return m_status; }
    [[nodiscard]] QString errorText() const { return m_errorText; }
    [[nodiscard]] bool hasMore() const { return m_hasMore; }
    using RoleListModel::fetchMore;
    Q_INVOKABLE void fetchMore();
    Q_INVOKABLE void refresh();
    [[nodiscard]] bool canFetchMore(const QModelIndex &parent) const override;
    void fetchMore(const QModelIndex &parent) override;

Q_SIGNALS:
    void inputChanged();
    void statusChanged();

protected:
    explicit CatalogListModel(QList<QByteArray> roles, QObject *parent = nullptr);
    /// The query for the current inputs; nullopt = nothing to ask (Idle).
    [[nodiscard]] virtual std::optional<catalog::CatalogQuery> query() const = 0;
    [[nodiscard]] virtual QString providerId() const = 0;
    /// Rows for the books received so far (default: one catalogue row each).
    [[nodiscard]] virtual QList<QVariantMap> rowsFor(const QList<catalog::CatalogBook> &books);
    [[nodiscard]] virtual bool pages() const { return true; }
    /// The `language` input: empty = the device languages, "*" = any.
    [[nodiscard]] virtual QString languageInput() const { return {}; }
    QPointer<AppContext> m_context;

private:
    void schedule();
    void run(bool more);
    void setStatus(int status, const QString &errorText = {});

    int m_status = 0;
    QString m_errorText;
    bool m_hasMore = false;
    bool m_scheduled = false;
    QString m_cursor;
    catalog::RequestId m_request = 0;
    QList<catalog::CatalogBook> m_books;
};

/// `CatalogSearch { query; author; genre; language; providerId }`.
class CatalogSearch : public CatalogListModel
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

protected:
    [[nodiscard]] std::optional<catalog::CatalogQuery> query() const override;
    [[nodiscard]] QString providerId() const override { return m_providerId; }
    [[nodiscard]] QString languageInput() const override { return m_language; }

private:
    QString m_providerId, m_query, m_genre, m_author, m_language;
};

/// `CatalogBrowse { kind: "newest" | "popular" | "genre" | "author" | "language"; value }`.
/// LibriVox has no popularity order: "popular" lists the newest books.
class CatalogBrowse : public CatalogListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString providerId MEMBER m_providerId NOTIFY inputChanged)
    Q_PROPERTY(QString kind MEMBER m_kind NOTIFY inputChanged)
    Q_PROPERTY(QString value MEMBER m_value NOTIFY inputChanged)
    Q_PROPERTY(QString language MEMBER m_language NOTIFY inputChanged)

public:
    explicit CatalogBrowse(QObject *parent = nullptr);

protected:
    [[nodiscard]] std::optional<catalog::CatalogQuery> query() const override;
    [[nodiscard]] QString providerId() const override { return m_providerId; }
    [[nodiscard]] QString languageInput() const override { return m_language; }

private:
    QString m_providerId;
    QString m_kind = QStringLiteral("newest");
    QString m_value;
    QString m_language;
};

/// `CatalogGenres { providerId }`: LibriVox has no genre list, so the genres
/// of its newest books are counted (roles `name, bookCount`).
class CatalogGenres : public CatalogListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString providerId MEMBER m_providerId NOTIFY inputChanged)

public:
    explicit CatalogGenres(QObject *parent = nullptr);

protected:
    [[nodiscard]] std::optional<catalog::CatalogQuery> query() const override;
    [[nodiscard]] QString providerId() const override { return m_providerId; }
    [[nodiscard]] QList<QVariantMap> rowsFor(const QList<catalog::CatalogBook> &books) override;
    [[nodiscard]] bool pages() const override { return false; }
    [[nodiscard]] QString languageInput() const override { return QStringLiteral("*"); }

private:
    QString m_providerId;
};

/// `CatalogBookDetails { providerId; bookKey }`: one catalogue book, its
/// sections and links (available without downloading, OB-22), and what the
/// library knows about it.
class CatalogBookDetails : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString providerId READ providerId WRITE setProviderId NOTIFY inputChanged)
    Q_PROPERTY(QString bookKey READ bookKey WRITE setBookKey NOTIFY inputChanged)
    Q_PROPERTY(QString title MEMBER m_title NOTIFY detailsChanged)
    Q_PROPERTY(QVariant authorsModel READ authorsModelVariant CONSTANT)
    Q_PROPERTY(QVariant readers MEMBER m_readers NOTIFY detailsChanged)
    Q_PROPERTY(QString description MEMBER m_description NOTIFY detailsChanged)
    Q_PROPERTY(QString language MEMBER m_language NOTIFY detailsChanged)
    Q_PROPERTY(int year MEMBER m_year NOTIFY detailsChanged)
    Q_PROPERTY(double durationMs MEMBER m_durationMs NOTIFY detailsChanged)
    Q_PROPERTY(double sizeBytes MEMBER m_sizeBytes NOTIFY detailsChanged)
    Q_PROPERTY(QVariant genres MEMBER m_genres NOTIFY detailsChanged)
    Q_PROPERTY(QUrl coverUrl MEMBER m_coverUrl NOTIFY detailsChanged)
    /// Server the audio and the download come from ("www.archive.org").
    Q_PROPERTY(QString audioHost MEMBER m_audioHost NOTIFY detailsChanged)
    Q_PROPERTY(QVariant sections READ sectionsVariant CONSTANT)
    Q_PROPERTY(QVariant links READ linksVariant CONSTANT)
    Q_PROPERTY(bool inLibrary MEMBER m_inLibrary NOTIFY detailsChanged)
    Q_PROPERTY(int libraryBookId MEMBER m_libraryBookId NOTIFY detailsChanged)
    Q_PROPERTY(int downloadState MEMBER m_downloadState NOTIFY detailsChanged)
    Q_PROPERTY(double downloadProgress MEMBER m_downloadProgress NOTIFY detailsChanged)
    Q_PROPERTY(int status MEMBER m_status NOTIFY detailsChanged)
    Q_PROPERTY(QString errorText MEMBER m_errorText NOTIFY detailsChanged)

public:
    explicit CatalogBookDetails(QObject *parent = nullptr);

    [[nodiscard]] QString providerId() const { return m_providerId; }
    void setProviderId(const QString &id);
    [[nodiscard]] QString bookKey() const { return m_bookKey; }
    void setBookKey(const QString &key);
    [[nodiscard]] RoleListModel *authorsModel() const { return m_authors; }
    [[nodiscard]] QVariant authorsModelVariant() const
    {
        return QVariant::fromValue<QObject *>(authorsModel());
    }
    [[nodiscard]] RoleListModel *sections() const { return m_sections; }
    [[nodiscard]] QVariant sectionsVariant() const
    {
        return QVariant::fromValue<QObject *>(sections());
    }
    [[nodiscard]] RoleListModel *links() const { return m_links; }
    [[nodiscard]] QVariant linksVariant() const { return QVariant::fromValue<QObject *>(links()); }

    Q_INVOKABLE void stream(int sectionIndex);
    /// @p allowMetered: start even on mobile data with “Wi-Fi only” on.
    Q_INVOKABLE void download(bool allowMetered = false);
    Q_INVOKABLE void cancelDownload();
    /// Asks again after an error (e.g. back online).
    Q_INVOKABLE void retry();

Q_SIGNALS:
    void inputChanged();
    void detailsChanged();

private:
    void schedule();
    void load();
    void fill(const catalog::CatalogBook &book);
    void refreshLibraryState();
    void resolveAuthorLinks(const catalog::CatalogBook &book);

    QPointer<AppContext> m_context;
    bool m_scheduled = false;
    std::optional<catalog::CatalogBook> m_book;
    QString m_providerId, m_bookKey;
    QString m_title, m_description, m_language, m_errorText;
    QVariant m_readers = QStringList(), m_genres = QStringList();
    int m_year = 0, m_libraryBookId = 0, m_downloadState = 0, m_status = 0;
    double m_durationMs = 0, m_sizeBytes = -1, m_downloadProgress = 0;
    QUrl m_coverUrl;
    QString m_audioHost;
    bool m_inLibrary = false;
    RoleListModel *m_authors;
    RoleListModel *m_sections;
    RoleListModel *m_links;
};

} // namespace akroa::app
