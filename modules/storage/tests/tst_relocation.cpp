// SPDX-License-Identifier: GPL-3.0-or-later
// Moved, missing, offline and returning books (OB-10, OB-11, ADR-019).
#include "TestSupport.h"

#include <dogear/storage/BookRepository.h>
#include <dogear/storage/BookmarkRepository.h>
#include <dogear/storage/HistoryRepository.h>
#include <dogear/storage/LibraryRootRepository.h>
#include <dogear/storage/ProgressRepository.h>

using namespace dogear;
using namespace dogear::storage;
using namespace dogear::storage::test;
using namespace Qt::StringLiterals;

namespace {

constexpr qint64 TwoHoursMs = 7'200'000;

BookLocation movedTo(const QString &folder, const QList<Track> &tracks)
{
    BookLocation location;
    location.rootUrl = QUrl::fromLocalFile(folder);
    for (Track track : tracks) {
        track.id = TrackId();
        track.url = QUrl::fromLocalFile(folder + track.relativePath);
        location.tracks.append(track);
    }
    return location;
}

} // namespace

class TestRelocation : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<Database> m_database;
    BookRecord m_book;

    LibraryRoot addRoot(const QString &path)
    {
        return LibraryRootRepository(*m_database)
            .add({LibraryRootId(), QUrl::fromLocalFile(path), path, false, true, QDateTime()})
            .value();
    }

    BookId addBookUnder(const QString &title, LibraryRootId root)
    {
        BookRecord record = makeRecord(title, {title + u"-1"_s});
        record.book.libraryRootId = root;
        return BookRepository(*m_database).save(record).value().book.id;
    }

private Q_SLOTS:
    void init()
    {
        m_database = temporaryDatabase();
        BookRecord record = makeRecord(u"X"_s, {u"t1"_s, u"t2"_s, u"t3"_s}, u"Author"_s);
        record.book.rootUrl = QUrl::fromLocalFile(u"/A/Unsorted/X/"_s);
        m_book = BookRepository(*m_database).save(record).value();

        Progress progress;
        progress.bookId = m_book.book.id;
        progress.positionMs = TwoHoursMs;
        progress.trackIndex = 1;
        progress.trackPositionMs = TwoHoursMs - 600'000;
        progress.trackFingerprint = u"t2"_s;
        progress.status = ReadingStatus::InProgress;
        QVERIFY(ProgressRepository(*m_database).save(progress));
        for (const qint64 position : {60'000, 120'000}) {
            Bookmark bookmark;
            bookmark.bookId = m_book.book.id;
            bookmark.positionMs = position;
            QVERIFY(BookmarkRepository(*m_database).add(bookmark));
        }
        ListeningEvent event;
        event.bookId = m_book.book.id;
        event.toMs = TwoHoursMs;
        event.startedAt = utc(2026, 1, 1);
        QVERIFY(ProgressRepository(*m_database).appendEvent(event));
    }

    void cleanup() { m_database.reset(); }

    void relocatingKeepsIdProgressBookmarksAndHistory()
    {
        // LR-RES-18: /A/Unsorted/X moved to /A/Author/X.
        BookRepository repository(*m_database);
        const BookId id = m_book.book.id;
        VERIFY_OK(repository.relocate(id, movedTo(u"/A/Author/X/"_s, m_book.tracks)));

        const BookRecord moved = repository.load(id).value();
        QCOMPARE(moved.book.id, id);
        QCOMPARE(moved.book.rootUrl, QUrl::fromLocalFile(u"/A/Author/X/"_s));
        QCOMPARE(moved.tracks.size(), 3);
        QCOMPARE(moved.tracks.at(1).url, QUrl::fromLocalFile(u"/A/Author/X/02.mp3"_s));
        QCOMPARE(moved.tracks.at(1).fingerprint, u"t2"_s);
        QCOMPARE(moved.book.title, m_book.book.title);
        QCOMPARE(moved.book.contributors, m_book.book.contributors);

        QCOMPARE(ProgressRepository(*m_database).load(id).value()->positionMs, TwoHoursMs);
        QCOMPARE(BookmarkRepository(*m_database).listForBook(id).value().size(), 2);
        QCOMPARE(HistoryRepository(*m_database).listForBook(id).value().size(), 1);
        QCOMPARE(repository.count({}).value(), 1);

        QCOMPARE(repository.relocate(BookId(999), movedTo(u"/B/"_s, {})).error().code,
                 ErrorCode::NotFound);
        QCOMPARE(repository.relocate(id, BookLocation{}).error().code, ErrorCode::InvalidArgument);
    }

    void missingBooksAreListedUnlessTheirLibraryRootIsOffline()
    {
        // LR-MIS-1 / ADR-019: an unplugged disk is offline, not missing.
        BookRepository repository(*m_database);
        LibraryRootRepository roots(*m_database);
        const LibraryRoot online = addRoot(u"/online"_s);
        const LibraryRoot nas = addRoot(u"/nas"_s);
        const BookId a = addBookUnder(u"A"_s, online.id);
        const BookId b = addBookUnder(u"B"_s, nas.id);
        VERIFY_OK(repository.setAvailability({a, b, m_book.book.id}, Availability::Missing));

        VERIFY_OK(roots.setReachable(nas.id, false, utc(2026, 3, 1)));
        QCOMPARE(titlesOf(repository.listMissing().value()), (QStringList{u"A"_s, u"X"_s}));
        QCOMPARE(roots.status(nas.id).value().reachable, false);

        VERIFY_OK(roots.setReachable(nas.id, true, utc(2026, 3, 2)));
        QCOMPARE(titlesOf(repository.listMissing().value()), (QStringList{u"A"_s, u"B"_s, u"X"_s}));
        QCOMPARE(roots.status(nas.id).value(), (LibraryRootStatus{true, utc(2026, 3, 2)}));

        VERIFY_OK(repository.setAvailability({a, b}, Availability::Present));
        QCOMPARE(titlesOf(repository.listMissing().value()), QStringList{u"X"_s});
    }

    void keptRecordIsFoundByFingerprintAndRevivedWhereverItReappears()
    {
        // LR-MIS-4: kept record at 2:00:00, same files restored elsewhere.
        BookRepository repository(*m_database);
        const BookId id = m_book.book.id;
        VERIFY_OK(repository.setAvailability({id}, Availability::Missing));

        const auto retained = repository.findByFingerprint(m_book.book.fingerprint);
        VERIFY_OK(retained);
        QVERIFY(retained.value().has_value());
        QCOMPARE(retained.value()->id, id);
        QCOMPARE(retained.value()->availability, Availability::Missing);

        BookLocation location = movedTo(u"/restored/X/"_s, m_book.tracks);
        location.sourceKind = BookSourceKind::Archive;
        VERIFY_OK(repository.relocate(id, location));
        const Book revived = repository.find(id).value();
        QCOMPARE(revived.availability, Availability::Present);
        QCOMPARE(revived.sourceKind, BookSourceKind::Archive);
        QVERIFY(repository.listMissing().value().isEmpty());
        QCOMPARE(ProgressRepository(*m_database).load(id).value()->status,
                 ReadingStatus::InProgress);
        QCOMPARE(ProgressRepository(*m_database).load(id).value()->positionMs, TwoHoursMs);
    }

    void presentRecordIsPreferredWhenFingerprintsCollide()
    {
        BookRepository repository(*m_database);
        VERIFY_OK(repository.setAvailability({m_book.book.id}, Availability::Missing));
        BookRecord copy = makeRecord(u"X copy"_s);
        copy.book.fingerprint = m_book.book.fingerprint;
        const BookId present = repository.save(copy).value().book.id;
        QCOMPARE(repository.findByFingerprint(m_book.book.fingerprint).value()->id, present);
    }

    void deletingWithHistoryRemovesEverythingOfThatBookOnly()
    {
        BookRepository repository(*m_database);
        const BookId other = repository.save(makeRecord(u"Other"_s, {u"o1"_s})).value().book.id;
        Progress progress;
        progress.bookId = other;
        progress.positionMs = 5;
        VERIFY_OK(ProgressRepository(*m_database).save(progress));

        VERIFY_OK(repository.removeWithHistory(m_book.book.id));
        QCOMPARE(repository.find(m_book.book.id).error().code, ErrorCode::NotFound);
        for (const QString &table : {u"tracks"_s, u"progress"_s, u"bookmarks"_s,
                                     u"listening_events"_s, u"book_contributors"_s}) {
            QCOMPARE(rawScalar(*m_database,
                               u"SELECT COUNT(*) FROM %1 WHERE book_id = ?"_s.arg(table),
                               {m_book.book.id.value()})
                         .toInt(),
                     0);
        }
        QCOMPARE(ProgressRepository(*m_database).load(other).value()->positionMs, qint64(5));
        QCOMPARE(repository.removeWithHistory(m_book.book.id).error().code, ErrorCode::NotFound);
        VERIFY_OK(m_database->checkIntegrity(IntegrityCheck::Full));
    }

    void candidatesAreRankedByTrackOverlap()
    {
        BookRepository repository(*m_database);
        const BookId y = repository.save(makeRecord(u"Y"_s, {u"t3"_s, u"t4"_s})).value().book.id;
        VERIFY_OK(repository.save(makeRecord(u"Z"_s, {u"t9"_s})));
        const BookId x = m_book.book.id;

        const auto candidates = repository.candidatesByTrackFingerprints(
            {u"t1"_s, u"t2"_s, u"t3"_s, u"t4"_s, u"t4"_s, u"new"_s});
        VERIFY_OK(candidates);
        QCOMPARE(candidates.value(), (QList<TrackOverlap>{{x, 3, 3}, {y, 2, 2}}));
        QCOMPARE(repository.candidatesByTrackFingerprints({u"t3"_s}).value(),
                 (QList<TrackOverlap>{{y, 1, 2}, {x, 1, 3}}));
        QCOMPARE(repository.candidatesByTrackFingerprints({u"t1"_s, u"t3"_s}, 1).value().size(), 1);
        QVERIFY(repository.candidatesByTrackFingerprints({u"nothing"_s}).value().isEmpty());
        QVERIFY(repository.candidatesByTrackFingerprints({}).value().isEmpty());
    }

    void removingALibraryRootKeepsItsBooks()
    {
        LibraryRootRepository roots(*m_database);
        const LibraryRoot root = addRoot(u"/gone"_s);
        const BookId book = addBookUnder(u"Orphan"_s, root.id);
        VERIFY_OK(roots.remove(root.id));
        const Book kept = BookRepository(*m_database).find(book).value();
        QVERIFY(!kept.libraryRootId.isValid());
    }
};

QTEST_GUILESS_MAIN(TestRelocation)
#include "tst_relocation.moc"
