// SPDX-License-Identifier: MIT
#include "TestFixtures.h"

#include <akroa/metadata/TagReader.h>

#include <QBuffer>
#include <QCryptographicHash>
#include <QFile>
#include <QtTest>

using namespace akroa;
using namespace akroa::metadata;
using namespace akroa::metadata::testing;
using namespace Qt::StringLiterals;

namespace {

constexpr qint64 ToleranceMs = 150;

Result<FileTags> readFile(const QString &relative)
{
    QFile file(fixture(relative));
    if (!file.open(QIODevice::ReadOnly))
        return makeError(ErrorCode::NotFound, relative);
    return TagReader::read(file, QFileInfo(relative).fileName());
}

Result<FileTags> readBytes(const QByteArray &bytes, const QString &name)
{
    QByteArray copy = bytes;
    QBuffer buffer(&copy);
    buffer.open(QIODevice::ReadOnly);
    return TagReader::read(buffer, name);
}

QStringList titles(const QList<Chapter> &chapters)
{
    QStringList out;
    for (const Chapter &c : chapters)
        out.append(c.title);
    return out;
}

/// Deterministic pseudo-random bytes (no dependency on QRandomGenerator seeding).
QByteArray noise(qsizetype size)
{
    QByteArray out(size, '\0');
    quint32 state = 0x2545F491;
    for (char &c : out) {
        state = state * 1664525u + 1013904223u;
        c = char(state >> 24);
    }
    return out;
}

void verifyTimeMachineChapters(const FileTags &tags)
{
    QCOMPARE(titles(tags.chapters),
             (QStringList{u"Introduction"_s, u"The Machine"_s, u"The Time Traveller Returns"_s}));
    QCOMPARE(tags.chapters.at(0).startMs, 0);
    QVERIFY(qAbs(tags.chapters.at(1).startMs - 2000) <= ToleranceMs);
    QVERIFY(qAbs(tags.chapters.at(2).startMs - 4500) <= ToleranceMs);
    QCOMPARE(tags.chapters.at(0).endMs, tags.chapters.at(1).startMs);
    QVERIFY(qAbs(tags.chapters.last().endMs - tags.durationMs) <= ToleranceMs);
    for (const Chapter &c : tags.chapters)
        QCOMPARE(c.source, ChapterSource::Embedded);
}

void verifyCover(const FileTags &tags)
{
    QVERIFY(!tags.pictures.isEmpty());
    const EmbeddedPicture &cover = tags.pictures.at(tags.preferredPictureIndex());
    QCOMPARE(cover.mimeType, u"image/jpeg"_s);
    QVERIFY(cover.data.startsWith("\xFF\xD8"));
    QCOMPARE(cover.widthPx, 240);
    QCOMPARE(cover.heightPx, 240);
}

} // namespace

class TagReaderTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void readsId3v23TagsOfAFolderBookTrack()
    {
        const Result<FileTags> r =
            readFile(u"media/folder-book/Jane Austen - Pride and Prejudice/01 - Chapter 1.mp3"_s);
        QVERIFY2(r.ok(), qPrintable(r.ok() ? QString() : r.error().message));
        const FileTags &t = r.value();
        QCOMPARE(t.container, AudioContainer::Mpeg);
        QCOMPARE(t.id3v2MajorVersion, 3);
        QVERIFY(t.tagFormat.startsWith(u"ID3v2.3"_s));
        QCOMPARE(t.title, u"Chapter 1"_s);
        QCOMPARE(t.album, u"Pride and Prejudice"_s);
        QCOMPARE(t.authors, QStringList{u"Jane Austen"_s});
        QCOMPARE(t.authorBasis, AuthorBasis::AlbumArtist);
        QCOMPARE(t.narrators, QStringList{u"Karen Savage"_s});
        QCOMPARE(t.narratorBasis, NarratorBasis::Composer);
        QCOMPARE(t.genres, QStringList{u"Audiobook"_s});
        QVERIFY(t.audiobookHint);
        QCOMPARE(t.year, 1813);
        QCOMPARE(t.trackNumber, 1);
        QCOMPARE(t.trackTotal, 3);
        QVERIFY(qAbs(t.durationMs - 2000) <= ToleranceMs);
        QCOMPARE(t.sampleRateHz, 22050);
        QCOMPARE(t.channels, 1);
        QVERIFY(t.bitrateKbps > 0);
        QVERIFY(t.chapters.isEmpty());
        QCOMPARE(t.chapterKind, ChapterKind::None);
        QVERIFY(t.pictures.isEmpty());
        QCOMPARE(t.rawValues(u"TCOM"_s), QStringList{u"Karen Savage"_s});
    }

    void readsMp4ChaptersAndCoverOfAnM4b()
    {
        const Result<FileTags> r = readFile(u"media/single/The Time Machine.m4b"_s);
        QVERIFY(r.ok());
        const FileTags &t = r.value();
        QCOMPARE(t.container, AudioContainer::Mp4);
        QCOMPARE(t.title, u"The Time Machine"_s);
        QCOMPARE(t.album, u"The Time Machine"_s);
        QCOMPARE(t.authors, QStringList{u"H. G. Wells"_s});
        QCOMPARE(t.narrators, QStringList{u"Mark Nelson"_s});
        QCOMPARE(t.narratorBasis, NarratorBasis::Composer);
        QCOMPARE(t.genres, QStringList{u"Science Fiction"_s});
        QCOMPARE(t.year, 1895);
        QCOMPARE(t.description, u"Synthetic test fixture"_s);
        QVERIFY(t.audiobookHint); // .m4b
        QVERIFY(qAbs(t.durationMs - 6000) <= ToleranceMs);
        // TagLib 1.13 has no MP4 chapter API; Akroa reads the QuickTime
        // chapter track itself (and falls back to Nero chpl).
        QCOMPARE(t.chapterKind, ChapterKind::Mp4QuickTime);
        verifyTimeMachineChapters(t);
        verifyCover(t);
        QCOMPARE(t.pictures.first().pictureType, EmbeddedPicture::Untyped);
    }

    void readsId3ChapFramesAndFrontCover()
    {
        const Result<FileTags> r = readFile(u"media/single/The Time Machine (chapters).mp3"_s);
        QVERIFY(r.ok());
        const FileTags &t = r.value();
        QCOMPARE(t.chapterKind, ChapterKind::Id3Chap);
        verifyTimeMachineChapters(t);
        verifyCover(t);
        QCOMPARE(t.pictures.at(t.preferredPictureIndex()).pictureType, EmbeddedPicture::FrontCover);
        QCOMPARE(t.authors, QStringList{u"H. G. Wells"_s});
        QCOMPARE(t.narrators, QStringList{u"Mark Nelson"_s});
        QCOMPARE(t.description, u"Synthetic test fixture"_s);
    }

    void readsEveryFixtureFormat_data()
    {
        QTest::addColumn<QString>("file");
        QTest::addColumn<AudioContainer>("container");
        QTest::newRow("mp3") << u"sample.mp3"_s << AudioContainer::Mpeg;
        QTest::newRow("m4a") << u"sample.m4a"_s << AudioContainer::Mp4;
        QTest::newRow("ogg") << u"sample.ogg"_s << AudioContainer::OggVorbis;
        QTest::newRow("opus") << u"sample.opus"_s << AudioContainer::OggOpus;
        QTest::newRow("flac") << u"sample.flac"_s << AudioContainer::Flac;
        QTest::newRow("wav") << u"sample.wav"_s << AudioContainer::Wav;
        QTest::newRow("wma") << u"sample.wma"_s << AudioContainer::Asf;
        QTest::newRow("mka") << u"sample.mka"_s << AudioContainer::Matroska;
    }

    void readsEveryFixtureFormat()
    {
        QFETCH(QString, file);
        QFETCH(AudioContainer, container);
        QFile f(fixture(u"media/formats/"_s + file));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(TagReader::detectContainer(f, file), container);
        const Result<FileTags> r = TagReader::read(f, file);
        if (container == AudioContainer::Matroska && !TagReader::isMatroskaSupported()) {
            QVERIFY(!r.ok());
            QCOMPARE(r.error().code, ErrorCode::Unsupported);
            return;
        }
        QVERIFY2(r.ok(), qPrintable(r.ok() ? QString() : r.error().message));
        const FileTags &t = r.value();
        QCOMPARE(t.container, container);
        QCOMPARE(t.title, u"Format sample"_s);
        QCOMPARE(t.album, u"Format Samples"_s);
        // Tagged before the project was renamed (ADR-030); kept byte-identical.
        QVERIFY2(t.authors == QStringList{u"Dogear Tests"_s}, qPrintable(t.authors.join(u'|')));
        QCOMPARE(t.authorBasis, AuthorBasis::Artist);
        QVERIFY2(qAbs(t.durationMs - 1000) <= ToleranceMs,
                 qPrintable(QString::number(t.durationMs)));
        QVERIFY(t.sampleRateHz > 0);
        QCOMPARE(t.channels, 1);
    }

    void readsThroughANonFileDevice()
    {
        const QByteArray bytes = readFixture(u"media/single/The Time Machine.m4b"_s);
        QVERIFY(!bytes.isEmpty());
        const Result<FileTags> r = readBytes(bytes, u"The Time Machine.m4b"_s);
        QVERIFY(r.ok());
        verifyTimeMachineChapters(r.value());
        verifyCover(r.value());
    }

    void readsLibriVoxEntriesInsideAZip()
    {
        const auto entries = storedZipEntries(
            readFixture(u"media/librivox/prideandprejudice_1005_librivox_64kb_mp3.zip"_s));
        QCOMPARE(entries.size(), 2);
        const Result<FileTags> r = readBytes(entries.first().second, entries.first().first);
        QVERIFY(r.ok());
        const FileTags &t = r.value();
        QCOMPARE(t.id3v2MajorVersion, 3);
        QCOMPARE(t.genres, QStringList{u"Speech"_s});
        QCOMPARE(t.album, u"Pride and Prejudice (version 3)"_s);
        QCOMPARE(t.authors, QStringList{u"Jane Austen"_s});
        QVERIFY(t.narrators.isEmpty());
        QVERIFY(t.description.contains(u"LibriVox"_s));
        QCOMPARE(t.trackNumber, 1);
    }

    void neverWritesToTheFile()
    {
        const QString path = fixture(u"media/single/The Time Machine (chapters).mp3"_s);
        const QByteArray before =
            QCryptographicHash::hash(readFixture(u"media/single/The Time Machine (chapters).mp3"_s),
                                     QCryptographicHash::Sha256);
        const QDateTime modified = QFileInfo(path).lastModified();
        QVERIFY(readFile(u"media/single/The Time Machine (chapters).mp3"_s).ok());
        QCOMPARE(
            QCryptographicHash::hash(readFixture(u"media/single/The Time Machine (chapters).mp3"_s),
                                     QCryptographicHash::Sha256),
            before);
        QCOMPARE(QFileInfo(path).lastModified(), modified);
    }

    void rejectsUnusableDevices()
    {
        QBuffer closed;
        QCOMPARE(TagReader::read(closed, u"x.mp3"_s).error().code, ErrorCode::InvalidArgument);
        QByteArray empty;
        QBuffer buffer(&empty);
        buffer.open(QIODevice::ReadOnly);
        QVERIFY(!TagReader::read(buffer, u"x.mp3"_s).ok());
    }

    void randomBytesGiveAnErrorNotACrash_data()
    {
        QTest::addColumn<QString>("name");
        for (const QString &name : {u"x.mp3"_s, u"x.m4b"_s, u"x.flac"_s, u"x.ogg"_s, u"x.opus"_s,
                                    u"x.wav"_s, u"x.wma"_s, u"x.ape"_s, u"x.bin"_s})
            QTest::newRow(qPrintable(name)) << name;
    }

    void randomBytesGiveAnErrorNotACrash()
    {
        QFETCH(QString, name);
        const Result<FileTags> r = readBytes(noise(8192), name);
        QVERIFY(!r.ok());
    }

    void truncatedFilesGiveAnErrorNotACrash_data()
    {
        QTest::addColumn<QString>("file");
        QTest::newRow("m4b") << u"media/single/The Time Machine.m4b"_s;
        QTest::newRow("chap mp3") << u"media/single/The Time Machine (chapters).mp3"_s;
        QTest::newRow("id3 mp3")
            << u"media/folder-book/Jane Austen - Pride and Prejudice/02 - Chapter 2.mp3"_s;
        QTest::newRow("flac") << u"media/formats/sample.flac"_s;
        QTest::newRow("ogg") << u"media/formats/sample.ogg"_s;
        QTest::newRow("wma") << u"media/formats/sample.wma"_s;
        QTest::newRow("wav") << u"media/formats/sample.wav"_s;
    }

    void truncatedFilesGiveAnErrorNotACrash()
    {
        QFETCH(QString, file);
        const QByteArray bytes = readFixture(file);
        const QString name = QFileInfo(file).fileName();
        QVERIFY(!readBytes(bytes.left(64), name).ok());
        // Cut anywhere: must never crash; partial results are allowed but sane.
        for (const qsizetype cut :
             {bytes.size() / 7, bytes.size() / 3, bytes.size() / 2, bytes.size() - 1}) {
            const Result<FileTags> r = readBytes(bytes.left(cut), name);
            if (r.ok()) {
                QVERIFY(r.value().durationMs >= 0);
                for (const Chapter &c : r.value().chapters)
                    QVERIFY(c.endMs >= c.startMs);
            }
        }
        // Corrupt the middle of the file as well.
        QByteArray corrupt = bytes;
        const QByteArray junk = noise(qMin<qsizetype>(512, corrupt.size() / 2));
        corrupt.replace(corrupt.size() / 4, junk.size(), junk);
        (void)readBytes(corrupt, name);
    }
};

QTEST_GUILESS_MAIN(TagReaderTest)
#include "tst_tagreader.moc"
