// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/core/Book.h>

#include <QTest>

#include <cmath>

using namespace dogear;

class TestBook : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void strongIds()
    {
        const BookId none;
        const BookId seven(7);
        QVERIFY(!none.isValid());
        QVERIFY(seven.isValid());
        QCOMPARE(seven.value(), 7);
        QVERIFY(seven == BookId(7));
        QVERIFY(seven != BookId(8));
        QVERIFY(BookId(1) < BookId(2));
        QCOMPARE(qHash(seven), qHash(BookId(7)));
    }

    void sequenceSortKey_data()
    {
        QTest::addColumn<QString>("sequence");
        QTest::addColumn<double>("expected");

        QTest::newRow("integer") << QStringLiteral("3") << 3.0;
        QTest::newRow("fraction") << QStringLiteral("2.5") << 2.5;
        QTest::newRow("comma fraction") << QStringLiteral("2,5") << 2.5;
        QTest::newRow("range uses first") << QStringLiteral("1-3") << 1.0;
        QTest::newRow("padded") << QStringLiteral(" 07 ") << 7.0;
        QTest::newRow("trailing text") << QStringLiteral("4 (omnibus)") << 4.0;
    }

    void sequenceSortKey()
    {
        QFETCH(QString, sequence);
        QFETCH(double, expected);
        const SeriesMembership membership{SeriesId(), QStringLiteral("Series"), sequence};
        QCOMPARE(membership.sequenceSortKey(), expected);
    }

    void sequenceSortKeyIsNanForText()
    {
        QVERIFY(std::isnan(SeriesMembership{{}, {}, QStringLiteral("Prequel")}.sequenceSortKey()));
        QVERIFY(std::isnan(SeriesMembership{}.sequenceSortKey()));
    }

    void namesByRole()
    {
        Book book;
        book.contributors = {
            {PersonId(1), QStringLiteral("Jane Austen"), ContributorRole::Author},
            {PersonId(2), QStringLiteral("Karen Savage"), ContributorRole::Narrator},
            {PersonId(3), QStringLiteral("A. Translator"), ContributorRole::Translator},
        };
        QCOMPARE(book.authorNames(), QStringList{QStringLiteral("Jane Austen")});
        QCOMPARE(book.narratorNames(), QStringList{QStringLiteral("Karen Savage")});
    }

    void mediaLocatorBasics()
    {
        const MediaLocator file =
            MediaLocator::fromLocalFile(QStringLiteral("/books/emma/01 - One.MP3"));
        QVERIFY(file.isValid());
        QVERIFY(!file.isArchiveEntry());
        QVERIFY(!file.isRemote());
        QCOMPARE(file.fileName(), QStringLiteral("01 - One.MP3"));
        QCOMPARE(file.suffix(), QStringLiteral("mp3"));

        const MediaLocator entry = MediaLocator::archiveEntry(
            QUrl::fromLocalFile(QStringLiteral("/books/emma.zip")), QStringLiteral("emma/02.ogg"));
        QVERIFY(entry.isArchiveEntry());
        QCOMPARE(entry.fileName(), QStringLiteral("02.ogg"));
        QCOMPARE(entry.suffix(), QStringLiteral("ogg"));

        const MediaLocator stream =
            MediaLocator::fromUrl(QUrl(QStringLiteral("https://example.org/a/emma_01.mp3")));
        QVERIFY(stream.isRemote());
        QCOMPARE(stream.suffix(), QStringLiteral("mp3"));

        QVERIFY(!MediaLocator{}.isValid());
        QCOMPARE(MediaLocator::fromLocalFile(QStringLiteral("/books/README")).suffix(), QString());
    }

    void locatorForFolderBook()
    {
        Book book;
        book.sourceKind = BookSourceKind::Folder;
        book.rootUrl = QUrl::fromLocalFile(QStringLiteral("/books/Emma"));

        Track track;
        track.relativePath = QStringLiteral("CD 1/01 - Chapter #1.mp3");

        const MediaLocator locator = locatorFor(book, track);
        QVERIFY(!locator.isArchiveEntry());
        QCOMPARE(locator.container.toLocalFile(),
                 QStringLiteral("/books/Emma/CD 1/01 - Chapter #1.mp3"));

        // An explicit track URL (e.g. an Android content URI) wins.
        track.url = QUrl(QStringLiteral("content://provider/tree/1/document/2"));
        QCOMPARE(locatorFor(book, track).container, track.url);
    }

    void locatorForArchiveBook()
    {
        Book book;
        book.sourceKind = BookSourceKind::Archive;
        book.rootUrl = QUrl::fromLocalFile(QStringLiteral("/books/emma.zip"));

        Track track;
        track.relativePath = QStringLiteral("emma/01.mp3");

        const MediaLocator locator = locatorFor(book, track);
        QVERIFY(locator.isArchiveEntry());
        QCOMPARE(locator.container, book.rootUrl);
        QCOMPARE(locator.entryPath, QStringLiteral("emma/01.mp3"));
    }

    void locatorForSingleFileAndStream()
    {
        Book single;
        single.sourceKind = BookSourceKind::SingleFile;
        single.rootUrl = QUrl::fromLocalFile(QStringLiteral("/books/emma.m4b"));
        QCOMPARE(locatorFor(single, Track{}).container, single.rootUrl);

        Book stream;
        stream.sourceKind = BookSourceKind::Stream;
        stream.rootUrl = QUrl(QStringLiteral("https://librivox.org/emma"));
        Track section;
        section.url = QUrl(QStringLiteral("https://archive.org/download/emma/emma_01.mp3"));
        const MediaLocator locator = locatorFor(stream, section);
        QVERIFY(locator.isRemote());
        QCOMPARE(locator.container, section.url);
    }
};

QTEST_APPLESS_MAIN(TestBook)
#include "tst_book.moc"
