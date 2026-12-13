// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/containers/ArchiveEntryDevice.h>
#include <dogear/containers/ArchiveReader.h>

#include "DeflateDevice.h"
#include "TestSupport.h"

#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>

#include <thread>
#include <utility>

using namespace dogear;
using namespace dogear::containers;

namespace {

/// The loose files every `pride*` archive was made from, by file name.
QMap<QString, QByteArray> looseFiles(bool audioOnly)
{
    QMap<QString, QByteArray> files;
    const QDir dir(test::folderBookDir());
    const QStringList names = dir.entryList(QDir::Files);
    for (const QString &name : names) {
        if (!audioOnly || name.endsWith(QLatin1String(".mp3")))
            files.insert(name, test::readFile(dir.filePath(name)));
    }
    return files;
}

/// Seeded random (offset, length) reads, each compared with @p expected,
/// together with the position bookkeeping QIODevice promises.
bool randomReadsMatch(QIODevice &device, const QByteArray &expected, quint32 seed, int rounds,
                      qint64 maxLength = 3000)
{
    QRandomGenerator rng(seed);
    const qint64 size = expected.size();
    for (int i = 0; i < rounds; ++i) {
        const qint64 offset = rng.bounded(size + 1);
        const qint64 length = rng.bounded(maxLength);
        if (!device.seek(offset))
            return false;
        const QByteArray got = device.read(length);
        if (got != expected.mid(offset, length))
            return false;
        if (device.pos() != offset + got.size() || device.bytesAvailable() != size - device.pos()
            || device.atEnd() != (device.pos() == size))
            return false;
    }
    return true;
}

ArchiveEntryDevice::Diagnostics diagnosticsOf(QIODevice &device)
{
    const auto *entry = qobject_cast<ArchiveEntryDevice *>(&device);
    return entry ? entry->diagnostics() : ArchiveEntryDevice::Diagnostics{};
}

std::optional<Error> lastErrorOf(QIODevice &device)
{
    const auto *entry = qobject_cast<ArchiveEntryDevice *>(&device);
    return entry ? entry->lastError() : std::nullopt;
}

QByteArray le32(quint32 value)
{
    QByteArray out;
    test::ZipBuilder::put32(out, value);
    return out;
}

QByteArray gzipOf(const QByteArray &content)
{
    return QByteArray("\x1f\x8b\x08\x00\x00\x00\x00\x00\x00\x03", 10) + test::rawDeflate(content)
        + le32(test::crc32Of(content)) + le32(quint32(content.size()));
}

/// A minimal ustar archive of regular files.
QByteArray tarArchive(const QList<std::pair<QByteArray, QByteArray>> &files)
{
    constexpr qsizetype BlockBytes = 512;
    QByteArray out;
    for (const auto &[name, data] : files) {
        QByteArray header(BlockBytes, '\0');
        const auto put = [&header](qsizetype offset, const QByteArray &text) {
            std::memcpy(header.data() + offset, text.constData(), size_t(text.size()));
        };
        const auto octal = [](quint64 value, int digits) {
            return QByteArray::number(value, 8).rightJustified(digits, '0');
        };
        put(0, name.left(100));
        put(100, octal(0644, 7));
        put(108, octal(0, 7));
        put(116, octal(0, 7));
        put(124, octal(quint64(data.size()), 11));
        put(136, octal(1577836800, 11)); // 2020-01-01T00:00:00Z
        put(148, QByteArray(8, ' '));
        header[156] = '0';
        put(257,
            QByteArray("ustar\0"
                       "00",
                       8));
        quint32 sum = 0;
        for (const char byte : std::as_const(header))
            sum += uchar(byte);
        put(148, octal(sum, 6) + QByteArray("\0 ", 2));
        out += header;
        out += data;
        out += QByteArray((BlockBytes - data.size() % BlockBytes) % BlockBytes, '\0');
    }
    out += QByteArray(2 * BlockBytes, '\0');
    return out;
}

const QDateTime FixtureTime = QDateTime::fromSecsSinceEpoch(1577836800).toUTC(); // 2020-01-01

} // namespace

#define OPEN_OR_SKIP(reader, archive)                                                              \
    if (!isFormatSupported(formatFromFileName(archive)))                                           \
        QSKIP("This build cannot read this format");                                               \
    const Result<ArchiveReader> reader = test::openArchiveFile(test::archivePath(archive));        \
    QVERIFY2(reader.ok(), reader.ok() ? "" : qPrintable(reader.error().message))

class TestArchiveReader : public QObject
{
    Q_OBJECT

private:
    test::TreeSnapshot m_before;

    /// Every fixture archive that holds the folder book, with the path
    /// prefix of the book's files inside it.
    static void addBookArchives()
    {
        QTest::addColumn<QString>("archive");
        QTest::addColumn<QString>("prefix");
        QTest::addColumn<bool>("audioOnly");
        const QString folder = test::folderBookName() + QLatin1Char('/');
        QTest::newRow("stored zip") << QStringLiteral("pride-stored.zip") << folder << false;
        QTest::newRow("deflated zip") << QStringLiteral("pride-deflated.zip") << folder << false;
        QTest::newRow("7z") << QStringLiteral("pride.7z") << folder << false;
        QTest::newRow("tar") << QStringLiteral("pride.tar") << folder << false;
        QTest::newRow("tar.gz") << QStringLiteral("pride.tar.gz") << folder << false;
        QTest::newRow("two books zip") << QStringLiteral("two-books.zip") << folder << false;
        QTest::newRow("flat zip") << QStringLiteral("flat-stored.zip") << QString() << true;
    }

private Q_SLOTS:
    // The non-destructive proof (OB-14): size, modification time and SHA-256
    // of every fixture are the same after all of the tests below, and no
    // file has appeared next to them.
    void initTestCase() { m_before = test::TreeSnapshot::take(test::mediaDir()); }

    void cleanupTestCase()
    {
        QVERIFY(m_before.files.size() > 20);
        const QStringList differences =
            m_before.differencesTo(test::TreeSnapshot::take(test::mediaDir()));
        QVERIFY2(differences.isEmpty(), qPrintable(differences.join(QLatin1Char('\n'))));
    }

    void knowsArchivesByNameAndByContent()
    {
        for (const char *name : {"Book.ZIP", "a.7z", "a.rar", "a.tar", "a.tar.gz", "a.tgz",
                                 "a.tar.bz2", "a.tar.xz", "a.tar.zst", "x_64kb_mp3.zip"})
            QVERIFY2(looksLikeArchive(QString::fromLatin1(name)), name);
        for (const char *name : {"a.mp3", "a.m4b", "a.gz", "zip", "a.zip.part", ""})
            QVERIFY2(!looksLikeArchive(QString::fromLatin1(name)), name);
        QCOMPARE(formatFromFileName(u"a.TGZ"), ArchiveFormat::TarGzip);

        const std::pair<const char *, ArchiveFormat> fixtures[] = {
            {"pride-stored.zip", ArchiveFormat::Zip}, {"pride-deflated.zip", ArchiveFormat::Zip},
            {"pride.7z", ArchiveFormat::SevenZip},    {"pride.tar", ArchiveFormat::Tar},
            {"pride.tar.gz", ArchiveFormat::TarGzip}, {"corrupt.zip", ArchiveFormat::None},
        };
        for (const auto &[name, format] : fixtures) {
            QFile file(test::archivePath(QString::fromLatin1(name)));
            QVERIFY(file.open(QIODevice::ReadOnly));
            QVERIFY(file.seek(7));
            // The content decides, whatever the name says.
            QCOMPARE(detectFormat(file, QString::fromLatin1(name)), format);
            QCOMPARE(detectFormat(file, u"misleading.rar"), format);
            QCOMPARE(file.pos(), qint64(7));
        }

        // One compressed file is not a book container.
        QBuffer single;
        single.setData(gzipOf(QByteArray(3000, 'x')));
        QVERIFY(single.open(QIODevice::ReadOnly));
        QCOMPARE(detectFormat(single, u"track.mp3.gz"), ArchiveFormat::None);
        QCOMPARE(detectFormat(single, u"book.tar.gz"), ArchiveFormat::None);
        QBuffer wrapped;
        wrapped.setData(gzipOf(tarArchive({{"a.mp3", "abc"}})));
        QVERIFY(wrapped.open(QIODevice::ReadOnly));
        QCOMPARE(detectFormat(wrapped), ArchiveFormat::TarGzip);

        QVERIFY(isFormatSupported(ArchiveFormat::Zip));
        QVERIFY(!isFormatSupported(ArchiveFormat::None));
        QVERIFY(supportedFormats().contains(ArchiveFormat::Zip));
        qInfo() << "Formats this build reads:" << supportedFormats();
    }

    void listsWhatTheFolderHolds_data() { addBookArchives(); }
    void listsWhatTheFolderHolds()
    {
        QFETCH(QString, archive);
        QFETCH(QString, prefix);
        QFETCH(bool, audioOnly);
        OPEN_OR_SKIP(reader, archive);
        QCOMPARE(reader->format(), formatFromFileName(archive));
        QCOMPARE(reader->skippedEntryCount(), 0);

        QMap<QString, qint64> listed;
        for (const ArchiveEntry &entry : reader->entries()) {
            QVERIFY(!entry.path.startsWith(QLatin1Char('/')));
            QVERIFY(!entry.path.endsWith(QLatin1Char('/')));
            if (entry.isDirectory || !entry.path.startsWith(prefix))
                continue;
            listed.insert(entry.path.mid(prefix.size()), entry.sizeBytes);
            QCOMPARE(entry.modified, FixtureTime);
            QCOMPARE(reader->entry(entry.path), std::optional<ArchiveEntry>(entry));
        }
        QMap<QString, qint64> expected;
        const QMap<QString, QByteArray> loose = looseFiles(audioOnly);
        for (auto it = loose.cbegin(); it != loose.cend(); ++it)
            expected.insert(it.key(), it.value().size());
        QCOMPARE(listed, expected);
    }

    void readsEveryFileByteForByte_data() { addBookArchives(); }
    void readsEveryFileByteForByte()
    {
        QFETCH(QString, archive);
        QFETCH(QString, prefix);
        QFETCH(bool, audioOnly);
        OPEN_OR_SKIP(reader, archive);
        const QMap<QString, QByteArray> loose = looseFiles(audioOnly);
        for (auto it = loose.cbegin(); it != loose.cend(); ++it) {
            auto opened = reader->openEntry(prefix + it.key());
            QVERIFY2(opened.ok(), opened.ok() ? "" : qPrintable(opened.error().message));
            const std::unique_ptr<QIODevice> device = std::move(opened).value();
            QCOMPARE(device->size(), qint64(it.value().size()));
            const QByteArray bytes = device->readAll();
            QCOMPARE(bytes.size(), it.value().size());
            QCOMPARE(test::sha256(bytes), test::sha256(it.value()));
            QVERIFY(device->atEnd());
        }
    }

    void randomReadsMatchTheLooseFiles_data() { addBookArchives(); }
    void randomReadsMatchTheLooseFiles()
    {
        QFETCH(QString, archive);
        QFETCH(QString, prefix);
        OPEN_OR_SKIP(reader, archive);
        const QMap<QString, QByteArray> loose = looseFiles(true);
        quint32 seed = 20200101;
        for (auto it = loose.cbegin(); it != loose.cend(); ++it) {
            auto opened = reader->openEntry(prefix + it.key());
            QVERIFY(opened.ok());
            QVERIFY2(randomReadsMatch(*opened.value(), it.value(), seed++, 300),
                     qPrintable(it.key()));
        }
    }

    void readsTheEndFirst_data() { addBookArchives(); }
    void readsTheEndFirst()
    {
        // What tag readers and demuxers do: ID3v1 and the MP4 index sit at the end.
        QFETCH(QString, archive);
        QFETCH(QString, prefix);
        OPEN_OR_SKIP(reader, archive);
        const QByteArray expected = looseFiles(true).value(QStringLiteral("03 - Chapter 3.mp3"));
        auto opened = reader->openEntry(prefix + QStringLiteral("03 - Chapter 3.mp3"));
        QVERIFY(opened.ok());
        const std::unique_ptr<QIODevice> device = std::move(opened).value();
        QVERIFY(device->seek(device->size() - 128));
        const QByteArray tail = device->read(128);
        QCOMPARE(tail, expected.right(128));
        QVERIFY(tail.startsWith("TAG"));
        QVERIFY(device->atEnd());
        QVERIFY(device->seek(0));
        QCOMPARE(device->read(3), QByteArrayLiteral("ID3"));
        QCOMPARE(device->readAll(), expected.mid(3));
    }

    void devicesOutliveTheReader_data() { addBookArchives(); }
    void devicesOutliveTheReader()
    {
        QFETCH(QString, archive);
        QFETCH(QString, prefix);
        if (!isFormatSupported(formatFromFileName(archive)))
            QSKIP("This build cannot read this format");
        const QString name = QStringLiteral("02 - Chapter 2.mp3");
        std::unique_ptr<QIODevice> device;
        {
            Result<ArchiveReader> reader = test::openArchiveFile(test::archivePath(archive));
            QVERIFY(reader.ok());
            auto opened = reader->openEntry(prefix + name);
            QVERIFY(opened.ok());
            device = std::move(opened).value();
            QCOMPARE(device->read(100).size(), 100);
        }
        QVERIFY(device->seek(0));
        QCOMPARE(device->readAll(), looseFiles(true).value(name));
    }

    void twoThreadsReadOneArchive_data() { addBookArchives(); }
    void twoThreadsReadOneArchive()
    {
        // The scanner reads tags while the player plays; and the audio
        // engine reads on a thread other than the one that opened the device.
        QFETCH(QString, archive);
        QFETCH(QString, prefix);
        OPEN_OR_SKIP(reader, archive);
        const QMap<QString, QByteArray> loose = looseFiles(true);
        const QString firstName = QStringLiteral("01 - Chapter 1.mp3");
        const QString secondName = QStringLiteral("03 - Chapter 3.mp3");
        auto first = reader->openEntry(prefix + firstName);
        auto second = reader->openEntry(prefix + secondName);
        QVERIFY(first.ok());
        QVERIFY(second.ok());

        bool firstMatches = false;
        bool secondMatches = false;
        std::thread one([&] {
            firstMatches = randomReadsMatch(*first.value(), loose.value(firstName), 11, 500);
        });
        std::thread two([&] {
            secondMatches = randomReadsMatch(*second.value(), loose.value(secondName), 12, 500);
        });
        one.join();
        two.join();
        QVERIFY(firstMatches);
        QVERIFY(secondMatches);
    }

    void devicesHonourTheQIODeviceContract_data() { addBookArchives(); }
    void devicesHonourTheQIODeviceContract()
    {
        QFETCH(QString, archive);
        QFETCH(QString, prefix);
        OPEN_OR_SKIP(reader, archive);
        const QByteArray expected = looseFiles(true).value(QStringLiteral("01 - Chapter 1.mp3"));
        const qint64 size = expected.size();
        auto opened = reader->openEntry(prefix + QStringLiteral("01 - Chapter 1.mp3"));
        QVERIFY(opened.ok());
        QIODevice &device = *opened.value();
        QVERIFY(qobject_cast<ArchiveEntryDevice *>(&device));

        QVERIFY(device.isOpen());
        QVERIFY(device.isReadable());
        QVERIFY(!device.isWritable());
        QVERIFY(!device.isSequential());
        QCOMPARE(device.size(), size);
        QCOMPARE(device.pos(), qint64(0));
        QCOMPARE(device.bytesAvailable(), size);
        QVERIFY(!device.atEnd());

        QCOMPARE(device.peek(4), expected.left(4));
        QCOMPARE(device.pos(), qint64(0));
        QCOMPARE(device.read(10), expected.left(10));
        QCOMPARE(device.pos(), qint64(10));
        QCOMPARE(device.bytesAvailable(), size - 10);
        char single = 0;
        QVERIFY(device.getChar(&single));
        QCOMPARE(single, expected.at(10));
        QCOMPARE(device.skip(5), qint64(5));
        QCOMPARE(device.pos(), qint64(16));

        // A short read happens only at the end, and the end is exact.
        QVERIFY(device.seek(size - 5));
        QCOMPARE(device.read(100), expected.right(5));
        QVERIFY(device.atEnd());
        QCOMPARE(device.bytesAvailable(), qint64(0));
        char buffer[8];
        QCOMPARE(device.read(buffer, sizeof(buffer)), qint64(0));
        QVERIFY(device.seek(size));
        QVERIFY(!device.seek(size + 1));
        QVERIFY(!device.seek(-1));
        QCOMPARE(device.pos(), size);

        // Read-only by construction.
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("ReadOnly device")));
        QCOMPARE(device.write("x", 1), qint64(-1));
        device.close();
        QVERIFY(!device.isOpen());
        QVERIFY(!device.open(QIODevice::ReadWrite));
        QVERIFY(!device.open(QIODevice::WriteOnly));
        QVERIFY(device.open(QIODevice::ReadOnly));
        QVERIFY(!device.isWritable());
        QCOMPARE(device.pos(), qint64(0));
        QCOMPARE(device.readAll(), expected);
    }

    void describesZipEntries()
    {
        const QString folder = test::folderBookName();
        const QString path = folder + QStringLiteral("/02 - Chapter 2.mp3");
        const QByteArray loose = looseFiles(true).value(QStringLiteral("02 - Chapter 2.mp3"));

        OPEN_OR_SKIP(stored, QStringLiteral("pride-stored.zip"));
        QVERIFY(stored->entry(folder).has_value());
        QVERIFY(stored->entry(folder)->isDirectory);
        const std::optional<ArchiveEntry> plain = stored->entry(path);
        QVERIFY(plain.has_value());
        QVERIFY(!plain->isDirectory);
        QCOMPARE(plain->name(), QStringLiteral("02 - Chapter 2.mp3"));
        QCOMPARE(plain->sizeBytes, qint64(6617));
        QCOMPARE(plain->compressedSizeBytes, qint64(6617));
        QCOMPARE(plain->crc32, std::optional<quint32>(test::crc32Of(loose)));
        QCOMPARE(plain->modified, FixtureTime);
        QCOMPARE(plain->compressionMethod, QStringLiteral("stored"));
        QVERIFY(!plain->isEncrypted);
        QVERIFY(plain->hasCheapRandomAccess);

        OPEN_OR_SKIP(deflated, QStringLiteral("pride-deflated.zip"));
        const std::optional<ArchiveEntry> packed = deflated->entry(path);
        QVERIFY(packed.has_value());
        QCOMPARE(packed->sizeBytes, qint64(6617));
        QVERIFY(packed->compressedSizeBytes < packed->sizeBytes);
        QCOMPARE(packed->crc32, plain->crc32);
        QCOMPARE(packed->compressionMethod, QStringLiteral("deflate"));
        QVERIFY(!packed->hasCheapRandomAccess);
    }

    void readsTheLibrivoxDownload()
    {
        const Result<ArchiveReader> reader = test::openArchiveFile(
            test::mediaDir()
            + QStringLiteral("/librivox/prideandprejudice_1005_librivox_64kb_mp3.zip"));
        QVERIFY(reader.ok());
        QCOMPARE(reader->entries().size(), 2);
        quint32 seed = 5;
        for (const ArchiveEntry &entry : reader->entries()) {
            QVERIFY(entry.path.startsWith(QLatin1String("prideandprejudice_0")));
            QCOMPARE(entry.sizeBytes, qint64(4541));
            QVERIFY(entry.hasCheapRandomAccess);
            auto opened = reader->openEntry(entry.path);
            QVERIFY(opened.ok());
            const QByteArray bytes = opened.value()->readAll();
            QCOMPARE(bytes.size(), 4541);
            QCOMPARE(std::optional<quint32>(test::crc32Of(bytes)), entry.crc32);
            QVERIFY(randomReadsMatch(*opened.value(), bytes, seed++, 300));
        }
    }

    void opensOnlyExistingFiles()
    {
        OPEN_OR_SKIP(reader, QStringLiteral("pride-stored.zip"));
        QVERIFY(!reader->entry(QStringLiteral("nope.mp3")).has_value());
        QCOMPARE(reader->openEntry(QStringLiteral("nope.mp3")).error().code, ErrorCode::NotFound);
        QCOMPARE(reader->openEntry(test::folderBookName()).error().code,
                 ErrorCode::InvalidArgument);
    }

    void refusesWhatIsNotAnArchive()
    {
        const auto corrupt =
            test::openArchiveFile(test::archivePath(QStringLiteral("corrupt.zip")));
        QVERIFY(!corrupt.ok());
        QCOMPARE(corrupt.error().code, ErrorCode::Corrupt);

        QCOMPARE(ArchiveReader::open(nullptr).error().code, ErrorCode::InvalidArgument);

        const QByteArray mp3 = looseFiles(true).value(QStringLiteral("01 - Chapter 1.mp3"));
        QCOMPARE(test::openArchiveBytes(mp3).error().code, ErrorCode::Unsupported);
        QCOMPARE(test::openArchiveBytes(mp3, {}, QStringLiteral("book.zip")).error().code,
                 ErrorCode::Corrupt);
        QCOMPARE(test::openArchiveBytes({}, {}, QStringLiteral("empty.zip")).error().code,
                 ErrorCode::Corrupt);

        // An archive must not be handed over writable.
        auto writable = std::make_unique<QBuffer>();
        writable->setData(test::readFile(test::archivePath(QStringLiteral("pride-stored.zip"))));
        QVERIFY(writable->open(QIODevice::ReadWrite));
        QCOMPARE(ArchiveReader::open(std::move(writable)).error().code, ErrorCode::InvalidArgument);

        // An empty archive is a valid archive.
        const auto empty = test::openArchiveBytes(test::ZipBuilder().build());
        QVERIFY(empty.ok());
        QVERIFY(empty->entries().isEmpty());
    }

    void refusesTruncatedArchives_data() { addBookArchives(); }
    void refusesTruncatedArchives()
    {
        QFETCH(QString, archive);
        QFETCH(QString, prefix);
        if (!isFormatSupported(formatFromFileName(archive)))
            QSKIP("This build cannot read this format");
        const QByteArray whole = test::readFile(test::archivePath(archive));
        const QMap<QString, QByteArray> loose = looseFiles(true);
        const bool isZip = formatFromFileName(archive) == ArchiveFormat::Zip;

        for (const qsizetype cut : {whole.size() - 1, whole.size() - 22, whole.size() / 2,
                                    qsizetype(600), qsizetype(100), qsizetype(30), qsizetype(3)}) {
            const auto reader = test::openArchiveBytes(whole.left(cut), {}, archive);
            if (isZip) {
                // The directory is at the end: any cut loses it.
                QVERIFY2(!reader.ok(), qPrintable(QString::number(cut)));
                QCOMPARE(reader.error().code, ErrorCode::Corrupt);
                continue;
            }
            // Formats without a directory may still list what is left. What
            // matters: an error or the right bytes, never wrong bytes.
            if (!reader.ok())
                continue;
            for (auto it = loose.cbegin(); it != loose.cend(); ++it) {
                auto opened = reader->openEntry(prefix + it.key());
                if (!opened.ok())
                    continue;
                const QByteArray bytes = opened.value()->readAll();
                if (bytes.size() == it.value().size())
                    QCOMPARE(test::sha256(bytes), test::sha256(it.value()));
                else
                    QVERIFY(lastErrorOf(*opened.value()).has_value());
            }
        }
    }

    void seeksInALargeDeflatedEntry()
    {
        Config config;
        config.deflateIndexSpanBytes = 256 * KibiByte;
        config.memoryBudgetBytes = 512 * KibiByte;  // Room for 16 access points.
        const qint64 expectedSpan = 384 * KibiByte; // 6 MiB / 16
        const qint64 memoryBound = config.memoryBudgetBytes + DeflateDevice::WorkingMemoryBytes;

        const QByteArray content = test::compressibleBytes(6 * MebiByte);
        const QByteArray zip = test::ZipBuilder().addDeflated("big.bin", content).build();
        QVERIFY(zip.size() < content.size() / 2);
        const auto reader = test::openArchiveBytes(zip, config);
        QVERIFY(reader.ok());

        {
            // Front to back: one pass, no restarts, the index grows on the way.
            auto opened = reader->openEntry(QStringLiteral("big.bin"));
            QVERIFY(opened.ok());
            QCOMPARE(test::sha256(opened.value()->readAll()), test::sha256(content));
            const auto diagnostics = diagnosticsOf(*opened.value());
            QCOMPARE(diagnostics.decodedBytes, qint64(content.size()));
            QCOMPARE(diagnostics.decoderRestarts, 0);
            QVERIFY2(diagnostics.seekIndexPoints >= 4 && diagnostics.seekIndexPoints <= 16,
                     qPrintable(QString::number(diagnostics.seekIndexPoints)));
            QVERIFY(diagnostics.peakBufferedBytes <= memoryBound);
        }
        {
            // The end first, then all over the place.
            auto opened = reader->openEntry(QStringLiteral("big.bin"));
            QVERIFY(opened.ok());
            QIODevice &device = *opened.value();
            QVERIFY(device.seek(device.size() - 128));
            QCOMPARE(device.read(128), content.right(128));
            QCOMPARE(diagnosticsOf(device).decodedBytes, qint64(content.size()));
            QVERIFY(device.seek(0));
            QCOMPARE(device.read(4096), content.left(4096));
            QVERIFY(randomReadsMatch(device, content, 77, 300, 20000));

            const auto before = diagnosticsOf(device);
            QVERIFY(before.peakBufferedBytes <= memoryBound);
            QVERIFY(before.seekIndexPoints <= 16);
            // With the index built, a seek decodes about a span, not the entry.
            QVERIFY(device.seek(3 * MebiByte + 12345));
            QCOMPARE(device.read(1000), content.mid(3 * MebiByte + 12345, 1000));
            const qint64 decodedForSeek = diagnosticsOf(device).decodedBytes - before.decodedBytes;
            QVERIFY2(decodedForSeek <= 3 * expectedSpan,
                     qPrintable(QString::number(decodedForSeek)));
        }
    }

    void deflatedEntriesSeekWithoutAnyBudget()
    {
        Config config;
        config.memoryBudgetBytes = 0;
        const QByteArray content = test::compressibleBytes(MebiByte, 3);
        const auto reader = test::openArchiveBytes(
            test::ZipBuilder().addDeflated("a.bin", content).build(), config);
        QVERIFY(reader.ok());
        auto opened = reader->openEntry(QStringLiteral("a.bin"));
        QVERIFY(opened.ok());
        QVERIFY(randomReadsMatch(*opened.value(), content, 5, 25, 5000));
        const auto diagnostics = diagnosticsOf(*opened.value());
        QCOMPARE(diagnostics.seekIndexPoints, 0);
        QVERIFY(diagnostics.decoderRestarts > 0);
        QVERIFY(diagnostics.peakBufferedBytes <= DeflateDevice::WorkingMemoryBytes);
    }

    void survivesHeadersThatLie()
    {
        const QByteArray content = test::compressibleBytes(1000);
        using Entry = test::ZipBuilder::Entry;

        // Stored, claiming far more bytes than the archive has.
        Entry hugeStored;
        hugeStored.name = "huge.mp3";
        hugeStored.data = "abc";
        hugeStored.zip64 = true;
        hugeStored.uncompressedSize = quint64(10 * GibiByte);
        hugeStored.compressedSize = quint64(10 * GibiByte);
        // Deflated, claiming a terabyte out of a few bytes.
        Entry bomb;
        bomb.name = "bomb.mp3";
        bomb.data = test::rawDeflate(content);
        bomb.method = 8;
        bomb.zip64 = true;
        bomb.uncompressedSize = quint64(1024 * GibiByte);
        // Deflated, claiming more than the stream produces.
        Entry tooLong;
        tooLong.name = "long.mp3";
        tooLong.data = test::rawDeflate(content);
        tooLong.method = 8;
        tooLong.uncompressedSize = 5000;
        // Stored, with two different sizes.
        Entry twoSizes;
        twoSizes.name = "sizes.mp3";
        twoSizes.data = "abcdef";
        twoSizes.uncompressedSize = 3;

        const auto reader = test::openArchiveBytes(test::ZipBuilder()
                                                       .add(hugeStored)
                                                       .add(bomb)
                                                       .add(tooLong)
                                                       .add(twoSizes)
                                                       .addStored("fine.mp3", content)
                                                       .build());
        QVERIFY2(reader.ok(), reader.ok() ? "" : qPrintable(reader.error().message));
        QCOMPARE(reader->entry(QStringLiteral("huge.mp3"))->sizeBytes, 10 * GibiByte);
        QCOMPARE(reader->openEntry(QStringLiteral("huge.mp3")).error().code, ErrorCode::Corrupt);
        QCOMPARE(reader->openEntry(QStringLiteral("bomb.mp3")).error().code,
                 ErrorCode::Unsupported);
        QCOMPARE(reader->openEntry(QStringLiteral("sizes.mp3")).error().code, ErrorCode::Corrupt);

        auto opened = reader->openEntry(QStringLiteral("long.mp3"));
        QVERIFY(opened.ok());
        QIODevice &device = *opened.value();
        QByteArray buffer(5000, '\0');
        QCOMPARE(device.read(buffer.data(), buffer.size()), qint64(-1));
        QCOMPARE(lastErrorOf(device)->code, ErrorCode::Corrupt);
        QVERIFY(device.seek(0)); // What really is there still reads.
        QCOMPARE(device.read(1000), content);

        auto fine = reader->openEntry(QStringLiteral("fine.mp3"));
        QVERIFY(fine.ok());
        QCOMPARE(fine.value()->readAll(), content);

        // A directory that claims more entries than it has room for.
        test::ZipBuilder overcounted;
        overcounted.addStored("a.mp3", "a");
        overcounted.claimedEntryCount = 60000;
        QCOMPARE(test::openArchiveBytes(overcounted.build()).error().code, ErrorCode::Corrupt);

        // More entries than the configured limit.
        Config strict;
        strict.maxEntryCount = 2;
        const QByteArray three = test::ZipBuilder()
                                     .addStored("a.mp3", "a")
                                     .addStored("b.mp3", "b")
                                     .addStored("c.mp3", "c")
                                     .build();
        QCOMPARE(test::openArchiveBytes(three, strict).error().code, ErrorCode::Unsupported);
        QVERIFY(test::openArchiveBytes(three).ok());
    }

    void keepsOnlyTheBudgetOfAStreamedEntry()
    {
        if (!isFormatSupported(ArchiveFormat::Tar))
            QSKIP("This build cannot read tar archives");
        constexpr qint64 ChunkBytes = 64 * KibiByte; // StreamDevice decodes in chunks of this size.
        Config config;
        config.memoryBudgetBytes = 128 * KibiByte;
        config.maxRedecodeBytes = 0;
        const QByteArray big = test::noiseBytes(MebiByte);
        const auto reader =
            test::openArchiveBytes(tarArchive({{"small.txt", "hello"}, {"big.mp3", big}}), config,
                                   QStringLiteral("book.tar"));
        QVERIFY2(reader.ok(), reader.ok() ? "" : qPrintable(reader.error().message));
        QCOMPARE(reader->entries().size(), 2);
        QVERIFY(!reader->entry(QStringLiteral("big.mp3"))->hasCheapRandomAccess);

        auto opened = reader->openEntry(QStringLiteral("big.mp3"));
        QVERIFY(opened.ok());
        QIODevice &device = *opened.value();
        QCOMPARE(device.read(1000), big.left(1000));
        // Forwards: decode and discard.
        QVERIFY(device.seek(900'000));
        QCOMPARE(device.read(5000), big.mid(900'000, 5000));
        // Backwards within what is kept.
        QVERIFY(device.seek(850'000));
        QCOMPARE(device.read(100), big.mid(850'000, 100));
        // Backwards beyond it: a clean refusal, and the device stays usable.
        // (Position 0 itself would be allowed: in a plain tar getting back
        // to the start of an entry costs no decoding.)
        QVERIFY(!device.seek(1000));
        QCOMPARE(lastErrorOf(device)->code, ErrorCode::Unsupported);
        QCOMPARE(device.pos(), qint64(850'100));
        QCOMPARE(device.read(10), big.mid(850'100, 10));
        QVERIFY(!lastErrorOf(device).has_value());
        QCOMPARE(device.readAll(), big.mid(850'110));

        const auto diagnostics = diagnosticsOf(device);
        QVERIFY2(diagnostics.peakBufferedBytes <= config.memoryBudgetBytes + ChunkBytes,
                 qPrintable(QString::number(diagnostics.peakBufferedBytes)));
        QVERIFY(diagnostics.bufferedBytes <= config.memoryBudgetBytes);

        // With re-decoding allowed, the same seek starts over instead.
        config.maxRedecodeBytes = MebiByte;
        const auto again =
            test::openArchiveBytes(tarArchive({{"small.txt", "hello"}, {"big.mp3", big}}), config,
                                   QStringLiteral("book.tar"));
        QVERIFY(again.ok());
        auto restarted = again->openEntry(QStringLiteral("big.mp3"));
        QVERIFY(restarted.ok());
        QVERIFY(restarted.value()->seek(big.size() - 128));
        QCOMPARE(restarted.value()->read(128), big.right(128));
        QVERIFY(restarted.value()->seek(0));
        QCOMPARE(restarted.value()->read(1000), big.left(1000));
        QCOMPARE(diagnosticsOf(*restarted.value()).decoderRestarts, 1);

        // An entry that fits the budget seeks freely.
        auto small = reader->openEntry(QStringLiteral("small.txt"));
        QVERIFY(small.ok());
        QCOMPARE(small.value()->readAll(), QByteArrayLiteral("hello"));
        QVERIFY(small.value()->seek(1));
        QCOMPARE(small.value()->read(3), QByteArrayLiteral("ell"));
    }

    void refusesEncryptedArchives()
    {
        if (!test::hasTool(QStringLiteral("zip")))
            QSKIP("The zip tool is not installed");
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        QVERIFY(test::writeFile(temp.filePath(QStringLiteral("01.mp3")), test::noiseBytes(5000)));
        QVERIFY(test::runTool(QStringLiteral("zip"),
                              {QStringLiteral("-q"), QStringLiteral("-P"), QStringLiteral("secret"),
                               QStringLiteral("locked.zip"), QStringLiteral("01.mp3")},
                              temp.path()));
        const auto zip = test::openArchiveFile(temp.filePath(QStringLiteral("locked.zip")));
        QVERIFY(zip.ok());
        QVERIFY(zip->entry(QStringLiteral("01.mp3"))->isEncrypted);
        QCOMPARE(zip->openEntry(QStringLiteral("01.mp3")).error().code,
                 ErrorCode::PermissionDenied);

        if (!test::hasTool(QStringLiteral("7z")) || !isFormatSupported(ArchiveFormat::SevenZip))
            return;
        const QStringList quiet = {QStringLiteral("-bso0"), QStringLiteral("-bsp0")};
        QVERIFY(
            test::runTool(QStringLiteral("7z"),
                          QStringList{QStringLiteral("a"), QStringLiteral("-psecret")} + quiet
                              + QStringList{QStringLiteral("locked.7z"), QStringLiteral("01.mp3")},
                          temp.path()));
        const auto sevenZip = test::openArchiveFile(temp.filePath(QStringLiteral("locked.7z")));
        QVERIFY(sevenZip.ok());
        QVERIFY(sevenZip->entry(QStringLiteral("01.mp3"))->isEncrypted);
        QCOMPARE(sevenZip->openEntry(QStringLiteral("01.mp3")).error().code,
                 ErrorCode::PermissionDenied);

        QVERIFY(test::runTool(
            QStringLiteral("7z"),
            QStringList{QStringLiteral("a"), QStringLiteral("-psecret"), QStringLiteral("-mhe=on")}
                + quiet + QStringList{QStringLiteral("hidden.7z"), QStringLiteral("01.mp3")},
            temp.path()));
        const auto hidden = test::openArchiveFile(temp.filePath(QStringLiteral("hidden.7z")));
        QVERIFY(!hidden.ok());
        QCOMPARE(hidden.error().code, ErrorCode::PermissionDenied);
    }

    void readsNonAsciiNamesInSevenZip()
    {
        if (!test::hasTool(QStringLiteral("7z")) || !isFormatSupported(ArchiveFormat::SevenZip))
            QSKIP("Needs the 7z tool and 7z support");
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString name = QString::fromUtf8("Größe – 01.mp3");
        QVERIFY(test::writeFile(temp.filePath(name), "data"));
        QVERIFY(
            test::runTool(QStringLiteral("7z"),
                          {QStringLiteral("a"), QStringLiteral("-bso0"), QStringLiteral("-bsp0"),
                           QStringLiteral("names.7z"), QStringLiteral("*.mp3")},
                          temp.path()));
        const auto reader = test::openArchiveFile(temp.filePath(QStringLiteral("names.7z")));
        QVERIFY(reader.ok());
        QCOMPARE(reader->entries().size(), 1);
        if (reader->entries().constFirst().path != name)
            QSKIP("The 7z tool stored a mangled name (it depends on the locale)");
        auto opened = reader->openEntry(name);
        QVERIFY(opened.ok());
        QCOMPARE(opened.value()->readAll(), QByteArrayLiteral("data"));
    }

    void readsNonAsciiNamesWhateverTheLocale()
    {
        // This test has no QCoreApplication, so the process locale is "C".
        if (!isFormatSupported(ArchiveFormat::Tar))
            QSKIP("This build cannot read tar archives");
        const QString path = QString::fromUtf8("Bücher/Größe – 01 Überraschung.mp3");
        const auto reader = test::openArchiveBytes(tarArchive({{path.toUtf8(), "data"}}), {},
                                                   QStringLiteral("unicode.tar"));
        QVERIFY2(reader.ok(), reader.ok() ? "" : qPrintable(reader.error().message));
        QCOMPARE(reader->entries().size(), 1);
        QCOMPARE(reader->entries().constFirst().path, path);
        auto opened = reader->openEntry(path);
        QVERIFY(opened.ok());
        QCOMPARE(opened.value()->readAll(), QByteArrayLiteral("data"));
    }
};

QTEST_APPLESS_MAIN(TestArchiveReader)
#include "tst_archivereader.moc"
