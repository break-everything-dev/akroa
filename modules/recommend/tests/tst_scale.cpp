// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/recommend/ContentBasedRecommender.h>
#include <dogear/recommend/TasteProfileBuilder.h>

#include "TestLibrary.h"

#include <QElapsedTimer>
#include <QTest>

#include <random>

using namespace dogear;
using namespace dogear::recommend;
using namespace dogear::recommend::testlib;

namespace {

constexpr int CandidateCount = 20000;
constexpr int HistorySize = 300;
/// Generous: a debug build with sanitizers on a shared, slow machine.
constexpr qint64 TimeLimitMs = 15000;

/// A synthetic catalogue. std::mt19937 output is specified by the standard,
/// so the catalogue is the same on every platform; distributions are not
/// used for that reason.
QList<Candidate> syntheticCatalogue()
{
    std::mt19937 random(20261213);
    const auto pick = [&random](int count) { return static_cast<int>(random() % count); };
    const QStringList languages = {QStringLiteral("en"), QStringLiteral("en"), QStringLiteral("en"),
                                   QStringLiteral("de"), QStringLiteral("fr")};
    QList<Candidate> candidates;
    candidates.reserve(CandidateCount);
    for (int i = 0; i < CandidateCount; ++i) {
        Candidate candidate = book(
            QStringLiteral("librivox:%1").arg(i), QStringLiteral("Title %1").arg(i),
            QStringLiteral("Author %1").arg(pick(2000)),
            {QStringLiteral("Genre %1").arg(pick(40)), QStringLiteral("Genre %1").arg(pick(40))},
            1600 + pick(400), 0.5 + pick(40), languages.at(pick(5)));
        candidate.features.narrators = {QStringLiteral("Reader %1").arg(pick(500))};
        candidate.features.topics = {QStringLiteral("Topic %1").arg(pick(200))};
        if (pick(4) == 0) {
            candidate.features.series = {{SeriesId(), QStringLiteral("Series %1").arg(pick(1000)),
                                          QString::number(1 + pick(8))}};
        }
        candidate.provider = QStringLiteral("librivox");
        candidate.popularity = pick(100000);
        candidates.append(candidate);
    }
    return candidates;
}

} // namespace

class TestScale : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void ranksTwentyThousandCandidatesQuickly()
    {
        const QList<Candidate> catalogue = syntheticCatalogue();
        QList<ListeningRecord> history;
        for (int i = 0; i < HistorySize; ++i)
            history.append(finished(catalogue.at(i * 61), i % 400));

        QElapsedTimer timer;
        timer.start();
        RecommendationContext context;
        context.history = history;
        context.profile = buildTasteProfile(history, now());
        context.candidates = catalogue;
        context.limit = 20;
        const qint64 profileMs = timer.restart();
        const QList<Recommendation> result = ContentBasedRecommender().recommend(context);
        const qint64 rankingMs = timer.elapsed();

        qInfo("profile from %d records: %lld ms; ranking %d candidates: %lld ms", HistorySize,
              profileMs, CandidateCount, rankingMs);
        QCOMPARE(result.size(), 20);
        QVERIFY2(rankingMs < TimeLimitMs, qPrintable(QString::number(rankingMs)));
        QCOMPARE(ContentBasedRecommender().recommend(context), result);
    }
};

QTEST_APPLESS_MAIN(TestScale)
#include "tst_scale.moc"
