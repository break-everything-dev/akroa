// SPDX-License-Identifier: MIT
#include "PlayerBackend.h"

#include "AppBackend.h"
#include "AppContext.h"
#include "CatalogBackend.h"
#include "CatalogBooks.h"
#include "ConfigMapping.h"
#include "DownloadsBackend.h"
#include "Logging.h"
#include "RecommendationService.h"
#include "SettingsStore.h"

#include <akroa/core/Text.h>
#include <akroa/playback/PlayerController.h>
#include <akroa/playback/ProgressTracker.h>
#include <akroa/storage/AppStateRepository.h>
#include <akroa/storage/BookRepository.h>
#include <akroa/storage/BookmarkRepository.h>

#include <QJSEngine>
#include <QTimer>

using namespace Qt::StringLiterals;

namespace akroa::app {

namespace {

constexpr qint64 MsPerMinute = 60'000;
namespace Notice = qmlenums::NoticeKind;

} // namespace

PlayerBackend::PlayerBackend(AppContext &context, QObject *parent)
    : QObject(parent)
    , m_context(context)
    , m_controller(context.player())
    , m_chapters(new RoleListModel(chapterRoleNames(), this))
    , m_bookmarks(new RoleListModel(bookmarkRoleNames(), this))
{
    connectController();
    connect(&context.settings(), &SettingsStore::changed, this, [this](const QString &key) {
        if (key.startsWith("playback/skip"_L1))
            Q_EMIT skipChanged();
        if (key == "playback/timeLeftReflectsSpeed"_L1)
            Q_EMIT positionChanged();
    });
    connect(&context, &AppContext::libraryChanged, this, &PlayerBackend::refreshMetadata);
    connect(&context, &AppContext::libraryChanged, this, &PlayerBackend::refreshSeries);
}

PlayerBackend *PlayerBackend::create(QQmlEngine *, QJSEngine *)
{
    AppContext *context = AppContext::current();
    PlayerBackend *self = context ? context->playerBackend() : nullptr;
    if (self)
        QJSEngine::setObjectOwnership(self, QJSEngine::CppOwnership);
    return self;
}

void PlayerBackend::connectController()
{
    using playback::PlayerController;
    PlayerController *c = &m_controller;
    connect(c, &PlayerController::bookChanged, this, &PlayerBackend::onBookChanged);
    connect(c, &PlayerController::stateChanged, this, [this]() {
        if (!m_controller.hasError() && !m_filesMissing)
            m_errorText.clear();
        onPlayingChanged();
        Q_EMIT stateChanged();
    });
    connect(c, &PlayerController::positionChanged, this, [this]() {
        Q_EMIT positionChanged();
        if (m_controller.sleepMode() != playback::SleepMode::Off)
            Q_EMIT sleepChanged();
    });
    connect(c, &PlayerController::durationChanged, this, [this]() {
        refreshChapters();
        Q_EMIT positionChanged();
        Q_EMIT chapterChanged();
    });
    connect(c, &PlayerController::chapterChanged, this, [this]() {
        refreshChapters();
        announceChapter();
        Q_EMIT chapterChanged();
    });
    connect(c, &PlayerController::speedChanged, this, [this]() {
        Q_EMIT speedChanged();
        Q_EMIT positionChanged();
    });
    connect(c, &PlayerController::volumeChanged, this, &PlayerBackend::volumeChanged);
    connect(c, &PlayerController::undoChanged, this, &PlayerBackend::undoChanged);
    connect(c, &PlayerController::sleepTimerChanged, this, [this]() {
        if (m_controller.sleepMode() == playback::SleepMode::Off)
            m_sleepDurationMs = 0;
        else
            m_sleepTimerRan = true;
        Q_EMIT sleepChanged();
    });
    connect(c, &PlayerController::sleepTimerFired, this, &PlayerBackend::onSleepTimerFired);
    connect(c, &PlayerController::bookFinished, this, &PlayerBackend::onBookFinished);
    connect(c, &PlayerController::errorOccurred, this, &PlayerBackend::onError);
    connect(c, &PlayerController::trackDurationLearned, this,
            [this](TrackId, int index, qint64 ms) { persistTrackDuration(index, ms); });
}

// ---- properties ------------------------------------------------------------

bool PlayerBackend::hasBook() const
{
    return m_controller.hasBook();
}

int PlayerBackend::bookId() const
{
    return m_controller.hasBook() ? static_cast<int>(m_controller.book().id.value()) : 0;
}

bool PlayerBackend::isStream() const
{
    return m_controller.hasBook() && m_controller.book().sourceKind == BookSourceKind::Stream;
}

bool PlayerBackend::playing() const
{
    return m_controller.isPlaying();
}

bool PlayerBackend::buffering() const
{
    return m_controller.isBuffering();
}

bool PlayerBackend::loading() const
{
    return m_controller.isLoading();
}

double PlayerBackend::positionMs() const
{
    return static_cast<double>(m_controller.positionMs());
}

double PlayerBackend::durationMs() const
{
    return static_cast<double>(m_controller.durationMs());
}

double PlayerBackend::progress() const
{
    const qint64 duration = m_controller.durationMs();
    return duration > 0 ? double(m_controller.positionMs()) / double(duration) : 0.0;
}

double PlayerBackend::remainingMs() const
{
    const bool atSpeed = m_context.settings().value(u"playback/timeLeftReflectsSpeed"_s).toBool();
    return static_cast<double>(atSpeed ? m_controller.remainingWallMs()
                                       : m_controller.remainingMs());
}

int PlayerBackend::chapterCount() const
{
    return m_controller.chapterCount();
}

int PlayerBackend::chapterIndex() const
{
    return m_controller.chapterIndex();
}

QString PlayerBackend::chapterTitle() const
{
    return m_controller.chapterIndex() >= 0 ? m_controller.currentChapter().title : QString();
}

double PlayerBackend::chapterPositionMs() const
{
    return static_cast<double>(m_controller.chapterPositionMs());
}

double PlayerBackend::chapterDurationMs() const
{
    return static_cast<double>(m_controller.chapterDurationMs());
}

double PlayerBackend::speed() const
{
    return m_controller.speed();
}

void PlayerBackend::setSpeed(double speed)
{
    m_controller.setSpeed(speed);
}

double PlayerBackend::minSpeed() const
{
    return m_controller.minSpeed();
}

double PlayerBackend::maxSpeed() const
{
    return m_controller.maxSpeed();
}

bool PlayerBackend::pitchCorrected() const
{
    return m_controller.pitchHandling() == playback::PitchHandling::Preserved;
}

double PlayerBackend::volume() const
{
    return m_controller.volume();
}

void PlayerBackend::setVolume(double volume)
{
    m_controller.setVolume(volume);
}

double PlayerBackend::skipForwardMs() const
{
    return static_cast<double>(m_controller.config().skipForwardMs);
}

double PlayerBackend::skipBackMs() const
{
    return static_cast<double>(m_controller.config().skipBackMs);
}

int PlayerBackend::sleepMode() const
{
    return static_cast<int>(m_controller.sleepMode());
}

double PlayerBackend::sleepRemainingMs() const
{
    return static_cast<double>(m_controller.sleepRemainingMs());
}

bool PlayerBackend::canUndoSeek() const
{
    return m_controller.canUndoSeek();
}

double PlayerBackend::undoSeekTargetMs() const
{
    return static_cast<double>(std::max<qint64>(0, m_controller.undoSeekTargetMs()));
}

QVariant PlayerBackend::nextInSeries() const
{
    return m_nextInSeries.isValid() ? m_nextInSeries : QVariant(noSeriesReference());
}

void PlayerBackend::refreshSeries()
{
    QVariant next = noSeriesReference();
    if (m_controller.hasBook()) {
        RecommendationService &service = m_context.recommendations();
        if (const auto info = service.series(m_controller.book().id))
            next = service.seriesReference(info->navigation.nextKey, *info);
    }
    if (next == m_nextInSeries)
        return;
    m_nextInSeries = next;
    Q_EMIT bookChanged();
}

void PlayerBackend::afterFinishingDownload(BookId id)
{
    const QString choice = m_context.settings().value(u"downloads/afterFinishing"_s).toString();
    const auto book = m_context.books().find(id);
    if (choice == "keep"_L1 || !book || book.value().libraryRootId != m_context.downloadsRoot())
        return;
    const QString download = m_context.downloadsBackend()->downloadOf(book.value());
    if (download.isEmpty())
        return;
    auto remove = [this, id, download]() {
        if (m_controller.hasBook() && m_controller.book().id == id)
            m_controller.stop(); // lets go of the file
        m_context.downloadsBackend()->remove(download);
    };
    if (choice == "remove"_L1)
        QTimer::singleShot(0, this, remove);
    else
        m_context.appBackend()->post(
            Notice::Info, tr("You finished “%1”. Keep the download?").arg(book.value().title),
            tr("Remove it"), remove);
}

void PlayerBackend::onBookFinished(BookId id)
{
    m_context.notifyLibraryChanged();
    afterFinishingDownload(id);
    Q_EMIT bookFinished(static_cast<int>(id.value()));
    RecommendationService &service = m_context.recommendations();
    service.refresh();
    service.planAutoDownloads();
    recommend::EndOfBookState state;
    state.sleepTimerActive = m_sleepTimerRan;
    state.booksAutoplayedInARow = m_autoplayedInARow;
    m_sleepTimerRan = false;
    const auto info = service.series(id, state);
    if (!info)
        return;
    const QVariantMap next = service.seriesReference(info->navigation.nextKey, *info);
    if (!next.value(u"available"_s).toBool())
        return;
    const BookId nextId(next.value(u"bookId"_s).toLongLong());
    switch (info->navigation.endOfBookAction) {
    case recommend::EndOfBookAction::AutoplayNext:
        ++m_autoplayedInARow;
        QTimer::singleShot(0, this, [this, nextId]() { startBook(nextId); });
        break;
    case recommend::EndOfBookAction::OfferNext:
        m_context.appBackend()->post(
            qmlenums::NoticeKind::Info,
            tr("Up next in %1: “%2”.")
                .arg(info->navigation.seriesName, next.value(u"title"_s).toString()),
            tr("Play"), [this, nextId]() { playBook(int(nextId.value())); });
        break;
    case recommend::EndOfBookAction::None:
        break;
    }
}

// ---- loading -----------------------------------------------------------------

Result<void> PlayerBackend::loadBook(BookId id, bool relisten)
{
    auto record = m_context.books().load(id);
    if (!record)
        return record.error();
    const storage::BookRecord &r = record.value();
    m_filesMissing = r.book.availability == Availability::Missing;
    m_sleepTimerRan = false;
    // QA-3: start-up and selection keep a finished book's place; only an
    // explicit play turns it into a re-listen from 0:00.
    playback::PlaybackConfig config = m_controller.config();
    const bool reopenAtStart = config.finishedBookReopensAtStart;
    config.finishedBookReopensAtStart = relisten;
    m_controller.setConfig(config);
    const Result<void> loaded = m_controller.load(r.book, r.tracks, r.chapters);
    config.finishedBookReopensAtStart = reopenAtStart;
    m_controller.setConfig(config);
    m_relistening = relisten;
    if (!loaded) {
        onError(loaded.error());
        return loaded;
    }
    if (auto saved = m_context.appState().set(storage::appstate::LastPlayedBook, id.value());
        !saved)
        qCWarning(lcApp) << "Remembering the last book failed:" << saved.error();
    if (m_filesMissing) {
        m_errorText =
            tr("The files of “%1” can’t be found. Your place is saved.").arg(r.book.title);
        Q_EMIT stateChanged();
    }
    return ok();
}

void PlayerBackend::restoreLastBook()
{
    const auto last = m_context.appState().value(storage::appstate::LastPlayedBook);
    if (!last || !last.value())
        return;
    if (auto loaded = loadBook(BookId(last.value()->toLongLong())); !loaded)
        qCInfo(lcApp) << "The last played book could not be restored:" << loaded.error().code;
}

void PlayerBackend::unloadBook()
{
    m_controller.unload();
    (void)m_context.appState().remove(storage::appstate::LastPlayedBook);
    m_filesMissing = false;
    m_errorText.clear();
    onBookChanged();
    Q_EMIT stateChanged();
}

void PlayerBackend::onBookChanged()
{
    refreshSeries();
    refreshMetadata();
    refreshChapters();
    refreshBookmarks();
    Q_EMIT bookChanged();
    Q_EMIT chapterChanged();
    Q_EMIT positionChanged();
    Q_EMIT speedChanged();
    Q_EMIT undoChanged();
    Q_EMIT sleepChanged();
}

void PlayerBackend::refreshMetadata()
{
    QString title, authors, narrators;
    QUrl cover;
    if (m_controller.hasBook()) {
        // Storage has the latest edits; the controller's copy is from load time.
        const auto stored = m_context.books().find(m_controller.book().id);
        const Book &book = stored ? stored.value() : m_controller.book();
        title = book.title;
        authors = book.authorNames().join(u", "_s);
        narrators = book.narratorNames().join(u", "_s);
        cover = app::coverUrl(book.cover, m_context.coversDirectory());
    }
    if (title == m_title && authors == m_authors && narrators == m_narrators && cover == m_coverUrl)
        return;
    m_title = title;
    m_authors = authors;
    m_narrators = narrators;
    m_coverUrl = cover;
    Q_EMIT bookChanged();
}

void PlayerBackend::refreshChapters()
{
    QList<QVariantMap> rows;
    const QList<Chapter> &chapters = m_controller.chapters();
    if (m_controller.hasBook()) {
        for (int i = 0; i < chapters.size(); ++i)
            rows.append(chapterRow(i, chapters.at(i), m_controller.positionMs(),
                                   m_controller.chapterIndex()));
    }
    m_chapters->setRows(rows);
}

void PlayerBackend::refreshBookmarks()
{
    QList<QVariantMap> rows;
    if (m_controller.hasBook()) {
        const auto marks = m_context.bookmarks().listForBook(m_controller.book().id);
        for (const Bookmark &b : marks.valueOr({}))
            rows.append(bookmarkRow(b, m_controller.chapters()));
    }
    m_bookmarks->setRows(rows);
}

void PlayerBackend::onError(const akroa::Error &error)
{
    qCInfo(lcApp) << "Playback error:" << error.code;
    // Name the part and the file, and say the place is safe (QA-7).
    const int index = m_controller.trackIndex();
    const QList<Track> &tracks = m_controller.tracks();
    const QString file = index >= 0 && index < tracks.size()
        ? tracks.at(index).relativePath.section(u'/', -1)
        : QString();
    QString part =
        m_controller.chapterIndex() >= 0 ? m_controller.currentChapter().title : QString();
    if (part.isEmpty() && index >= 0 && index < tracks.size())
        part = tracks.at(index).title;
    if (isStream() && !m_context.catalogBackend()->online())
        m_errorText = tr("This book is streamed, and offline mode is on. Turn offline mode off in "
                         "Settings › Privacy to go on listening. Your place is saved.");
    else if (isStream() && (error.code == ErrorCode::Network || error.code == ErrorCode::Timeout))
        m_errorText = tr("The Internet Archive cannot be reached. Check your connection and press "
                         "play again. Your place is saved.");
    else if (file.isEmpty())
        m_errorText = tr("This part of the book could not be played. Your place is saved.");
    else if (error.code == ErrorCode::NotFound)
        m_errorText = tr("%1 (%2) cannot be found. Your place is saved.").arg(part, file);
    else if (error.code == ErrorCode::Unsupported)
        m_errorText =
            tr("%1 (%2) cannot be played on this device. Your place is saved.").arg(part, file);
    else
        m_errorText = tr("%1 (%2) could not be played. Your place is saved.").arg(part, file);
    Q_EMIT stateChanged();
}

void PlayerBackend::persistTrackDuration(int trackIndex, qint64 durationMs)
{
    if (!m_controller.hasBook())
        return;
    auto record = m_context.books().load(m_controller.book().id);
    if (!record || trackIndex < 0 || trackIndex >= record.value().tracks.size())
        return;
    storage::BookRecord r = std::move(record).value();
    if (r.tracks[trackIndex].durationMs == durationMs)
        return;
    r.tracks[trackIndex].durationMs = durationMs;
    qint64 total = 0;
    for (const Track &t : std::as_const(r.tracks))
        total += t.durationMs;
    r.book.durationMs = total;
    r.provenance.clear();
    if (auto saved = m_context.books().save(r); !saved)
        qCWarning(lcApp) << "Saving a learned track duration failed:" << saved.error();
    m_context.notifyLibraryChanged();
}

void PlayerBackend::postNotice(const QString &text)
{
    m_context.appBackend()->post(Notice::Info, text);
}

// ---- transport -----------------------------------------------------------------

void PlayerBackend::playBook(int bookId)
{
    m_autoplayedInARow = 0; // the listener chose: the autoplay count starts again
    startBook(BookId(bookId));
}

void PlayerBackend::startBook(BookId id)
{
    if (!m_controller.hasBook() || m_controller.book().id != id) {
        if (auto loaded = loadBook(id); !loaded) {
            postNotice(tr("This book could not be opened."));
            return;
        }
    }
    play();
}

void PlayerBackend::playCatalogBook(const QString &providerId, const QString &bookKey,
                                    int sectionIndex)
{
    // Streaming is a Stream record like any other book (OB-22): the same
    // progress, bookmarks and history, and it continues when downloaded.
    auto start = [this, sectionIndex](BookId id) {
        if (!m_controller.hasBook() || m_controller.book().id != id) {
            if (auto loaded = loadBook(id); !loaded) {
                postNotice(tr("This book could not be opened."));
                return;
            }
        }
        if (sectionIndex > 0)
            m_controller.goToChapter(sectionIndex);
        play();
    };
    if (const auto known = catalogBookRecord(m_context, providerId, bookKey)) {
        start(*known);
        return;
    }
    m_context.catalogBackend()->fetchBook(
        providerId, bookKey, this, [this, start](const Result<catalog::CatalogBook> &book) {
            const Result<BookId> id =
                book ? ensureStreamBook(m_context, book.value()) : Result<BookId>(book.error());
            if (!id) {
                qCInfo(lcApp) << "Streaming failed:" << id.error().code;
                postNotice(tr("This book could not be streamed right now."));
                return;
            }
            start(id.value());
        });
}

void PlayerBackend::play()
{
    if (m_filesMissing) {
        postNotice(m_errorText);
        return;
    }
    // Pressing play on a finished book listens again from 0:00 (LR-RES-12).
    if (m_controller.hasBook() && !m_relistening
        && m_context.tracker().progress().status == ReadingStatus::Finished) {
        if (auto reloaded = loadBook(m_controller.book().id, true); !reloaded)
            return;
    }
    m_controller.play();
}

bool PlayerBackend::errorCanSkip() const
{
    // Offline, the next part of a stream would fail in the same way.
    return m_controller.hasError() && m_controller.canSkipFailedTrack()
        && !(isStream() && !m_context.catalogBackend()->online());
}

void PlayerBackend::skipFailedTrack()
{
    m_controller.skipFailedTrack();
}

void PlayerBackend::pause()
{
    m_controller.pause();
}

void PlayerBackend::toggle()
{
    if (m_controller.isPlaying())
        pause();
    else
        play();
}

void PlayerBackend::stop()
{
    m_controller.stop();
}

void PlayerBackend::seek(double positionMs)
{
    m_controller.seek(static_cast<qint64>(positionMs));
}

void PlayerBackend::skipForward()
{
    m_controller.skipForward();
}

void PlayerBackend::skipBack()
{
    m_controller.skipBack();
}

void PlayerBackend::skipBy(double deltaMs)
{
    m_controller.skipBy(static_cast<qint64>(deltaMs));
}

void PlayerBackend::nextChapter()
{
    m_controller.nextChapter();
}

void PlayerBackend::previousChapter()
{
    m_controller.previousChapter();
}

void PlayerBackend::goToChapter(int index)
{
    m_controller.goToChapter(index);
}

// ---- sleep timer -------------------------------------------------------------

void PlayerBackend::startSleepTimer(int minutes)
{
    if (minutes <= 0)
        return;
    m_sleepDurationMs = double(minutes * MsPerMinute);
    m_controller.startSleepTimer(minutes * MsPerMinute);
    (void)m_context.settings().setValue(u"sleep/defaultMinutes"_s, minutes);
    Q_EMIT sleepChanged();
    postNotice(tr("Sleep timer set for %1 min.").arg(minutes));
}

void PlayerBackend::sleepAtEndOfChapter()
{
    if (!m_controller.canSleepAtEndOfChapter())
        return;
    m_controller.sleepAtEndOfChapter();
    m_sleepDurationMs = double(m_controller.sleepRemainingMs());
    Q_EMIT sleepChanged();
}

void PlayerBackend::extendSleepTimer(int minutes)
{
    if (m_controller.sleepMode() != playback::SleepMode::Duration) {
        startSleepTimer(minutes);
        return;
    }
    m_controller.extendSleepTimer(minutes * MsPerMinute);
    m_sleepDurationMs += double(minutes * MsPerMinute);
    Q_EMIT sleepChanged();
}

void PlayerBackend::onPlayingChanged()
{
    const bool playing = m_controller.isPlaying();
    if (playing == m_wasPlaying)
        return;
    m_wasPlaying = playing;
    if (playing) // later: the controller is still in the middle of play()
        QMetaObject::invokeMethod(this, &PlayerBackend::startBedtimeTimer, Qt::QueuedConnection);
}

void PlayerBackend::startBedtimeTimer()
{
    const QDateTime now = m_context.clock().nowUtc().toLocalTime();
    if (!m_controller.isPlaying() || m_controller.sleepMode() != playback::SleepMode::Off
        || !isBedtime(m_context.settings(), now.time())
        || (m_bedtimeOffUntil.isValid() && now < m_bedtimeOffUntil))
        return;
    startSleepTimer(m_context.settings().value(u"sleep/defaultMinutes"_s).toInt());
}

void PlayerBackend::announceChapter()
{
    if (m_controller.isPlaying() && m_controller.chapterIndex() >= 0
        && m_context.settings().value(u"accessibility/announceChapters"_s).toBool())
        m_context.appBackend()->announce(m_controller.currentChapter().title);
}

void PlayerBackend::cancelSleepTimer()
{
    const QDateTime now = m_context.clock().nowUtc().toLocalTime();
    if (isBedtime(m_context.settings(), now.time())) {
        const QTime end = QTime::fromString(
            m_context.settings().value(u"sleep/bedtimeEnd"_s).toString(), u"H:mm"_s);
        m_bedtimeOffUntil = QDateTime(now.date().addDays(end > now.time() ? 0 : 1), end);
    }
    m_sleepTimerRan = false;
    m_controller.cancelSleepTimer();
    m_sleepDurationMs = 0;
    Q_EMIT sleepChanged();
}

void PlayerBackend::onSleepTimerFired(const QList<akroa::Bookmark> &marks)
{
    if (m_context.settings().value(u"sleep/offerSleepMarks"_s).toBool()) {
        for (const Bookmark &mark : marks) {
            if (auto added = m_context.bookmarks().add(mark); !added)
                qCWarning(lcApp) << "Storing a sleep bookmark failed:" << added.error();
        }
        refreshBookmarks();
    }
    m_sleepDurationMs = 0;
    Q_EMIT sleepChanged();
    Q_EMIT sleepTimerFired();
}

void PlayerBackend::undoSeek()
{
    m_controller.undoSeek();
}

// ---- bookmarks ----------------------------------------------------------------

void PlayerBackend::addBookmark(const QString &note)
{
    if (!m_controller.hasBook())
        return;
    Bookmark mark;
    mark.bookId = m_controller.book().id;
    mark.positionMs = m_controller.positionMs();
    mark.note = note;
    mark.createdAt = m_context.clock().nowUtc();
    if (auto added = m_context.bookmarks().add(mark); !added) {
        qCWarning(lcApp) << "Adding a bookmark failed:" << added.error();
        return;
    }
    refreshBookmarks();
    m_context.notifyLibraryChanged();
    postNotice(tr("Bookmark added at %1.").arg(text::formatClock(mark.positionMs)));
}

void PlayerBackend::updateBookmark(int bookmarkId, const QString &note)
{
    auto mark = m_context.bookmarks().find(BookmarkId(bookmarkId));
    if (!mark)
        return;
    Bookmark b = mark.value();
    b.note = note;
    if (auto updated = m_context.bookmarks().update(b); !updated)
        qCWarning(lcApp) << "Updating a bookmark failed:" << updated.error();
    refreshBookmarks();
    m_context.notifyLibraryChanged();
}

void PlayerBackend::removeBookmark(int bookmarkId)
{
    auto mark = m_context.bookmarks().find(BookmarkId(bookmarkId));
    if (!mark || !m_context.bookmarks().remove(BookmarkId(bookmarkId)))
        return;
    refreshBookmarks();
    m_context.notifyLibraryChanged();
    m_context.appBackend()->post(Notice::Info, tr("Bookmark deleted."), tr("Undo"),
                                 [this, removed = mark.value()]() {
                                     (void)m_context.bookmarks().add(removed);
                                     refreshBookmarks();
                                     m_context.notifyLibraryChanged();
                                 });
}

void PlayerBackend::goToBookmark(int bookmarkId)
{
    for (const QVariantMap &row : m_bookmarks->rows()) {
        if (row.value(u"bookmarkId"_s).toInt() == bookmarkId) {
            m_controller.seek(static_cast<qint64>(row.value(u"positionMs"_s).toDouble()));
            return;
        }
    }
}

void PlayerBackend::playNextInSeries()
{
    const QVariantMap next = nextInSeries().toMap();
    if (next.value(u"available"_s).toBool())
        playBook(next.value(u"bookId"_s).toInt());
}

} // namespace akroa::app
