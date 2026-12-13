// SPDX-License-Identifier: GPL-3.0-or-later
#include "TestFixtures.h"

#include <dogear/metadata/BookGrouping.h>
#include <dogear/metadata/TrackOrdering.h>

#include <QDirIterator>
#include <QtTest>

using namespace dogear;
using namespace dogear::metadata;
using namespace dogear::metadata::testing;
using namespace Qt::StringLiterals;

namespace {

QList<TrackInput> inputs(const QStringList &paths, const QList<int> &tracks = {},
                         const QList<int> &discs = {})
{
    QList<TrackInput> out;
    for (qsizetype i = 0; i < paths.size(); ++i)
        out.append(TrackInput{paths.at(i), discs.value(i), tracks.value(i)});
    return out;
}

QStringList ordered(const QList<TrackInput> &tracks, const TrackOrder &order)
{
    QStringList out;
    for (const int i : order.order)
        out.append(tracks.at(i).relativePath);
    return out;
}

ListingEntry file(const QString &path, const QString &album = {}, qint64 durationMs = -1)
{
    ListingEntry e;
    e.relativePath = path;
    e.isAudio = BookGrouping::isAudioFileName(path);
    e.album = album;
    e.durationMs = durationMs;
    return e;
}

QList<ListingEntry> files(const QStringList &paths)
{
    QList<ListingEntry> out;
    for (const QString &p : paths)
        out.append(file(p));
    return out;
}

QStringList roots(const QList<BookCandidate> &books)
{
    QStringList out;
    for (const BookCandidate &b : books)
        out.append(b.rootPath);
    return out;
}

} // namespace

class OrderingTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    // --- track ordering -------------------------------------------------------

    void partTenDoesNotSortBeforePartTwo()
    {
        const auto tracks = inputs({u"Part 10.mp3"_s, u"Part 2.mp3"_s, u"Part 1.mp3"_s});
        const TrackOrder order = TrackOrdering::order(tracks);
        QCOMPARE(ordered(tracks, order),
                 (QStringList{u"Part 1.mp3"_s, u"Part 2.mp3"_s, u"Part 10.mp3"_s}));
        QCOMPARE(order.basis, OrderBasis::FileNameNumbers);
        QVERIFY(!order.needsReview);
    }

    void handlesMixedPadding()
    {
        const auto tracks = inputs({u"10.mp3"_s, u"1.mp3"_s, u"02.mp3"_s});
        QCOMPARE(ordered(tracks, TrackOrdering::order(tracks)),
                 (QStringList{u"1.mp3"_s, u"02.mp3"_s, u"10.mp3"_s}));
    }

    void consistentTrackTagsWin()
    {
        const auto tracks = inputs({u"a.mp3"_s, u"b.mp3"_s, u"c.mp3"_s}, {3, 1, 2});
        const TrackOrder order = TrackOrdering::order(tracks);
        QCOMPARE(ordered(tracks, order), (QStringList{u"b.mp3"_s, u"c.mp3"_s, u"a.mp3"_s}));
        QCOMPARE(order.basis, OrderBasis::Tags);
    }

    void discFoldersOrderNumerically()
    {
        const auto tracks = inputs(
            {u"Disc 10/01.mp3"_s, u"Disc 2/01.mp3"_s, u"Disc 1/02.mp3"_s, u"Disc 1/01.mp3"_s},
            {1, 1, 2, 1});
        const TrackOrder order = TrackOrdering::order(tracks);
        QCOMPARE(ordered(tracks, order),
                 (QStringList{u"Disc 1/01.mp3"_s, u"Disc 1/02.mp3"_s, u"Disc 2/01.mp3"_s,
                              u"Disc 10/01.mp3"_s}));
        QCOMPARE(order.basis, OrderBasis::Tags);
    }

    void duplicateTagsFallBackToFileNames()
    {
        const auto tracks =
            inputs({u"Book - 03.mp3"_s, u"Book - 01.mp3"_s, u"Book - 02.mp3"_s}, {1, 1, 1});
        const TrackOrder order = TrackOrdering::order(tracks);
        QCOMPARE(ordered(tracks, order),
                 (QStringList{u"Book - 01.mp3"_s, u"Book - 02.mp3"_s, u"Book - 03.mp3"_s}));
        QCOMPARE(order.basis, OrderBasis::FileNameNumbers);
    }

    void ignoresAConstantNumberColumn()
    {
        const auto tracks = inputs({u"Title 1999 - 12.mp3"_s, u"Title 1999 - 2.mp3"_s});
        QCOMPARE(ordered(tracks, TrackOrdering::order(tracks)),
                 (QStringList{u"Title 1999 - 2.mp3"_s, u"Title 1999 - 12.mp3"_s}));
    }

    void ordersDiscTrackPairs()
    {
        const auto tracks = inputs({u"2-01 x.mp3"_s, u"1-02 x.mp3"_s, u"1-01 x.mp3"_s});
        QCOMPARE(ordered(tracks, TrackOrdering::order(tracks)),
                 (QStringList{u"1-01 x.mp3"_s, u"1-02 x.mp3"_s, u"2-01 x.mp3"_s}));
    }

    void playlistCoveringEveryFileWins()
    {
        const auto tracks = inputs({u"a.mp3"_s, u"b.mp3"_s}, {1, 2});
        const TrackOrder order = TrackOrdering::order(tracks, {u"http://x/b.mp3"_s, u"a.mp3"_s});
        QCOMPARE(ordered(tracks, order), (QStringList{u"b.mp3"_s, u"a.mp3"_s}));
        QCOMPARE(order.basis, OrderBasis::Playlist);
        // An incomplete playlist is ignored.
        QCOMPARE(TrackOrdering::order(tracks, {u"b.mp3"_s}).basis, OrderBasis::Tags);
    }

    void unnumberedFilesNeedReview()
    {
        const auto tracks = inputs({u"Prologue.mp3"_s, u"Credits.mp3"_s});
        const TrackOrder order = TrackOrdering::order(tracks);
        QCOMPARE(order.basis, OrderBasis::NaturalSort);
        QVERIFY(order.needsReview);
        QCOMPARE(ordered(tracks, order), (QStringList{u"Credits.mp3"_s, u"Prologue.mp3"_s}));
    }

    void findsDiscNumbersInPaths()
    {
        QCOMPARE(TrackOrdering::discFromPath(u"CD 2/01.mp3"_s), 2);
        QCOMPARE(TrackOrdering::discFromPath(u"Title CD3 - 01.mp3"_s), 3);
        QCOMPARE(TrackOrdering::discFromPath(u"Disc_04 - x.mp3"_s), 4);
        QCOMPARE(TrackOrdering::discFromPath(u"Abcd1.mp3"_s), 0);
    }

    // --- book grouping ---------------------------------------------------------

    void folderBookFixtureIsOneBook()
    {
        const QString root = fixture(u"media/folder-book"_s);
        QList<ListingEntry> entries;
        QDirIterator it(root, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            entries.append(file(QDir(root).relativeFilePath(it.filePath())));
        }
        const QList<BookCandidate> books = BookGrouping::group(entries);
        QCOMPARE(books.size(), qsizetype(1));
        const BookCandidate &b = books.first();
        QCOMPARE(b.rootPath, u"Jane Austen - Pride and Prejudice"_s);
        QCOMPARE(b.audioFiles.size(), qsizetype(3));
        QVERIFY(b.audioFiles.first().endsWith(u"01 - Chapter 1.mp3"_s));
        QVERIFY(b.otherFiles.contains(u"Jane Austen - Pride and Prejudice/cover.jpg"_s));
        QVERIFY(b.otherFiles.contains(u"Jane Austen - Pride and Prejudice/desc.txt"_s));
        QCOMPARE(b.rule, u"G1"_s);
        QVERIFY(!b.needsReview);
    }

    void audioInTheScannedRootIsSingleFileBooks()
    {
        const auto books = BookGrouping::group(files({u"a.m4b"_s, u"b.mp3"_s, u"b.jpg"_s}));
        QCOMPARE(roots(books), (QStringList{u"a.m4b"_s, u"b.mp3"_s}));
        QVERIFY(books.at(0).isSingleFile);
        QCOMPARE(books.at(1).otherFiles, QStringList{u"b.jpg"_s});
        QCOMPARE(books.at(1).rule, u"G6"_s);
    }

    void discSubfoldersMergeInDiscOrder()
    {
        const auto books = BookGrouping::group(files({u"Book/CD10/01.mp3"_s, u"Book/CD2/01.mp3"_s,
                                                      u"Book/CD1/01.mp3"_s, u"Book/cover.jpg"_s}));
        QCOMPARE(books.size(), qsizetype(1));
        QCOMPARE(books.first().rootPath, u"Book"_s);
        QCOMPARE(books.first().audioFiles,
                 (QStringList{u"Book/CD1/01.mp3"_s, u"Book/CD2/01.mp3"_s, u"Book/CD10/01.mp3"_s}));
        QCOMPARE(books.first().rule, u"G4"_s);
        QVERIFY(books.first().otherFiles.contains(u"Book/cover.jpg"_s));
    }

    void folderOfDifferentM4bIsSeveralBooks()
    {
        const auto books = BookGrouping::group(
            files({u"Stoker/Dracula.m4b"_s, u"Stoker/The Lair of the White Worm.m4b"_s}));
        QCOMPARE(
            roots(books),
            (QStringList{u"Stoker/Dracula.m4b"_s, u"Stoker/The Lair of the White Worm.m4b"_s}));
        QCOMPARE(books.first().rule, u"G3"_s);
        QVERIFY(books.first().isSingleFile);
    }

    void folderOfM4bPartsIsOneBook()
    {
        const auto books = BookGrouping::group(
            files({u"Book/Title - Part 01.m4b"_s, u"Book/Title - Part 02.m4b"_s}));
        QCOMPARE(roots(books), QStringList{u"Book"_s});
        QCOMPARE(books.first().audioFiles.size(), qsizetype(2));
    }

    void differentAlbumsSplitAFolder()
    {
        const auto books = BookGrouping::group({file(u"Mixed/a.mp3"_s, u"Emma"_s),
                                                file(u"Mixed/b.mp3"_s, u"Emma (Disc 2)"_s),
                                                file(u"Mixed/c.mp3"_s, u"Persuasion"_s)});
        QCOMPARE(books.size(), qsizetype(2));
        QCOMPARE(books.first().audioFiles, (QStringList{u"Mixed/a.mp3"_s, u"Mixed/b.mp3"_s}));
        QCOMPARE(books.last().audioFiles, QStringList{u"Mixed/c.mp3"_s});
        QVERIFY(books.first().needsReview);
        QCOMPARE(books.first().rule, u"G2"_s);
    }

    void agreeingAlbumTagsRaiseConfidence()
    {
        const auto books =
            BookGrouping::group({file(u"B/1.mp3"_s, u"Emma"_s), file(u"B/2.mp3"_s, u"Emma"_s)});
        QCOMPARE(books.size(), qsizetype(1));
        QCOMPARE(books.first().confidence, 0.95);
    }

    void looseFilesBesideBookFoldersAreFlagged()
    {
        const auto books = BookGrouping::group(
            files({u"Author/loose.mp3"_s, u"Author/Book/01.mp3"_s, u"Author/Book/02.mp3"_s}));
        QCOMPARE(roots(books), (QStringList{u"Author"_s, u"Author/Book"_s}));
        QVERIFY(books.first().needsReview);
        QCOMPARE(books.first().rule, u"G5"_s);
        QVERIFY(!books.last().needsReview);
    }

    void partFoldersNeedCorroboration()
    {
        const QStringList paths{u"Saga/Part 1/01.mp3"_s, u"Saga/Part 2/01.mp3"_s};
        QCOMPARE(BookGrouping::group(files(paths)).size(), qsizetype(2));
        const auto merged =
            BookGrouping::group({file(paths.at(0), u"Saga"_s), file(paths.at(1), u"Saga"_s)});
        QCOMPARE(roots(merged), QStringList{u"Saga"_s});
    }

    void archiveListingsGroupLikeFolders()
    {
        GroupingOptions archive;
        archive.isArchive = true;
        const auto two =
            BookGrouping::group(files({u"./Jane Austen - Pride and Prejudice/01 - Chapter 1.mp3"_s,
                                       u"./Jane Austen - Pride and Prejudice/02 - Chapter 2.mp3"_s,
                                       u"./H. G. Wells - The Time Machine/The Time Machine.m4b"_s}),
                                archive);
        QCOMPARE(roots(two),
                 (QStringList{u"H. G. Wells - The Time Machine"_s,
                              u"Jane Austen - Pride and Prejudice"_s}));
        const auto flat = BookGrouping::group(files({u"prideandprejudice_02_austen_64kb.mp3"_s,
                                                     u"prideandprejudice_01_austen_64kb.mp3"_s}),
                                              archive);
        QCOMPARE(flat.size(), qsizetype(1));
        QCOMPARE(flat.first().rootPath, QString());
        QCOMPARE(flat.first().rule, u"G7"_s);
        QCOMPARE(flat.first().audioFiles.first(), u"prideandprejudice_01_austen_64kb.mp3"_s);
    }

    void ignoresJunkAndShortFiles()
    {
        QList<ListingEntry> entries = files({u"Book/01.mp3"_s, u"__MACOSX/Book/._01.mp3"_s,
                                             u"Book/.hidden.mp3"_s, u"Book/02.mp3.part"_s});
        entries.append(file(u"Book/jingle.mp3"_s, {}, 1200));
        const auto books = BookGrouping::group(entries);
        QCOMPARE(books.size(), qsizetype(1));
        QCOMPARE(books.first().audioFiles, QStringList{u"Book/01.mp3"_s});
        QVERIFY(BookGrouping::isIgnored(u"a/Thumbs.db"_s));
    }

    void userOpenedFolderIsOneBook()
    {
        GroupingOptions options;
        options.rootIsBook = true;
        const auto books =
            BookGrouping::group(files({u"x/Dracula.m4b"_s, u"y/Emma.m4b"_s}), options);
        QCOMPARE(books.size(), qsizetype(1));
        QCOMPARE(books.first().audioFiles.size(), qsizetype(2));
        QVERIFY(books.first().needsReview);
    }
};

QTEST_GUILESS_MAIN(OrderingTest)
#include "tst_ordering.moc"
