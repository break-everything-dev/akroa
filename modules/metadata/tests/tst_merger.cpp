// SPDX-License-Identifier: GPL-3.0-or-later
#include "TestFixtures.h"

#include <dogear/metadata/MetadataMerger.h>
#include <dogear/metadata/PathParser.h>
#include <dogear/metadata/SidecarParser.h>
#include <dogear/metadata/TagReader.h>

#include <QFile>
#include <QtTest>

#include <algorithm>

using namespace dogear;
using namespace dogear::metadata;
using namespace dogear::metadata::testing;
using namespace Qt::StringLiterals;

namespace {

const QString FolderBook = u"media/folder-book/Jane Austen - Pride and Prejudice/"_s;

Evidence evidence(EvidenceKind kind)
{
    return makeEvidence(kind, u"test"_s);
}

const FieldProvenance *provenanceOf(const MergeResult &r, QLatin1StringView field)
{
    for (const FieldProvenance &p : r.provenance) {
        if (p.field == field)
            return &p;
    }
    return nullptr;
}

QStringList genreNames(const Book &book, TagKind kind)
{
    QStringList out;
    for (const Tag &t : book.tags) {
        if (t.kind == kind)
            out.append(t.name);
    }
    return out;
}

/// Evidence for the folder-book fixture: metadata.json, tags of its three
/// files and its folder name.
QList<Evidence> folderBookEvidence(qint64 *durationMs)
{
    QList<FileTags> files;
    QStringList names;
    *durationMs = 0;
    for (int i = 1; i <= 3; ++i) {
        const QString name = u"0%1 - Chapter %1.mp3"_s.arg(i);
        QFile file(fixture(FolderBook + name));
        if (!file.open(QIODevice::ReadOnly))
            continue; // read() would fail too; the caller checks the count
        const Result<FileTags> tags = TagReader::read(file, name);
        if (tags.ok()) {
            files.append(tags.value());
            names.append(name);
            *durationMs += tags.value().durationMs;
        }
    }
    QList<Evidence> out = evidenceFromTags(files, names);
    out += PathParser::toEvidence(PathParser::parse(u"Jane Austen - Pride and Prejudice"_s));
    out.append(SidecarParser::parseAbsJson(readFixture(u"metadata/abs_metadata.json"_s)).value());
    out.append(SidecarParser::parseDescTxt(readFixture(FolderBook + u"desc.txt"_s)).value());
    return out;
}

MergeResult mergeOf(const QList<Evidence> &list, qint64 durationMs = 0)
{
    MergeInput input;
    input.evidence = list;
    input.durationMs = durationMs;
    return MetadataMerger::merge(input);
}

} // namespace

class MergerTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void sidecarBeatsTagsAndPath()
    {
        qint64 durationMs = 0;
        const QList<Evidence> list = folderBookEvidence(&durationMs);
        const MergeResult r = mergeOf(list, durationMs);
        const Book &b = r.book;
        QCOMPARE(b.title, u"Pride and Prejudice"_s);
        QCOMPARE(b.subtitle, u"A Novel"_s);
        QCOMPARE(b.authorNames(), QStringList{u"Jane Austen"_s});
        // metadata.json narrators beat the composer tag (a weak signal).
        QCOMPARE(b.narratorNames(), (QStringList{u"Example Reader"_s, u"Sample Voice"_s}));
        QCOMPARE(b.series.size(), qsizetype(1));
        QCOMPARE(b.series.first().name, u"Austen Novels"_s);
        QCOMPARE(b.series.first().sequence, u"2"_s);
        QCOMPARE(b.year, 1813);
        QCOMPARE(b.language, u"en"_s);
        QCOMPARE(genreNames(b, TagKind::Genre), (QStringList{u"Classics"_s, u"Romance"_s}));
        QCOMPARE(genreNames(b, TagKind::Topic), (QStringList{u"classic"_s, u"regency"_s}));
        QCOMPARE(b.externalIds.value(u"isbn"_s), u"9780000000002"_s);
        QVERIFY(b.description.startsWith(u"A synthetic description"_s));
        QCOMPARE(b.durationMs, durationMs);

        const FieldProvenance *title = provenanceOf(r, field::Title);
        QVERIFY(title);
        QCOMPARE(title->source, MetadataSource::Sidecar);
        QVERIFY(title->confidence > 0.99);
        QVERIFY(!title->locked);
        QCOMPARE(provenanceOf(r, field::Narrators)->source, MetadataSource::Sidecar);

        // The metadata.json chapters run past the (synthetic, 9 s) audio and
        // are rejected; one chapter per file remains.
        QCOMPARE(r.chapters.size(), qsizetype(3));
        QCOMPARE(r.chapters.first().title, u"Chapter 1"_s);
        QCOMPARE(r.chapters.first().source, ChapterSource::FileBoundary);
        QCOMPARE(r.chapters.last().endMs, durationMs);
        QCOMPARE(provenanceOf(r, field::Chapters)->source, MetadataSource::EmbeddedTags);
        QVERIFY2(r.conflicted.isEmpty(), qPrintable(r.conflicted.join(u", "_s)));
    }

    void acceptsSidecarChaptersThatFit()
    {
        const Evidence abs =
            SidecarParser::parseAbsJson(readFixture(u"metadata/abs_metadata.json"_s)).value();
        Evidence cue = evidence(EvidenceKind::CueSheet);
        cue.chapters = {Chapter{0, u"Far"_s, 5000000, 5000000, ChapterSource::CueSheet}};
        const MergeResult r = mergeOf({cue, abs}, 1950000);
        QCOMPARE(r.chapters.size(), qsizetype(3));
        QCOMPARE(r.chapters.last().endMs, qint64(1950000));
        QCOMPARE(provenanceOf(r, field::Chapters)->source, MetadataSource::Sidecar);
    }

    void normalisesTitlesAndPeople()
    {
        Evidence tags = evidence(EvidenceKind::TagGeneric);
        tags.title = u"Pride and Prejudice (Unabridged) (LibriVox) 64kb"_s;
        tags.authors = {u"Austen, Jane"_s};
        const MergeResult r = mergeOf({tags});
        QCOMPARE(r.book.title, u"Pride and Prejudice"_s);
        QCOMPARE(r.book.authorNames(), QStringList{u"Jane Austen"_s});
        QCOMPARE(r.people.first().sortName, u"Austen, Jane"_s);
        QCOMPARE(r.people.first().role, std::optional<ContributorRole>(ContributorRole::Author));

        tags.authors = {u"Dickens, Charles & Collins, Wilkie"_s};
        QCOMPARE(mergeOf({tags}).book.authorNames(),
                 (QStringList{u"Charles Dickens"_s, u"Wilkie Collins"_s}));
    }

    void lockedFieldsNeverChange()
    {
        qint64 durationMs = 0;
        MergeInput input;
        input.evidence = folderBookEvidence(&durationMs);
        input.current.title = u"My Own Title"_s;
        input.current.contributors = {
            Contributor{PersonId{}, u"Me Myself"_s, ContributorRole::Narrator}};
        input.currentProvenance = {
            FieldProvenance{QString(field::Title), MetadataSource::User, 1.0, true},
            FieldProvenance{QString(field::Narrators), MetadataSource::User, 1.0, true},
        };
        const MergeResult r = MetadataMerger::merge(input);
        QCOMPARE(r.book.title, u"My Own Title"_s);
        QCOMPARE(r.book.narratorNames(), QStringList{u"Me Myself"_s});
        QVERIFY(provenanceOf(r, field::Title)->locked);
        QCOMPARE(provenanceOf(r, field::Title)->source, MetadataSource::User);
        QCOMPARE(r.book.authorNames(),
                 QStringList{u"Jane Austen"_s}); // unlocked fields still merge
    }

    void isDeterministicWhateverTheEvidenceOrder()
    {
        qint64 durationMs = 0;
        QList<Evidence> list = folderBookEvidence(&durationMs);
        Evidence conflicting = evidence(EvidenceKind::PathLayout);
        conflicting.authors = {u"Somebody Else"_s};
        list.append(conflicting);
        const MergeResult first = mergeOf(list, durationMs);
        for (int round = 0; round < 4; ++round) {
            std::rotate(list.begin(), list.begin() + 1, list.end());
            if (round == 2)
                std::reverse(list.begin(), list.end());
            const MergeResult other = mergeOf(list, durationMs);
            QCOMPARE(other.book, first.book);
            QCOMPARE(other.provenance, first.provenance);
            QCOMPARE(other.chapters, first.chapters);
            QCOMPARE(other.people, first.people);
            QCOMPARE(other.conflicted, first.conflicted);
            QCOMPARE(other.uncertain, first.uncertain);
        }
    }

    void albumArtistBeatsADifferentFolderAuthorButConflicts()
    {
        Evidence tags = evidence(EvidenceKind::TagGeneric);
        tags.authors = {u"Mark Twain"_s};
        Evidence path = evidence(EvidenceKind::PathLayout);
        path.authors = {u"Samuel Clemens"_s};
        const MergeResult r = mergeOf({path, tags});
        QCOMPARE(r.book.authorNames(), QStringList{u"Mark Twain"_s});
        QVERIFY(r.conflicted.contains(u"authors"_s));
    }

    void extraNamesBesideTheFolderAuthorBecomeNarrators()
    {
        Evidence tags = evidence(EvidenceKind::TagGeneric);
        tags.authors = {u"Jane Austen"_s, u"Karen Savage"_s};
        Evidence path = evidence(EvidenceKind::PathLayout);
        path.authors = {u"Austen, Jane"_s};
        const MergeResult r = mergeOf({tags, path});
        QCOMPARE(r.book.authorNames(), QStringList{u"Jane Austen"_s});
        QCOMPARE(r.book.narratorNames(), QStringList{u"Karen Savage"_s});
        QVERIFY(r.uncertain.contains(u"narrators"_s));
    }

    void authorAsOnlyNarratorNeedsADedicatedSource()
    {
        Evidence generic = evidence(EvidenceKind::TagGeneric);
        generic.authors = {u"Jane Austen"_s};
        generic.narrators = {u"Jane Austen"_s};
        QVERIFY(mergeOf({generic}).book.narratorNames().isEmpty());
        Evidence dedicated = evidence(EvidenceKind::TagDedicated);
        dedicated.narrators = {u"Jane Austen"_s};
        QCOMPARE(mergeOf({generic, dedicated}).book.narratorNames(), QStringList{u"Jane Austen"_s});
    }

    void placeholdersAndProducersYieldToTheFolder()
    {
        Evidence tags = evidence(EvidenceKind::TagGeneric);
        tags.title = u"Unknown Album"_s;
        tags.authors = {u"LibriVox"_s};
        Evidence path = evidence(EvidenceKind::PathPattern);
        path.title = u"Emma"_s;
        path.authors = {u"Jane Austen"_s};
        const MergeResult r = mergeOf({tags, path});
        QCOMPARE(r.book.title, u"Emma"_s);
        QCOMPARE(r.book.authorNames(), QStringList{u"Jane Austen"_s});
    }

    void truncatedAlbumYieldsToTheFolderTitle()
    {
        Evidence tags = evidence(EvidenceKind::TagGeneric);
        tags.title = u"The Adventures of Sherlock Hol"_s; // ID3v1, 30 characters
        Evidence path = evidence(EvidenceKind::PathPattern);
        path.title = u"The Adventures of Sherlock Holmes"_s;
        QCOMPARE(mergeOf({tags, path}).book.title, u"The Adventures of Sherlock Holmes"_s);
    }

    void normalisesLanguageAndGenres()
    {
        Evidence nfo = evidence(EvidenceKind::Nfo);
        nfo.language = u"English"_s;
        nfo.genres = {u"Audiobook"_s, u"Classics"_s};
        const MergeResult r = mergeOf({nfo});
        QCOMPARE(r.book.language, u"en"_s);
        QCOMPARE(genreNames(r.book, TagKind::Genre), QStringList{u"Classics"_s});
    }

    void weakEvidenceIsUncertainOrIgnored()
    {
        Evidence names = evidence(EvidenceKind::FileName);
        names.title = u"Some Title"_s;      // weight 0.40: kept, uncertain
        names.authors = {u"Some Author"_s}; // weight 0.30: evidence only
        const MergeResult r = mergeOf({names});
        QCOMPARE(r.book.title, u"Some Title"_s);
        QVERIFY(r.uncertain.contains(u"title"_s));
        QVERIFY(r.book.authorNames().isEmpty());
        QVERIFY(!provenanceOf(r, field::Authors));
    }

    void strongerStoredSourceIsNotOverwrittenByAWeakerOne()
    {
        MergeInput input;
        input.current.title = u"Stored Title"_s;
        input.currentProvenance = {
            FieldProvenance{QString(field::Title), MetadataSource::Sidecar, 0.95, false}};
        Evidence path = evidence(EvidenceKind::PathPattern);
        path.title = u"Folder Title"_s;
        input.evidence = {path};
        const MergeResult r = MetadataMerger::merge(input);
        QCOMPARE(r.book.title, u"Stored Title"_s);
        QCOMPARE(provenanceOf(r, field::Title)->source, MetadataSource::Sidecar);
    }

    void extractsSeriesFromTitlesAndComparesPositionsNumerically()
    {
        Evidence tags = evidence(EvidenceKind::TagGeneric);
        tags.title = u"The Marvelous Land of Oz (Oz #2)"_s;
        MergeResult r = mergeOf({tags});
        QCOMPARE(r.book.title, u"The Marvelous Land of Oz"_s);
        QCOMPARE(r.book.series.size(), qsizetype(1));
        QCOMPARE(r.book.series.first().name, u"Oz"_s);
        QCOMPARE(r.book.series.first().sequence, u"2"_s);

        Evidence opf = evidence(EvidenceKind::Opf);
        opf.series = {SeriesMembership{SeriesId{}, u"Anne of Green Gables"_s, u"1.0"_s}};
        Evidence path = evidence(EvidenceKind::PathLayout);
        path.series = {SeriesMembership{SeriesId{}, u"Anne of Green Gables"_s, u"01"_s}};
        r = mergeOf({opf, path});
        QCOMPARE(r.book.series.first().sequence, u"1"_s);
        QVERIFY(!r.conflicted.contains(u"series"_s));
    }
};

QTEST_GUILESS_MAIN(MergerTest)
#include "tst_merger.moc"
