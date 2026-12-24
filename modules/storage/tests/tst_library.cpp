// SPDX-License-Identifier: MIT
// The library screen's queries: search, filters, sorting, paging, shelves.
#include "TestSupport.h"

#include <akroa/storage/BookRepository.h>
#include <akroa/storage/LibraryRootRepository.h>
#include <akroa/storage/ProgressRepository.h>

using namespace akroa;
using namespace akroa::storage;
using namespace akroa::storage::test;
using namespace Qt::StringLiterals;

namespace {

constexpr qint64 HourMs = 3'600'000;

struct Spec {
    QString title;
    QString author;
    QString narrator;
    QString series;
    QString sequence;
    int addedDay = 1;
    qint64 hours = 1;
    BookSourceKind kind = BookSourceKind::Folder;
};

} // namespace

class TestLibrary : public QObject
{
    Q_OBJECT

private:
    BookId add(const Spec &spec)
    {
        BookRecord record = makeRecord(spec.title, {}, spec.author);
        if (!spec.narrator.isEmpty())
            record.book.contributors.append({PersonId(), spec.narrator, ContributorRole::Narrator});
        if (!spec.series.isEmpty())
            record.book.series = {{SeriesId(), spec.series, spec.sequence}};
        record.book.addedAt = utc(2026, 1, spec.addedDay);
        record.book.durationMs = spec.hours * HourMs;
        record.book.sourceKind = spec.kind;
        const auto saved = BookRepository(*m_database).save(record);
        if (!saved)
            qFatal("could not add a book: %s", qPrintable(saved.error().message));
        m_records.insert(spec.title, saved.value());
        return saved.value().book.id;
    }

    void play(const QString &title, qint64 positionHours, const QDateTime &lastPlayed,
              ReadingStatus status = ReadingStatus::InProgress)
    {
        Progress progress;
        progress.bookId = m_records.value(title).book.id;
        progress.positionMs = positionHours * HourMs;
        progress.status = status;
        progress.lastPlayedAt = lastPlayed;
        if (status == ReadingStatus::Finished) {
            progress.finishedAt = lastPlayed;
            progress.timesFinished = 1;
        }
        if (!ProgressRepository(*m_database).save(progress))
            qFatal("could not save progress");
    }

    QStringList titles(const LibraryQuery &query) const
    {
        const auto entries = BookRepository(*m_database).list(query);
        if (!entries)
            qFatal("list failed: %s", qPrintable(entries.error().message));
        return titlesOf(entries.value());
    }

    std::unique_ptr<Database> m_database;
    QHash<QString, BookRecord> m_records;

private Q_SLOTS:
    void initTestCase()
    {
        m_database = temporaryDatabase();
        const QString austen = u"Jane Austen"_s;
        const QString novels = u"Austen Novels"_s;
        add({u"The Hobbit"_s, u"J. R. R. Tolkien"_s, u"Rob Unreal"_s, {}, {}, 1, 10});
        add({u"Sense and Sensibility"_s, austen, {}, novels, u"1"_s, 2, 11});
        add({u"Pride and Prejudice"_s, austen, u"Karen Sinely"_s, novels, u"2"_s, 3, 12,
             BookSourceKind::Archive});
        add({u"Juvenilia"_s, austen, {}, novels, u"Prequel"_s, 4, 3, BookSourceKind::SingleFile});
        add({u"Emma"_s, austen, u"Moira Fitzgibbon"_s, novels, u"4"_s, 5, 20,
             BookSourceKind::Archive});
        add({u"Persuasion"_s, austen, {}, novels, u"10"_s, 5, 9});
        add({u"A Tale of Two Cities"_s,
             u"Charles Dickens"_s,
             u"Karen Sinely"_s,
             {},
             {},
             6,
             15,
             BookSourceKind::Stream});
        add({u"Germinal"_s, u"Émile Zola"_s, {}, {}, {}, 7, 8});
        add({u"100% Wolf"_s, {}, {}, {}, {}, 8, 4});

        BookRecord hobbit = m_records.value(u"The Hobbit"_s);
        hobbit.book.tags = {{TagId(), TagKind::Genre, u"Fantasy"_s}};
        m_records[u"The Hobbit"_s] = BookRepository(*m_database).save(hobbit).value();

        // LR-RES-15: B played today, A yesterday, C last week.
        play(u"A Tale of Two Cities"_s, 1, utc(2026, 2, 11));
        play(u"The Hobbit"_s, 5, utc(2026, 2, 10));
        play(u"Emma"_s, 2, utc(2026, 2, 4));
        play(u"Germinal"_s, 1, utc(2026, 2, 12));
        play(u"Pride and Prejudice"_s, 12, utc(2026, 2, 1), ReadingStatus::Finished);
        play(u"Sense and Sensibility"_s, 11, utc(2026, 2, 5), ReadingStatus::Finished);
        QVERIFY(ProgressRepository(*m_database)
                    .setAside({m_records.value(u"Germinal"_s).book.id}, true));
        QVERIFY(
            BookRepository(*m_database)
                .setAvailability({m_records.value(u"Germinal"_s).book.id}, Availability::Missing));

        // "100% Wolf" lives on a disk that is unplugged.
        LibraryRootRepository roots(*m_database);
        const LibraryRoot usb = roots
                                    .add({LibraryRootId(), QUrl::fromLocalFile(u"/media/usb"_s),
                                          u"USB"_s, false, true, QDateTime()})
                                    .value();
        QVERIFY(roots.setReachable(usb.id, false, utc(2026, 2, 12)));
        QVERIFY(rawExec(*m_database, u"UPDATE books SET library_root_id = ? WHERE title = ?"_s,
                        {usb.id.value(), u"100% Wolf"_s}));
    }

    void cleanupTestCase() { m_database.reset(); }

    void sortsByTitleIgnoringLeadingArticles()
    {
        QCOMPARE(titles({}),
                 (QStringList{u"100% Wolf"_s, u"Emma"_s, u"Germinal"_s, u"The Hobbit"_s,
                              u"Juvenilia"_s, u"Persuasion"_s, u"Pride and Prejudice"_s,
                              u"Sense and Sensibility"_s, u"A Tale of Two Cities"_s}));
        LibraryQuery descending;
        descending.descending = true;
        QCOMPARE(titles(descending).first(), u"A Tale of Two Cities"_s);

        LibraryQuery asWritten;
        asWritten.titleAsWritten = true;
        QCOMPARE(titles(asWritten),
                 (QStringList{u"100% Wolf"_s, u"A Tale of Two Cities"_s, u"Emma"_s, u"Germinal"_s,
                              u"Juvenilia"_s, u"Persuasion"_s, u"Pride and Prejudice"_s,
                              u"Sense and Sensibility"_s, u"The Hobbit"_s}));
    }

    void searchMatchesTitlesAndNamesIgnoringCaseAndAccents()
    {
        LibraryQuery query;
        query.text = u"emile"_s;
        QCOMPARE(titles(query), QStringList{u"Germinal"_s});
        query.text = u"KAREN  sinely"_s;
        QCOMPARE(titles(query), (QStringList{u"Pride and Prejudice"_s, u"A Tale of Two Cities"_s}));
        query.text = u"austen novels prej"_s;
        QCOMPARE(titles(query), QStringList{u"Pride and Prejudice"_s});
        query.text = u"tolkien hobbit"_s;
        QCOMPARE(titles(query), QStringList{u"The Hobbit"_s});
        query.text = u"100%"_s;
        QCOMPARE(titles(query), QStringList{u"100% Wolf"_s});
        query.text = u"_"_s;
        QVERIFY(titles(query).isEmpty());
    }

    void filtersCombine()
    {
        LibraryQuery query;
        query.status = ReadingStatus::InProgress;
        QCOMPARE(
            titles(query),
            (QStringList{u"Emma"_s, u"Germinal"_s, u"The Hobbit"_s, u"A Tale of Two Cities"_s}));
        query.includeSetAside = false;
        QCOMPARE(titles(query),
                 (QStringList{u"Emma"_s, u"The Hobbit"_s, u"A Tale of Two Cities"_s}));

        query = {};
        query.status = ReadingStatus::NotStarted;
        QCOMPARE(titles(query), (QStringList{u"100% Wolf"_s, u"Juvenilia"_s, u"Persuasion"_s}));

        query = {};
        query.availability = Availability::Missing;
        QCOMPARE(titles(query), QStringList{u"Germinal"_s});

        query = {};
        query.sourceKind = BookSourceKind::Archive;
        QCOMPARE(titles(query), (QStringList{u"Emma"_s, u"Pride and Prejudice"_s}));

        query = {};
        query.tag = m_records.value(u"The Hobbit"_s).book.tags.first().id;
        QCOMPARE(titles(query), QStringList{u"The Hobbit"_s});

        const PersonId sinely =
            m_records.value(u"Pride and Prejudice"_s).book.contributors.last().personId;
        query = {};
        query.person = sinely;
        query.personRole = ContributorRole::Narrator;
        QCOMPARE(titles(query), (QStringList{u"Pride and Prejudice"_s, u"A Tale of Two Cities"_s}));
        query.personRole = ContributorRole::Author;
        QVERIFY(titles(query).isEmpty());

        const PersonId austen = m_records.value(u"Emma"_s).book.contributors.first().personId;
        const auto byAusten = BookRepository(*m_database).booksByPerson(austen);
        VERIFY_OK(byAusten);
        QCOMPARE(byAusten.value().size(), 5);

        query = {};
        query.person = austen;
        query.sourceKind = BookSourceKind::Archive;
        query.status = ReadingStatus::Finished;
        QCOMPARE(titles(query), QStringList{u"Pride and Prejudice"_s});
    }

    void pagesThroughResultsAndCountsThem()
    {
        LibraryQuery query;
        query.limit = 3;
        query.offset = 2;
        QCOMPARE(titles(query), (QStringList{u"Germinal"_s, u"The Hobbit"_s, u"Juvenilia"_s}));
        QCOMPARE(BookRepository(*m_database).count(query).value(), 9);
        query.offset = 8;
        QCOMPARE(titles(query), QStringList{u"A Tale of Two Cities"_s});
        query.text = u"austen"_s;
        QCOMPARE(BookRepository(*m_database).count(query).value(), 5);
    }

    void sortsByEveryKey()
    {
        LibraryQuery query;
        query.sort = LibrarySort::Duration;
        QCOMPARE(titles(query).mid(0, 2), (QStringList{u"Juvenilia"_s, u"100% Wolf"_s}));

        query.sort = LibrarySort::Author;
        const QStringList byAuthor = titles(query);
        QCOMPARE(byAuthor.mid(0, 3),
                 (QStringList{u"A Tale of Two Cities"_s, u"Germinal"_s, u"The Hobbit"_s}));
        QCOMPARE(byAuthor.last(), u"100% Wolf"_s);

        query.sort = LibrarySort::AddedAt;
        query.descending = true;
        QCOMPARE(titles(query).first(), u"100% Wolf"_s);

        query.sort = LibrarySort::LastPlayed;
        QCOMPARE(titles(query).mid(0, 6),
                 (QStringList{u"Germinal"_s, u"A Tale of Two Cities"_s, u"The Hobbit"_s,
                              u"Sense and Sensibility"_s, u"Emma"_s, u"Pride and Prejudice"_s}));

        query.sort = LibrarySort::Progress;
        QCOMPARE(
            titles(query).mid(0, 3),
            (QStringList{u"Pride and Prejudice"_s, u"Sense and Sensibility"_s, u"The Hobbit"_s}));

        query = {};
        query.sort = LibrarySort::SeriesSequence;
        const auto refused = BookRepository(*m_database).list(query);
        QVERIFY(!refused);
        QCOMPARE(refused.error().code, ErrorCode::InvalidArgument);
    }

    void continueListeningIsInProgressMostRecentlyPlayedFirst()
    {
        const auto shelf = BookRepository(*m_database).continueListening();
        VERIFY_OK(shelf);
        QCOMPARE(titlesOf(shelf.value()),
                 (QStringList{u"A Tale of Two Cities"_s, u"The Hobbit"_s, u"Emma"_s}));
        QCOMPARE(shelf.value().first().progress->positionMs, 1 * HourMs);
        QCOMPARE(titlesOf(BookRepository(*m_database).continueListening(1).value()),
                 QStringList{u"A Tale of Two Cities"_s});
    }

    void recentlyAddedAndRecentlyFinishedShelves()
    {
        BookRepository repository(*m_database);
        QCOMPARE(titlesOf(repository.recentlyAdded(3).value()),
                 (QStringList{u"100% Wolf"_s, u"Germinal"_s, u"A Tale of Two Cities"_s}));
        QCOMPARE(titlesOf(repository.recentlyFinished(10).value()),
                 (QStringList{u"Sense and Sensibility"_s, u"Pride and Prejudice"_s}));
    }

    void seriesBooksFollowTheirSequenceWithTextLast()
    {
        const SeriesId series = m_records.value(u"Emma"_s).book.series.first().seriesId;
        QCOMPARE(titlesOf(BookRepository(*m_database).booksInSeries(series).value()),
                 (QStringList{u"Sense and Sensibility"_s, u"Pride and Prejudice"_s, u"Emma"_s,
                              u"Persuasion"_s, u"Juvenilia"_s}));
    }

    void entriesCarryProgressSetAsideAndOfflineState()
    {
        const auto all = BookRepository(*m_database).list({});
        VERIFY_OK(all);
        for (const LibraryEntry &entry : all.value()) {
            QCOMPARE(entry.book.id, m_records.value(entry.book.title).book.id);
            QCOMPARE(entry.setAside, entry.book.title == u"Germinal"_s);
            QCOMPARE(entry.offline, entry.book.title == u"100% Wolf"_s);
            const bool played = entry.book.title != u"100% Wolf"_s
                && entry.book.title != u"Juvenilia"_s && entry.book.title != u"Persuasion"_s;
            QCOMPARE(entry.progress.has_value(), played);
        }
        const LibraryEntry hobbit = all.value().at(3);
        QCOMPARE(hobbit.book.title, u"The Hobbit"_s);
        QCOMPARE(hobbit.book.tags.size(), 1);
        QCOMPARE(hobbit.book.contributors.size(), 2);
        QCOMPARE(hobbit.progress->positionMs, 5 * HourMs);
    }
};

QTEST_GUILESS_MAIN(TestLibrary)
#include "tst_library.moc"
