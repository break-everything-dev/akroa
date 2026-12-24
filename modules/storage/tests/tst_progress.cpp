// SPDX-License-Identifier: MIT
#include "TestSupport.h"

#include <akroa/storage/BookRepository.h>
#include <akroa/storage/BookmarkRepository.h>
#include <akroa/storage/HistoryRepository.h>
#include <akroa/storage/ProgressRepository.h>

#include <QElapsedTimer>
#include <QTemporaryDir>

#include <limits>

using namespace akroa;
using namespace akroa::storage;
using namespace akroa::storage::test;
using namespace Qt::StringLiterals;

namespace {

Progress inProgressAt(BookId book, qint64 positionMs)
{
    Progress progress;
    progress.bookId = book;
    progress.positionMs = positionMs;
    progress.trackIndex = 3;
    progress.trackPositionMs = 1234;
    progress.trackFingerprint = u"track-fp-3"_s;
    progress.furthestPositionMs = positionMs;
    progress.speed = 1.4;
    progress.status = ReadingStatus::InProgress;
    progress.startedAt = utc(2026, 1, 2, 20, 0);
    progress.lastPlayedAt = utc(2026, 1, 3, 21, 30);
    return progress;
}

Progress loaded(ProgressRepository &repository, BookId book)
{
    const auto result = repository.load(book);
    if (!result || !result.value())
        qFatal("no progress for the book");
    return *result.value();
}

} // namespace

class TestProgress : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<Database> m_database;
    BookId m_book;

private Q_SLOTS:
    void init()
    {
        m_database = temporaryDatabase();
        m_book = insertBareBook(*m_database);
        insertBareTrack(*m_database, m_book, 0, u"first-track"_s);
    }

    void cleanup() { m_database.reset(); }

    void loadIsEmptyForABookThatWasNeverOpened()
    {
        ProgressRepository repository(*m_database);
        const auto result = repository.load(m_book);
        VERIFY_OK(result);
        QVERIFY(!result.value().has_value());
    }

    void savedProgressLoadsBackUnchanged()
    {
        ProgressRepository repository(*m_database);
        Progress progress = inProgressAt(m_book, 3'600'000);
        progress.timesFinished = 2;
        progress.finishedAt = utc(2025, 12, 31, 23, 59, 59);
        VERIFY_OK(repository.save(progress));
        QCOMPARE(loaded(repository, m_book), progress);

        // A second save replaces the first.
        progress.positionMs = 3'700'000;
        progress.furthestPositionMs = 3'700'000;
        progress.speed = 0.0;
        VERIFY_OK(repository.save(progress));
        QCOMPARE(loaded(repository, m_book), progress);
    }

    void furthestPositionNeverGoesBackwards()
    {
        ProgressRepository repository(*m_database);
        VERIFY_OK(repository.save(inProgressAt(m_book, 7'000'000)));

        // The player rewinds and sends a smaller high-water mark.
        Progress rewound = inProgressAt(m_book, 6'000'000);
        rewound.furthestPositionMs = 0;
        VERIFY_OK(repository.save(rewound));
        const Progress stored = loaded(repository, m_book);
        QCOMPARE(stored.positionMs, qint64(6'000'000));
        QCOMPARE(stored.furthestPositionMs, qint64(7'000'000));
    }

    void rejectsProgressThatMakesNoSenseAndKeepsTheStoredOne()
    {
        ProgressRepository repository(*m_database);
        const Progress good = inProgressAt(m_book, 1000);
        VERIFY_OK(repository.save(good));

        Progress negative = good;
        negative.positionMs = -1;
        Progress badSpeed = good;
        badSpeed.speed = std::numeric_limits<double>::quiet_NaN();
        Progress noBook = good;
        noBook.bookId = BookId();
        for (const Progress &bad : {negative, badSpeed, noBook}) {
            const Result<void> saved = repository.save(bad);
            QVERIFY(!saved);
            QCOMPARE(saved.error().code, ErrorCode::InvalidArgument);
        }
        QCOMPARE(loaded(repository, m_book), good);
    }

    void savingForAnUnknownBookIsNotFound()
    {
        ProgressRepository repository(*m_database);
        const Result<void> saved = repository.save(inProgressAt(BookId(9999), 1));
        QVERIFY(!saved);
        QCOMPARE(saved.error().code, ErrorCode::NotFound);
    }

    void appendedEventsAreListedNewestFirst()
    {
        ProgressRepository repository(*m_database);
        ListeningEvent first;
        first.bookId = m_book;
        first.kind = ListeningEventKind::Played;
        first.fromMs = 0;
        first.toMs = 60'000;
        first.speed = 1.25;
        first.startedAt = utc(2026, 1, 1, 10, 0);
        first.endedAt = utc(2026, 1, 1, 10, 1);
        ListeningEvent second = first;
        second.kind = ListeningEventKind::Seeked;
        second.fromMs = 60'000;
        second.toMs = 600'000;
        second.startedAt = utc(2026, 1, 2, 10, 0);
        second.endedAt = second.startedAt;
        VERIFY_OK(repository.appendEvent(first));
        VERIFY_OK(repository.appendEvent(second));

        HistoryRepository history(*m_database);
        const auto events = history.listForBook(m_book);
        VERIFY_OK(events);
        QCOMPARE(events.value().size(), 2);
        ListeningEvent expectedFirst = first;
        ListeningEvent expectedSecond = second;
        expectedFirst.id = events.value().at(1).id;
        expectedSecond.id = events.value().at(0).id;
        QCOMPARE(events.value().at(0), expectedSecond);
        QCOMPARE(events.value().at(1), expectedFirst);

        const auto recent = history.listRecent(1);
        VERIFY_OK(recent);
        QCOMPARE(recent.value().size(), 1);
        QCOMPARE(recent.value().first().kind, ListeningEventKind::Seeked);

        const auto onFirstDay = history.listBetween(utc(2026, 1, 1), utc(2026, 1, 2));
        VERIFY_OK(onFirstDay);
        QCOMPARE(onFirstDay.value().size(), 1);
        QCOMPARE(onFirstDay.value().first().kind, ListeningEventKind::Played);

        ListeningEvent orphan = first;
        orphan.bookId = BookId(4242);
        const Result<void> appended = repository.appendEvent(orphan);
        QVERIFY(!appended);
        QCOMPARE(appended.error().code, ErrorCode::NotFound);
    }

    void markFinishedKeepsThePositionAndCountsOnce()
    {
        ProgressRepository repository(*m_database);
        VERIFY_OK(repository.save(inProgressAt(m_book, 15'000'000)));

        const QDateTime at = utc(2026, 2, 1, 12, 0);
        const auto changes = repository.markFinished({m_book}, at);
        VERIFY_OK(changes);
        QCOMPARE(changes.value().size(), 1);
        const Progress after = loaded(repository, m_book);
        QCOMPARE(changes.value().first().after, after);
        QCOMPARE(after.status, ReadingStatus::Finished);
        QCOMPARE(after.timesFinished, 1);
        QCOMPARE(after.finishedAt, at);
        QCOMPARE(after.positionMs, qint64(15'000'000));

        // Marking again changes nothing and is not counted.
        const auto again = repository.markFinished({m_book}, at.addDays(1));
        VERIFY_OK(again);
        QCOMPARE(again.value().first().before, again.value().first().after);
        QCOMPARE(loaded(repository, m_book).timesFinished, 1);

        const auto events = HistoryRepository(*m_database).listForBook(m_book);
        VERIFY_OK(events);
        QCOMPARE(events.value().size(), 1);
        QCOMPARE(events.value().first().kind, ListeningEventKind::MarkedFinished);
    }

    void markUnfinishedRestoresWhatMarkFinishedReplaced()
    {
        // LR-RES-10: In progress at 4:10:00 -> Finished -> Unfinished gives
        // In progress at 4:10:00 with the original finish count.
        ProgressRepository repository(*m_database);
        Progress before = inProgressAt(m_book, 15'000'000);
        before.timesFinished = 1;
        before.finishedAt = utc(2025, 6, 1);
        VERIFY_OK(repository.save(before));

        VERIFY_OK(repository.markFinished({m_book}, utc(2026, 2, 1)));
        const auto undone = repository.markUnfinished({m_book}, utc(2026, 2, 2));
        VERIFY_OK(undone);
        const Progress after = loaded(repository, m_book);
        QCOMPARE(after.status, ReadingStatus::InProgress);
        QCOMPARE(after.positionMs, before.positionMs);
        QCOMPARE(after.timesFinished, 1);
        // The completion before the history began is kept.
        QCOMPARE(after.finishedAt, before.finishedAt);
    }

    void markUnfinishedOnANeverStartedBookReturnsItToNotStarted()
    {
        ProgressRepository repository(*m_database);
        VERIFY_OK(repository.markFinished({m_book}, utc(2026, 2, 1)));
        VERIFY_OK(repository.markUnfinished({m_book}, utc(2026, 2, 2)));
        const Progress after = loaded(repository, m_book);
        QCOMPARE(after.status, ReadingStatus::NotStarted);
        QCOMPARE(after.timesFinished, 0);
        QVERIFY(after.finishedAt.isNull());
    }

    void markUnfinishedAfterPlayingToTheEndGoesBackToInProgress()
    {
        ProgressRepository repository(*m_database);
        VERIFY_OK(repository.save(inProgressAt(m_book, 35'000'000)));
        Progress finished = inProgressAt(m_book, 36'000'000);
        finished.status = ReadingStatus::Finished;
        finished.timesFinished = 1;
        finished.finishedAt = utc(2026, 3, 1);
        VERIFY_OK(repository.save(finished));
        ListeningEvent event;
        event.bookId = m_book;
        event.kind = ListeningEventKind::Finished;
        event.startedAt = finished.finishedAt;
        VERIFY_OK(repository.appendEvent(event));

        VERIFY_OK(repository.markUnfinished({m_book}, utc(2026, 3, 2)));
        const Progress after = loaded(repository, m_book);
        QCOMPARE(after.status, ReadingStatus::InProgress);
        QCOMPARE(after.timesFinished, 0);
        QVERIFY(after.finishedAt.isNull());
        QCOMPARE(after.positionMs, qint64(36'000'000));
    }

    void finishDatesListEveryCompletionThatStands()
    {
        ProgressRepository repository(*m_database);
        VERIFY_OK(repository.markFinished({m_book}, utc(2026, 1, 1)));
        VERIFY_OK(repository.restart(m_book, utc(2026, 2, 1)));
        VERIFY_OK(repository.markFinished({m_book}, utc(2026, 3, 1)));
        VERIFY_OK(repository.restart(m_book, utc(2026, 4, 1)));
        VERIFY_OK(repository.markFinished({m_book}, utc(2026, 5, 1)));
        VERIFY_OK(repository.markUnfinished({m_book}, utc(2026, 5, 2)));

        const auto dates = repository.finishDates(m_book);
        VERIFY_OK(dates);
        QCOMPARE(dates.value(), (QList<QDateTime>{utc(2026, 1, 1), utc(2026, 3, 1)}));
        const Progress after = loaded(repository, m_book);
        QCOMPARE(after.timesFinished, 2);
        QCOMPARE(after.finishedAt, utc(2026, 3, 1));
    }

    void markFinishedForASelectionIsAllOrNothing()
    {
        ProgressRepository repository(*m_database);
        QList<BookId> selection = {m_book};
        for (int i = 0; i < 5; ++i)
            selection.append(insertBareBook(*m_database, u"Book %1"_s.arg(i)));

        const auto refused =
            repository.markFinished(selection + QList{BookId(9999)}, utc(2026, 1, 1));
        QVERIFY(!refused);
        QCOMPARE(refused.error().code, ErrorCode::NotFound);
        for (const BookId book : selection)
            QVERIFY(!repository.load(book).value().has_value());

        const auto marked = repository.markFinished(selection, utc(2026, 1, 1));
        VERIFY_OK(marked);
        QCOMPARE(marked.value().size(), selection.size());
        for (const BookId book : selection)
            QCOMPARE(loaded(repository, book).status, ReadingStatus::Finished);

        const auto undone = repository.markUnfinished(selection, utc(2026, 1, 2));
        VERIFY_OK(undone);
        for (const BookId book : selection)
            QCOMPARE(loaded(repository, book).status, ReadingStatus::NotStarted);
    }

    void restartGoesToTheBeginningAndKeepsEverythingElse()
    {
        // LR-RES-12: finished once, 3 bookmarks; restart -> 0:00, count 1,
        // bookmarks and history kept; saving `before` is the undo.
        ProgressRepository repository(*m_database);
        BookmarkRepository bookmarks(*m_database);
        VERIFY_OK(repository.save(inProgressAt(m_book, 20'000'000)));
        VERIFY_OK(repository.markFinished({m_book}, utc(2026, 1, 1)));
        for (const qint64 position : {1000, 2000, 3000}) {
            Bookmark bookmark;
            bookmark.bookId = m_book;
            bookmark.positionMs = position;
            VERIFY_OK(bookmarks.add(bookmark));
        }

        const auto restarted = repository.restart(m_book, utc(2026, 1, 5));
        VERIFY_OK(restarted);
        const Progress after = loaded(repository, m_book);
        QCOMPARE(restarted.value().after, after);
        QCOMPARE(after.positionMs, qint64(0));
        QCOMPARE(after.trackIndex, 0);
        QCOMPARE(after.trackPositionMs, qint64(0));
        QCOMPARE(after.trackFingerprint, u"first-track"_s);
        QCOMPARE(after.status, ReadingStatus::InProgress);
        QCOMPARE(after.timesFinished, 1);
        QCOMPARE(after.finishedAt, utc(2026, 1, 1));
        QCOMPARE(after.furthestPositionMs, qint64(20'000'000));
        QCOMPARE(bookmarks.listForBook(m_book).value().size(), 3);

        const auto events = HistoryRepository(*m_database).listForBook(m_book);
        VERIFY_OK(events);
        QCOMPARE(events.value().size(), 2);
        const ListeningEvent restartEvent = events.value().first();
        QCOMPARE(restartEvent.kind, ListeningEventKind::Restarted);
        QCOMPARE(restartEvent.fromMs, qint64(20'000'000));
        QCOMPARE(restartEvent.toMs, qint64(0));

        // Undo.
        VERIFY_OK(repository.save(restarted.value().before));
        QCOMPARE(loaded(repository, m_book), restarted.value().before);
    }

    void restartingABookThatWasNeverStartedChangesNothing()
    {
        ProgressRepository repository(*m_database);
        const auto restarted = repository.restart(m_book, utc(2026, 1, 5));
        VERIFY_OK(restarted);
        QCOMPARE(restarted.value().before, restarted.value().after);
        QVERIFY(!repository.load(m_book).value().has_value());
        QVERIFY(HistoryRepository(*m_database).listForBook(m_book).value().isEmpty());
    }

    void setAsideIsAFlagThatLeavesProgressAlone()
    {
        ProgressRepository repository(*m_database);
        const Progress progress = inProgressAt(m_book, 4'800'000);
        VERIFY_OK(repository.save(progress));
        VERIFY_OK(repository.setAside({m_book}, true));
        QCOMPARE(repository.isSetAside(m_book).value(), true);
        QCOMPARE(loaded(repository, m_book), progress);
        // Saving (playing) does not clear the flag by itself; the app does.
        VERIFY_OK(repository.save(progress));
        QCOMPARE(repository.isSetAside(m_book).value(), true);
        VERIFY_OK(repository.setAside({m_book}, false));
        QCOMPARE(repository.isSetAside(m_book).value(), false);
    }

    void clearAllForgetsTheListeningAndKeepsTheBooks()
    {
        ProgressRepository repository(*m_database);
        ProgressRepository other(*m_database, 2);
        VERIFY_OK(repository.save(inProgressAt(m_book, 4'800'000)));
        VERIFY_OK(other.save(inProgressAt(m_book, 2000)));
        VERIFY_OK(repository.markFinished({m_book}, utc(2026, 1, 4, 8, 0)));
        BookmarkRepository bookmarks(*m_database);
        Bookmark mark;
        mark.bookId = m_book;
        mark.positionMs = 1000;
        VERIFY_OK(bookmarks.add(mark));

        VERIFY_OK(repository.clearAll());
        QVERIFY(!repository.load(m_book).value().has_value());
        QVERIFY(bookmarks.listForBook(m_book).value().isEmpty());
        QVERIFY(HistoryRepository(*m_database).listForBook(m_book).value().isEmpty());
        QVERIFY(repository.finishDates(m_book).value().isEmpty());
        QVERIFY(BookRepository(*m_database).find(m_book));
        QCOMPARE(loaded(other, m_book).positionMs, qint64(2000));
    }

    void listenersHaveSeparateProgress()
    {
        ProgressRepository first(*m_database);
        ProgressRepository second(*m_database, 2);
        VERIFY_OK(first.save(inProgressAt(m_book, 1000)));
        QVERIFY(!second.load(m_book).value().has_value());
        VERIFY_OK(second.save(inProgressAt(m_book, 2000)));
        QCOMPARE(loaded(first, m_book).positionMs, qint64(1000));
        QCOMPARE(loaded(second, m_book).positionMs, qint64(2000));
    }

    void deletingTheBookDeletesItsProgress()
    {
        ProgressRepository repository(*m_database);
        VERIFY_OK(repository.save(inProgressAt(m_book, 1000)));
        VERIFY_OK(rawExec(*m_database, u"DELETE FROM books WHERE id = ?"_s, {m_book.value()}));
        QVERIFY(!repository.load(m_book).value().has_value());
    }

    void saveIsCheapEnoughToCallEveryFewSeconds()
    {
        // The default durability (NORMAL, ADR-028) is what the player gets; it
        // must stay cheap on any disk. FULL is an option whose cost is one
        // flush per save (about 50 ms on the Windows CI runner), so it only
        // gets a sanity bound.
        constexpr int Saves = 200;
        struct Case {
            SynchronousMode mode;
            const char *name;
            double boundMsPerSave;
        };
        for (const Case &c : {Case{SynchronousMode::Normal, "NORMAL", 10.0},
                              Case{SynchronousMode::Full, "FULL", 250.0}}) {
            const auto database = temporaryDatabase(c.mode);
            const BookId book = insertBareBook(*database);
            ProgressRepository repository(*database);
            Progress progress = inProgressAt(book, 0);
            VERIFY_OK(repository.save(progress)); // first save prepares the statement

            QElapsedTimer timer;
            timer.start();
            for (int i = 1; i <= Saves; ++i) {
                progress.positionMs = i * 1000;
                progress.furthestPositionMs = progress.positionMs;
                VERIFY_OK(repository.save(progress));
            }
            const double perSaveMs = double(timer.nsecsElapsed()) / 1e6 / Saves;
            qInfo("progress save, synchronous=%s: %.3f ms per save", c.name, perSaveMs);
            QVERIFY2(perSaveMs < c.boundMsPerSave, qPrintable(QString::number(perSaveMs)));
        }
    }
};

QTEST_GUILESS_MAIN(TestProgress)
#include "tst_progress.moc"
