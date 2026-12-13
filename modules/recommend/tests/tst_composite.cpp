// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/recommend/CompositeRecommender.h>
#include <dogear/recommend/ContentBasedRecommender.h>
#include <dogear/recommend/ScorerRecommender.h>
#include <dogear/recommend/TasteProfileBuilder.h>

#include "TestLibrary.h"

#include <QHash>
#include <QTest>

#include <cmath>

using namespace dogear;
using namespace dogear::recommend;
using namespace dogear::recommend::testlib;

namespace {

/// Test-only stand-in for an AI strategy, proving the seam: books are
/// vectors (an embedding service would supply them; here they are made up
/// from genres), the listener is the mean of the books they finished, and
/// relevance is cosine similarity. It knows nothing about series, languages
/// or dismissals; ScorerRecommender applies those rules.
class EmbeddingScorer final : public Scorer
{
public:
    explicit EmbeddingScorer(QHash<QString, QList<double>> embeddings)
        : m_embeddings(std::move(embeddings))
    {
    }

    [[nodiscard]] QString id() const override { return QStringLiteral("embedding-example"); }

    [[nodiscard]] QList<CandidateScore> score(const QList<Candidate> &candidates,
                                              const RecommendationContext &context) const override
    {
        QList<double> listener;
        for (const ListeningRecord &record : context.history) {
            const QList<double> vector = m_embeddings.value(record.key);
            if (!record.isFinished() || vector.isEmpty())
                continue;
            listener.resize(vector.size(), 0.0);
            for (qsizetype i = 0; i < vector.size(); ++i)
                listener[i] += vector.at(i);
        }

        QList<CandidateScore> scores;
        for (const Candidate &candidate : candidates) {
            const double similarity = cosine(listener, m_embeddings.value(candidate.key));
            if (similarity <= 0.0) {
                scores.append(CandidateScore{});
                continue;
            }
            scores.append(CandidateScore{similarity,
                                         {Reason{ReasonKind::Model,
                                                 QStringLiteral("close to your recent listening"),
                                                 {},
                                                 {},
                                                 0,
                                                 1.0}}});
        }
        return scores;
    }

private:
    static double cosine(const QList<double> &left, const QList<double> &right)
    {
        if (left.isEmpty() || left.size() != right.size())
            return 0.0;
        double dot = 0.0;
        double leftNorm = 0.0;
        double rightNorm = 0.0;
        for (qsizetype i = 0; i < left.size(); ++i) {
            dot += left.at(i) * right.at(i);
            leftNorm += left.at(i) * left.at(i);
            rightNorm += right.at(i) * right.at(i);
        }
        return leftNorm > 0.0 && rightNorm > 0.0 ? dot / std::sqrt(leftNorm * rightNorm) : 0.0;
    }

    QHash<QString, QList<double>> m_embeddings;
};

/// Axes: romance, social, mystery, children.
QHash<QString, QList<double>> exampleEmbeddings()
{
    QHash<QString, QList<double>> embeddings;
    const auto put = [&embeddings](const QList<Candidate> &books, const QList<double> &vector) {
        for (const Candidate &book : books)
            embeddings.insert(book.key, vector);
    };
    put(austen(), {1.0, 0.3, 0.0, 0.0});
    put(dickens(), {0.2, 1.0, 0.1, 0.1});
    put(holmes(), {0.0, 0.1, 1.0, 0.0});
    put(anne(), {0.4, 0.0, 0.0, 1.0});
    put(oz(), {0.0, 0.0, 0.0, 1.0});
    return embeddings;
}

/// Returns a fixed list, for exact blending arithmetic.
class FixedRecommender final : public Recommender
{
public:
    FixedRecommender(QString id, QList<Recommendation> list)
        : m_id(std::move(id))
        , m_list(std::move(list))
    {
        for (Recommendation &recommendation : m_list)
            recommendation.source = m_id;
    }
    [[nodiscard]] QString id() const override { return m_id; }
    [[nodiscard]] QList<Recommendation>
    recommend(const RecommendationContext &context) const override
    {
        return m_list.mid(0, context.limit);
    }

private:
    QString m_id;
    QList<Recommendation> m_list;
};

Recommendation fixed(const QString &key, double score, ReasonKind kind, bool pinned = false)
{
    return Recommendation{key, score, {Reason{kind, key, {}, {}, 0, 1.0}}, true, pinned, {}};
}

RecommendationContext contextFor(const QList<ListeningRecord> &history, int limit = 10)
{
    RecommendationContext context;
    context.history = history;
    context.profile = buildTasteProfile(history, now());
    context.candidates = wholeLibrary();
    context.limit = limit;
    return context;
}

QList<ListeningRecord> austenAndTwoHolmes()
{
    return {finished(austen().at(0), 30), finished(austen().at(1), 20),
            finished(holmes().at(0), 10), finished(holmes().at(1), 5)};
}

QStringList keysOf(const QList<Recommendation> &recommendations)
{
    QStringList keys;
    for (const Recommendation &recommendation : recommendations)
        keys.append(recommendation.candidateKey);
    return keys;
}

} // namespace

class TestComposite : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void aNewScorerGetsTheSharedRulesForFree()
    {
        const ScorerRecommender recommender(std::make_unique<EmbeddingScorer>(exampleEmbeddings()));
        RecommendationContext context = contextFor(austenAndTwoHolmes());
        context.dismissedKeys = {QStringLiteral("austen-emma")};
        const QList<Recommendation> result = recommender.recommend(context);

        QCOMPARE(recommender.id(), QStringLiteral("embedding-example"));
        QVERIFY(result.size() >= 3);
        QCOMPARE(result.constFirst().candidateKey,
                 QStringLiteral("holmes-3")); // pinned by the rules
        QVERIFY(result.constFirst().pinned);
        const QStringList keys = keysOf(result);
        for (const QString &excluded : {QStringLiteral("austen-sense"), QStringLiteral("holmes-2"),
                                        QStringLiteral("holmes-4"), QStringLiteral("austen-emma"),
                                        QStringLiteral("anne-2")}) {
            QVERIFY2(!keys.contains(excluded), qPrintable(excluded));
        }
        const Recommendation &second = result.at(1);
        QCOMPARE(second.reasons.constFirst().kind, ReasonKind::Model);
        QCOMPARE(second.source, QStringLiteral("embedding-example"));
        QVERIFY(second.personalised);
    }

    void aScorerReturningTooFewScoresIsTolerated()
    {
        class Silent final : public Scorer
        {
        public:
            [[nodiscard]] QString id() const override { return QStringLiteral("silent"); }
            [[nodiscard]] QList<CandidateScore> score(const QList<Candidate> &,
                                                      const RecommendationContext &) const override
            {
                return {};
            }
        };
        RecommendationContext context = contextFor({finished(austen().at(0), 3)});
        QVERIFY(ScorerRecommender(std::make_unique<Silent>()).recommend(context).isEmpty());
    }

    void blendsScoresByWeight()
    {
        CompositeRecommender blend;
        blend.add(std::make_unique<FixedRecommender>(
                      QStringLiteral("a"),
                      QList{fixed(QStringLiteral("x"), 0.8, ReasonKind::SameAuthor),
                            fixed(QStringLiteral("y"), 0.4, ReasonKind::SameAuthor)}),
                  1.0);
        blend.add(std::make_unique<FixedRecommender>(
                      QStringLiteral("b"),
                      QList{fixed(QStringLiteral("y"), 1.0, ReasonKind::Model),
                            fixed(QStringLiteral("z"), 0.6, ReasonKind::Model)}),
                  1.0);
        QCOMPARE(blend.size(), 2);

        RecommendationContext context;
        const QList<Recommendation> result = blend.recommend(context);
        QCOMPARE(keysOf(result),
                 (QStringList{QStringLiteral("y"), QStringLiteral("x"), QStringLiteral("z")}));
        QCOMPARE(result.at(0).score, 0.7);
        QCOMPARE(result.at(1).score, 0.4);
        QCOMPARE(result.at(2).score, 0.3);
        QCOMPARE(result.at(0).source, QStringLiteral("b"));
        QCOMPARE(result.at(0).reasons.size(), 2);
        QCOMPARE(result.at(0).reasons.at(0).kind, ReasonKind::Model); // the larger contribution
        QCOMPARE(result.at(0).source, QStringLiteral("b"));
        QCOMPARE(blend.id(), QStringLiteral("composite"));

        context.limit = 1;
        QCOMPARE(keysOf(blend.recommend(context)), QStringList{QStringLiteral("y")});
    }

    void aZeroWeightMemberIsNotConsulted()
    {
        CompositeRecommender blend(QStringLiteral("mix"));
        blend.add(std::make_unique<FixedRecommender>(
                      QStringLiteral("a"),
                      QList{fixed(QStringLiteral("x"), 0.5, ReasonKind::SameAuthor)}),
                  1.0);
        blend.add(
            std::make_unique<FixedRecommender>(
                QStringLiteral("b"), QList{fixed(QStringLiteral("y"), 1.0, ReasonKind::Model)}),
            0.0);
        const QList<Recommendation> result = blend.recommend(RecommendationContext{});
        QCOMPARE(keysOf(result), QStringList{QStringLiteral("x")});
        QCOMPARE(result.constFirst().score, 0.5);
        QVERIFY(CompositeRecommender().recommend(RecommendationContext{}).isEmpty());
    }

    void pinnedBooksStayFirst()
    {
        CompositeRecommender blend;
        blend.add(std::make_unique<FixedRecommender>(
                      QStringLiteral("a"),
                      QList{fixed(QStringLiteral("next"), 1.0, ReasonKind::NextInSeries, true),
                            fixed(QStringLiteral("x"), 0.9, ReasonKind::SameAuthor)}),
                  0.2);
        blend.add(
            std::make_unique<FixedRecommender>(
                QStringLiteral("b"), QList{fixed(QStringLiteral("x"), 1.0, ReasonKind::Model)}),
            0.8);
        const QList<Recommendation> result = blend.recommend(RecommendationContext{});
        QCOMPARE(keysOf(result), (QStringList{QStringLiteral("next"), QStringLiteral("x")}));
        QVERIFY(result.constFirst().pinned);
        QCOMPARE(result.constFirst().score, 1.0);
    }

    void contentAndAnAiStrategyBlendDeterministically()
    {
        const auto build = [] {
            auto blend = std::make_unique<CompositeRecommender>();
            blend->add(std::make_unique<ContentBasedRecommender>(), 0.7);
            blend->add(std::make_unique<ScorerRecommender>(
                           std::make_unique<EmbeddingScorer>(exampleEmbeddings())),
                       0.3);
            return blend;
        };
        const RecommendationContext context = contextFor(austenAndTwoHolmes(), 6);
        const QList<Recommendation> first = build()->recommend(context);
        QCOMPARE(first.size(), 6);
        QCOMPARE(first.constFirst().candidateKey, QStringLiteral("holmes-3"));
        QCOMPARE(build()->recommend(context), first);
        for (const Recommendation &recommendation : first) {
            QVERIFY(!recommendation.reasons.isEmpty());
            QVERIFY(recommendation.personalised);
        }
    }
};

QTEST_APPLESS_MAIN(TestComposite)
#include "tst_composite.moc"
