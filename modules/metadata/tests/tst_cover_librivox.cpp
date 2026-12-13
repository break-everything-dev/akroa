// SPDX-License-Identifier: GPL-3.0-or-later
#include "TestFixtures.h"

#include <dogear/metadata/CoverSelector.h>
#include <dogear/metadata/LibriVoxRecognizer.h>
#include <dogear/metadata/TagReader.h>

#include <QBuffer>
#include <QImageReader>
#include <QtTest>

using namespace dogear;
using namespace dogear::metadata;
using namespace dogear::metadata::testing;
using namespace Qt::StringLiterals;

namespace {

ImageFile image(const QString &path, int width, int height, qint64 sizeBytes = 50000)
{
    return ImageFile{path, sizeBytes, width, height};
}

QStringList paths(const QList<CoverCandidate> &candidates)
{
    QStringList out;
    for (const CoverCandidate &c : candidates)
        out.append(c.kind == CoverCandidate::Kind::Embedded ? u"<embedded>"_s : c.relativePath);
    return out;
}

FileTags tagsOf(const QByteArray &bytes, const QString &name)
{
    QByteArray copy = bytes;
    QBuffer buffer(&copy);
    buffer.open(QIODevice::ReadOnly);
    const Result<FileTags> r = TagReader::read(buffer, name);
    return r.ok() ? r.value() : FileTags{};
}

const QString LibriVoxZip = u"media/librivox/prideandprejudice_1005_librivox_64kb_mp3.zip"_s;

} // namespace

class CoverAndLibriVoxTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    // --- covers -----------------------------------------------------------------

    void folderBookUsesItsCoverJpg()
    {
        const QString path = u"media/folder-book/Jane Austen - Pride and Prejudice/cover.jpg"_s;
        QImageReader reader(fixture(path));
        const QSize size = reader.size();
        QCOMPARE(size, QSize(240, 240));
        CoverQuery query;
        query.folderName = u"Jane Austen - Pride and Prejudice"_s;
        query.audioFiles = {u"01 - Chapter 1.mp3"_s};
        query.images = {
            ImageFile{u"cover.jpg"_s, readFixture(path).size(), size.width(), size.height()}};
        const QList<CoverCandidate> ranked = CoverSelector::rank(query);
        QCOMPARE(paths(ranked), QStringList{u"cover.jpg"_s});
        QCOMPARE(ranked.first().step, 3);
    }

    void followsTheNamePrecedence()
    {
        CoverQuery query;
        query.folderName = u"Emma"_s;
        query.images = {image(u"random.png"_s, 600, 600), image(u"folder.jpg"_s, 500, 500),
                        image(u"Emma.jpg"_s, 500, 500),   image(u"Front.png"_s, 500, 500),
                        image(u"COVER.jpg"_s, 500, 500),  image(u"cover-2.jpg"_s, 500, 500)};
        QCOMPARE(paths(CoverSelector::rank(query)),
                 (QStringList{u"COVER.jpg"_s, u"folder.jpg"_s, u"Front.png"_s, u"Emma.jpg"_s,
                              u"cover-2.jpg"_s, u"random.png"_s}));
    }

    void neverAutoPicksBackCoversUnlessAlone()
    {
        CoverQuery query;
        query.images = {image(u"back.jpg"_s, 600, 600), image(u"cover.jpg"_s, 400, 400),
                        image(u"cd-label.jpg"_s, 600, 600)};
        QCOMPARE(paths(CoverSelector::rank(query)), QStringList{u"cover.jpg"_s});
        query.images = {image(u"back.jpg"_s, 600, 600)};
        QCOMPARE(paths(CoverSelector::rank(query)), QStringList{u"back.jpg"_s});
    }

    void prefersLargerSameStemAndSkipsTinyImages()
    {
        CoverQuery query;
        query.images = {image(u"cover.jpg"_s, 300, 300), image(u"cover.png"_s, 600, 600),
                        image(u"folder.jpg"_s, 50, 50), image(u"thumb.jpg"_s, 0, 0, 1200)};
        QCOMPARE(paths(CoverSelector::rank(query)), (QStringList{u"cover.png"_s, u"cover.jpg"_s}));
    }

    void largeEmbeddedFrontCoverBeatsASmallSidecar()
    {
        CoverQuery query;
        query.audioFiles = {u"01.mp3"_s};
        query.images = {image(u"folder.jpg"_s, 200, 200)};
        query.embedded = {EmbeddedCover{0, 0, EmbeddedPicture::FrontCover, 600, 600, 90000}};
        QCOMPARE(paths(CoverSelector::rank(query)),
                 (QStringList{u"<embedded>"_s, u"folder.jpg"_s}));
        query.embedded.first().pictureType = EmbeddedPicture::Other;
        QCOMPARE(paths(CoverSelector::rank(query)),
                 (QStringList{u"folder.jpg"_s, u"<embedded>"_s}));
    }

    void sharedFolderUsesPerFileSidecarsOnly()
    {
        CoverQuery query;
        query.sharedFolder = true;
        query.audioFiles = {u"Dracula.m4b"_s};
        query.images = {image(u"cover.jpg"_s, 500, 500), image(u"Dracula-cover.jpg"_s, 500, 500),
                        image(u"Dracula.jpg"_s, 500, 500)};
        QCOMPARE(paths(CoverSelector::rank(query)),
                 (QStringList{u"Dracula.jpg"_s, u"Dracula-cover.jpg"_s}));
    }

    void embeddedPicturesComeFromTheFirstFileThatHasOne()
    {
        const FileTags chap = tagsOf(readFixture(u"media/single/The Time Machine (chapters).mp3"_s),
                                     u"The Time Machine (chapters).mp3"_s);
        CoverQuery query;
        query.audioFiles = {u"a.mp3"_s, u"b.mp3"_s};
        query.embedded = CoverSelector::embeddedCovers({FileTags{}, chap});
        const QList<CoverCandidate> ranked = CoverSelector::rank(query);
        QCOMPARE(ranked.size(), qsizetype(1));
        QCOMPARE(ranked.first().kind, CoverCandidate::Kind::Embedded);
        QCOMPARE(ranked.first().fileIndex, 1);
        QCOMPARE(ranked.first().pictureIndex, chap.preferredPictureIndex());
        QCOMPARE(ranked.first().step, 4);
    }

    void looksInDiscAndArtworkFoldersLast()
    {
        CoverQuery query;
        query.images = {image(u"Scans/cover.jpg"_s, 500, 500), image(u"CD2/cover.jpg"_s, 500, 500),
                        image(u"CD1/folder.jpg"_s, 500, 500),
                        image(u"Other/cover.jpg"_s, 500, 500)};
        QCOMPARE(paths(CoverSelector::rank(query)),
                 (QStringList{u"CD1/folder.jpg"_s, u"Scans/cover.jpg"_s}));
    }

    void declaredCoverComesFirst()
    {
        CoverQuery query;
        query.declaredCover = u"art.png"_s;
        query.images = {image(u"cover.jpg"_s, 500, 500), image(u"art.png"_s, 500, 500)};
        QCOMPARE(paths(CoverSelector::rank(query)).first(), u"art.png"_s);
    }

    // --- LibriVox -------------------------------------------------------------------

    void parsesLibriVoxFileNames()
    {
        const auto a =
            LibriVoxRecognizer::parseFileName(u"count_of_monte_cristo_001_dumas_64kb.mp3"_s);
        QVERIFY(a);
        QCOMPARE(a->slug, u"count_of_monte_cristo"_s);
        QCOMPARE(a->section, 1);
        QCOMPARE(a->authorToken, u"dumas"_s);
        QCOMPARE(a->bitrateKbps, 64);
        const auto b = LibriVoxRecognizer::parseFileName(u"omarresung_5_blanden.mp3"_s);
        QVERIFY(b);
        QCOMPARE(b->section, 5);
        QCOMPARE(b->bitrateKbps, 0);
        QVERIFY(!LibriVoxRecognizer::parseFileName(u"01 - Chapter 1.mp3"_s));
    }

    void derivesIaIdentifiersFromNames()
    {
        QCOMPARE(LibriVoxRecognizer::iaIdentifierFromName(
                     u"prideandprejudice_1005_librivox_64kb_mp3.zip"_s),
                 u"prideandprejudice_1005_librivox"_s);
        QCOMPARE(LibriVoxRecognizer::iaIdentifierFromName(u"count_monte_cristo_0711_librivox"_s),
                 u"count_monte_cristo_0711_librivox"_s);
        QCOMPARE(LibriVoxRecognizer::iaIdentifierFromName(u"Jane Austen - Pride and Prejudice"_s),
                 QString());
    }

    void recognisesTheLibriVoxZip()
    {
        LibriVoxInput input;
        input.containerName = QFileInfo(LibriVoxZip).fileName();
        for (const auto &[name, bytes] : storedZipEntries(readFixture(LibriVoxZip))) {
            input.audioFileNames.append(name);
            input.tags.append(tagsOf(bytes, name));
        }
        const LibriVoxMatch m = LibriVoxRecognizer::recognize(input);
        QVERIFY(m.isLibriVox);
        QCOMPARE(m.iaIdentifier, u"prideandprejudice_1005_librivox"_s);
        QCOMPARE(m.slug, u"prideandprejudice"_s);
        QCOMPARE(m.authorToken, u"austen"_s);
        QCOMPARE(m.sections, (QList<int>{1, 2}));
        QCOMPARE(m.matchedSignals, (QStringList{u"S3"_s, u"S4"_s, u"S5"_s}));
        QVERIFY(m.confidence >= 0.95);
        QVERIFY(m.confidence < 1.0);
    }

    void recognisesInternetArchiveMetadata()
    {
        LibriVoxInput input;
        const Result<Evidence> meta =
            SidecarParser::parseIaMeta(readFixture(u"metadata/ia_meta.xml"_s));
        QVERIFY(meta.ok());
        input.iaMeta = meta.value();
        const LibriVoxMatch m = LibriVoxRecognizer::recognize(input);
        QVERIFY(m.isLibriVox);
        QCOMPARE(m.matchedSignals, QStringList{u"S2"_s});
        QCOMPARE(m.iaIdentifier, u"example_pride_prejudice_0000_librivox"_s);
        QCOMPARE(m.librivoxUrl,
                 u"https://librivox.org/example-pride-and-prejudice-by-jane-austen/"_s);
        QCOMPARE(m.confidence, 0.98);
    }

    void matchingHashesAreCertain()
    {
        const Result<IaFileList> files =
            SidecarParser::parseIaFiles(readFixture(u"metadata/ia_files.xml"_s));
        QVERIFY(files.ok());
        LibriVoxInput input;
        input.iaFiles = files.value();
        input.md5ByFileName.insert(u"prideandprejudice_01_austen_64kb.mp3"_s,
                                   u"AA791EAA37ADBE9D5BA8178E3BA10550"_s);
        LibriVoxMatch m = LibriVoxRecognizer::recognize(input);
        QCOMPARE(m.confidence, 1.0);
        QCOMPARE(m.iaIdentifier, u"example_pride_prejudice_0000_librivox"_s);
        input.md5ByFileName.insert(u"prideandprejudice_02_austen_64kb.mp3"_s, u"00"_s);
        m = LibriVoxRecognizer::recognize(input);
        QVERIFY(!m.matchedSignals.contains(u"S1"_s));
        QVERIFY(!m.isLibriVox);
    }

    void ordinaryBooksAreNotLibriVox()
    {
        LibriVoxInput input;
        input.containerName = u"Jane Austen - Pride and Prejudice"_s;
        const QString dir = u"media/folder-book/Jane Austen - Pride and Prejudice/"_s;
        for (const QString &name : {u"01 - Chapter 1.mp3"_s, u"02 - Chapter 2.mp3"_s}) {
            input.audioFileNames.append(name);
            input.tags.append(tagsOf(readFixture(dir + name), name));
        }
        const LibriVoxMatch m = LibriVoxRecognizer::recognize(input);
        QVERIFY(!m.isLibriVox);
        QCOMPARE(m.confidence, 0.0);
        QVERIFY(m.iaIdentifier.isEmpty());
    }
};

QTEST_GUILESS_MAIN(CoverAndLibriVoxTest)
#include "tst_cover_librivox.moc"
