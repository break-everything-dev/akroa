// SPDX-License-Identifier: GPL-3.0-or-later
//
// "Remove from library, keep history" (books.binned_at, LR-MIS-5).

#include "TestSupport.h"

#include <dogear/storage/BookRepository.h>
#include <dogear/storage/ProgressRepository.h>

#include <QTest>

using namespace dogear;
using namespace dogear::storage;
using namespace dogear::storage::test;

class BinTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void binnedBooksLeaveTheShelvesButKeepTheirHistory()
    {
        auto db = temporaryDatabase();
        BookRepository books(*db);
        ProgressRepository progress(*db);
        const BookId kept = books.save(makeRecord(u"Kept"_s, {u"k1"_s})).value().book.id;
        const BookId removed = books.save(makeRecord(u"Removed"_s, {u"r1"_s})).value().book.id;
        Progress p;
        p.bookId = removed;
        p.positionMs = 5000;
        p.status = ReadingStatus::InProgress;
        p.lastPlayedAt = utc(2026, 1, 2);
        QVERIFY(progress.save(p));

        QVERIFY(books.setBinned({removed}, utc(2026, 1, 3)));
        QCOMPARE(titlesOf(books.list({}).value()), QStringList{u"Kept"_s});
        QCOMPARE(books.count({}).value(), 1);
        QVERIFY(books.continueListening().value().isEmpty());
        QCOMPARE(titlesOf(books.listBinned().value()), QStringList{u"Removed"_s});
        QVERIFY(books.find(removed)); // the record and its history stay
        QCOMPARE(progress.load(removed).value()->positionMs, qint64(5000));

        QVERIFY(books.setBinned({removed}, {})); // undo
        QCOMPARE(books.count({}).value(), 2);
        Q_UNUSED(kept)
    }

    void filesFoundAgainReviveABinnedBook()
    {
        auto db = temporaryDatabase();
        BookRepository books(*db);
        const BookRecord saved = books.save(makeRecord(u"Removed"_s, {u"r1"_s})).value();
        const BookId id = saved.book.id;
        QVERIFY(books.setBinned({id}, utc(2026, 1, 3)));
        QCOMPARE(books.findByFingerprint(saved.book.fingerprint).value()->id, id);

        BookLocation moved;
        moved.rootUrl = QUrl::fromLocalFile(u"/elsewhere/Removed"_s);
        moved.tracks = saved.tracks;
        QVERIFY(books.relocate(id, moved));
        QVERIFY(books.listBinned().value().isEmpty());

        QVERIFY(books.setBinned({id}, utc(2026, 1, 3)));
        QVERIFY(books.setAvailability({id}, Availability::Present));
        QVERIFY(books.listBinned().value().isEmpty());
    }

    void purgeDeletesOnlyOldBinnedBooks()
    {
        auto db = temporaryDatabase();
        BookRepository books(*db);
        const BookId old = books.save(makeRecord(u"Old"_s, {u"o1"_s})).value().book.id;
        const BookId recent = books.save(makeRecord(u"Recent"_s, {u"n1"_s})).value().book.id;
        QVERIFY(books.save(makeRecord(u"Shelved"_s, {u"s1"_s})));
        QVERIFY(books.setBinned({old}, utc(2026, 1, 1)));
        QVERIFY(books.setBinned({recent}, utc(2026, 2, 1)));
        QCOMPARE(books.purgeBinned(utc(2026, 1, 15)).value(), 1);
        QVERIFY(!books.find(old));
        QVERIFY(books.find(recent));
        QCOMPARE(books.count({}).value(), 1);
    }

    void aSampledBookKeepsItsPlaceButStaysNotStarted()
    {
        // LR-RES-8: storage keeps the status it is given; only ten seconds of
        // listening (decided by playback) makes a book "in progress".
        auto db = temporaryDatabase();
        BookRepository books(*db);
        ProgressRepository progress(*db);
        const BookId id = books.save(makeRecord(u"Book"_s, {u"b1"_s})).value().book.id;
        Progress p;
        p.bookId = id;
        p.positionMs = 1200; // e.g. a seek before ten seconds were heard
        QVERIFY(progress.save(p));
        const auto loaded = progress.load(id).value();
        QCOMPARE(loaded->status, ReadingStatus::NotStarted);
        QCOMPARE(loaded->positionMs, qint64(1200));
    }
};

QTEST_GUILESS_MAIN(BinTest)
#include "tst_bin.moc"
