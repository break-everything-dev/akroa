// SPDX-License-Identifier: MIT
#pragma once

#include "RoleListModel.h"

#include <akroa/core/Ids.h>
#include <akroa/core/Progress.h>
#include <akroa/core/Result.h>

#include <QDateTime>
#include <QObject>
#include <QUrl>
#include <QVariant>
#include <QtQml/qqmlregistration.h>

class QJSEngine;
class QQmlEngine;

namespace akroa::playback {
class PlayerController;
}

namespace akroa::app {

class AppContext;

/// QML singleton `Player`: PlayerController (one book = one timeline,
/// resume, sleep timer, undo) presented as the contract's properties. The
/// controller publishes its position four times a second; that is the
/// cadence of positionChanged here too. Learned track durations are written
/// back to storage so the next resume lands exactly (playback handoff).
class PlayerBackend : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Player)
    QML_SINGLETON

    Q_PROPERTY(bool hasBook READ hasBook NOTIFY bookChanged)
    Q_PROPERTY(int bookId READ bookId NOTIFY bookChanged)
    Q_PROPERTY(QString providerId READ emptyText NOTIFY bookChanged)
    Q_PROPERTY(QString bookKey READ emptyText NOTIFY bookChanged)
    Q_PROPERTY(bool isStream READ isStream NOTIFY bookChanged)
    Q_PROPERTY(QString title READ title NOTIFY bookChanged)
    Q_PROPERTY(QString authors READ authors NOTIFY bookChanged)
    Q_PROPERTY(QString narrators READ narrators NOTIFY bookChanged)
    Q_PROPERTY(QUrl coverUrl READ coverUrl NOTIFY bookChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY stateChanged)
    Q_PROPERTY(bool buffering READ buffering NOTIFY stateChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY stateChanged)
    Q_PROPERTY(bool errorCanSkip READ errorCanSkip NOTIFY stateChanged)
    Q_PROPERTY(double positionMs READ positionMs NOTIFY positionChanged)
    Q_PROPERTY(double durationMs READ durationMs NOTIFY positionChanged)
    Q_PROPERTY(double progress READ progress NOTIFY positionChanged)
    Q_PROPERTY(double remainingMs READ remainingMs NOTIFY positionChanged)
    Q_PROPERTY(int chapterCount READ chapterCount NOTIFY chapterChanged)
    Q_PROPERTY(int chapterIndex READ chapterIndex NOTIFY chapterChanged)
    Q_PROPERTY(QString chapterTitle READ chapterTitle NOTIFY chapterChanged)
    Q_PROPERTY(double chapterPositionMs READ chapterPositionMs NOTIFY positionChanged)
    Q_PROPERTY(double chapterDurationMs READ chapterDurationMs NOTIFY chapterChanged)
    Q_PROPERTY(QVariant chapters READ chaptersVariant CONSTANT)
    Q_PROPERTY(QVariant bookmarks READ bookmarksVariant CONSTANT)
    Q_PROPERTY(double speed READ speed WRITE setSpeed NOTIFY speedChanged)
    Q_PROPERTY(double minSpeed READ minSpeed NOTIFY speedChanged)
    Q_PROPERTY(double maxSpeed READ maxSpeed NOTIFY speedChanged)
    Q_PROPERTY(bool pitchCorrected READ pitchCorrected NOTIFY speedChanged)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(double skipForwardMs READ skipForwardMs NOTIFY skipChanged)
    Q_PROPERTY(double skipBackMs READ skipBackMs NOTIFY skipChanged)
    Q_PROPERTY(int sleepMode READ sleepMode NOTIFY sleepChanged)
    Q_PROPERTY(double sleepRemainingMs READ sleepRemainingMs NOTIFY sleepChanged)
    Q_PROPERTY(double sleepDurationMs READ sleepDurationMs NOTIFY sleepChanged)
    Q_PROPERTY(bool canUndoSeek READ canUndoSeek NOTIFY undoChanged)
    Q_PROPERTY(double undoSeekTargetMs READ undoSeekTargetMs NOTIFY undoChanged)
    Q_PROPERTY(QVariant nextInSeries READ nextInSeries NOTIFY bookChanged)

public:
    explicit PlayerBackend(AppContext &context, QObject *parent = nullptr);
    static PlayerBackend *create(QQmlEngine *qmlEngine, QJSEngine *jsEngine);

    [[nodiscard]] bool hasBook() const;
    [[nodiscard]] int bookId() const;
    [[nodiscard]] QString emptyText() const { return {}; }
    [[nodiscard]] bool isStream() const;
    [[nodiscard]] QString title() const { return m_title; }
    [[nodiscard]] QString authors() const { return m_authors; }
    [[nodiscard]] QString narrators() const { return m_narrators; }
    [[nodiscard]] QUrl coverUrl() const { return m_coverUrl; }
    [[nodiscard]] bool playing() const;
    [[nodiscard]] bool buffering() const;
    [[nodiscard]] bool loading() const;
    [[nodiscard]] QString errorText() const { return m_errorText; }
    [[nodiscard]] double positionMs() const;
    [[nodiscard]] double durationMs() const;
    [[nodiscard]] double progress() const;
    [[nodiscard]] double remainingMs() const;
    [[nodiscard]] int chapterCount() const;
    [[nodiscard]] int chapterIndex() const;
    [[nodiscard]] QString chapterTitle() const;
    [[nodiscard]] double chapterPositionMs() const;
    [[nodiscard]] double chapterDurationMs() const;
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
    [[nodiscard]] double speed() const;
    void setSpeed(double speed);
    [[nodiscard]] double minSpeed() const;
    [[nodiscard]] double maxSpeed() const;
    [[nodiscard]] bool pitchCorrected() const;
    [[nodiscard]] double volume() const;
    void setVolume(double volume);
    [[nodiscard]] double skipForwardMs() const;
    [[nodiscard]] double skipBackMs() const;
    [[nodiscard]] int sleepMode() const;
    [[nodiscard]] double sleepRemainingMs() const;
    [[nodiscard]] double sleepDurationMs() const { return m_sleepDurationMs; }
    [[nodiscard]] bool canUndoSeek() const;
    [[nodiscard]] double undoSeekTargetMs() const;
    [[nodiscard]] QVariant nextInSeries() const;

    /// Loads @p id paused at its resume position. `NotFound` for an unknown book.
    /// A finished book opens where it was; @p relisten opens it at 0:00 as a
    /// re-listen (with the old place one undo away).
    Result<void> loadBook(BookId id, bool relisten = false);
    /// The failed track can be skipped to the next one (QA-7).
    [[nodiscard]] bool errorCanSkip() const;
    /// Loads the book played last, paused (start-up, LR-RES-4). Quiet on failure.
    void restoreLastBook();
    /// Closes the current book (after saving) and forgets it as "last played".
    void unloadBook();

    Q_INVOKABLE void playBook(int bookId);
    Q_INVOKABLE void playCatalogBook(const QString &providerId, const QString &bookKey,
                                     int sectionIndex);
    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void seek(double positionMs);
    Q_INVOKABLE void skipForward();
    Q_INVOKABLE void skipBack();
    Q_INVOKABLE void skipBy(double deltaMs);
    Q_INVOKABLE void nextChapter();
    Q_INVOKABLE void previousChapter();
    Q_INVOKABLE void goToChapter(int index);
    Q_INVOKABLE void startSleepTimer(int minutes);
    Q_INVOKABLE void sleepAtEndOfChapter();
    Q_INVOKABLE void extendSleepTimer(int minutes);
    Q_INVOKABLE void cancelSleepTimer();
    Q_INVOKABLE void undoSeek();
    Q_INVOKABLE void addBookmark(const QString &note);
    Q_INVOKABLE void updateBookmark(int bookmarkId, const QString &note);
    Q_INVOKABLE void removeBookmark(int bookmarkId);
    Q_INVOKABLE void goToBookmark(int bookmarkId);
    Q_INVOKABLE void playNextInSeries();
    Q_INVOKABLE void skipFailedTrack();

Q_SIGNALS:
    void bookChanged();
    void stateChanged();
    void positionChanged();
    void chapterChanged();
    void speedChanged();
    void volumeChanged();
    void skipChanged();
    void sleepChanged();
    void undoChanged();
    void bookFinished(int bookId);
    void sleepTimerFired();

private:
    void connectController();
    void onBookChanged();
    void refreshMetadata();
    void refreshChapters();
    void refreshBookmarks();
    void onError(const akroa::Error &error);
    void onSleepTimerFired(const QList<akroa::Bookmark> &marks);
    void persistTrackDuration(int trackIndex, qint64 durationMs);
    void postNotice(const QString &text);
    void refreshSeries();
    void onBookFinished(BookId id);
    void startBook(BookId id);
    void onPlayingChanged();
    void startBedtimeTimer();
    void announceChapter();
    void afterFinishingDownload(BookId id);

    AppContext &m_context;
    playback::PlayerController &m_controller;
    RoleListModel *m_chapters;
    RoleListModel *m_bookmarks;
    QString m_title;
    QString m_authors;
    QString m_narrators;
    QUrl m_coverUrl;
    QString m_errorText;
    bool m_filesMissing = false;
    double m_sleepDurationMs = 0;
    QVariant m_nextInSeries;
    bool m_relistening = false;   ///< This load is a re-listen of a finished book.
    bool m_sleepTimerRan = false; ///< A sleep timer ran in this listening session (ADR-021).
    int m_autoplayedInARow = 0;
    bool m_wasPlaying = false;
    /// The listener cancelled the timer at bedtime: none starts by itself before this.
    QDateTime m_bedtimeOffUntil;
};

} // namespace akroa::app
