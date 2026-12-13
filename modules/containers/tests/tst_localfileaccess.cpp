// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/containers/CompositeFileAccess.h>
#include <dogear/containers/LocalFileAccess.h>

#include "TestSupport.h"

#include <QBuffer>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryDir>
#include <QTest>

using namespace dogear;
using namespace dogear::containers;

namespace {

bool writeFile(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

QMap<QString, FileEntry> byName(const QList<FileEntry> &entries)
{
    QMap<QString, FileEntry> map;
    for (const FileEntry &entry : entries)
        map.insert(entry.name, entry);
    return map;
}

/// A FileAccess for the made-up scheme "fake": one file with fixed content.
class FakeFileAccess final : public FileAccess
{
public:
    bool canHandle(const QUrl &url) const override { return url.scheme() == QLatin1String("fake"); }
    Result<QList<FileEntry>> list(const QUrl &directory) const override
    {
        FileEntry entry;
        entry.url = QUrl(directory.toString() + QStringLiteral("/only.mp3"));
        entry.name = QStringLiteral("only.mp3");
        entry.sizeBytes = 4;
        return QList<FileEntry>{entry};
    }
    Result<FileEntry> stat(const QUrl &url) const override
    {
        FileEntry entry;
        entry.url = url;
        entry.name = url.fileName();
        entry.sizeBytes = 4;
        return entry;
    }
    Result<std::unique_ptr<QIODevice>> openRead(const QUrl &) const override
    {
        auto buffer = std::make_unique<QBuffer>();
        buffer->setData(QByteArrayLiteral("fake"));
        buffer->open(QIODevice::ReadOnly);
        return std::unique_ptr<QIODevice>(std::move(buffer));
    }
};

} // namespace

class TestLocalFileAccess : public QObject
{
    Q_OBJECT

private:
    test::TreeSnapshot m_before;
    LocalFileAccess m_files;

private Q_SLOTS:
    void initTestCase() { m_before = test::TreeSnapshot::take(test::mediaDir()); }

    void cleanupTestCase()
    {
        const QStringList differences =
            m_before.differencesTo(test::TreeSnapshot::take(test::mediaDir()));
        QVERIFY2(differences.isEmpty(), qPrintable(differences.join(QLatin1Char('\n'))));
    }

    void handlesOnlyFileUrls()
    {
        QVERIFY(m_files.canHandle(QUrl::fromLocalFile(test::mediaDir())));
        QVERIFY(!m_files.canHandle(QUrl(QStringLiteral("content://media/external/audio/1"))));
        QVERIFY(!m_files.canHandle(QUrl(QStringLiteral("https://example.org/a.mp3"))));

        const QUrl remote(QStringLiteral("https://example.org/a.mp3"));
        QCOMPARE(m_files.list(remote).error().code, ErrorCode::InvalidArgument);
        QCOMPARE(m_files.stat(remote).error().code, ErrorCode::InvalidArgument);
        QCOMPARE(m_files.openRead(remote).error().code, ErrorCode::InvalidArgument);
    }

    void listsTheFolderBook()
    {
        const auto listed = m_files.list(QUrl::fromLocalFile(test::folderBookDir()));
        QVERIFY(listed.ok());
        const QMap<QString, FileEntry> entries = byName(listed.value());
        QCOMPARE(
            entries.keys(),
            QStringList({QStringLiteral("01 - Chapter 1.mp3"), QStringLiteral("02 - Chapter 2.mp3"),
                         QStringLiteral("03 - Chapter 3.mp3"), QStringLiteral("cover.jpg"),
                         QStringLiteral("desc.txt")}));

        const FileEntry chapter = entries.value(QStringLiteral("01 - Chapter 1.mp3"));
        QVERIFY(!chapter.isDirectory);
        QCOMPARE(chapter.sizeBytes, qint64(4632));
        QVERIFY(chapter.modified.isValid());
        QCOMPARE(chapter.modified.timeSpec(), Qt::UTC);
        QCOMPARE(chapter.url.toLocalFile(),
                 test::folderBookDir() + QStringLiteral("/01 - Chapter 1.mp3"));
    }

    void listsDirectoriesAsDirectories()
    {
        const auto listed = m_files.list(QUrl::fromLocalFile(test::mediaDir()));
        QVERIFY(listed.ok());
        const QMap<QString, FileEntry> entries = byName(listed.value());
        QVERIFY(entries.contains(QStringLiteral("archives")));
        QVERIFY(entries.value(QStringLiteral("archives")).isDirectory);
        QCOMPARE(entries.value(QStringLiteral("archives")).sizeBytes, qint64(-1));
    }

    void statMatchesTheListing()
    {
        const QUrl directory = QUrl::fromLocalFile(test::folderBookDir());
        const auto listed = m_files.list(directory);
        QVERIFY(listed.ok());
        for (const FileEntry &entry : listed.value()) {
            const auto single = m_files.stat(entry.url);
            QVERIFY(single.ok());
            QCOMPARE(single.value(), entry);
        }
        const auto self = m_files.stat(directory);
        QVERIFY(self.ok());
        QVERIFY(self->isDirectory);
        QCOMPARE(self->name, test::folderBookName());
    }

    void readsTheBytesOfAFile()
    {
        const QString path = test::folderBookDir() + QStringLiteral("/02 - Chapter 2.mp3");
        auto opened = m_files.openRead(QUrl::fromLocalFile(path));
        QVERIFY(opened.ok());
        const std::unique_ptr<QIODevice> device = std::move(opened).value();
        QVERIFY(device->isOpen());
        QVERIFY(!device->isSequential());
        QCOMPARE(device->size(), qint64(6617));
        QCOMPARE(device->readAll(), test::readFile(path));

        QVERIFY(device->seek(6617 - 128));
        QCOMPARE(device->read(3), QByteArrayLiteral("TAG")); // The fixture ends in ID3v1.
    }

    void devicesCannotWrite()
    {
        auto opened = m_files.openRead(
            QUrl::fromLocalFile(test::folderBookDir() + QStringLiteral("/desc.txt")));
        QVERIFY(opened.ok());
        const std::unique_ptr<QIODevice> device = std::move(opened).value();
        QCOMPARE(device->openMode() & QIODevice::WriteOnly, QIODevice::NotOpen);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("ReadOnly device")));
        QCOMPARE(device->write("x", 1), qint64(-1));
    }

    void reportsWhatDoesNotExist()
    {
        const QUrl missing =
            QUrl::fromLocalFile(test::mediaDir() + QStringLiteral("/no/such/thing"));
        QCOMPARE(m_files.list(missing).error().code, ErrorCode::NotFound);
        QCOMPARE(m_files.stat(missing).error().code, ErrorCode::NotFound);
        QCOMPARE(m_files.openRead(missing).error().code, ErrorCode::NotFound);
    }

    void refusesToMixUpFilesAndDirectories()
    {
        const QUrl file = QUrl::fromLocalFile(test::folderBookDir() + QStringLiteral("/desc.txt"));
        QCOMPARE(m_files.list(file).error().code, ErrorCode::InvalidArgument);
        QCOMPARE(m_files.openRead(QUrl::fromLocalFile(test::folderBookDir())).error().code,
                 ErrorCode::InvalidArgument);
    }

    void copesWithOddNames()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString base = temp.path() + QStringLiteral("/odd #1 & 100% süß");
        QVERIFY(QDir().mkpath(base));

        QStringList names = {
            QStringLiteral("with space.mp3"),
            QStringLiteral("hash#tag.mp3"),
            QStringLiteral("100%.mp3"),
            QStringLiteral("percent%20encoded.mp3"),
            QStringLiteral("question?mark&amp.mp3"),
            QStringLiteral("plus+and=equals.mp3"),
            QString::fromUtf8("Überraschung – naïve façade.mp3"),
            QString::fromUtf8("日本語のタイトル.mp3"),
            QString::fromUtf8("emoji 🎧.mp3"),
            QStringLiteral(" leading and trailing .mp3 "),
        };
#ifdef Q_OS_WIN
        // Windows cannot store '?' in a file name and drops trailing spaces.
        names.removeIf(
            [](const QString &name) { return name.contains(u'?') || name.endsWith(u' '); });
#endif
        for (const QString &name : names)
            QVERIFY2(writeFile(base + QLatin1Char('/') + name, name.toUtf8()), qPrintable(name));

        const auto listed = m_files.list(QUrl::fromLocalFile(base));
        QVERIFY(listed.ok());
        const QMap<QString, FileEntry> entries = byName(listed.value());
        QCOMPARE(QSet<QString>(entries.keyBegin(), entries.keyEnd()),
                 QSet<QString>(names.cbegin(), names.cend()));

        for (const FileEntry &entry : listed.value()) {
            // The URL must survive a round trip through its encoded form,
            // which is how it is stored in the database.
            const QUrl reparsed = QUrl::fromEncoded(entry.url.toEncoded());
            QCOMPARE(reparsed, entry.url);

            const auto single = m_files.stat(reparsed);
            QVERIFY2(single.ok(), qPrintable(entry.name));
            QCOMPARE(single->name, entry.name);
            QCOMPARE(single->sizeBytes, qint64(entry.name.toUtf8().size()));

            auto opened = m_files.openRead(reparsed);
            QVERIFY2(opened.ok(), qPrintable(entry.name));
            QCOMPARE(opened.value()->readAll(), entry.name.toUtf8());
        }
    }

    void leavesHiddenEntriesOutUnlessAsked()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        QVERIFY(writeFile(temp.path() + QStringLiteral("/visible.mp3"), "v"));
        QVERIFY(writeFile(temp.path() + QStringLiteral("/.hidden.mp3"), "h"));
        QVERIFY(QDir(temp.path()).mkdir(QStringLiteral(".thumbnails")));
#ifdef Q_OS_WIN
        QSKIP("Dot-files are not hidden on Windows");
#endif
        const QUrl url = QUrl::fromLocalFile(temp.path());
        const auto plain = m_files.list(url);
        QVERIFY(plain.ok());
        QCOMPARE(byName(plain.value()).keys(), QStringList({QStringLiteral("visible.mp3")}));

        const LocalFileAccess everything(LocalFileAccess::Options{.includeHidden = true});
        const auto all = everything.list(url);
        QVERIFY(all.ok());
        QCOMPARE(byName(all.value()).keys(),
                 QStringList({QStringLiteral(".hidden.mp3"), QStringLiteral(".thumbnails"),
                              QStringLiteral("visible.mp3")}));
    }

    void followsLinksButNotInCircles()
    {
#ifdef Q_OS_WIN
        QSKIP("Creating symbolic links needs privileges on Windows");
#endif
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString root = temp.path();
        QVERIFY(QDir().mkpath(root + QStringLiteral("/books/austen")));
        QVERIFY(QDir().mkpath(root + QStringLiteral("/elsewhere/wells")));
        QVERIFY(writeFile(root + QStringLiteral("/books/austen/01.mp3"), "one"));
        QVERIFY(writeFile(root + QStringLiteral("/elsewhere/wells/01.mp3"), "eleven"));

        // A useful link, three kinds of loop, and a dangling link.
        QVERIFY(QFile::link(root + QStringLiteral("/elsewhere/wells"),
                            root + QStringLiteral("/books/wells")));
        QVERIFY(QFile::link(root + QStringLiteral("/books/austen/01.mp3"),
                            root + QStringLiteral("/books/first.mp3")));
        QVERIFY(QFile::link(root + QStringLiteral("/books"),
                            root + QStringLiteral("/books/austen/up")));
        QVERIFY(QFile::link(root + QStringLiteral("/books/austen"),
                            root + QStringLiteral("/books/austen/self")));
        QVERIFY(QFile::link(root + QStringLiteral("/books"),
                            root + QStringLiteral("/elsewhere/wells/back")));
        QVERIFY(QFile::link(root + QStringLiteral("/nowhere"),
                            root + QStringLiteral("/books/dangling")));

        const auto top = m_files.list(QUrl::fromLocalFile(root + QStringLiteral("/books")));
        QVERIFY(top.ok());
        const QMap<QString, FileEntry> entries = byName(top.value());
        QCOMPARE(entries.keys(),
                 QStringList({QStringLiteral("austen"), QStringLiteral("first.mp3"),
                              QStringLiteral("wells")}));
        QVERIFY(entries.value(QStringLiteral("wells")).isDirectory);
        QVERIFY(!entries.value(QStringLiteral("first.mp3")).isDirectory);
        QCOMPARE(entries.value(QStringLiteral("first.mp3")).sizeBytes, qint64(3));
        // A link is reported where the user put it, not where it points.
        QCOMPARE(entries.value(QStringLiteral("wells")).url,
                 QUrl::fromLocalFile(root + QStringLiteral("/books/wells")));

        // A recursive walk terminates and sees every real file.
        QStringList files;
        QList<QUrl> pending = {QUrl::fromLocalFile(root + QStringLiteral("/books"))};
        int directoriesVisited = 0;
        while (!pending.isEmpty()) {
            QVERIFY2(++directoriesVisited < 50, "the walk does not terminate");
            const auto listed = m_files.list(pending.takeFirst());
            QVERIFY(listed.ok());
            for (const FileEntry &entry : listed.value()) {
                if (entry.isDirectory)
                    pending.append(entry.url);
                else
                    files.append(QDir(root).relativeFilePath(entry.url.toLocalFile()));
            }
        }
        files.sort();
        QCOMPARE(
            files,
            QStringList({QStringLiteral("books/austen/01.mp3"), QStringLiteral("books/first.mp3"),
                         QStringLiteral("books/wells/01.mp3")}));
        QCOMPARE(directoriesVisited, 3);
    }

    void compositeDispatchesByScheme()
    {
        const FakeFileAccess fake;
        CompositeFileAccess composite;
        QVERIFY(!composite.canHandle(QUrl::fromLocalFile(test::mediaDir())));
        composite.add(std::make_unique<LocalFileAccess>());
        composite.add(fake);

        const QUrl local = QUrl::fromLocalFile(test::folderBookDir() + QStringLiteral("/desc.txt"));
        const QUrl faked(QStringLiteral("fake://tree/document"));
        const QUrl unknown(QStringLiteral("content://tree/document"));

        QVERIFY(composite.canHandle(local));
        QVERIFY(composite.canHandle(faked));
        QVERIFY(!composite.canHandle(unknown));

        QCOMPARE(composite.stat(local)->sizeBytes, qint64(87));
        QCOMPARE(composite.stat(faked)->sizeBytes, qint64(4));
        QCOMPARE(composite.list(faked)->size(), 1);
        QCOMPARE(composite.list(QUrl::fromLocalFile(test::folderBookDir()))->size(), 5);

        auto fromLocal = composite.openRead(local);
        QVERIFY(fromLocal.ok());
        QVERIFY(fromLocal.value()->readAll().startsWith("Pride and Prejudice"));
        auto fromFake = composite.openRead(faked);
        QVERIFY(fromFake.ok());
        QCOMPARE(fromFake.value()->readAll(), QByteArrayLiteral("fake"));

        QCOMPARE(composite.stat(unknown).error().code, ErrorCode::Unsupported);
        QCOMPARE(composite.list(unknown).error().code, ErrorCode::Unsupported);
        QCOMPARE(composite.openRead(unknown).error().code, ErrorCode::Unsupported);
    }
};

QTEST_APPLESS_MAIN(TestLocalFileAccess)
#include "tst_localfileaccess.moc"
