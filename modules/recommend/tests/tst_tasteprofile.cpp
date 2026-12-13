// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/recommend/TasteProfile.h>
#include <dogear/recommend/TasteProfileBuilder.h>

#include "TestLibrary.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QTest>

#include <algorithm>

using namespace dogear;
using namespace dogear::recommend;
using namespace dogear::recommend::testlib;

namespace {

const QString AustenKey = QStringLiteral("janeausten");
const QString DickensKey = QStringLiteral("charlesdickens");

double authorWeight(const QList<ListeningRecord> &records, const QString &authorKey,
                    const TasteProfileConfig &config = {})
{
    return buildTasteProfile(records, now(), config).weight(FeatureDimension::Author, authorKey);
}

} // namespace

class TestTasteProfile : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void emptyHistoryGivesAnEmptyProfile()
    {
        const TasteProfile profile = buildTasteProfile({}, now());
        QVERIFY(profile.isEmpty());
        QCOMPARE(profile.engagedBooks(), 0);
        for (const FeatureDimension dimension : AllFeatureDimensions)
            QVERIFY(profile.affinities(dimension).isEmpty());
        QCOMPARE(profile.weight(FeatureDimension::Author, AustenKey), 0.0);
        QVERIFY(profile.find(FeatureDimension::Author, AustenKey) == nullptr);
    }

    void finishingCountsForMoreThanStarting()
    {
        const Candidate emma = byKey(austen(), QStringLiteral("austen-emma"));
        const double started = authorWeight({inProgress(emma, 0.3, 1)}, AustenKey);
        const double nearlyDone = authorWeight({inProgress(emma, 0.9, 1)}, AustenKey);
        const double done = authorWeight({finished(emma, 1)}, AustenKey);
        QVERIFY(started > 0.0);
        QVERIFY(nearlyDone > started);
        QVERIFY(done > nearlyDone);
    }

    void relisteningCountsForMoreThanFinishing()
    {
        const Candidate emma = byKey(austen(), QStringLiteral("austen-emma"));
        const double once = authorWeight({finished(emma, 1, 1)}, AustenKey);
        const double twice = authorWeight({finished(emma, 1, 2)}, AustenKey);
        QVERIFY(twice > once);

        // Only a bounded number of re-listens count.
        TasteProfileConfig config;
        QCOMPARE(engagementSignal(finished(emma, 1, 50), config),
                 config.finishedSignal + config.relistenSignal * config.maxRelistensCounted);
    }

    void abandoningEarlyIsAMildNegative()
    {
        const Candidate twist = byKey(dickens(), QStringLiteral("dickens-twist"));
        const double gaveUp = authorWeight({abandoned(twist, 40)}, DickensKey);
        const double done = authorWeight({finished(twist, 40)}, DickensKey);
        QVERIFY(gaveUp < 0.0);
        QVERIFY(-gaveUp < done); // Milder than a finish is positive.

        const TasteProfile profile = buildTasteProfile({abandoned(twist, 40)}, now());
        QVERIFY(profile.isEmpty()); // Nothing in favour of anything yet.
        QCOMPARE(profile.find(FeatureDimension::Author, DickensKey)->booksAbandoned, 1);
    }

    void aFinishOutweighsAnAbandonedBookBySameAuthor()
    {
        const QList<Candidate> books = dickens();
        QVERIFY(authorWeight({finished(books.at(0), 10), abandoned(books.at(1), 10)}, DickensKey)
                > 0.0);
    }

    void recencyHalvesAtTheHalfLifeAndStopsAtTheFloor()
    {
        TasteProfileConfig config;
        config.recencyHalfLifeDays = 100.0;
        config.recencyFloor = 0.1;
        QCOMPARE(recencyFactor(now(), now(), config), 1.0);
        QCOMPARE(recencyFactor(daysAgo(100), now(), config), 0.5);
        QCOMPARE(recencyFactor(daysAgo(200), now(), config), 0.25);
        QCOMPARE(recencyFactor(daysAgo(5000), now(), config), 0.1);
        // Unknown and future times are not penalised.
        QCOMPARE(recencyFactor(QDateTime(), now(), config), 1.0);
        QCOMPARE(recencyFactor(now().addDays(3), now(), config), 1.0);
    }

    void recentListeningWeighsMoreThanOldListening()
    {
        const Candidate emma = byKey(austen(), QStringLiteral("austen-emma"));
        const double recent = authorWeight({finished(emma, 2)}, AustenKey);
        const double old = authorWeight({finished(emma, 720)}, AustenKey);
        QVERIFY(recent > old);
        QVERIFY(old > 0.0);

        // A shorter half-life forgets faster.
        TasteProfileConfig forgetful;
        forgetful.recencyHalfLifeDays = 30.0;
        forgetful.recencyFloor = 0.0;
        QVERIFY(authorWeight({finished(emma, 200)}, AustenKey, forgetful)
                < authorWeight({finished(emma, 200)}, AustenKey));
    }

    void prolificFeaturesDoNotDrownRareOnes()
    {
        // Thirty finished Dickens recordings against two finished Austens.
        QList<ListeningRecord> records;
        for (int i = 0; i < 30; ++i) {
            Candidate copy = dickens().at(i % 6);
            copy.key += QStringLiteral("-copy%1").arg(i);
            records.append(finished(copy, 5));
        }
        records.append(finished(austen().at(0), 5));
        records.append(finished(austen().at(1), 5));

        const TasteProfile profile = buildTasteProfile(records, now());
        const double prolific = profile.weight(FeatureDimension::Author, DickensKey);
        const double rare = profile.weight(FeatureDimension::Author, AustenKey);
        QVERIFY(prolific > rare);       // More evidence still counts...
        QVERIFY(rare > 0.4);            // ...but two finished books are a clear like
        QVERIFY(prolific / rare < 2.5); // ...and 15x the books is not 15x the weight.
        QVERIFY(prolific <= 1.0);
    }

    void moreEvidenceMeansMoreConfidence()
    {
        const QList<Candidate> books = austen();
        const double one = authorWeight({finished(books.at(0), 1)}, AustenKey);
        const double three = authorWeight(
            {finished(books.at(0), 1), finished(books.at(1), 1), finished(books.at(2), 1)},
            AustenKey);
        QVERIFY(three > one);
    }

    void aBookWithManyGenresDoesNotVoteOnceForEach()
    {
        Candidate focused = book(QStringLiteral("a"), QStringLiteral("A"), QStringLiteral("X"),
                                 {QStringLiteral("Mystery")}, 1900, 5);
        Candidate scattered = book(QStringLiteral("b"), QStringLiteral("B"), QStringLiteral("Y"),
                                   {QStringLiteral("Mystery"), QStringLiteral("Humour"),
                                    QStringLiteral("Travel"), QStringLiteral("Poetry")},
                                   1900, 5);
        const QString mystery = QStringLiteral("mystery");
        const double fromFocused = buildTasteProfile({finished(focused, 1)}, now())
                                       .weight(FeatureDimension::Genre, mystery);
        const double fromScattered = buildTasteProfile({finished(scattered, 1)}, now())
                                         .weight(FeatureDimension::Genre, mystery);
        QVERIFY(fromFocused > fromScattered);
        QVERIFY(fromScattered > 0.0);
    }

    void theProfileSaysWhyItThinksSo()
    {
        const QList<Candidate> books = austen();
        const TasteProfile profile =
            buildTasteProfile({finished(books.at(0), 3, 2), finished(books.at(1), 30),
                               inProgress(books.at(2), 0.5, 1), finished(dickens().at(0), 300)},
                              now());

        QCOMPARE(profile.engagedBooks(), 4);
        QCOMPARE(profile.builtAt(), now());

        const Affinity *austenAffinity = profile.find(FeatureDimension::Author, AustenKey);
        QVERIFY(austenAffinity != nullptr);
        QCOMPARE(austenAffinity->label, QStringLiteral("Jane Austen"));
        QCOMPARE(austenAffinity->booksStarted, 3);
        QCOMPARE(austenAffinity->booksFinished, 2);
        QCOMPARE(austenAffinity->timesRelistened, 1);
        QCOMPARE(austenAffinity->booksAbandoned, 0);
        QVERIFY(austenAffinity->evidence > 0.0);

        // Strongest first, and only what the listener likes.
        const QList<Affinity> top = profile.top(FeatureDimension::Author, 5);
        QCOMPARE(top.size(), 2);
        QCOMPARE(top.at(0).key, AustenKey);
        QCOMPARE(top.at(1).key, DickensKey);
        QCOMPARE(profile.top(FeatureDimension::Author, 1).size(), 1);

        // Every dimension is learned.
        QVERIFY(profile.weight(FeatureDimension::Genre, QStringLiteral("romance")) > 0.0);
        QVERIFY(profile.weight(FeatureDimension::Language, QStringLiteral("en")) > 0.0);
        QVERIFY(profile.weight(FeatureDimension::Era, QStringLiteral("1800-1849")) > 0.0);
        QVERIFY(profile.weight(FeatureDimension::Length, QStringLiteral("long")) > 0.0);
    }

    void narratorsSeriesAndTopicsAreLearned()
    {
        const Candidate first = about(readBy(anne().at(0), QStringLiteral("Karen Savage")),
                                      {QStringLiteral("Orphans")});
        const TasteProfile profile = buildTasteProfile({finished(first, 1)}, now());
        QVERIFY(profile.weight(FeatureDimension::Narrator, QStringLiteral("karensavage")) > 0.0);
        QVERIFY(profile.weight(FeatureDimension::Series, QStringLiteral("anneofgreengables"))
                > 0.0);
        QVERIFY(profile.weight(FeatureDimension::Topic, QStringLiteral("orphans")) > 0.0);
    }

    void samplingABookForAMomentIsNotASignal()
    {
        const Candidate emma = byKey(austen(), QStringLiteral("austen-emma"));
        ListeningRecord sampled = recordOf(emma);
        sampled.status = ReadingStatus::InProgress;
        sampled.furthestPositionMs = 20 * 1000;
        sampled.totalListenedMs = 20 * 1000;
        sampled.lastPlayedAt = daysAgo(1);
        QCOMPARE(engagementSignal(sampled), 0.0);
        QVERIFY(buildTasteProfile({sampled}, now()).isEmpty());

        ListeningRecord untouched = recordOf(emma);
        QCOMPARE(engagementSignal(untouched), 0.0);
    }

    void theProfileDoesNotDependOnTheOrderOfTheHistory()
    {
        QList<ListeningRecord> records;
        int age = 1;
        for (const Candidate &candidate : wholeLibrary())
            records.append(finished(candidate, age += 7));
        QList<ListeningRecord> reversed = records;
        std::reverse(reversed.begin(), reversed.end());

        const TasteProfile forwards = buildTasteProfile(records, now());
        QCOMPARE(buildTasteProfile(reversed, now()), forwards);
        QCOMPARE(buildTasteProfile(records, now()), forwards);
    }

    void jsonRoundTripPreservesTheProfile()
    {
        QList<ListeningRecord> records;
        int age = 1;
        for (const Candidate &candidate : wholeLibrary())
            records.append(finished(readBy(candidate, QStringLiteral("Élodie Müller")), age += 11));
        records.append(abandoned(book(QStringLiteral("x"), QStringLiteral("Faust"),
                                      QStringLiteral("J. W. von Goethe"), {QStringLiteral("Drama")},
                                      1808, 6, QStringLiteral("de")),
                                 60));
        const TasteProfile original = buildTasteProfile(records, now());
        QVERIFY(!original.isEmpty());

        // Through text, as it would be cached on disk.
        const QByteArray text = QJsonDocument(original.toJson()).toJson(QJsonDocument::Compact);
        const Result<TasteProfile> restored =
            TasteProfile::fromJson(QJsonDocument::fromJson(text).object());
        QVERIFY(restored.ok());
        QCOMPARE(restored.value(), original);
        // The lookup index is rebuilt, not just the lists.
        QCOMPARE(restored.value().weight(FeatureDimension::Author, AustenKey),
                 original.weight(FeatureDimension::Author, AustenKey));
        QCOMPARE(restored.value().toJson(), original.toJson());
    }

    void jsonOfAnotherVersionOrShapeIsRejected()
    {
        QJsonObject json = buildTasteProfile({finished(austen().at(0), 1)}, now()).toJson();

        QJsonObject future = json;
        future.insert(QStringLiteral("version"), TasteProfile::FormatVersion + 1);
        const Result<TasteProfile> fromFuture = TasteProfile::fromJson(future);
        QVERIFY(!fromFuture.ok());
        QCOMPARE(fromFuture.error().code, ErrorCode::Unsupported);

        QCOMPARE(TasteProfile::fromJson(QJsonObject()).error().code, ErrorCode::Unsupported);

        QJsonObject noDimensions = json;
        noDimensions.remove(QStringLiteral("dimensions"));
        QCOMPARE(TasteProfile::fromJson(noDimensions).error().code, ErrorCode::Parse);

        QJsonObject badEntry = json;
        QJsonObject dimensions = json.value(QStringLiteral("dimensions")).toObject();
        dimensions.insert(QStringLiteral("author"), QJsonArray{QJsonObject()});
        badEntry.insert(QStringLiteral("dimensions"), dimensions);
        QCOMPARE(TasteProfile::fromJson(badEntry).error().code, ErrorCode::Parse);

        // A dimension added by a later version is skipped, not an error.
        QJsonObject extra = json;
        dimensions = json.value(QStringLiteral("dimensions")).toObject();
        dimensions.insert(QStringLiteral("mood"), QJsonArray());
        extra.insert(QStringLiteral("dimensions"), dimensions);
        QVERIFY(TasteProfile::fromJson(extra).ok());
    }

    void booksWithoutTagsOrDurationsAreHandled()
    {
        ListeningRecord bare;
        bare.key = QStringLiteral("bare");
        bare.status = ReadingStatus::Finished;
        bare.timesFinished = 1;

        ListeningRecord noDuration = recordOf(book(QStringLiteral("nd"), QStringLiteral("Untimed"),
                                                   QStringLiteral("Anon"), {}, 0, 0, QString()));
        noDuration.status = ReadingStatus::InProgress;
        noDuration.fractionCompleted = 0.5;

        const TasteProfile profile = buildTasteProfile({bare, noDuration}, now());
        QCOMPARE(profile.engagedBooks(), 2);
        QVERIFY(profile.affinities(FeatureDimension::Genre).isEmpty());
        QVERIFY(profile.affinities(FeatureDimension::Length).isEmpty());
        QVERIFY(profile.weight(FeatureDimension::Author, QStringLiteral("anon")) > 0.0);
    }

    void setAffinitiesSortsAndDropsUnusableEntries()
    {
        TasteProfile profile;
        Affinity weak{QStringLiteral("b"), QStringLiteral("B"), 0.2, 1.0, 1, 1, 0, 0};
        Affinity strong{QStringLiteral("a"), QStringLiteral("A"), 0.9, 1.0, 1, 1, 0, 0};
        Affinity repeated = strong;
        repeated.weight = 0.1;
        profile.setAffinities(FeatureDimension::Genre, {weak, Affinity{}, repeated, strong});
        QCOMPARE(profile.affinities(FeatureDimension::Genre).size(), 2);
        QCOMPARE(profile.affinities(FeatureDimension::Genre).at(0), strong);
        QCOMPARE(profile.weight(FeatureDimension::Genre, QStringLiteral("b")), 0.2);
    }
};

QTEST_APPLESS_MAIN(TestTasteProfile)
#include "tst_tasteprofile.moc"
