// SPDX-License-Identifier: GPL-3.0-or-later
//
// Library queries stay fast on a large library. Runs 2,000 books by
// default; set DOGEAR_STORAGE_SCALE_BOOKS=20000 for the full-size check.
// Labelled `slow`.
#include "TestSupport.h"

#include <dogear/storage/BookRepository.h>
#include <dogear/storage/ProgressRepository.h>

#include <QElapsedTimer>

#include <functional>

using namespace dogear;
using namespace dogear::storage;
using namespace dogear::storage::test;
using namespace Qt::StringLiterals;

namespace {

constexpr int DefaultBooks = 2000;
constexpr int Authors = 400;
constexpr int SeriesCount = 300;
constexpr int TracksPerBook = 4;
constexpr int PageSize = 50;
/// Generous: a phone is several times slower than a CI machine, and the
/// UI queries off the GUI thread.
constexpr qint64 BoundMs = 250;

int bookCount()
{
    bool ok = false;
    const int requested = qEnvironmentVariableIntValue("DOGEAR_STORAGE_SCALE_BOOKS", &ok);
    return ok && requested > 0 ? requested : DefaultBooks;
}

} // namespace

class TestScale : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<Database> m_database;
    int m_books = 0;
    SeriesId m_series;
    PersonId m_person;

    void measure(const char *name, const std::function<bool()> &query)
    {
        query(); // warm the statement cache
        QElapsedTimer timer;
        timer.start();
        const bool succeeded = query();
        const qint64 elapsed = timer.elapsed();
        qInfo("%d books, %s: %lld ms", m_books, name, static_cast<long long>(elapsed));
        QVERIFY2(succeeded, name);
        QVERIFY2(elapsed < BoundMs, name);
    }

private Q_SLOTS:
    void initTestCase()
    {
        m_books = bookCount();
        m_database = temporaryDatabase();
        BookRepository books(*m_database);
        ProgressRepository progress(*m_database);

        QElapsedTimer timer;
        timer.start();
        const Result<void> filled = m_database->transaction([&]() -> Result<void> {
            for (int i = 0; i < m_books; ++i) {
                QStringList fingerprints;
                for (int t = 0; t < TracksPerBook; ++t)
                    fingerprints.append(u"b%1-t%2"_s.arg(i).arg(t));
                BookRecord record = makeRecord(u"Book %1 of the Great Library"_s.arg(i),
                                               fingerprints, u"Author %1"_s.arg(i % Authors));
                record.book.contributors.append(
                    {PersonId(), u"Narrator %1"_s.arg(i % 97), ContributorRole::Narrator});
                record.book.series = {{SeriesId(), u"Series %1"_s.arg(i % SeriesCount),
                                       QString::number(i / SeriesCount + 1)}};
                record.book.tags = {{TagId(), TagKind::Genre, u"Genre %1"_s.arg(i % 20)}};
                record.book.addedAt = utc(2025, 1, 1).addSecs(i * 60LL);
                const Result<BookRecord> saved = books.save(record);
                if (!saved)
                    return saved.error();
                if (i % 3 == 0) {
                    Progress p;
                    p.bookId = saved.value().book.id;
                    p.positionMs = i * 1000LL;
                    p.status = i % 9 == 0 ? ReadingStatus::Finished : ReadingStatus::InProgress;
                    p.lastPlayedAt = utc(2026, 1, 1).addSecs(i);
                    if (const Result<void> stored = progress.save(p); !stored)
                        return stored;
                }
                if (i == 0) {
                    m_series = saved.value().book.series.first().seriesId;
                    m_person = saved.value().book.contributors.first().personId;
                }
            }
            return ok();
        });
        VERIFY_OK(filled);
        qInfo("inserted %d books in %lld ms", m_books, static_cast<long long>(timer.elapsed()));
    }

    void cleanupTestCase() { m_database.reset(); }

    void libraryQueriesStayFast()
    {
        BookRepository books(*m_database);
        LibraryQuery page;
        page.limit = PageSize;
        page.offset = m_books / 2;
        measure("title page", [&] { return books.list(page).value().size() == PageSize; });

        LibraryQuery search;
        search.text = u"author 17 great"_s;
        search.limit = PageSize;
        measure("text search", [&] { return books.list(search).ok(); });

        LibraryQuery byAuthor;
        byAuthor.sort = LibrarySort::Author;
        byAuthor.limit = PageSize;
        measure("author page", [&] { return books.list(byAuthor).ok(); });

        LibraryQuery byProgress;
        byProgress.sort = LibrarySort::Progress;
        byProgress.descending = true;
        byProgress.limit = PageSize;
        measure("progress page", [&] { return books.list(byProgress).ok(); });

        measure("count all", [&] { return books.count({}).value() == m_books; });
        measure("continue listening", [&] { return books.continueListening(20).ok(); });
        measure("recently added", [&] { return books.recentlyAdded(20).value().size() == 20; });
        measure("series", [&] { return !books.booksInSeries(m_series).value().isEmpty(); });
        measure("person", [&] { return !books.booksByPerson(m_person).value().isEmpty(); });
        measure("missing", [&] { return books.listMissing().value().isEmpty(); });
        measure("fingerprint", [&] {
            return books.findByFingerprint(u"fp-Book %1 of the Great Library"_s.arg(m_books - 1))
                .value()
                .has_value();
        });
        measure("track overlap", [&] {
            return books.candidatesByTrackFingerprints({u"b7-t0"_s, u"b7-t1"_s}).value().size()
                == 1;
        });
    }
};

QTEST_GUILESS_MAIN(TestScale)
#include "tst_scale.moc"
