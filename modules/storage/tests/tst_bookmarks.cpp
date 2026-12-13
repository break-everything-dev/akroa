// SPDX-License-Identifier: GPL-3.0-or-later
#include "TestSupport.h"

#include <dogear/storage/BookmarkRepository.h>

using namespace dogear;
using namespace dogear::storage;
using namespace dogear::storage::test;
using namespace Qt::StringLiterals;

namespace {

Bookmark bookmarkAt(BookId book, qint64 positionMs, const QString &note = {})
{
    Bookmark bookmark;
    bookmark.bookId = book;
    bookmark.positionMs = positionMs;
    bookmark.note = note;
    bookmark.createdAt = utc(2026, 4, 1, 8, 30);
    return bookmark;
}

} // namespace

class TestBookmarks : public QObject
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
    }

    void cleanup() { m_database.reset(); }

    void addedBookmarkLoadsBackWithItsNewId()
    {
        BookmarkRepository repository(*m_database);
        Bookmark bookmark = bookmarkAt(m_book, 90'000, u"the proposal"_s);
        bookmark.kind = BookmarkKind::SleepTimer;
        const auto added = repository.add(bookmark);
        VERIFY_OK(added);
        QVERIFY(added.value().id.isValid());
        bookmark.id = added.value().id;
        QCOMPARE(added.value(), bookmark);
        QCOMPARE(repository.find(bookmark.id).value(), bookmark);
    }

    void listsABooksBookmarksInTimelineOrder()
    {
        BookmarkRepository repository(*m_database);
        const BookId other = insertBareBook(*m_database, u"Other"_s);
        VERIFY_OK(repository.add(bookmarkAt(m_book, 50'000)));
        VERIFY_OK(repository.add(bookmarkAt(m_book, 10'000)));
        VERIFY_OK(repository.add(bookmarkAt(other, 20'000)));
        VERIFY_OK(repository.add(bookmarkAt(m_book, 30'000)));

        const auto listed = repository.listForBook(m_book);
        VERIFY_OK(listed);
        QList<qint64> positions;
        for (const Bookmark &bookmark : listed.value())
            positions.append(bookmark.positionMs);
        QCOMPARE(positions, (QList<qint64>{10'000, 30'000, 50'000}));
    }

    void updateChangesPositionNoteAndKind()
    {
        BookmarkRepository repository(*m_database);
        Bookmark bookmark = repository.add(bookmarkAt(m_book, 1000)).value();
        bookmark.positionMs = 2000;
        bookmark.note = u"moved"_s;
        bookmark.kind = BookmarkKind::SleepTimer;
        VERIFY_OK(repository.update(bookmark));
        QCOMPARE(repository.find(bookmark.id).value(), bookmark);
    }

    void removeDeletesOnlyThatBookmark()
    {
        BookmarkRepository repository(*m_database);
        const Bookmark kept = repository.add(bookmarkAt(m_book, 1000)).value();
        const Bookmark removed = repository.add(bookmarkAt(m_book, 2000)).value();
        VERIFY_OK(repository.remove(removed.id));
        QCOMPARE(repository.listForBook(m_book).value(), QList<Bookmark>{kept});
    }

    void missingBookmarksAndBooksAreReportedAsNotFound()
    {
        BookmarkRepository repository(*m_database);
        QCOMPARE(repository.find(BookmarkId(77)).error().code, ErrorCode::NotFound);
        QCOMPARE(repository.remove(BookmarkId(77)).error().code, ErrorCode::NotFound);
        Bookmark ghost = bookmarkAt(m_book, 1);
        ghost.id = BookmarkId(77);
        QCOMPARE(repository.update(ghost).error().code, ErrorCode::NotFound);
        QCOMPARE(repository.add(bookmarkAt(BookId(4242), 1)).error().code, ErrorCode::NotFound);
        QCOMPARE(repository.add(bookmarkAt(m_book, -5)).error().code, ErrorCode::InvalidArgument);
    }

    void listenersHaveSeparateBookmarks()
    {
        BookmarkRepository first(*m_database);
        BookmarkRepository second(*m_database, 2);
        const Bookmark mine = first.add(bookmarkAt(m_book, 1000)).value();
        QVERIFY(second.listForBook(m_book).value().isEmpty());
        QCOMPARE(second.find(mine.id).error().code, ErrorCode::NotFound);
        QCOMPARE(second.remove(mine.id).error().code, ErrorCode::NotFound);
        QCOMPARE(first.listForBook(m_book).value().size(), 1);
    }
};

QTEST_GUILESS_MAIN(TestBookmarks)
#include "tst_bookmarks.moc"
