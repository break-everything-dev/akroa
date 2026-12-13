// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/recommend/Candidate.h>
#include <dogear/recommend/Features.h>
#include <dogear/recommend/ListeningRecord.h>

#include "TestLibrary.h"

#include <QTest>

using namespace dogear;
using namespace dogear::recommend;

class TestFeatures : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void namesMatchRegardlessOfCaseAccentsAndPunctuation()
    {
        QCOMPARE(normalizedKey(QStringLiteral("L. M. Montgomery")),
                 normalizedKey(QStringLiteral("l.m.  MONTGOMERY")));
        QCOMPARE(normalizedKey(QStringLiteral("Charlotte Brontë")),
                 normalizedKey(QStringLiteral("Charlotte Bronte")));
        QCOMPARE(normalizedKey(QStringLiteral("Science-Fiction")),
                 QStringLiteral("sciencefiction"));
        QVERIFY(normalizedKey(QStringLiteral(" - ")).isEmpty());
        QVERIFY(normalizedKey(QStringLiteral("Jane Austen"))
                != normalizedKey(QStringLiteral("Jane Eyre")));
    }

    void languageIsReducedToItsPrimarySubtag()
    {
        QCOMPARE(languageKey(QStringLiteral("en-GB")), QStringLiteral("en"));
        QCOMPARE(languageKey(QStringLiteral(" pt_BR ")), QStringLiteral("pt"));
        QCOMPARE(languageKey(QStringLiteral("DE")), QStringLiteral("de"));
        QVERIFY(languageKey(QString()).isEmpty());
    }

    void erasAreHalfCenturies()
    {
        QCOMPARE(eraLabel(1813), QStringLiteral("1800-1849"));
        QCOMPARE(eraLabel(1850), QStringLiteral("1850-1899"));
        QCOMPARE(eraLabel(1321), QStringLiteral("pre-1500"));
        QVERIFY(eraLabel(0).isEmpty());
    }

    void lengthBucketsFollowTheDocumentedBounds()
    {
        QVERIFY(lengthBucket(0).isEmpty());
        QCOMPARE(lengthBucket(ShortBookMaxMs - 1), QStringLiteral("short"));
        QCOMPARE(lengthBucket(ShortBookMaxMs), QStringLiteral("medium"));
        QCOMPARE(lengthBucket(MediumBookMaxMs), QStringLiteral("long"));
        QCOMPARE(lengthBucket(LongBookMaxMs), QStringLiteral("epic"));
    }

    void recordingsOfOneWorkShareAWorkKey()
    {
        const QString author = QStringLiteral("Arthur Conan Doyle");
        const QString plain = workKey(QStringLiteral("The Adventures of Sherlock Holmes"), author);
        QCOMPARE(workKey(QStringLiteral("Adventures of Sherlock Holmes, The (version 2)"), author),
                 plain);
        QCOMPARE(workKey(QStringLiteral("The Adventures of Sherlock Holmes [Dramatic Reading]"),
                         QStringLiteral("ARTHUR CONAN DOYLE")),
                 plain);
        QVERIFY(workKey(QStringLiteral("The Memoirs of Sherlock Holmes"), author) != plain);
        QVERIFY(workKey(QStringLiteral("The Adventures of Sherlock Holmes"),
                        QStringLiteral("Somebody Else"))
                != plain);
        QVERIFY(workKey(QString(), author).isEmpty());
        // A title that is nothing but a bracketed phrase keeps it.
        QVERIFY(!workKey(QStringLiteral("(Untitled)"), author).isEmpty());
    }

    void seriesAreKeyedByNameThenById()
    {
        QCOMPARE(seriesKey({SeriesId(7), QStringLiteral("Anne of Green Gables"), {}}),
                 QStringLiteral("anneofgreengables"));
        QCOMPARE(seriesKey({SeriesId(7), QString(), {}}), QStringLiteral("#7"));
        QVERIFY(seriesKey({}).isEmpty());
    }

    void featureSetIsSortedAndFreeOfDuplicates()
    {
        BookFeatures features;
        features.title = QStringLiteral("Emma");
        features.authors = {QStringLiteral("Jane Austen"), QStringLiteral("jane austen")};
        features.genres = {QStringLiteral("Romance"), QStringLiteral("Classics"),
                           QStringLiteral("romance")};
        features.language = QStringLiteral("en-GB");
        features.year = 1815;
        features.eras = {QStringLiteral("Regency")};
        features.durationMs = 14 * testlib::HourMs;

        const FeatureSet set = featureSet(features);
        QCOMPARE(set.of(FeatureDimension::Author).size(), 1);
        QCOMPARE(set.of(FeatureDimension::Author).constFirst().label,
                 QStringLiteral("Jane Austen"));
        QCOMPARE(set.of(FeatureDimension::Genre).size(), 2);
        QCOMPARE(set.of(FeatureDimension::Genre).at(0).key, QStringLiteral("classics"));
        QCOMPARE(set.of(FeatureDimension::Genre).at(1).key, QStringLiteral("romance"));
        QCOMPARE(set.of(FeatureDimension::Language).constFirst().key, QStringLiteral("en"));
        QCOMPARE(set.of(FeatureDimension::Era).size(), 2);
        QCOMPARE(set.of(FeatureDimension::Length).constFirst().key, QStringLiteral("long"));
        QCOMPARE(set.work, QStringLiteral("emma|janeausten"));
    }

    void aBookWithoutMetadataHasNoFeatures()
    {
        const FeatureSet set = featureSet(BookFeatures{});
        for (const FeatureDimension dimension : AllFeatureDimensions)
            QVERIFY(set.of(dimension).isEmpty());
        QVERIFY(set.work.isEmpty());
    }

    void dimensionNamesRoundTrip()
    {
        for (const FeatureDimension dimension : AllFeatureDimensions) {
            const QLatin1StringView name = dimensionName(dimension);
            QVERIFY(!name.isEmpty());
            QCOMPARE(dimensionFromName(QString(name)), std::optional(dimension));
        }
        QVERIFY(!dimensionFromName(u"mood").has_value());
    }

    void libraryBooksBecomeCandidatesAndRecords()
    {
        Book book;
        book.id = BookId(42);
        book.title = QStringLiteral("Anne of Avonlea");
        book.language = QStringLiteral("en");
        book.year = 1909;
        book.durationMs = 10 * testlib::HourMs;
        book.contributors = {
            {PersonId(1), QStringLiteral("L. M. Montgomery"), ContributorRole::Author},
            {PersonId(2), QStringLiteral("Karen Savage"), ContributorRole::Narrator},
        };
        book.series = {{SeriesId(3), QStringLiteral("Anne of Green Gables"), QStringLiteral("2")}};
        book.tags = {
            {TagId(1), TagKind::Genre, QStringLiteral("Children's Fiction")},
            {TagId(2), TagKind::AgeGroup, QStringLiteral("Young readers")},
            {TagId(3), TagKind::Era, QStringLiteral("Edwardian")},
            {TagId(4), TagKind::Custom, QStringLiteral("bedtime")},
        };
        book.externalIds.insert(externalid::LibriVox, QStringLiteral("253"));

        const Candidate candidate = candidateFromBook(book);
        QCOMPARE(candidate.key, QStringLiteral("book:42"));
        QCOMPARE(candidate.aliases, QStringList{QStringLiteral("librivox:253")});
        QVERIFY(candidate.downloaded);
        QCOMPARE(candidate.features.genres, QStringList{QStringLiteral("Children's Fiction")});
        QCOMPARE(candidate.features.topics, QStringList{QStringLiteral("Young readers")});
        QCOMPARE(candidate.features.eras, QStringList{QStringLiteral("Edwardian")});
        QCOMPARE(candidate.features.narrators, QStringList{QStringLiteral("Karen Savage")});

        book.sourceKind = BookSourceKind::Stream;
        QVERIFY(!candidateFromBook(book).downloaded);
    }

    void recordsAreDerivedFromProgress()
    {
        Book book;
        book.id = BookId(5);
        book.durationMs = 10 * testlib::HourMs;

        Progress progress;
        progress.status = ReadingStatus::InProgress;
        progress.positionMs = 1 * testlib::HourMs;
        progress.furthestPositionMs = 4 * testlib::HourMs;
        progress.lastPlayedAt = testlib::daysAgo(3);

        const ListeningRecord paused =
            makeListeningRecord(book, progress, 4 * testlib::HourMs, testlib::now());
        QCOMPARE(paused.key, QStringLiteral("book:5"));
        QCOMPARE(paused.fractionCompleted, 0.1);
        QCOMPARE(paused.furthestFraction(), 0.4);
        QVERIFY(!paused.abandonedEarly);
        QVERIFY(!paused.isFinished());

        // Barely started and untouched for months: abandoned.
        progress.furthestPositionMs = 1 * testlib::HourMs;
        progress.lastPlayedAt = testlib::daysAgo(90);
        QVERIFY(makeListeningRecord(book, progress, 0, testlib::now()).abandonedEarly);
        // Barely started yesterday: still just started.
        progress.lastPlayedAt = testlib::daysAgo(1);
        QVERIFY(!makeListeningRecord(book, progress, 0, testlib::now()).abandonedEarly);

        progress.status = ReadingStatus::Finished;
        progress.timesFinished = 1;
        progress.finishedAt = testlib::daysAgo(1);
        const ListeningRecord done = makeListeningRecord(book, progress, 0, testlib::now());
        QVERIFY(done.isFinished());
        QCOMPARE(done.fractionCompleted, 1.0);
        QCOMPARE(done.lastActivityAt(), testlib::daysAgo(1));
    }

    void listenedTimeIsTheSumOfPlayedStretches()
    {
        ListeningEvent played;
        played.kind = ListeningEventKind::Played;
        played.fromMs = 1000;
        played.toMs = 61000;
        ListeningEvent seeked;
        seeked.kind = ListeningEventKind::Seeked;
        seeked.fromMs = 0;
        seeked.toMs = 3'600'000;
        ListeningEvent backwards = played;
        backwards.fromMs = 5000;
        backwards.toMs = 1000;
        QCOMPARE(totalListenedMs({played, seeked, played, backwards}), 120000);
    }
};

QTEST_APPLESS_MAIN(TestFeatures)
#include "tst_features.moc"
