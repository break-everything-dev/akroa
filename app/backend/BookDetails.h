// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "RoleListModel.h"

#include <QPointer>
#include <QUrl>

namespace dogear::app {

class AppContext;

/// Instantiable QML type `BookDetails { bookId }`: everything the book page
/// shows about one local book. Refreshes when the library changes and when
/// the player moves to another chapter of this book.
class BookDetails : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(int bookId READ bookId WRITE setBookId NOTIFY bookIdChanged)
    Q_PROPERTY(QString title MEMBER m_title NOTIFY detailsChanged)
    Q_PROPERTY(QString subtitle MEMBER m_subtitle NOTIFY detailsChanged)
    Q_PROPERTY(QString authors MEMBER m_authors NOTIFY detailsChanged)
    Q_PROPERTY(QString narrators MEMBER m_narrators NOTIFY detailsChanged)
    Q_PROPERTY(QString seriesName MEMBER m_seriesName NOTIFY detailsChanged)
    Q_PROPERTY(double seriesSequence MEMBER m_seriesSequence NOTIFY detailsChanged)
    Q_PROPERTY(QUrl coverUrl MEMBER m_coverUrl NOTIFY detailsChanged)
    Q_PROPERTY(double durationMs MEMBER m_durationMs NOTIFY detailsChanged)
    Q_PROPERTY(double positionMs MEMBER m_positionMs NOTIFY detailsChanged)
    Q_PROPERTY(double progress MEMBER m_progress NOTIFY detailsChanged)
    Q_PROPERTY(int readingStatus MEMBER m_readingStatus NOTIFY detailsChanged)
    Q_PROPERTY(bool available MEMBER m_available NOTIFY detailsChanged)
    Q_PROPERTY(bool offline MEMBER m_offline NOTIFY detailsChanged)
    Q_PROPERTY(QString formatText MEMBER m_formatText NOTIFY detailsChanged)
    Q_PROPERTY(QString locationHint MEMBER m_locationHint NOTIFY detailsChanged)
    Q_PROPERTY(bool canShowInFileManager MEMBER m_canShowInFileManager NOTIFY detailsChanged)
    Q_PROPERTY(int sourceKind MEMBER m_sourceKind NOTIFY detailsChanged)
    Q_PROPERTY(bool isDownload MEMBER m_isDownload NOTIFY detailsChanged)
    Q_PROPERTY(QVariant addedAt MEMBER m_addedAt NOTIFY detailsChanged)
    Q_PROPERTY(QVariant lastPlayedAt MEMBER m_lastPlayedAt NOTIFY detailsChanged)
    Q_PROPERTY(double remainingMs MEMBER m_remainingMs NOTIFY detailsChanged)
    Q_PROPERTY(QString description MEMBER m_description NOTIFY detailsChanged)
    Q_PROPERTY(QString language MEMBER m_language NOTIFY detailsChanged)
    Q_PROPERTY(QString publisher MEMBER m_publisher NOTIFY detailsChanged)
    Q_PROPERTY(int year MEMBER m_year NOTIFY detailsChanged)
    Q_PROPERTY(double sizeBytes MEMBER m_sizeBytes NOTIFY detailsChanged)
    Q_PROPERTY(QString locationText MEMBER m_locationText NOTIFY detailsChanged)
    Q_PROPERTY(QVariant genres MEMBER m_genres NOTIFY detailsChanged)
    Q_PROPERTY(QVariant topics MEMBER m_topics NOTIFY detailsChanged)
    Q_PROPERTY(QString ageGroup MEMBER m_ageGroup NOTIFY detailsChanged)
    Q_PROPERTY(QVariant tags READ tagsVariant CONSTANT)
    Q_PROPERTY(QVariant authorsModel READ authorsModelVariant CONSTANT)
    Q_PROPERTY(QVariant narratorsModel READ narratorsModelVariant CONSTANT)
    Q_PROPERTY(int seriesId MEMBER m_seriesId NOTIFY detailsChanged)
    Q_PROPERTY(QVariant chapters READ chaptersVariant CONSTANT)
    Q_PROPERTY(QVariant bookmarks READ bookmarksVariant CONSTANT)
    Q_PROPERTY(QVariant links READ linksVariant CONSTANT)
    Q_PROPERTY(QVariant fieldSources MEMBER m_fieldSources NOTIFY detailsChanged)
    Q_PROPERTY(int timesFinished MEMBER m_timesFinished NOTIFY detailsChanged)
    Q_PROPERTY(QVariant startedAt MEMBER m_startedAt NOTIFY detailsChanged)
    Q_PROPERTY(QVariant finishedAt MEMBER m_finishedAt NOTIFY detailsChanged)
    Q_PROPERTY(QVariant nextInSeries MEMBER m_nextInSeries NOTIFY detailsChanged)
    Q_PROPERTY(QVariant previousInSeries MEMBER m_previousInSeries NOTIFY detailsChanged)
    Q_PROPERTY(bool hasCustomCover MEMBER m_hasCustomCover NOTIFY detailsChanged)
    Q_PROPERTY(int status MEMBER m_status NOTIFY detailsChanged)

public:
    explicit BookDetails(QObject *parent = nullptr);

    [[nodiscard]] int bookId() const { return m_bookId; }
    void setBookId(int bookId);
    [[nodiscard]] RoleListModel *tags() const { return m_tags; }
    [[nodiscard]] QVariant tagsVariant() const { return QVariant::fromValue<QObject *>(tags()); }
    [[nodiscard]] RoleListModel *authorsModel() const { return m_authorsModel; }
    [[nodiscard]] QVariant authorsModelVariant() const
    {
        return QVariant::fromValue<QObject *>(authorsModel());
    }
    [[nodiscard]] RoleListModel *narratorsModel() const { return m_narratorsModel; }
    [[nodiscard]] QVariant narratorsModelVariant() const
    {
        return QVariant::fromValue<QObject *>(narratorsModel());
    }
    [[nodiscard]] RoleListModel *chapters() const { return m_chapters; }
    [[nodiscard]] QVariant chaptersVariant() const
    {
        return QVariant::fromValue<QObject *>(chapters());
    }
    [[nodiscard]] RoleListModel *bookmarks() const { return m_bookmarks; }
    [[nodiscard]] QVariant bookmarksVariant() const
    {
        return QVariant::fromValue<QObject *>(bookmarks());
    }
    [[nodiscard]] RoleListModel *links() const { return m_links; }
    [[nodiscard]] QVariant linksVariant() const { return QVariant::fromValue<QObject *>(links()); }

    /// Reads everything now (normally on the next event-loop turn).
    void refresh();

Q_SIGNALS:
    void bookIdChanged();
    void detailsChanged();

private:
    void schedule();
    void clearModels();

    QPointer<AppContext> m_context;
    int m_bookId = 0;
    bool m_scheduled = false;
    QString m_title, m_subtitle, m_authors, m_narrators, m_seriesName;
    double m_seriesSequence = 0;
    QUrl m_coverUrl;
    double m_durationMs = 0, m_positionMs = 0, m_progress = 0, m_remainingMs = 0;
    int m_readingStatus = 0;
    bool m_available = true;
    bool m_offline = false;
    bool m_canShowInFileManager = false;
    QString m_formatText, m_locationHint;
    int m_sourceKind = 0;
    bool m_isDownload = false;
    QVariant m_addedAt, m_lastPlayedAt;
    QString m_description, m_language, m_publisher, m_locationText, m_ageGroup;
    int m_year = 0;
    double m_sizeBytes = 0;
    QVariant m_genres = QStringList(), m_topics = QStringList();
    int m_seriesId = 0;
    QVariant m_fieldSources = QVariantMap();
    int m_timesFinished = 0;
    QVariant m_startedAt, m_finishedAt;
    QVariant m_nextInSeries, m_previousInSeries;
    bool m_hasCustomCover = false;
    int m_status = 0;
    RoleListModel *m_tags;
    RoleListModel *m_authorsModel;
    RoleListModel *m_narratorsModel;
    RoleListModel *m_chapters;
    RoleListModel *m_bookmarks;
    RoleListModel *m_links;
};

} // namespace dogear::app
