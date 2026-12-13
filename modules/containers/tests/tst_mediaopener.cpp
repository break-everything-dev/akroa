// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/containers/ContainerMediaOpener.h>
#include <dogear/containers/LocalFileAccess.h>

#include "TestSupport.h"

#include <QTemporaryDir>
#include <QTest>

using namespace dogear;
using namespace dogear::containers;

class TestContainerMediaOpener : public QObject
{
    Q_OBJECT

private:
    test::TreeSnapshot m_before;
    LocalFileAccess m_files;

    static QString chapter(int number)
    {
        return QStringLiteral("0%1 - Chapter %1.mp3").arg(number);
    }
    static QString loosePath(int number)
    {
        return test::folderBookDir() + QLatin1Char('/') + chapter(number);
    }
    static QString entryPath(int number)
    {
        return test::folderBookName() + QLatin1Char('/') + chapter(number);
    }

private Q_SLOTS:
    void initTestCase() { m_before = test::TreeSnapshot::take(test::mediaDir()); }

    void cleanupTestCase()
    {
        const QStringList differences
            = m_before.differencesTo(test::TreeSnapshot::take(test::mediaDir()));
        QVERIFY2(differences.isEmpty(), qPrintable(differences.join(QLatin1Char('\n'))));
    }

    void directUrlIsOnlyForWhatTheEngineOpensItself()
    {
        const ContainerMediaOpener opener(m_files);
        const QUrl file = QUrl::fromLocalFile(loosePath(1));
        const QUrl stream(QStringLiteral("https://archive.org/download/x/x_01.mp3"));
        const QUrl zip = QUrl::fromLocalFile(test::archivePath(QStringLiteral("pride-stored.zip")));

        QVERIFY(opener.directUrl(MediaLocator::fromUrl(file)) == std::optional<QUrl>(file));
        QVERIFY(opener.directUrl(MediaLocator::fromUrl(stream)) == std::optional<QUrl>(stream));
        QVERIFY(!opener.directUrl(MediaLocator::archiveEntry(zip, entryPath(1))));
        QVERIFY(!opener.directUrl(
            MediaLocator::fromUrl(QUrl(QStringLiteral("content://provider/document/7")))));
        QVERIFY(!opener.directUrl(MediaLocator{}));
    }

    void opensPlainFiles()
    {
        const ContainerMediaOpener opener(m_files);
        auto opened = opener.open(MediaLocator::fromLocalFile(loosePath(2)));
        QVERIFY(opened.ok());
        const std::unique_ptr<QIODevice> device = std::move(opened).value();
        QVERIFY(!device->isSequential());
        QCOMPARE(device->pos(), qint64(0));
        QCOMPARE(device->readAll(), test::readFile(loosePath(2)));
    }

    void opensArchiveEntries_data()
    {
        QTest::addColumn<QString>("archive");
        QTest::newRow("stored zip") << QStringLiteral("pride-stored.zip");
        QTest::newRow("deflated zip") << QStringLiteral("pride-deflated.zip");
        QTest::newRow("7z") << QStringLiteral("pride.7z");
        QTest::newRow("tar") << QStringLiteral("pride.tar");
        QTest::newRow("tar.gz") << QStringLiteral("pride.tar.gz");
    }

    void opensArchiveEntries()
    {
        QFETCH(QString, archive);
        if (!isFormatSupported(formatFromFileName(archive)))
            QSKIP("This build cannot read this format");

        std::unique_ptr<QIODevice> kept;
        {
            const ContainerMediaOpener opener(m_files);
            const QUrl url = QUrl::fromLocalFile(test::archivePath(archive));
            for (int number = 1; number <= 3; ++number) {
                auto opened = opener.open(MediaLocator::archiveEntry(url, entryPath(number)));
                QVERIFY2(opened.ok(), opened.ok() ? "" : qPrintable(opened.error().message));
                const QByteArray expected = test::readFile(loosePath(number));
                QCOMPARE(opened.value()->size(), qint64(expected.size()));
                QCOMPARE(opened.value()->readAll(), expected);
                kept = std::move(opened).value();
            }
        }
        // The device needs neither the opener nor its cache any more.
        QVERIFY(kept->seek(0));
        QCOMPARE(kept->readAll(), test::readFile(loosePath(3)));
    }

    void parsesAnArchiveOnceForManyTracks()
    {
        const ContainerMediaOpener opener(m_files);
        const QUrl url = QUrl::fromLocalFile(test::archivePath(QStringLiteral("pride-stored.zip")));
        for (int round = 0; round < 4; ++round) {
            for (int number = 1; number <= 3; ++number) {
                auto opened = opener.open(MediaLocator::archiveEntry(url, entryPath(number)));
                QVERIFY(opened.ok());
                QCOMPARE(opened.value()->readAll(), test::readFile(loosePath(number)));
            }
        }
        QCOMPARE(opener.cacheStatistics().misses, qint64(1));
        QCOMPARE(opener.cacheStatistics().hits, qint64(11));
    }

    void noticesThatAnArchiveWasReplaced()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString path = temp.path() + QStringLiteral("/book.zip");
        const QUrl url = QUrl::fromLocalFile(path);
        const ContainerMediaOpener opener(m_files);

        // First the flat archive: chapters at the top level.
        QVERIFY(QFile::copy(test::archivePath(QStringLiteral("flat-stored.zip")), path));
        QVERIFY(opener.open(MediaLocator::archiveEntry(url, chapter(1))).ok());
        QVERIFY(opener.open(MediaLocator::archiveEntry(url, chapter(2))).ok());
        QCOMPARE(opener.cacheStatistics().misses, qint64(1));

        // The same name now holds a different archive: chapters in a folder.
        QVERIFY(QFile::remove(path));
        QVERIFY(QFile::copy(test::archivePath(QStringLiteral("pride-stored.zip")), path));
        const auto stale = opener.open(MediaLocator::archiveEntry(url, chapter(1)));
        QVERIFY(!stale.ok());
        QCOMPARE(stale.error().code, ErrorCode::NotFound);
        auto fresh = opener.open(MediaLocator::archiveEntry(url, entryPath(1)));
        QVERIFY(fresh.ok());
        QCOMPARE(fresh.value()->readAll(), test::readFile(loosePath(1)));
        QCOMPARE(opener.cacheStatistics().misses, qint64(2));

        // Same size, different modification time: parsed again as well.
        {
            QFile file(path);
            QVERIFY(file.open(QIODevice::ReadWrite));
            QVERIFY(file.setFileTime(QDateTime::currentDateTimeUtc().addDays(-3),
                                     QFileDevice::FileModificationTime));
        }
        QVERIFY(opener.open(MediaLocator::archiveEntry(url, entryPath(2))).ok());
        QCOMPARE(opener.cacheStatistics().misses, qint64(3));
        QVERIFY(opener.open(MediaLocator::archiveEntry(url, entryPath(3))).ok());
        QCOMPARE(opener.cacheStatistics().misses, qint64(3));
    }

    void leavesRemoteMediaToTheEngine()
    {
        const ContainerMediaOpener opener(m_files);
        const QUrl stream(QStringLiteral("https://archive.org/download/x/x_01.mp3"));
        const auto plain = opener.open(MediaLocator::fromUrl(stream));
        QVERIFY(!plain.ok());
        QCOMPARE(plain.error().code, ErrorCode::Unsupported);
        const auto inside = opener.open(
            MediaLocator::archiveEntry(QUrl(QStringLiteral("https://example.org/a.zip")),
                                       QStringLiteral("01.mp3")));
        QVERIFY(!inside.ok());
        QCOMPARE(inside.error().code, ErrorCode::Unsupported);
    }

    void reportsWhatCannotBeOpened()
    {
        const ContainerMediaOpener opener(m_files);
        const QUrl zip = QUrl::fromLocalFile(test::archivePath(QStringLiteral("pride-stored.zip")));

        QCOMPARE(opener.open(MediaLocator{}).error().code, ErrorCode::InvalidArgument);
        QCOMPARE(opener.open(MediaLocator::fromLocalFile(QStringLiteral("/no/such/file.mp3")))
                     .error()
                     .code,
                 ErrorCode::NotFound);
        QCOMPARE(opener
                     .open(MediaLocator::archiveEntry(
                         QUrl::fromLocalFile(QStringLiteral("/no/such.zip")), entryPath(1)))
                     .error()
                     .code,
                 ErrorCode::NotFound);
        QCOMPARE(opener.open(MediaLocator::archiveEntry(zip, QStringLiteral("nope.mp3")))
                     .error()
                     .code,
                 ErrorCode::NotFound);
        QCOMPARE(opener
                     .open(MediaLocator::archiveEntry(
                         QUrl::fromLocalFile(test::archivePath(QStringLiteral("corrupt.zip"))),
                         entryPath(1)))
                     .error()
                     .code,
                 ErrorCode::Corrupt);
        // An entry "inside" a file that is no archive at all.
        QVERIFY(!opener
                     .open(MediaLocator::archiveEntry(QUrl::fromLocalFile(loosePath(1)),
                                                      QStringLiteral("x.mp3")))
                     .ok());
    }
};

QTEST_APPLESS_MAIN(TestContainerMediaOpener)
#include "tst_mediaopener.moc"
