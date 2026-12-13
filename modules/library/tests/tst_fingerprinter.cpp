// SPDX-License-Identifier: GPL-3.0-or-later
#include "LibraryTestSupport.h"

#include <dogear/containers/ArchiveReader.h>
#include <dogear/library/Fingerprinter.h>

#include <QBuffer>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QtEndian>
#include <QtTest>

using namespace dogear;
using namespace dogear::library;
using namespace Qt::StringLiterals;

namespace {

constexpr qint64 AudioBytes = 300'000;
const QString BookFolder = u"Jane Austen - Pride and Prejudice"_s;

QByteArray audio(quint32 seed = 42)
{
    QByteArray bytes(AudioBytes, Qt::Uninitialized);
    QRandomGenerator generator(seed);
    for (char &b : bytes)
        b = char(generator.bounded(256));
    return bytes;
}

QByteArray id3v2(int payloadBytes, char fill)
{
    QByteArray tag("ID3\x03\x00\x00", 6);
    for (const int shift : {21, 14, 7, 0})
        tag.append(char((payloadBytes >> shift) & 0x7f));
    return tag + QByteArray(payloadBytes, fill);
}

QByteArray atom(const char *type, const QByteArray &payload)
{
    QByteArray header(4, '\0');
    qToBigEndian(quint32(payload.size() + 8), header.data());
    return header + QByteArray(type, 4) + payload;
}

QString fingerprintOf(const QByteArray &bytes,
                      qint64 sampleBytes = Fingerprinter::DefaultSampleBytes)
{
    QBuffer buffer;
    buffer.setData(bytes);
    buffer.open(QIODevice::ReadOnly);
    auto fp = Fingerprinter(sampleBytes).track(buffer);
    return fp ? fp.value() : QString();
}

} // namespace

class TestFingerprinter : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void sameAudioLooseAndInsideArchives_data();
    void sameAudioLooseAndInsideArchives();
    void retaggingMp3KeepsTheFingerprint();
    void flacAndMp4MetadataDoNotCount();
    void differentAudioGivesADifferentFingerprint();
    void bookFingerprintIgnoresTrackOrder();
};

void TestFingerprinter::sameAudioLooseAndInsideArchives_data()
{
    QTest::addColumn<qint64>("sampleBytes");
    QTest::newRow("default samples (whole file)") << Fingerprinter::DefaultSampleBytes;
    QTest::newRow("1 KiB samples (three samples)") << qint64(1024);
}

void TestFingerprinter::sameAudioLooseAndInsideArchives()
{
    QFETCH(qint64, sampleBytes);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString media = test::mediaFixtures();
    QVERIFY(test::copyTree(media + u"/folder-book/"_s + BookFolder, dir.filePath(BookFolder)));
    const QStringList archives{u"pride-stored.zip"_s, u"pride-deflated.zip"_s, u"pride.7z"_s,
                               u"pride.tar.gz"_s};
    for (const QString &name : archives)
        QVERIFY(test::copyFile(media + u"/archives/"_s + name, dir.filePath(name)));
    const test::TreeSnapshot before = test::snapshot(dir.path());

    const Fingerprinter fingerprinter(sampleBytes);
    for (const QString &track :
         {u"01 - Chapter 1.mp3"_s, u"02 - Chapter 2.mp3"_s, u"03 - Chapter 3.mp3"_s}) {
        QFile loose(dir.filePath(BookFolder + QLatin1Char('/') + track));
        QVERIFY(loose.open(QIODevice::ReadOnly));
        const auto expected = fingerprinter.track(loose);
        QVERIFY(expected);
        QVERIFY(expected->startsWith(u"t1-"_s));
        for (const QString &name : archives) {
            auto file = std::make_unique<QFile>(dir.filePath(name));
            QVERIFY(file->open(QIODevice::ReadOnly));
            auto reader = containers::ArchiveReader::open(std::move(file), {}, name);
            QVERIFY2(reader, qPrintable(name));
            auto entry = reader->openEntry(BookFolder + QLatin1Char('/') + track);
            QVERIFY2(entry, qPrintable(name));
            const auto actual = fingerprinter.track(*entry.value());
            QVERIFY(actual);
            QCOMPARE(actual.value(), expected.value());
        }
    }
    QVERIFY(test::sameTree(before, test::snapshot(dir.path())));
}

void TestFingerprinter::retaggingMp3KeepsTheFingerprint()
{
    const QByteArray sound = audio();
    QByteArray id3v1("TAG");
    id3v1.append(QByteArray(125, 'x'));
    const QString original = fingerprintOf(id3v2(1000, 'a') + sound + id3v1);
    QVERIFY(!original.isEmpty());
    QCOMPARE(fingerprintOf(id3v2(70'000, 'b') + sound), original);
    QCOMPARE(fingerprintOf(sound), original);
}

void TestFingerprinter::flacAndMp4MetadataDoNotCount()
{
    const QByteArray sound = audio();
    const QByteArray streamInfo = QByteArray("\x80\x00\x00\x22", 4) + QByteArray(34, 's');
    const QByteArray info = QByteArray("\x00\x00\x00\x22", 4) + QByteArray(34, 's');
    const QByteArray comment = QByteArray("\x84\x00\x01\x00", 4) + QByteArray(256, 'c');
    QCOMPARE(fingerprintOf("fLaC" + info + comment + sound),
             fingerprintOf("fLaC" + streamInfo + sound));

    const QByteArray ftyp = atom("ftyp", "M4B \x00\x00\x02\x00");
    const QString mdatFirst =
        fingerprintOf(ftyp + atom("mdat", sound) + atom("moov", QByteArray(300, 'm')));
    QCOMPARE(fingerprintOf(ftyp + atom("moov", QByteArray(900, 'n')) + atom("mdat", sound)),
             mdatFirst);
    QCOMPARE(fingerprintOf(sound), mdatFirst);
}

void TestFingerprinter::differentAudioGivesADifferentFingerprint()
{
    QByteArray sound = audio();
    const QString original = fingerprintOf(sound);
    sound[AudioBytes / 2] = char(sound.at(AudioBytes / 2) ^ 0x01);
    QVERIFY(fingerprintOf(sound) != original);
    QVERIFY(fingerprintOf(audio(7)) != original);
    QVERIFY(fingerprintOf(sound.left(AudioBytes - 1)) != original);
}

void TestFingerprinter::bookFingerprintIgnoresTrackOrder()
{
    const QString a = Fingerprinter::book({u"t1-a"_s, u"t1-b"_s, u"t1-c"_s});
    QVERIFY(a.startsWith(u"b1-"_s));
    QCOMPARE(Fingerprinter::book({u"t1-c"_s, u"t1-a"_s, u"t1-b"_s}), a);
    QVERIFY(Fingerprinter::book({u"t1-a"_s, u"t1-b"_s}) != a);
}

QTEST_GUILESS_MAIN(TestFingerprinter)
#include "tst_fingerprinter.moc"
