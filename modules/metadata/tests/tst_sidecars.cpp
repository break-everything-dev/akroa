// SPDX-License-Identifier: GPL-3.0-or-later
#include "TestFixtures.h"

#include <dogear/metadata/SidecarParser.h>

#include <QtTest>

using namespace dogear;
using namespace dogear::metadata;
using namespace dogear::metadata::testing;
using namespace Qt::StringLiterals;

namespace {

QList<qint64> starts(const QList<Chapter> &chapters)
{
    QList<qint64> out;
    for (const Chapter &c : chapters)
        out.append(c.startMs);
    return out;
}

QStringList titles(const QList<Chapter> &chapters)
{
    QStringList out;
    for (const Chapter &c : chapters)
        out.append(c.title);
    return out;
}

Evidence parsed(SidecarKind kind, const QString &file)
{
    const Result<Evidence> r = SidecarParser::parse(kind, readFixture(file), file);
    if (!r.ok()) {
        qWarning() << r.error();
        return {};
    }
    return r.value();
}

} // namespace

class SidecarParserTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void detectsKindsByNameAndContent()
    {
        QCOMPARE(SidecarParser::detect(u"metadata.json"_s), SidecarKind::AbsJson);
        QCOMPARE(SidecarParser::detect(u"content.opf"_s), SidecarKind::Opf);
        QCOMPARE(SidecarParser::detect(u"Book.NFO"_s), SidecarKind::Nfo);
        QCOMPARE(SidecarParser::detect(u"desc.txt"_s), SidecarKind::DescTxt);
        QCOMPARE(SidecarParser::detect(u"reader.txt"_s), SidecarKind::ReaderTxt);
        QCOMPARE(SidecarParser::detect(u"book.cue"_s), SidecarKind::CueSheet);
        QCOMPARE(SidecarParser::detect(u"x_meta.xml"_s), SidecarKind::IaMeta);
        QCOMPARE(SidecarParser::detect(u"x_files.xml"_s), SidecarKind::IaFiles);
        QCOMPARE(SidecarParser::detect(u"ffmetadata_chapters.txt"_s,
                                       readFixture(u"metadata/ffmetadata_chapters.txt"_s).left(16)),
                 SidecarKind::FfMetadata);
        QCOMPARE(SidecarParser::detect(u"notes.txt"_s), SidecarKind::Unknown);
    }

    void parsesAudiobookshelfJson()
    {
        const Evidence e = parsed(SidecarKind::AbsJson, u"metadata/abs_metadata.json"_s);
        QCOMPARE(e.kind, EvidenceKind::AbsJson);
        QCOMPARE(e.source, MetadataSource::Sidecar);
        QCOMPARE(e.title, u"Pride and Prejudice"_s);
        QCOMPARE(e.subtitle, u"A Novel"_s);
        QCOMPARE(e.authors, QStringList{u"Jane Austen"_s});
        QCOMPARE(e.narrators, (QStringList{u"Example Reader"_s, u"Sample Voice"_s}));
        QCOMPARE(e.series.size(), qsizetype(1));
        QCOMPARE(e.series.first().name, u"Austen Novels"_s);
        QCOMPARE(e.series.first().sequence, u"2"_s);
        QCOMPARE(e.genres, (QStringList{u"Classics"_s, u"Romance"_s}));
        QCOMPARE(e.topics, (QStringList{u"classic"_s, u"regency"_s}));
        QCOMPARE(e.year, 1813);
        QCOMPARE(e.publisher, u"Example Audio (synthetic)"_s);
        QVERIFY(e.description.startsWith(u"A synthetic description written for this fixture."_s));
        QCOMPARE(e.externalIds.value(u"isbn"_s), u"9780000000002"_s);
        QVERIFY(!e.externalIds.contains(u"asin"_s));
        QCOMPARE(e.language, u"en"_s);
        QCOMPARE(e.abridged, std::optional<bool>(false));
        QCOMPARE(starts(e.chapters), (QList<qint64>{0, 612480, 1250000}));
        QCOMPARE(e.chapters.last().endMs, qint64(1903127));
        QCOMPARE(titles(e.chapters), (QStringList{u"Chapter 1"_s, u"Chapter 2"_s, u"Chapter 3"_s}));
    }

    void parsesOpfWithCalibreSeries()
    {
        const Evidence e = parsed(SidecarKind::Opf, u"metadata/metadata.opf"_s);
        QCOMPARE(e.title, u"Anne of Green Gables"_s);
        QCOMPARE(e.authors, QStringList{u"L. M. Montgomery"_s});
        QCOMPARE(e.narrators, QStringList{u"Example Reader"_s});
        QVERIFY(e.translators.isEmpty());
        QCOMPARE(e.year, 1908);
        QCOMPARE(e.description,
                 u"A synthetic description written for this fixture.\n\nAn orphan girl is sent by "
                 u"mistake to a brother and sister who wanted a boy, and stays."_s);
        QCOMPARE(e.publisher, u"Example Audio (synthetic)"_s);
        QCOMPARE(e.externalIds.value(u"isbn"_s), u"9780000000019"_s);
        QCOMPARE(e.externalIds.value(u"asin"_s), u"B0EXAMPLE3"_s);
        QCOMPARE(e.language, u"en"_s);
        QCOMPARE(e.genres, (QStringList{u"Children's Fiction"_s, u"Classics"_s}));
        QCOMPARE(e.series.size(), qsizetype(1));
        QCOMPARE(e.series.first().name, u"Anne of Green Gables"_s);
        QCOMPARE(e.series.first().sequence, u"1"_s);
        QCOMPARE(e.coverPath, u"cover.jpg"_s);
        QVERIFY(e.rawValues(u"file-as"_s).contains(u"Montgomery, L. M."_s));
    }

    void parsesKeyValueNfo()
    {
        const Evidence e = parsed(SidecarKind::Nfo, u"metadata/book.nfo"_s);
        QCOMPARE(e.title, u"The Adventures of Sherlock Holmes"_s);
        QCOMPARE(e.subtitle, u"Twelve Stories"_s);
        QCOMPARE(e.authors, QStringList{u"Arthur Conan Doyle"_s});
        QCOMPARE(e.narrators, (QStringList{u"Example Reader"_s, u"Sample Voice"_s}));
        QCOMPARE(e.series.size(), qsizetype(1));
        QCOMPARE(e.series.first().name, u"Sherlock Holmes"_s);
        QCOMPARE(e.series.first().sequence, u"3"_s);
        QCOMPARE(e.genres, (QStringList{u"Crime & Mystery"_s, u"Short Stories"_s}));
        QCOMPARE(e.topics, (QStringList{u"classic"_s, u"detective"_s}));
        QCOMPARE(e.year, 1892);
        QCOMPARE(e.publisher, u"Example Audio (synthetic)"_s);
        QCOMPARE(e.externalIds.value(u"isbn"_s), u"9780000000026"_s);
        QCOMPARE(e.externalIds.value(u"asin"_s), u"B0EXAMPLE4"_s);
        QCOMPARE(e.language, u"en"_s);
        QCOMPARE(e.abridged, std::optional<bool>(false));
        QVERIFY(e.description.startsWith(
            u"A synthetic description written for this fixture.\n\nTwelve cases told by Dr. Watson"_s));
        QVERIFY(e.description.contains(u"\"Note: this one\" inside the description must stay"_s));
    }

    void rejectsBoilerplateNfo()
    {
        const QByteArray scene = "Ripped by NOBODY\nGreets: everyone\n\n*** enjoy ***\n";
        QCOMPARE(SidecarParser::parseNfo(scene).error().code, ErrorCode::Parse);
    }

    void parsesXmlNfo()
    {
        const QByteArray xml =
            "<?xml version=\"1.0\"?><album><title>Emma</title>"
            "<artist>Jane Austen</artist><genre>Classics</genre>"
            "<year>1815</year><review>&lt;b&gt;Matchmaking&lt;/b&gt;.</review></album>";
        const Result<Evidence> r = SidecarParser::parseNfo(xml);
        QVERIFY(r.ok());
        QCOMPARE(r.value().title, u"Emma"_s);
        QCOMPARE(r.value().authors, QStringList{u"Jane Austen"_s});
        QCOMPARE(r.value().year, 1815);
        QCOMPARE(r.value().description, u"Matchmaking."_s);
    }

    void parsesDescAndReaderTxt()
    {
        const Evidence desc =
            parsed(SidecarKind::DescTxt,
                   u"media/folder-book/Jane Austen - Pride and Prejudice/desc.txt"_s);
        QCOMPARE(
            desc.description,
            u"Pride and Prejudice by Jane Austen.\nA synthetic test fixture: the audio is sine tones."_s);
        const Result<Evidence> reader =
            SidecarParser::parseReaderTxt("\n  Example Reader & Sample Voice\nignored line\n");
        QVERIFY(reader.ok());
        QCOMPARE(reader.value().narrators, (QStringList{u"Example Reader"_s, u"Sample Voice"_s}));
        QVERIFY(!SidecarParser::parseDescTxt("  \n").ok());
    }

    void parsesCueSheetChapters()
    {
        const Evidence e = parsed(SidecarKind::CueSheet, u"metadata/sample.cue"_s);
        QCOMPARE(e.title, u"The Hound of the Baskervilles"_s);
        QCOMPARE(e.authors, QStringList{u"Arthur Conan Doyle"_s});
        QCOMPARE(e.year, 1902);
        QCOMPARE(e.genres, QStringList{u"Audiobook"_s});
        QCOMPARE(e.fileOrder, QStringList{u"The Hound of the Baskervilles.mp3"_s});
        // mm:ss:ff with 75 frames per second, minutes beyond 99, INDEX 00 ignored.
        QCOMPARE(
            starts(e.chapters),
            (QList<qint64>{0, 1421160, 2885800, 4290000, 6002493, 7485987, 9069040, 10700667}));
        QCOMPARE(e.chapters.at(6).title, u"Chapter 7: The Stapletons of \"Merripit House\""_s);
        QCOMPARE(e.chapters.last().title, u"Retrospection"_s);
        QCOMPARE(e.chapters.first().source, ChapterSource::CueSheet);
    }

    void cueWithSeveralFilesGivesPlayOrderOnly()
    {
        const QByteArray cue = "FILE \"b.mp3\" MP3\n  TRACK 01 AUDIO\n    INDEX 01 00:00:00\n"
                               "FILE \"a.mp3\" MP3\n  TRACK 02 AUDIO\n    INDEX 01 00:00:00\n";
        const Result<Evidence> r = SidecarParser::parseCue(cue);
        QVERIFY(r.ok());
        QCOMPARE(r.value().fileOrder, (QStringList{u"b.mp3"_s, u"a.mp3"_s}));
        QVERIFY(r.value().chapters.isEmpty());
    }

    void parsesFfmetadataWithEscapesAndTimebases()
    {
        const Evidence e = parsed(SidecarKind::FfMetadata, u"metadata/ffmetadata_chapters.txt"_s);
        QCOMPARE(e.title, u"Anne of Green Gables"_s);
        QCOMPARE(e.authors, QStringList{u"L. M. Montgomery"_s});
        QCOMPARE(e.narrators, QStringList{u"Example Reader"_s});
        QCOMPARE(e.year, 1908);
        QCOMPARE(e.description, u"First line of the description\nsecond line of the description"_s);
        QCOMPARE(
            e.rawValues(u"comment"_s),
            QStringList{u"Synthetic fixture; with an escaped semicolon, an escaped equals sign "
                        u"(1+1=2), a hash #1 and a backslash \\"_s});
        QCOMPARE(starts(e.chapters), (QList<qint64>{0, 754000, 1522500, 2310000, 3005000}));
        QCOMPARE(e.chapters.last().endMs, qint64(3650000));
        QCOMPARE(e.chapters.at(3).title, u"Chapter 4: Morning at Green Gables"_s);
        QCOMPARE(e.chapters.at(4).title, u"Chapter 5: Anne's History"_s);
    }

    void ffmetadataWithoutTimebasePicksTheUnitByDuration()
    {
        const QByteArray ns = ";FFMETADATA1\n[CHAPTER]\nSTART=0\nEND=60000000000\ntitle=One\n";
        const Result<Evidence> r = SidecarParser::parseFfMetadata(ns, 60000);
        QVERIFY(r.ok());
        QCOMPARE(r.value().chapters.first().endMs, qint64(60000));
        QVERIFY(!SidecarParser::parseFfMetadata("title=x\n").ok());
    }

    void parsesInternetArchiveMeta()
    {
        const Evidence e = parsed(SidecarKind::IaMeta, u"metadata/ia_meta.xml"_s);
        QCOMPARE(e.externalIds.value(u"ia"_s), u"example_pride_prejudice_0000_librivox"_s);
        QCOMPARE(e.title, u"Pride and Prejudice (version 9)"_s);
        QCOMPARE(e.authors, QStringList{u"Jane Austen"_s});
        QCOMPARE(e.language, u"en"_s);
        QCOMPARE(e.genres, (QStringList{u"romance"_s, u"classics"_s, u"regency"_s}));
        QVERIFY(e.description.contains(u"Read in English by Example Reader."_s));
        QVERIFY(!e.description.contains(u"<br"_s));
        QVERIFY(e.rawValues(u"collection"_s).contains(u"librivoxaudio"_s));
    }

    void parsesInternetArchiveFiles()
    {
        const Result<IaFileList> r =
            SidecarParser::parseIaFiles(readFixture(u"metadata/ia_files.xml"_s));
        QVERIFY(r.ok());
        const IaFileList &list = r.value();
        QCOMPARE(list.identifier, u"example_pride_prejudice_0000_librivox"_s);
        QCOMPARE(list.files.size(), qsizetype(13));
        const QList<IaFile> audio = list.originalAudio();
        QCOMPARE(audio.size(), qsizetype(5));
        QCOMPARE(audio.first().name, u"prideandprejudice_01_austen_64kb.mp3"_s);
        QCOMPARE(audio.first().md5, u"aa791eaa37adbe9d5ba8178e3ba10550"_s);
        QCOMPARE(audio.first().lengthMs, qint64(540120));
        QCOMPARE(audio.last().track, 5);

        const Evidence e = SidecarParser::evidenceFromIaFiles(list);
        QCOMPARE(e.title, u"Pride and Prejudice (version 9)"_s);
        QCOMPARE(e.authors, QStringList{u"Jane Austen"_s});
        QCOMPARE(e.fileOrder.size(), qsizetype(5));
        QVERIFY(e.genres.isEmpty()); // "speech" is a media kind
    }

    void parsesOverDriveMarkers()
    {
        const QString xml =
            QString::fromUtf8(readFixture(u"metadata/overdrive_mediamarkers.txt"_s));
        const Result<QList<Chapter>> r = SidecarParser::parseOverDriveMarkers(xml);
        QVERIFY(r.ok());
        QCOMPARE(titles(r.value()),
                 (QStringList{u"Chapter 1"_s, u"Chapter 2"_s, u"Chapter 3 & a Letter"_s,
                              u"Chapter 4"_s}));
        QCOMPARE(starts(r.value()), (QList<qint64>{0, 754567, 2895000, 3723500}));
    }

    void malformedInputGivesErrors()
    {
        QVERIFY(!SidecarParser::parseAbsJson("{ not json").ok());
        QVERIFY(!SidecarParser::parseOpf("<package><metadata><dc:title>x").ok());
        QVERIFY(!SidecarParser::parseIaMeta("garbage").ok());
        QVERIFY(!SidecarParser::parseIaFiles("<metadata/>").ok());
        QVERIFY(!SidecarParser::parseCue("hello").ok());
        QVERIFY(!SidecarParser::parse(SidecarKind::Unknown, "x").ok());
    }
};

QTEST_GUILESS_MAIN(SidecarParserTest)
#include "tst_sidecars.moc"
