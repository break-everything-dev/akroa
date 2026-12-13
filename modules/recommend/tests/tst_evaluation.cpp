// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/recommend/CatalogQuery.h>
#include <dogear/recommend/ContentBasedRecommender.h>
#include <dogear/recommend/Evaluation.h>
#include <dogear/recommend/TasteProfileBuilder.h>

#include "TestLibrary.h"

#include <QTest>

#include <algorithm>

using namespace dogear;
using namespace dogear::recommend;
using namespace dogear::recommend::testlib;

namespace {

/// Recommends the given keys in order, skipping books already heard.
class FixedOrderRecommender final : public Recommender
{
public:
    explicit FixedOrderRecommender(QStringList order)
        : m_order(std::move(order))
    {
    }
    [[nodiscard]] QString id() const override { return QStringLiteral("fixed"); }
    [[nodiscard]] QList<Recommendation>
    recommend(const RecommendationContext &context) const override
    {
        QList<Recommendation> result;
        for (const QString &key : m_order) {
            const bool heard =
                std::any_of(context.history.cbegin(), context.history.cend(),
                            [&key](const ListeningRecord &r) { return r.key == key; });
            const bool known = std::any_of(context.candidates.cbegin(), context.candidates.cend(),
                                           [&key](const Candidate &c) { return c.key == key; });
            if (!heard && known && result.size() < context.limit)
                result.append(Recommendation{key, 0.5, {Reason{}}, true, false, id()});
        }
        return result;
    }

private:
    QStringList m_order;
};

/// Austen first, then the Holmes stories in order.
QList<ListeningRecord> chronologicalHistory()
{
    const QList<Candidate> stories = holmes();
    return {finished(austen().at(0), 100), finished(austen().at(1), 90),
            finished(stories.at(0), 60),   finished(stories.at(1), 30),
            finished(stories.at(2), 10),   inProgress(oz().at(0), 0.3, 1)};
}

} // namespace

class TestEvaluation : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void theBaselinePredictsTheNextBookOfASeries()
    {
        EvaluationConfig config;
        config.heldOut = 2;
        const EvaluationResult result = evaluateHoldOut(
            ContentBasedRecommender(), chronologicalHistory(), wholeLibrary(), config);
        QCOMPARE(result.cases, 2);
        QCOMPARE(result.details,
                 (QList<EvaluationCase>{{QStringLiteral("holmes-2"), 1},
                                        {QStringLiteral("holmes-3"), 1}}));
        QCOMPARE(result.hitRate, 1.0);
        QCOMPARE(result.meanReciprocalRank, 1.0);
    }

    void metricsMatchAConstructedCase()
    {
        const FixedOrderRecommender second({QStringLiteral("austen-emma"),
                                            QStringLiteral("holmes-2"),
                                            QStringLiteral("holmes-3")});
        EvaluationConfig config;
        config.heldOut = 2;
        config.k = 2;
        EvaluationResult result =
            evaluateHoldOut(second, chronologicalHistory(), wholeLibrary(), config);
        QCOMPARE(result.hitRate, 1.0);
        QCOMPARE(result.meanReciprocalRank, 0.5);

        config.k = 1;
        result = evaluateHoldOut(second, chronologicalHistory(), wholeLibrary(), config);
        QCOMPARE(result.hitRate, 0.0);
        QCOMPARE(result.meanReciprocalRank, 0.0);
        QCOMPARE(result.details.constFirst().rank, 0);

        const FixedOrderRecommender never({QStringLiteral("austen-emma")});
        config.k = 10;
        QCOMPARE(evaluateHoldOut(never, chronologicalHistory(), wholeLibrary(), config).hitRate,
                 0.0);
    }

    void aHeldOutBookMissingFromTheCatalogueIsAddedFromItsRecord()
    {
        EvaluationConfig config;
        config.heldOut = 1;
        const EvaluationResult result =
            evaluateHoldOut(ContentBasedRecommender(), chronologicalHistory(), austen(), config);
        QCOMPARE(result.details, (QList<EvaluationCase>{{QStringLiteral("holmes-3"), 1}}));
    }

    void degenerateHistoriesGiveNoCases()
    {
        const ContentBasedRecommender recommender;
        QCOMPARE(evaluateHoldOut(recommender, {}, wholeLibrary()).cases, 0);
        EvaluationConfig many;
        many.heldOut = 50;
        QCOMPARE(evaluateHoldOut(recommender, chronologicalHistory(), wholeLibrary(), many).cases,
                 5);
        many.heldOut = -1;
        QCOMPARE(evaluateHoldOut(recommender, chronologicalHistory(), wholeLibrary(), many).cases,
                 0);
    }

    void queriesFollowTheStrongestTastes()
    {
        const QList<ListeningRecord> history = {
            finished(readBy(austen().at(0), QStringLiteral("Karen Savage")), 5),
            finished(austen().at(1), 5),
            finished(austen().at(2), 5),
            finished(holmes().at(0), 50),
            abandoned(dickens().at(0), 60),
            abandoned(dickens().at(1), 60)};
        const TasteProfile profile = buildTasteProfile(history, now());
        const QList<CatalogQuery> queries = suggestCatalogQueries(profile, {QStringLiteral("fr")});

        QVERIFY(!queries.isEmpty());
        QCOMPARE(queries.constFirst().kind, CatalogQueryKind::Author);
        QCOMPARE(queries.constFirst().value, QStringLiteral("Jane Austen"));
        QCOMPARE(queries.constFirst().languages, QStringList{QStringLiteral("en")});
        bool series = false;
        for (const CatalogQuery &query : queries) {
            QVERIFY(query.value != QStringLiteral("Charles Dickens"));
            QVERIFY(!catalogQueryKindName(query.kind).isEmpty());
            series = series
                || (query.kind == CatalogQueryKind::Series
                    && query.value == QStringLiteral("Sherlock Holmes"));
        }
        QVERIFY(series);
        for (qsizetype i = 1; i < queries.size(); ++i)
            QVERIFY(queries.at(i - 1).weight >= queries.at(i).weight);
        QCOMPARE(suggestCatalogQueries(profile, {QStringLiteral("fr")}), queries);

        CatalogQueryConfig small;
        small.maxQueries = 2;
        QCOMPARE(suggestCatalogQueries(profile, {}, small).size(), 2);
    }

    void anEmptyProfileBrowsesByLanguage()
    {
        const QList<CatalogQuery> queries = suggestCatalogQueries(
            TasteProfile(),
            {QStringLiteral("en-GB"), QStringLiteral("de"), QStringLiteral("en-US")});
        QCOMPARE(queries.size(), 2);
        QCOMPARE(queries.at(0).kind, CatalogQueryKind::Language);
        QCOMPARE(queries.at(0).value, QStringLiteral("de"));
        QCOMPARE(queries.at(1).value, QStringLiteral("en"));
        QVERIFY(suggestCatalogQueries(TasteProfile()).isEmpty());
    }
};

QTEST_APPLESS_MAIN(TestEvaluation)
#include "tst_evaluation.moc"
