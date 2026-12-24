// SPDX-License-Identifier: MIT
#include "LibraryTestSupport.h"

#include <akroa/containers/LocalFileAccess.h>
#include <akroa/core/ports/Clock.h>
#include <akroa/library/CoverStore.h>
#include <akroa/library/LibraryScanner.h>
#include <akroa/storage/BookQuery.h>
#include <akroa/storage/BookRepository.h>
#include <akroa/storage/BookmarkRepository.h>
#include <akroa/storage/Database.h>
#include <akroa/storage/LibraryRootRepository.h>
#include <akroa/storage/ProgressRepository.h>
#include <akroa/storage/ProvenanceRepository.h>

#include <QImage>
#include <QTemporaryDir>
#include <QTimeZone>
#include <QtTest>

using namespace akroa;
using namespace akroa::library;
using namespace Qt::StringLiterals;

namespace {

const QString PrideFolder = u"Jane Austen - Pride and Prejudice"_s;
constexpr int BooksInLibrary = 9; // folder, m4b, stored, deflated, 7z, tar.gz, 2 × two-books, flat

class FixedClock final : public Clock
{
public:
    [[nodiscard]] QDateTime nowUtc() const override
    {
        return QDateTime::fromMSecsSinceEpoch(1'767'268'800'000, QTimeZone::utc());
    }
};

/// A temporary library made of fixture copies, a temporary database and a scanner.
struct Env {
    QTemporaryDir tmp;
    QString lib1;
    QString lib2;
    std::unique_ptr<storage::Database> db;
    containers::LocalFileAccess files;
    FixedClock clock;
    LibraryConfig config;
    std::unique_ptr<CoverStore> covers;
    std::unique_ptr<LibraryScanner> scanner;
    LibraryRoot root1;
    LibraryRoot root2;

    [[nodiscard]] QString path(const QString &relative) const { return lib1 + u"/"_s + relative; }
    [[nodiscard]] storage::BookRepository books() const { return storage::BookRepository(*db); }

    [[nodiscard]] QList<Book> allBooks() const
    {
        QList<Book> result;
        for (const auto &entry : books().list(storage::LibraryQuery{}).valueOr({}))
            result.append(entry.book);
        return result;
    }

    [[nodiscard]] Book bookWhere(const std::function<bool(const Book &)> &predicate) const
    {
        for (const Book &book : allBooks()) {
            if (predicate(book))
                return book;
        }
        return Book{};
    }

    [[nodiscard]] Book bookAt(const QString &fileName) const
    {
        return bookWhere([&](const Book &b) { return b.rootUrl.fileName() == fileName; });
    }

    [[nodiscard]] Book folderBook() const
    {
        return bookWhere([](const Book &b) {
            return b.sourceKind == BookSourceKind::Folder && b.title == u"Pride and Prejudice"_s;
        });
    }

    /// Scans and proves that nothing in either library changed (OB-14).
    [[nodiscard]] bool scan(ScanSummary &summary, const ScanRequest &request = {})
    {
        const test::TreeSnapshot before1 = test::snapshot(lib1);
        const test::TreeSnapshot before2 = test::snapshot(lib2);
        summary = scanner->scanBlocking(request);
        return test::sameTree(before1, test::snapshot(lib1))
            && test::sameTree(before2, test::snapshot(lib2));
    }
};

std::unique_ptr<Env> makeEnv()
{
    auto env = std::make_unique<Env>();
    if (!env->tmp.isValid())
        return nullptr;
    env->lib1 = env->tmp.filePath(u"lib1"_s);
    env->lib2 = env->tmp.filePath(u"lib2"_s);
    const QString media = test::mediaFixtures();
    bool copied = test::copyTree(media + u"/folder-book/"_s + PrideFolder,
                                 env->path(u"Audiobooks/"_s + PrideFolder))
        && test::copyFile(media + u"/single/The Time Machine.m4b"_s,
                          env->path(u"single/The Time Machine.m4b"_s))
        && QDir().mkpath(env->lib2);
    for (const QString &name :
         {u"pride-stored.zip"_s, u"pride-deflated.zip"_s, u"pride.7z"_s, u"pride.tar.gz"_s,
          u"two-books.zip"_s, u"flat-stored.zip"_s, u"corrupt.zip"_s})
        copied = copied
            && test::copyFile(media + u"/archives/"_s + name, env->path(u"archives/"_s + name));
    if (!copied)
        return nullptr;

    auto db = storage::Database::openTemporary();
    if (!db)
        return nullptr;
    env->db = std::move(db).value();
    env->config.coverDirectory = env->tmp.filePath(u"covers"_s);
    env->covers = std::make_unique<CoverStore>(env->files, *env->db, env->config);
    env->scanner = std::make_unique<LibraryScanner>(env->files, *env->db, *env->covers, env->config,
                                                    &env->clock);
    storage::LibraryRootRepository roots(*env->db);
    auto r1 = roots.add(LibraryRoot{{}, QUrl::fromLocalFile(env->lib1), u"One"_s, false, true, {}});
    auto r2 = roots.add(LibraryRoot{{}, QUrl::fromLocalFile(env->lib2), u"Two"_s, false, true, {}});
    if (!r1 || !r2)
        return nullptr;
    env->root1 = r1.value();
    env->root2 = r2.value();
    return env;
}

} // namespace

class TestScanner : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void firstScanFindsEveryBookAndReportsTheCorruptZip();
    void rescanWithoutChangesReadsNothing();
    void movedFolderAndMovedArchiveKeepIdProgressAndBookmarks();
    void deletedBookIsMissingThenRevivedByAnIdenticalCopy();
    void unreachableRootIsOfflineNotMissing();
    void userLockedTitleAndUserCoverSurviveAForcedRescan();
    void asyncScanReportsThroughSignals();
    void scanningNeverChangesTheLibrary();
    void excludedFoldersAndArchivesAreLeftAlone();
};

void TestScanner::firstScanFindsEveryBookAndReportsTheCorruptZip()
{
    auto env = makeEnv();
    QVERIFY(env);
    ScanSummary s;
    QVERIFY(env->scan(s));
    QCOMPARE(s.newBooks, BooksInLibrary);
    QCOMPARE(s.duplicates, 7); // six more Pride and Prejudice copies, one more Time Machine
    QCOMPARE(s.failed, 1);
    QVERIFY(s.failures.first().url.toLocalFile().endsWith(u"corrupt.zip"_s));
    QCOMPARE(s.missing, 0);

    const QList<Book> books = env->allBooks();
    QCOMPARE(books.size(), BooksInLibrary);
    QMap<BookSourceKind, int> kinds;
    QSet<QString> prideFingerprints;
    for (const Book &book : books) {
        ++kinds[book.sourceKind];
        if (book.title == u"Pride and Prejudice"_s)
            prideFingerprints.insert(book.fingerprint);
        const auto tracks = env->books().tracks(book.id).valueOr({});
        QVERIFY(!tracks.isEmpty());
        for (const Track &t : tracks)
            QVERIFY(t.durationMs > 0);
        QVERIFY2(!book.cover.isNull() || book.rootUrl.fileName() == u"flat-stored.zip"_s,
                 qPrintable(book.rootUrl.toString()));
    }
    // A folder holding one audio file is a folder book (BookGrouping), so
    // "single/The Time Machine.m4b" is the book "single/".
    QCOMPARE(kinds.value(BookSourceKind::Folder), 2);
    QCOMPARE(kinds.value(BookSourceKind::Archive), 7);
    QCOMPARE(prideFingerprints.size(), 1); // loose, stored, deflated, 7z, tar.gz: one identity

    int inTwoBooks = 0;
    for (const Book &book : books)
        inTwoBooks += book.rootUrl.fileName() == u"two-books.zip"_s ? 1 : 0;
    QCOMPARE(inTwoBooks, 2);
    QCOMPARE(env->books().tracks(env->bookAt(u"flat-stored.zip"_s).id)->size(), qsizetype(3));

    const Book folder = env->folderBook();
    QCOMPARE(folder.title, u"Pride and Prejudice"_s);
    QCOMPARE(folder.authorNames(), QStringList{u"Jane Austen"_s});
    QCOMPARE(folder.narratorNames(), QStringList{u"Karen Sinely"_s});
    QVERIFY(qAbs(folder.durationMs - 9000) < 500);
    QCOMPARE(env->books().chapters(folder.id)->size(), qsizetype(3));
    QCOMPARE(folder.cover.source, CoverSource::Sidecar);
    QVERIFY(QFile::exists(env->covers->imagePath(folder.cover)));
    QVERIFY(QFile::exists(env->covers->thumbnailPath(folder.cover)));

    const Book m4b = env->bookAt(u"single"_s);
    QCOMPARE(env->books().tracks(m4b.id)->first().relativePath, u"The Time Machine.m4b"_s);
    QCOMPARE(m4b.title, u"The Time Machine"_s);
    QCOMPARE(m4b.authorNames(), QStringList{u"H. G. Wells"_s});
    QCOMPARE(m4b.narratorNames(), QStringList{u"Mark Noname"_s});
    QVERIFY(qAbs(m4b.durationMs - 6000) < 500);
    QCOMPARE(m4b.fingerprint,
             env->bookWhere([](const Book &b) {
                    return b.sourceKind == BookSourceKind::Archive
                        && b.title == u"The Time Machine"_s;
                })
                 .fingerprint);
    const QList<Chapter> chapters = env->books().chapters(m4b.id).valueOr({});
    QCOMPARE(chapters.size(), qsizetype(3));
    QCOMPARE(chapters.at(1).title, u"The Machine"_s);
    QVERIFY(qAbs(chapters.at(1).startMs - 2000) < 100);
    QCOMPARE(m4b.cover.source, CoverSource::Embedded);
    QVERIFY(QFile::exists(env->covers->imagePath(m4b.cover)));
}

void TestScanner::rescanWithoutChangesReadsNothing()
{
    auto env = makeEnv();
    QVERIFY(env);
    ScanSummary s;
    QVERIFY(env->scan(s));
    QVERIFY(s.tagReads > 0);
    QVERIFY(env->scan(s));
    QCOMPARE(s.unchanged, BooksInLibrary);
    QCOMPARE(s.changedBooks(), 0);
    QCOMPARE(s.tagReads, 0);
    QCOMPARE(s.fingerprintedFiles, 0);
    QCOMPARE(s.missing, 0);
    QCOMPARE(s.failed, 1); // the corrupt zip, again, still not fatal
}

void TestScanner::movedFolderAndMovedArchiveKeepIdProgressAndBookmarks()
{
    auto env = makeEnv();
    QVERIFY(env);
    ScanSummary s;
    QVERIFY(env->scan(s));
    const Book folder = env->folderBook();
    QVERIFY(folder.id.isValid());
    const QList<Track> tracks = env->books().tracks(folder.id).valueOr({});
    QCOMPARE(tracks.size(), qsizetype(3));

    storage::ProgressRepository progress(*env->db);
    Progress p;
    p.bookId = folder.id;
    p.positionMs = 4500;
    p.trackIndex = 1;
    p.trackPositionMs = 2500;
    p.trackFingerprint = tracks.at(1).fingerprint;
    p.status = ReadingStatus::InProgress;
    p.startedAt = env->clock.nowUtc();
    p.lastPlayedAt = env->clock.nowUtc();
    QVERIFY(progress.save(p));
    storage::BookmarkRepository bookmarks(*env->db);
    Bookmark mark;
    mark.bookId = folder.id;
    mark.positionMs = 3000;
    mark.note = u"here"_s;
    mark.createdAt = env->clock.nowUtc();
    QVERIFY(bookmarks.add(mark));

    const QString moved = env->path(u"Moved/Pride (renamed)"_s);
    QVERIFY(QDir().mkpath(env->path(u"Moved"_s)));
    QVERIFY(QDir().rename(env->path(u"Audiobooks/"_s + PrideFolder), moved));
    QVERIFY(env->scan(s));
    QCOMPARE(s.relocated, 1);
    QCOMPARE(s.newBooks, 0);
    QCOMPARE(s.missing, 0);
    const Book after = env->books().find(folder.id).value();
    QCOMPARE(after.rootUrl, QUrl::fromLocalFile(moved));
    QCOMPARE(after.availability, Availability::Present);
    QCOMPARE(after.title, folder.title);
    QCOMPARE(env->books().tracks(folder.id)->first().url.toLocalFile(),
             moved + u"/01 - Chapter 1.mp3"_s);
    QCOMPARE(progress.load(folder.id).value()->positionMs, 4500);
    QCOMPARE(bookmarks.listForBook(folder.id)->size(), qsizetype(1));
    QCOMPARE(env->allBooks().size(), BooksInLibrary);

    // An archive moved to another library root.
    const Book deflated = env->bookAt(u"pride-deflated.zip"_s);
    QVERIFY(deflated.id.isValid());
    QVERIFY(QFile::rename(env->path(u"archives/pride-deflated.zip"_s),
                          env->lib2 + u"/pride-deflated.zip"_s));
    QVERIFY(env->scan(s));
    QCOMPARE(s.relocated, 1);
    QCOMPARE(s.newBooks, 0);
    QCOMPARE(s.missing, 0);
    const Book movedArchive = env->books().find(deflated.id).value();
    QCOMPARE(movedArchive.libraryRootId, env->root2.id);
    QCOMPARE(movedArchive.rootUrl, QUrl::fromLocalFile(env->lib2 + u"/pride-deflated.zip"_s));
    QCOMPARE(progress.load(folder.id).value()->positionMs, 4500);
}

void TestScanner::deletedBookIsMissingThenRevivedByAnIdenticalCopy()
{
    auto env = makeEnv();
    QVERIFY(env);
    ScanSummary s;
    QVERIFY(env->scan(s));
    const Book folder = env->folderBook();
    storage::ProgressRepository progress(*env->db);
    Progress p;
    p.bookId = folder.id;
    p.positionMs = 1234;
    p.status = ReadingStatus::InProgress;
    p.lastPlayedAt = env->clock.nowUtc();
    QVERIFY(progress.save(p));

    QVERIFY(QDir(env->path(u"Audiobooks/"_s + PrideFolder)).removeRecursively());
    QVERIFY(env->scan(s));
    QCOMPARE(s.missing, 1);
    QCOMPARE(s.missingBooks.size(), qsizetype(1));
    QCOMPARE(s.missingBooks.first().id, folder.id);
    QCOMPARE(env->books().find(folder.id)->availability, Availability::Missing);
    QCOMPARE(env->books().listMissing()->size(), qsizetype(1));
    QCOMPARE(progress.load(folder.id).value()->positionMs, 1234);

    // A second scan does not report it again: one prompt per disappearance.
    QVERIFY(env->scan(s));
    QCOMPARE(s.missing, 0);

    const QString restored = env->path(u"Restored/Another name"_s);
    QVERIFY(test::copyTree(test::mediaFixtures() + u"/folder-book/"_s + PrideFolder, restored));
    QVERIFY(env->scan(s));
    QCOMPARE(s.revived, 1);
    QCOMPARE(s.newBooks, 0);
    const Book revived = env->books().find(folder.id).value();
    QCOMPARE(revived.availability, Availability::Present);
    QCOMPARE(revived.rootUrl, QUrl::fromLocalFile(restored));
    QCOMPARE(progress.load(folder.id).value()->positionMs, 1234);
}

void TestScanner::unreachableRootIsOfflineNotMissing()
{
    auto env = makeEnv();
    QVERIFY(env);
    ScanSummary s;
    QVERIFY(env->scan(s));
    const QString unplugged = env->lib1 + u"-unplugged"_s;
    QVERIFY(QDir().rename(env->lib1, unplugged));
    QVERIFY(env->scan(s));
    QCOMPARE(s.offlineRoots, QList<LibraryRootId>{env->root1.id});
    QCOMPARE(s.missing, 0);
    QVERIFY(s.missingBooks.isEmpty());
    storage::LibraryRootRepository roots(*env->db);
    QCOMPARE(roots.status(env->root1.id)->reachable, false);
    QVERIFY(env->books().listMissing()->isEmpty());
    for (const Book &book : env->allBooks())
        QCOMPARE(book.availability, Availability::Present);

    QVERIFY(QDir().rename(unplugged, env->lib1));
    QVERIFY(env->scan(s));
    QVERIFY(s.offlineRoots.isEmpty());
    QCOMPARE(s.unchanged, BooksInLibrary);
    QCOMPARE(s.missing, 0);
    QCOMPARE(roots.status(env->root1.id)->reachable, true);
}

void TestScanner::userLockedTitleAndUserCoverSurviveAForcedRescan()
{
    auto env = makeEnv();
    QVERIFY(env);
    ScanSummary s;
    QVERIFY(env->scan(s));
    const BookId id = env->folderBook().id;

    auto record = env->books().load(id);
    QVERIFY(record);
    record->book.title = u"My Own Title"_s;
    record->provenance = {FieldProvenance{QString(field::Title), MetadataSource::User, 1.0, true}};
    QVERIFY(env->books().save(record.value()));
    QVERIFY(storage::ProvenanceRepository(*env->db).set(
        id, FieldProvenance{QString(field::Title), MetadataSource::User, 1.0, true}, true));

    const QString image = env->tmp.filePath(u"elsewhere/mine.png"_s);
    QVERIFY(QDir().mkpath(QFileInfo(image).absolutePath()));
    QImage picture(64, 48, QImage::Format_RGB32);
    picture.fill(Qt::red);
    QVERIFY(picture.save(image));
    const auto userCover = env->covers->setUserCover(id, QUrl::fromLocalFile(image));
    QVERIFY(userCover);
    QCOMPARE(userCover->source, CoverSource::User);

    ScanRequest force;
    force.force = true;
    QVERIFY(env->scan(s, force));
    QVERIFY(s.tagReads > 0);
    QCOMPARE(s.updated, BooksInLibrary);
    Book book = env->books().find(id).value();
    QCOMPARE(book.title, u"My Own Title"_s); // the tags say "Pride and Prejudice"
    QCOMPARE(book.cover, userCover.value());

    QVERIFY(env->covers->resetToAutomatic(id));
    QVERIFY(env->scan(s));
    QCOMPARE(s.updated, 1);
    book = env->books().find(id).value();
    QCOMPARE(book.cover.source, CoverSource::Sidecar);
    QCOMPARE(book.title, u"My Own Title"_s);

    // A file the store did not create must survive garbage collection, even
    // when nothing references it (a misconfigured directory must cost nothing).
    const QString foreign =
        QFileInfo(env->covers->imagePath(book.cover)).dir().filePath(u"holiday-photo.jpg"_s);
    {
        QFile file(foreign);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("not ours");
    }

    const auto removed = env->covers->collectGarbage(QDateTime::currentDateTimeUtc().addDays(1));
    QVERIFY(removed);
    QCOMPARE(removed.value(), 2); // the user image and its thumbnail
    QVERIFY(QFile::exists(foreign));
    QVERIFY(!QFile::exists(env->covers->imagePath(userCover.value())));
    QVERIFY(QFile::exists(env->covers->imagePath(book.cover)));
}

void TestScanner::asyncScanReportsThroughSignals()
{
    auto env = makeEnv();
    QVERIFY(env);
    LibraryScanner &scanner = *env->scanner;
    ScanSummary got;
    bool done = false;
    int progressSignals = 0;
    QList<MissingBook> missing;
    connect(&scanner, &LibraryScanner::finished, this, [&](const ScanSummary &summary) {
        got = summary;
        done = true;
    });
    connect(&scanner, &LibraryScanner::progressChanged, this, [&] { ++progressSignals; });
    connect(&scanner, &LibraryScanner::missingBooksFound, this,
            [&](const QList<MissingBook> &books) { missing = books; });

    const test::TreeSnapshot before = test::snapshot(env->lib1);
    scanner.start();
    QVERIFY(scanner.isRunning());
    QTRY_VERIFY_WITH_TIMEOUT(done, 60000);
    QVERIFY(!scanner.isRunning());
    QCOMPARE(got.newBooks, BooksInLibrary);
    QVERIFY(progressSignals > 0);
    QVERIFY(missing.isEmpty());
    QVERIFY(test::sameTree(before, test::snapshot(env->lib1)));

    QVERIFY(QFile::remove(env->path(u"single/The Time Machine.m4b"_s)));
    done = false;
    scanner.start();
    QTRY_VERIFY_WITH_TIMEOUT(done, 60000);
    QCOMPARE(got.missing, 1);
    QCOMPARE(missing.size(), qsizetype(1));
    QCOMPARE(missing.first().title, u"The Time Machine"_s);
}

void TestScanner::scanningNeverChangesTheLibrary()
{
    auto env = makeEnv();
    QVERIFY(env);
    const test::TreeSnapshot original = test::snapshot(env->lib1);
    QVERIFY(!original.isEmpty());
    ScanSummary s;
    ScanRequest force;
    force.force = true;
    QVERIFY(env->scan(s));
    QVERIFY(env->scan(s));
    QVERIFY(env->scan(s, force));
    QVERIFY(env->covers->setUserCover(
        env->folderBook().id,
        QUrl::fromLocalFile(env->path(u"Audiobooks/"_s + PrideFolder + u"/cover.jpg"_s))));
    QVERIFY(test::sameTree(original, test::snapshot(env->lib1)));
    QVERIFY(!env->config.coverDirectory.startsWith(env->lib1));
}

void TestScanner::excludedFoldersAndArchivesAreLeftAlone()
{
    // Left out from the start: nothing below is read or listed.
    auto env = makeEnv();
    QVERIFY(env);
    LibraryConfig config = env->config;
    config.excludedFolderNames = {u"ARCH*"_s, u"nothing"_s};
    env->scanner->setConfig(config);
    ScanSummary s;
    QVERIFY(env->scan(s));
    QCOMPARE(env->allBooks().size(), qsizetype(2)); // the folder book and the m4b
    QCOMPARE(s.failed, 0);                          // the corrupt ZIP is in the excluded folder

    // Taken back in, then left out again: known books stay as they are.
    env->scanner->setConfig(env->config);
    QVERIFY(env->scan(s));
    QCOMPARE(env->allBooks().size(), qsizetype(BooksInLibrary));
    env->scanner->setConfig(config);
    QVERIFY(env->scan(s));
    QCOMPARE(s.missing, 0);
    QCOMPARE(env->allBooks().size(), qsizetype(BooksInLibrary));

    // The same for archives.
    config = env->config;
    config.openArchives = false;
    env->scanner->setConfig(config);
    QVERIFY(env->scan(s, ScanRequest{{}, true}));
    QCOMPARE(s.missing, 0);
    QCOMPARE(env->allBooks().size(), qsizetype(BooksInLibrary));

    auto fresh = makeEnv();
    QVERIFY(fresh);
    fresh->scanner->setConfig(config);
    QVERIFY(fresh->scan(s));
    QCOMPARE(fresh->allBooks().size(), qsizetype(2));

    // Akroa's own downloads are archives and are read whatever the settings.
    storage::LibraryRootRepository roots(*fresh->db);
    LibraryRoot downloads;
    downloads.url = QUrl::fromLocalFile(fresh->tmp.filePath(u"downloads"_s));
    downloads.managedDownloads = true;
    QVERIFY(test::copyFile(test::mediaFixtures() + u"/archives/pride-stored.zip"_s,
                           fresh->tmp.filePath(u"downloads/archives/pride-stored.zip"_s)));
    QVERIFY(roots.add(downloads));
    QVERIFY(fresh->scan(s));
    QCOMPARE(fresh->allBooks().size(), qsizetype(3));
}

QTEST_GUILESS_MAIN(TestScanner)
#include "tst_scanner.moc"
