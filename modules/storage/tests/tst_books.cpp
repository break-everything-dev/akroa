// SPDX-License-Identifier: GPL-3.0-or-later
#include "TestSupport.h"

#include <dogear/storage/BookRepository.h>
#include <dogear/storage/LibraryRootRepository.h>

using namespace dogear;
using namespace dogear::storage;
using namespace dogear::storage::test;
using namespace Qt::StringLiterals;

namespace {

BookRecord fullRecord()
{
    const QUrl root = QUrl::fromLocalFile(u"/books/Jane Austen - Pride and Prejudice/"_s);
    BookRecord record;
    Book &book = record.book;
    book.title = u"Pride and Prejudice"_s;
    book.subtitle = u"A Novel"_s;
    book.sortTitle = u"Pride and Prejudice"_s;
    book.description = u"It is a truth universally acknowledged…"_s;
    book.language = u"en"_s;
    book.publisher = u"LibriVox"_s;
    book.year = 1813;
    book.contributors = {
        {PersonId(), u"Jane Austen"_s, ContributorRole::Author},
        {PersonId(), u"Karen Savage"_s, ContributorRole::Narrator},
    };
    book.series = {{SeriesId(), u"Austen Novels"_s, u"2"_s}};
    book.tags = {{TagId(), TagKind::Genre, u"Romance"_s}, {TagId(), TagKind::Topic, u"Marriage"_s}};
    book.externalIds = {{u"librivox"_s, u"123"_s}, {u"ia"_s, u"pride_librivox"_s}};
    book.links = {
        {LinkKind::Wikipedia, QUrl(u"https://en.wikipedia.org/wiki/Pride_and_Prejudice"_s), {}},
        {LinkKind::LibriVox, QUrl(u"https://librivox.org/pride-and-prejudice/"_s), u"LibriVox"_s},
    };
    book.cover = {CoverSource::Embedded, u"0f3a.jpg"_s};
    book.sourceKind = BookSourceKind::Folder;
    book.rootUrl = root;
    book.availability = Availability::Present;
    book.fingerprint = u"book-fp-pride"_s;
    book.addedAt = utc(2026, 1, 1, 12, 0, 1);

    for (int i = 0; i < 3; ++i) {
        Track track;
        track.index = i;
        track.relativePath = u"0%1 - Chapter %1.mp3"_s.arg(i + 1);
        track.url = QUrl::fromLocalFile(root.toLocalFile() + track.relativePath);
        track.title = u"Chapter %1"_s.arg(i + 1);
        track.durationMs = 600'000 + i;
        track.sizeBytes = 4'800'000 + i;
        track.fingerprint = u"track-fp-%1"_s.arg(i + 1);
        record.tracks.append(track);
        record.chapters.append(
            {i, track.title, i * 600'000LL, (i + 1) * 600'000LL, ChapterSource::FileBoundary});
        book.durationMs += track.durationMs;
    }
    record.provenance = {
        {u"authors"_s, MetadataSource::Sidecar, 0.9, false},
        {u"title"_s, MetadataSource::EmbeddedTags, 0.75, false},
    };
    return record;
}

/// @p original with the ids that saving assigned taken from @p saved.
BookRecord withAssignedIds(BookRecord original, const BookRecord &saved)
{
    original.book.id = saved.book.id;
    for (qsizetype i = 0; i < original.book.contributors.size(); ++i)
        original.book.contributors[i].personId = saved.book.contributors.value(i).personId;
    for (qsizetype i = 0; i < original.book.series.size(); ++i)
        original.book.series[i].seriesId = saved.book.series.value(i).seriesId;
    for (qsizetype i = 0; i < original.book.tags.size(); ++i)
        original.book.tags[i].id = saved.book.tags.value(i).id;
    for (qsizetype i = 0; i < original.tracks.size(); ++i) {
        original.tracks[i].id = saved.tracks.value(i).id;
        original.tracks[i].bookId = saved.book.id;
    }
    return original;
}

} // namespace

class TestBooks : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<Database> m_database;

private Q_SLOTS:
    void init() { m_database = temporaryDatabase(); }
    void cleanup() { m_database.reset(); }

    void wholeBookRoundTripsUnchanged()
    {
        BookRepository repository(*m_database);
        const BookRecord original = fullRecord();
        const auto saved = repository.save(original);
        VERIFY_OK(saved);
        QVERIFY(saved.value().book.id.isValid());
        for (const Contributor &contributor : saved.value().book.contributors)
            QVERIFY(contributor.personId.isValid());
        QVERIFY(saved.value().book.series.first().seriesId.isValid());
        for (const Track &track : saved.value().tracks)
            QVERIFY(track.id.isValid());

        const BookRecord expected = withAssignedIds(original, saved.value());
        QCOMPARE(saved.value(), expected);
        const BookId id = expected.book.id;
        QCOMPARE(repository.load(id).value(), expected);
        QCOMPARE(repository.find(id).value(), expected.book);
        QCOMPARE(repository.tracks(id).value(), expected.tracks);
        QCOMPARE(repository.chapters(id).value(), expected.chapters);
    }

    void savingAgainReplacesEveryListAndKeepsTrackIds()
    {
        BookRepository repository(*m_database);
        BookRecord record = repository.save(fullRecord()).value();
        const TrackId firstTrack = record.tracks.first().id;

        record.book.title = u"Pride & Prejudice"_s;
        record.book.contributors.removeLast();
        record.book.tags = {{TagId(), TagKind::Custom, u"Favourites"_s}};
        record.book.series.clear();
        record.book.externalIds.remove(u"ia"_s);
        record.book.links.removeFirst();
        record.tracks.removeLast();
        record.chapters.removeLast();
        const auto saved = repository.save(record);
        VERIFY_OK(saved);

        const BookRecord expected = withAssignedIds(record, saved.value());
        QCOMPARE(saved.value(), expected);
        QCOMPARE(saved.value().tracks.first().id, firstTrack);
        QCOMPARE(repository.load(record.book.id).value(), expected);
        QCOMPARE(rawScalar(*m_database, u"SELECT COUNT(*) FROM tracks"_s).toInt(), 2);
    }

    void contributorsSeriesAndTagsAreSharedByName()
    {
        BookRepository repository(*m_database);
        BookRecord first = makeRecord(u"Emma"_s, {}, u"Jane Austen"_s);
        first.book.series = {{SeriesId(), u"Austen Novels"_s, u"4"_s}};
        first.book.tags = {{TagId(), TagKind::Genre, u"Romance"_s}};
        BookRecord second = makeRecord(u"Persuasion"_s, {}, u"  jane   AUSTEN "_s);
        second.book.series = {{SeriesId(), u"austen novels"_s, u"6"_s}};
        second.book.tags = {{TagId(), TagKind::Genre, u"romance"_s},
                            {TagId(), TagKind::Topic, u"Romance"_s}};

        const BookRecord a = repository.save(first).value();
        const BookRecord b = repository.save(second).value();
        QCOMPARE(b.book.contributors.first().personId, a.book.contributors.first().personId);
        QCOMPARE(b.book.contributors.first().name, u"Jane Austen"_s);
        QCOMPARE(b.book.series.first().seriesId, a.book.series.first().seriesId);
        QCOMPARE(b.book.series.first().name, u"Austen Novels"_s);
        QCOMPARE(b.book.tags.first().id, a.book.tags.first().id);
        // Same name, different kind: a different tag.
        QVERIFY(b.book.tags.last().id != a.book.tags.first().id);
        QCOMPARE(rawScalar(*m_database, u"SELECT COUNT(*) FROM people"_s).toInt(), 1);
    }

    void findsBooksByFingerprintRootUrlAndLibraryRoot()
    {
        BookRepository repository(*m_database);
        LibraryRootRepository roots(*m_database);
        const LibraryRoot root = roots
                                     .add({LibraryRootId(), QUrl::fromLocalFile(u"/books"_s),
                                           u"Books"_s, false, true, QDateTime()})
                                     .value();
        BookRecord emma = makeRecord(u"Emma"_s);
        emma.book.libraryRootId = root.id;
        BookRecord kim = makeRecord(u"Kim"_s);
        kim.book.libraryRootId = root.id;
        const Book saved = repository.save(emma).value().book;
        VERIFY_OK(repository.save(kim));
        VERIFY_OK(repository.save(makeRecord(u"Elsewhere"_s)));

        QCOMPARE(repository.findByFingerprint(u"fp-Emma"_s).value(), std::optional(saved));
        QCOMPARE(repository.findByRootUrl(saved.rootUrl).value(), std::optional(saved));
        QVERIFY(!repository.findByFingerprint(u"unknown"_s).value().has_value());
        QVERIFY(!repository.findByFingerprint(QString()).value().has_value());
        QVERIFY(!repository.findByRootUrl(QUrl(u"file:///nowhere"_s)).value().has_value());
        QCOMPARE(titlesOf(repository.listByLibraryRoot(root.id).value()),
                 (QStringList{u"Emma"_s, u"Kim"_s}));
    }

    void unusualTextAndLocationsRoundTrip()
    {
        BookRepository repository(*m_database);
        const QList<QUrl> locations = {
            QUrl(u"content://com.android.externalstorage.documents/tree/primary%3AAudiobooks/"
                 u"document/primary%3AAudiobooks%2FGerminal"_s),
            QUrl::fromLocalFile(u"/home/listener/Hörbücher/Zola – Germinal [64k] #1 50%/"_s),
            QUrl(u"https://archive.org/download/germinal_librivox/germinal_64kb.mp3?x=1&y=%20"_s),
            QUrl::fromLocalFile(u"C:/Users/Listener/Audiobooks/Germinal/"_s),
        };
        for (const QUrl &location : locations) {
            BookRecord record = makeRecord(u"Germinal — «Émile» 日本語 '; DROP TABLE books;--"_s,
                                           {u"t1"_s}, u"Émile Zola"_s);
            record.book.rootUrl = location;
            record.tracks.first().url = location;
            const auto saved = repository.save(record);
            VERIFY_OK(saved);
            const BookRecord loaded = repository.load(saved.value().book.id).value();
            QCOMPARE(loaded.book.rootUrl, location);
            QCOMPARE(loaded.tracks.first().url, location);
            QCOMPARE(loaded.book.title, record.book.title);
            QCOMPARE(loaded.book.contributors.first().name, u"Émile Zola"_s);
            QCOMPARE(repository.findByRootUrl(location).value()->id, saved.value().book.id);
        }
    }

    void invalidOrUnknownReferencesAreRefusedAndNothingIsWritten()
    {
        BookRepository repository(*m_database);
        BookRecord noLocation = makeRecord(u"Nowhere"_s);
        noLocation.book.rootUrl = QUrl();
        QCOMPARE(repository.save(noLocation).error().code, ErrorCode::InvalidArgument);

        BookRecord unknownPerson = makeRecord(u"Ghost"_s, {u"t1"_s});
        unknownPerson.book.contributors = {{PersonId(999), u"Nobody"_s, ContributorRole::Author}};
        QCOMPARE(repository.save(unknownPerson).error().code, ErrorCode::NotFound);

        BookRecord unknownBook = makeRecord(u"Phantom"_s);
        unknownBook.book.id = BookId(999);
        QCOMPARE(repository.save(unknownBook).error().code, ErrorCode::NotFound);

        BookRecord namelessTag = makeRecord(u"Tagged"_s);
        namelessTag.book.tags = {{TagId(), TagKind::Genre, u"   "_s}};
        QCOMPARE(repository.save(namelessTag).error().code, ErrorCode::InvalidArgument);

        QCOMPARE(rawScalar(*m_database, u"SELECT COUNT(*) FROM books"_s).toInt(), 0);
        QCOMPARE(rawScalar(*m_database, u"SELECT COUNT(*) FROM tracks"_s).toInt(), 0);
        QCOMPARE(repository.load(BookId(999)).error().code, ErrorCode::NotFound);
        QCOMPARE(repository.find(BookId(999)).error().code, ErrorCode::NotFound);
    }

    void trackOwnedByAnotherBookIsAConflict()
    {
        BookRepository repository(*m_database);
        const BookRecord first = repository.save(makeRecord(u"One"_s, {u"a"_s})).value();
        BookRecord second = makeRecord(u"Two"_s, {u"b"_s});
        second.tracks.first().id = first.tracks.first().id;
        QCOMPARE(repository.save(second).error().code, ErrorCode::Conflict);
        QCOMPARE(repository.load(first.book.id).value(), first);
    }
};

QTEST_GUILESS_MAIN(TestBooks)
#include "tst_books.moc"
