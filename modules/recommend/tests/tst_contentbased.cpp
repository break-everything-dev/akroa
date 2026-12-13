// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/recommend/ContentBasedRecommender.h>
#include <dogear/recommend/TasteProfileBuilder.h>

#include "TestLibrary.h"

#include <QTest>

#include <algorithm>
#include <random>

using namespace dogear;
using namespace dogear::recommend;
using namespace dogear::recommend::testlib;

Q_DECLARE_METATYPE(dogear::recommend::BookFeatures)

namespace {

RecommendationContext contextFor(const QList<ListeningRecord> &history,
                                 const QList<Candidate> &candidates, int limit = 10)
{
    RecommendationContext context;
    context.history = history;
    context.profile = buildTasteProfile(history, now());
    context.candidates = candidates;
    context.limit = limit;
    return context;
}

QStringList keysOf(const QList<Recommendation> &recommendations)
{
    QStringList keys;
    for (const Recommendation &recommendation : recommendations)
        keys.append(recommendation.candidateKey);
    return keys;
}

QList<ListeningRecord> threeAustens()
{
    const QList<Candidate> books = austen();
    return {finished(books.at(0), 30), finished(books.at(1), 20), finished(books.at(2), 10)};
}

QList<Candidate> moreAusten()
{
    const QString author = QStringLiteral("Jane Austen");
    return {
        book(QStringLiteral("austen-susan"), QStringLiteral("Lady Susan"), author, Romance, 1871,
             2.5),
        book(QStringLiteral("austen-sanditon"), QStringLiteral("Sanditon"), author, Romance, 1925,
             3.0),
        book(QStringLiteral("austen-watsons"), QStringLiteral("The Watsons"), author, Romance, 1871,
             2.0),
    };
}

ReasonKind kindFor(FeatureDimension dimension)
{
    switch (dimension) {
    case FeatureDimension::Author:
        return ReasonKind::SameAuthor;
    case FeatureDimension::Narrator:
        return ReasonKind::SameNarrator;
    case FeatureDimension::Series:
        return ReasonKind::SameSeries;
    case FeatureDimension::Genre:
        return ReasonKind::SimilarGenre;
    case FeatureDimension::Topic:
        return ReasonKind::SimilarTopic;
    case FeatureDimension::Era:
        return ReasonKind::SameEra;
    case FeatureDimension::Length:
        return ReasonKind::SimilarLength;
    case FeatureDimension::Language:
        break;
    }
    return ReasonKind::Model;
}

const Recommendation *find(const QList<Recommendation> &recommendations, const QString &key)
{
    for (const Recommendation &recommendation : recommendations) {
        if (recommendation.candidateKey == key)
            return &recommendation;
    }
    return nullptr;
}

} // namespace

class TestContentBased : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void eachDimensionScoresOnItsOwn_data()
    {
        QTest::addColumn<int>("dimension");
        QTest::addColumn<BookFeatures>("liked");
        QTest::addColumn<BookFeatures>("matching");
        QTest::addColumn<BookFeatures>("other");
        QTest::addColumn<QString>("label");
        QTest::addColumn<int>("kind");

        int serial = 0;
        const auto only = [&serial](auto setter) {
            BookFeatures features;
            features.title = QStringLiteral("Untitled %1").arg(++serial);
            setter(features);
            return features;
        };
        const auto row = [&](const char *name, FeatureDimension dimension, auto set, auto setOther,
                             const QString &label) {
            QTest::newRow(name) << static_cast<int>(dimension) << only(set) << only(set)
                                << only(setOther) << label << static_cast<int>(kindFor(dimension));
        };
        row(
            "author", FeatureDimension::Author,
            [](BookFeatures &f) { f.authors = {QStringLiteral("Jane Austen")}; },
            [](BookFeatures &f) { f.authors = {QStringLiteral("Charles Dickens")}; },
            QStringLiteral("Jane Austen"));
        row(
            "narrator", FeatureDimension::Narrator,
            [](BookFeatures &f) { f.narrators = {QStringLiteral("Karen Savage")}; },
            [](BookFeatures &f) { f.narrators = {QStringLiteral("Mark Nelson")}; },
            QStringLiteral("Karen Savage"));
        row(
            "series", FeatureDimension::Series,
            [](BookFeatures &f) { f.series = {{SeriesId(), QStringLiteral("Oz"), {}}}; },
            [](BookFeatures &f) { f.series = {{SeriesId(), QStringLiteral("Anne"), {}}}; },
            QStringLiteral("Oz"));
        row(
            "genre", FeatureDimension::Genre,
            [](BookFeatures &f) { f.genres = {QStringLiteral("Mystery")}; },
            [](BookFeatures &f) { f.genres = {QStringLiteral("Poetry")}; },
            QStringLiteral("Mystery"));
        row(
            "topic", FeatureDimension::Topic,
            [](BookFeatures &f) { f.topics = {QStringLiteral("Orphans")}; },
            [](BookFeatures &f) { f.topics = {QStringLiteral("Sea voyages")}; },
            QStringLiteral("Orphans"));
        row(
            "era", FeatureDimension::Era, [](BookFeatures &f) { f.year = 1813; },
            [](BookFeatures &f) { f.year = 1925; }, QStringLiteral("1800-1849"));
        row(
            "length", FeatureDimension::Length, [](BookFeatures &f) { f.durationMs = 12 * HourMs; },
            [](BookFeatures &f) { f.durationMs = 1 * HourMs; }, QStringLiteral("long"));
    }

    void eachDimensionScoresOnItsOwn()
    {
        QFETCH(int, dimension);
        QFETCH(BookFeatures, liked);
        QFETCH(BookFeatures, matching);
        QFETCH(BookFeatures, other);
        QFETCH(QString, label);
        QFETCH(int, kind);

        Candidate seen;
        seen.key = QStringLiteral("seen");
        seen.features = liked;
        const TasteProfile profile = buildTasteProfile({finished(seen, 1)}, now());
        const ContentBasedRecommender recommender;

        const CandidateScore match = recommender.score(matching, profile);
        QVERIFY(match.relevance > 0.0);
        QCOMPARE(match.reasons.size(), 1);
        QCOMPARE(static_cast<int>(match.reasons.constFirst().kind), kind);
        QCOMPARE(match.reasons.constFirst().value, label);
        QCOMPARE(match.reasons.constFirst().count, 1);
        QCOMPARE(match.reasons.constFirst().strength, 1.0);

        QCOMPARE(recommender.score(other, profile).relevance, 0.0);
        QVERIFY(recommender.score(other, profile).reasons.isEmpty());

        // Switching the dimension off removes its influence.
        ContentBasedConfig config;
        config.setWeight(static_cast<FeatureDimension>(dimension), 0.0);
        QCOMPARE(ContentBasedRecommender(config).score(matching, profile).relevance, 0.0);
    }

    void moreMatchesScoreHigherAndDislikesSubtract()
    {
        const TasteProfile profile = buildTasteProfile(
            threeAustens() + QList{abandoned(dickens().at(0), 60), abandoned(dickens().at(1), 60)},
            now());
        const ContentBasedRecommender recommender;
        const auto relevance = [&](const Candidate &candidate) {
            return recommender.score(candidate.features, profile).relevance;
        };
        const Candidate emma = byKey(austen(), QStringLiteral("austen-emma"));
        Candidate emmaNoGenre = emma;
        emmaNoGenre.features.genres.clear();
        QVERIFY(relevance(emma) > relevance(emmaNoGenre));

        const Candidate byDickens =
            book(QStringLiteral("d"), QStringLiteral("Little Dorrit"),
                 QStringLiteral("Charles Dickens"), {QStringLiteral("Classics")}, 1857, 30);
        const Candidate byNobody =
            book(QStringLiteral("n"), QStringLiteral("Unknown Classic"), QStringLiteral("Somebody"),
                 {QStringLiteral("Classics")}, 1857, 30);
        QVERIFY(relevance(byNobody) > relevance(byDickens));
    }

    void finishedAndStartedBooksAreNotRecommended()
    {
        const QList<Candidate> books = austen();
        QList<ListeningRecord> history = threeAustens();
        history.append(inProgress(byKey(books, QStringLiteral("austen-emma")), 0.4, 2));
        history.append(abandoned(byKey(books, QStringLiteral("austen-persuasion")), 90));

        const QStringList keys =
            keysOf(ContentBasedRecommender().recommend(contextFor(history, wholeLibrary(), 50)));
        QVERIFY(!keys.isEmpty());
        for (const QString &touched :
             {QStringLiteral("austen-sense"), QStringLiteral("austen-pride"),
              QStringLiteral("austen-mansfield"), QStringLiteral("austen-emma"),
              QStringLiteral("austen-persuasion")}) {
            QVERIFY2(!keys.contains(touched), qPrintable(touched));
        }
        QVERIFY(keys.contains(QStringLiteral("austen-northanger")));
    }

    void historyMatchesCandidatesThroughAliases()
    {
        QList<ListeningRecord> history = threeAustens();
        Candidate catalogueEmma = byKey(austen(), QStringLiteral("austen-emma"));
        catalogueEmma.key = QStringLiteral("librivox:999");
        ListeningRecord heard = finished(byKey(austen(), QStringLiteral("austen-emma")), 3);
        heard.key = QStringLiteral("book:7");
        heard.aliases = {QStringLiteral("librivox:999")};
        history.append(heard);
        QVERIFY(!keysOf(ContentBasedRecommender().recommend(contextFor(history, {catalogueEmma})))
                     .contains(QStringLiteral("librivox:999")));
    }

    void anotherRecordingOfAFinishedBookIsStronglyDemoted()
    {
        Candidate otherPride = byKey(austen(), QStringLiteral("austen-pride"));
        otherPride.key = QStringLiteral("pride-dramatic");
        otherPride.features.title = QStringLiteral("Pride and Prejudice (Dramatic Reading)");
        const Candidate northanger = byKey(austen(), QStringLiteral("austen-northanger"));

        const QList<Recommendation> result = ContentBasedRecommender().recommend(
            contextFor(threeAustens(), {otherPride, northanger}));
        QCOMPARE(
            keysOf(result),
            (QStringList{QStringLiteral("austen-northanger"), QStringLiteral("pride-dramatic")}));
        QVERIFY(result.at(1).score < 0.2 * result.at(0).score);
    }

    void laterBooksOfAnUnstartedSeriesAreNeverRecommended()
    {
        const Candidate garden =
            book(QStringLiteral("garden"), QStringLiteral("The Secret Garden"),
                 QStringLiteral("Frances Hodgson Burnett"), Fantasy, 1911, 8.0);
        const QList<Recommendation> result =
            ContentBasedRecommender().recommend(contextFor({finished(garden, 5)}, anne() + oz()));

        QCOMPARE(keysOf(result), (QStringList{QStringLiteral("oz-1"), QStringLiteral("anne-1")}));
        const Reason &starts = result.at(0).reasons.constLast();
        QCOMPARE(starts.kind, ReasonKind::StartsSeries);
        QCOMPARE(starts.value, QStringLiteral("Oz"));
        QCOMPARE(starts.detail, QStringLiteral("1"));
    }

    void theNextBookOfASeriesInProgressComesFirst()
    {
        const QList<Candidate> books = holmes();
        const QList<ListeningRecord> history =
            threeAustens() + QList{finished(books.at(0), 20), finished(books.at(1), 5)};
        const QList<Recommendation> result =
            ContentBasedRecommender().recommend(contextFor(history, wholeLibrary()));

        QVERIFY(!result.isEmpty());
        const Recommendation &first = result.constFirst();
        QCOMPARE(first.candidateKey, QStringLiteral("holmes-3"));
        QVERIFY(first.pinned);
        QCOMPARE(first.score, 1.0);
        const Reason &why = first.reasons.constFirst();
        QCOMPARE(why.kind, ReasonKind::NextInSeries);
        QCOMPARE(why.value, QStringLiteral("Sherlock Holmes"));
        QCOMPARE(why.detail, QStringLiteral("3"));
        QCOMPARE(why.relatedKey, QStringLiteral("holmes-2"));
        QCOMPARE(why.count, 2);

        const QStringList keys = keysOf(result);
        for (const QString &later :
             {QStringLiteral("holmes-4"), QStringLiteral("holmes-5"), QStringLiteral("holmes-6")}) {
            QVERIFY(!keys.contains(later));
        }
        // Not pinned when the app turns pinning off; still recommended.
        RecommendationContext context = contextFor(history, wholeLibrary());
        ContentBasedConfig config;
        config.ranking.pinNextInSeries = false;
        const QList<Recommendation> unpinned = ContentBasedRecommender(config).recommend(context);
        const Recommendation *holmes3 = find(unpinned, QStringLiteral("holmes-3"));
        QVERIFY(holmes3 != nullptr);
        QVERIFY(!holmes3->pinned);
        QCOMPARE(holmes3->reasons.constFirst().kind, ReasonKind::NextInSeries);
    }

    void aSeriesInProgressOffersTheBookAfterTheOneBeingHeard()
    {
        const QList<Candidate> books = oz();
        const QList<Recommendation> result = ContentBasedRecommender().recommend(
            contextFor({finished(books.at(0), 30), inProgress(books.at(1), 0.5, 1)}, books));
        QCOMPARE(keysOf(result), QStringList{QStringLiteral("oz-3")});
    }

    void otherLanguagesAreLeftOutUnlessTheListenerUsesThem()
    {
        const Candidate german =
            book(QStringLiteral("stolz"), QStringLiteral("Stolz und Vorurteil"),
                 QStringLiteral("Jane Austen"), Romance, 1813, 12.0, QStringLiteral("de"));
        const Candidate english = byKey(austen(), QStringLiteral("austen-emma"));
        const ContentBasedRecommender recommender;

        const QStringList englishOnly =
            keysOf(recommender.recommend(contextFor(threeAustens(), {german, english})));
        QCOMPARE(englishOnly, QStringList{QStringLiteral("austen-emma")});

        const Candidate faust =
            book(QStringLiteral("faust"), QStringLiteral("Faust"), QStringLiteral("Goethe"),
                 {QStringLiteral("Drama")}, 1808, 6, QStringLiteral("de-DE"));
        const QStringList bilingual = keysOf(recommender.recommend(
            contextFor(threeAustens() + QList{finished(faust, 3)}, {german, english})));
        QVERIFY(bilingual.contains(QStringLiteral("stolz")));

        // Demoting instead of excluding is a configuration choice.
        ContentBasedConfig lenient;
        lenient.ranking.otherLanguageFactor = 0.1;
        const QList<Recommendation> demoted = ContentBasedRecommender(lenient).recommend(
            contextFor(threeAustens(), {german, english}));
        QCOMPARE(keysOf(demoted),
                 (QStringList{QStringLiteral("austen-emma"), QStringLiteral("stolz")}));

        // Books without a language are not penalised.
        Candidate unknown = english;
        unknown.key = QStringLiteral("unknown-language");
        unknown.features.title = QStringLiteral("Lady Susan");
        unknown.features.language.clear();
        QVERIFY(keysOf(recommender.recommend(contextFor(threeAustens(), {unknown})))
                    .contains(QStringLiteral("unknown-language")));
    }

    void diversityBreaksUpRunsOfOneAuthor()
    {
        const QList<Candidate> candidates = austen().mid(3) + moreAusten() + dickens() + holmes();
        RecommendationContext context = contextFor(threeAustens(), candidates);

        ContentBasedConfig plain;
        plain.ranking.diversity = 0.0;
        const QStringList byRelevance = keysOf(ContentBasedRecommender(plain).recommend(context));
        QVERIFY(byRelevance.size() >= 7);
        for (int i = 0; i < 6; ++i)
            QVERIFY2(byRelevance.at(i).startsWith(QStringLiteral("austen")),
                     qPrintable(byRelevance.at(i)));

        const QStringList diverse = keysOf(ContentBasedRecommender().recommend(context));
        QCOMPARE(diverse.size(), byRelevance.size());
        QVERIFY(diverse.at(0).startsWith(QStringLiteral("austen")));
        QVERIFY(diverse.at(1).startsWith(QStringLiteral("dickens")));
    }

    void reasonsNameWhatMatchedAndHowOften()
    {
        const QList<Recommendation> result =
            ContentBasedRecommender().recommend(contextFor(threeAustens(), wholeLibrary()));
        QVERIFY(!result.isEmpty());
        for (const Recommendation &recommendation : result) {
            QVERIFY(!recommendation.reasons.isEmpty());
            QVERIFY(recommendation.reasons.size() <= 3);
            QVERIFY(recommendation.personalised);
            QCOMPARE(recommendation.source, QStringLiteral("content"));
            QVERIFY(recommendation.score > 0.0 && recommendation.score <= 1.0);
            double total = 0.0;
            for (const Reason &reason : recommendation.reasons)
                total += reason.strength;
            QVERIFY(total <= 1.0 + 1e-9);
        }
        const Recommendation *emma = find(result, QStringLiteral("austen-emma"));
        QVERIFY(emma != nullptr);
        const Reason &top = emma->reasons.constFirst();
        QCOMPARE(top.kind, ReasonKind::SameAuthor);
        QCOMPARE(top.value, QStringLiteral("Jane Austen"));
        QCOMPARE(top.count, 3);
        QCOMPARE(reasonKindName(top.kind), QLatin1StringView("sameAuthor"));
    }

    void dismissedBooksAreNeverShown()
    {
        Candidate emma = byKey(austen(), QStringLiteral("austen-emma"));
        emma.aliases = {QStringLiteral("librivox:158")};
        RecommendationContext context = contextFor(threeAustens(), austen().mid(4) + QList{emma});
        QVERIFY(keysOf(ContentBasedRecommender().recommend(context))
                    .contains(QStringLiteral("austen-emma")));

        context.dismissedKeys = {QStringLiteral("librivox:158"),
                                 QStringLiteral("austen-persuasion")};
        QCOMPARE(keysOf(ContentBasedRecommender().recommend(context)),
                 QStringList{QStringLiteral("austen-northanger")});
    }

    void aLocalCopyHidesTheSameCatalogueBook()
    {
        Candidate local = byKey(austen(), QStringLiteral("austen-emma"));
        local.key = QStringLiteral("book:12");
        local.bookId = BookId(12);
        local.downloaded = true;
        local.aliases = {QStringLiteral("librivox:158")};
        Candidate remote = byKey(austen(), QStringLiteral("austen-emma"));
        remote.key = QStringLiteral("librivox:158");
        remote.provider = QStringLiteral("librivox");
        remote.popularity = 5000;

        QCOMPARE(keysOf(ContentBasedRecommender().recommend(
                     contextFor(threeAustens(), {remote, local}))),
                 QStringList{QStringLiteral("book:12")});
    }

    void sameInputGivesTheSameOutputInAnyOrder()
    {
        QList<ListeningRecord> history = threeAustens();
        history += {finished(holmes().at(0), 40), inProgress(oz().at(0), 0.6, 2),
                    abandoned(dickens().at(0), 100)};
        QList<Candidate> candidates = wholeLibrary() + moreAusten();
        for (qsizetype i = 0; i < candidates.size(); ++i)
            candidates[i].popularity = static_cast<double>((i * 37) % 11); // Many ties.

        const ContentBasedRecommender recommender;
        const QList<Recommendation> first =
            recommender.recommend(contextFor(history, candidates, 20));
        QVERIFY(first.size() > 5);
        QCOMPARE(recommender.recommend(contextFor(history, candidates, 20)), first);

        std::mt19937 shuffle(42);
        for (int round = 0; round < 5; ++round) {
            std::shuffle(candidates.begin(), candidates.end(), shuffle);
            std::shuffle(history.begin(), history.end(), shuffle);
            QCOMPARE(recommender.recommend(contextFor(history, candidates, 20)), first);
        }
    }

    void coldStartIsPopularInTheDeviceLanguageAndSaysSo()
    {
        QList<Candidate> candidates = austen() + dickens();
        for (qsizetype i = 0; i < candidates.size(); ++i) {
            candidates[i].provider = QStringLiteral("librivox");
            candidates[i].popularity = static_cast<double>(i * 100);
        }
        Candidate german = book(QStringLiteral("faust"), QStringLiteral("Faust"),
                                QStringLiteral("Goethe"), {}, 1808, 6, QStringLiteral("de"));
        german.provider = QStringLiteral("librivox");
        german.popularity = 1e9;
        Candidate starter = byKey(holmes(), QStringLiteral("holmes-1"));
        starter.starterPick = true;
        candidates += {german, starter, byKey(holmes(), QStringLiteral("holmes-2"))};

        RecommendationContext context = contextFor({}, candidates, 5);
        context.preferredLanguages = {QStringLiteral("en-GB")};
        const QList<Recommendation> result = ContentBasedRecommender().recommend(context);

        QCOMPARE(result.size(), 5);
        QCOMPARE(keysOf(result).mid(0, 2),
                 (QStringList{QStringLiteral("dickens-expectations"), QStringLiteral("holmes-1")}));
        for (const Recommendation &recommendation : result) {
            QVERIFY(!recommendation.personalised);
            QVERIFY(!recommendation.reasons.isEmpty());
            QVERIFY(recommendation.candidateKey != QStringLiteral("faust"));
            QVERIFY(recommendation.candidateKey != QStringLiteral("holmes-2")); // Not book 1.
        }
        QCOMPARE(result.at(0).reasons.constFirst().kind, ReasonKind::Popular);
        QCOMPARE(result.at(0).reasons.constFirst().value, QStringLiteral("librivox"));
        QCOMPARE(result.at(1).reasons.constFirst().kind, ReasonKind::StarterPick);

        // Without device languages nothing is filtered.
        context.preferredLanguages.clear();
        QCOMPARE(ContentBasedRecommender().recommend(context).constFirst().candidateKey,
                 QStringLiteral("faust"));
    }

    void coldStartWithoutCatalogueSignalsOffersWhatIsOnTheDevice()
    {
        QList<Candidate> candidates = austen();
        candidates[2].downloaded = true;
        const QList<Recommendation> result =
            ContentBasedRecommender().recommend(contextFor({}, candidates));
        QCOMPARE(keysOf(result), QStringList{QStringLiteral("austen-mansfield")});
        QCOMPARE(result.constFirst().reasons.constFirst().kind, ReasonKind::Downloaded);
    }

    void moreLikeThisFollowsTheSeedBook()
    {
        const Candidate seed = byKey(austen(), QStringLiteral("austen-pride"));
        Candidate german = seed;
        german.key = QStringLiteral("stolz");
        german.features.title = QStringLiteral("Stolz und Vorurteil");
        german.features.language = QStringLiteral("de");
        Candidate anotherRecording = seed;
        anotherRecording.key = QStringLiteral("pride-2");

        RecommendationContext context =
            contextFor({}, wholeLibrary() + QList{german, anotherRecording}, 5);
        const QList<Recommendation> result =
            ContentBasedRecommender().moreLikeThis(seed.features, seed.key, context);

        QCOMPARE(result.size(), 5);
        const QStringList keys = keysOf(result);
        QVERIFY(keys.at(0).startsWith(QStringLiteral("austen-")));
        QVERIFY(!keys.contains(seed.key));
        QVERIFY(!keys.contains(QStringLiteral("stolz")));
        QVERIFY(!keys.contains(QStringLiteral("pride-2")));
        const Reason &why = result.constFirst().reasons.constFirst();
        QCOMPARE(why.kind, ReasonKind::SimilarTo);
        QCOMPARE(why.value, QStringLiteral("Pride and Prejudice"));
        QCOMPARE(why.relatedKey, seed.key);
        QCOMPARE(result.constFirst().reasons.at(1).kind, ReasonKind::SameAuthor);
        QVERIFY(!result.constFirst().personalised); // No history behind it.
    }

    void becauseYouListenedToUsesRecentDistinctSeeds()
    {
        const QList<ListeningRecord> history = threeAustens()
            + QList{finished(dickens().at(0), 50), inProgress(holmes().at(0), 0.7, 1),
                    inProgress(oz().at(0), 0.1, 1), abandoned(anne().at(0), 200)};
        const QList<ListeningRecord> seeds = ContentBasedRecommender::shelfSeeds(history, 5);
        QStringList seedKeys;
        for (const ListeningRecord &seed : seeds)
            seedKeys.append(seed.key);
        QCOMPARE(seedKeys,
                 (QStringList{QStringLiteral("holmes-1"), QStringLiteral("austen-mansfield"),
                              QStringLiteral("dickens-twist")}));
        QCOMPARE(ContentBasedRecommender::shelfSeeds(history, 1).size(), 1);

        const QList<Recommendation> shelf = ContentBasedRecommender().becauseYouListenedTo(
            seeds.at(0), contextFor(history, wholeLibrary(), 3));
        QVERIFY(!shelf.isEmpty());
        QCOMPARE(shelf.constFirst().candidateKey, QStringLiteral("holmes-2"));
        QVERIFY(shelf.constFirst().pinned);
        for (const Recommendation &recommendation : shelf)
            QVERIFY(recommendation.personalised);
    }

    void emptyAndDegenerateInputsAreHandled()
    {
        const ContentBasedRecommender recommender;
        QVERIFY(recommender.recommend(RecommendationContext{}).isEmpty());
        QVERIFY(recommender.recommend(contextFor(threeAustens(), {})).isEmpty());
        QVERIFY(recommender.recommend(contextFor(threeAustens(), wholeLibrary(), 0)).isEmpty());
        QVERIFY(recommender.recommend(contextFor(threeAustens(), wholeLibrary(), -3)).isEmpty());

        // No metadata at all, empty keys, zero durations, duplicate keys.
        QList<Candidate> odd(3);
        odd[1].key = QStringLiteral("bare");
        odd[2].key = QStringLiteral("bare");
        ListeningRecord bare;
        bare.key = QStringLiteral("x");
        bare.status = ReadingStatus::Finished;
        bare.timesFinished = 1;
        QVERIFY(recommender.recommend(contextFor({bare}, odd)).isEmpty()); // Nothing to explain.
        QVERIFY(recommender.recommend(contextFor({}, odd)).isEmpty());
        QVERIFY(recommender.moreLikeThis({}, {}, contextFor({bare}, odd)).isEmpty());

        // The limit holds.
        QCOMPARE(recommender.recommend(contextFor(threeAustens(), wholeLibrary(), 2)).size(), 2);
    }
};

QTEST_APPLESS_MAIN(TestContentBased)
#include "tst_contentbased.moc"
