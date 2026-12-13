// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/recommend/SeriesNavigator.h>

#include "TestLibrary.h"

#include <QTest>

#include <algorithm>
#include <cmath>

using namespace dogear;
using namespace dogear::recommend;
using namespace dogear::recommend::testlib;

namespace {

const QString Holmes = QStringLiteral("Sherlock Holmes");

SeriesBook entry(const QString &key, const QString &series, const QString &sequence,
                 ReadingStatus status = ReadingStatus::NotStarted)
{
    SeriesBook book;
    book.key = key;
    book.title = key;
    book.series = {{SeriesId(), series, sequence}};
    book.language = QStringLiteral("en");
    book.status = status;
    return book;
}

QList<SeriesBook> anneBooks(int finishedUpTo)
{
    QList<SeriesBook> books;
    for (const Candidate &candidate : anne()) {
        const int number = candidate.features.series.constFirst().sequence.toInt();
        books.append(seriesBook(candidate,
                                number <= finishedUpTo ? ReadingStatus::Finished
                                                       : ReadingStatus::NotStarted));
    }
    return books;
}

SeriesNavigation navigateOne(const SeriesBook &current, const QList<SeriesBook> &known,
                             const SeriesNavigatorConfig &config = {},
                             const EndOfBookState &state = {})
{
    const QList<SeriesNavigation> all = SeriesNavigator(config).navigate(current, known, state);
    return all.isEmpty() ? SeriesNavigation{} : all.constFirst();
}

} // namespace

class TestSeriesNavigator : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void readsRealWorldSequences_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<double>("first");
        QTest::addColumn<double>("last");

        QTest::newRow("whole") << QStringLiteral("3") << 3.0 << 3.0;
        QTest::newRow("novella") << QStringLiteral("2.5") << 2.5 << 2.5;
        QTest::newRow("comma decimal") << QStringLiteral("2,5") << 2.5 << 2.5;
        QTest::newRow("omnibus") << QStringLiteral("1-3") << 1.0 << 3.0;
        QTest::newRow("en dash") << QStringLiteral("1–3") << 1.0 << 3.0;
        QTest::newRow("spaced words") << QStringLiteral("Books 4 to 6") << 4.0 << 6.0;
        QTest::newRow("book prefix") << QStringLiteral("Book 4") << 4.0 << 4.0;
        QTest::newRow("hash") << QStringLiteral("#5") << 5.0 << 5.0;
        QTest::newRow("reversed range") << QStringLiteral("3-1") << 3.0 << 3.0;
        QTest::newRow("prequel zero") << QStringLiteral("0") << 0.0 << 0.0;
    }

    void readsRealWorldSequences()
    {
        QFETCH(QString, text);
        QFETCH(double, first);
        QFETCH(double, last);
        const SeriesSequence sequence = SeriesSequence::parse(text);
        QVERIFY(sequence.isValid());
        QCOMPARE(sequence.first, first);
        QCOMPARE(sequence.last, last);
        QCOMPARE(sequence.isOmnibus(), last > first);
        QCOMPARE(sequence.isFractional(), first != std::floor(first) && last == first);
    }

    void textualSequencesHaveNoPosition()
    {
        QVERIFY(!SeriesSequence::parse(QStringLiteral("Prequel")).isValid());
        QVERIFY(!SeriesSequence::parse(QString()).isValid());
        QVERIFY(!SeriesSequence{}.covers(1.0));
    }

    void anOmnibusCoversItsBooksAndTheyCoverIt()
    {
        const SeriesSequence omnibus = SeriesSequence::parse(QStringLiteral("1-3"));
        const auto single = [](double n) { return SeriesSequence{n, n}; };
        QVERIFY(single(2).isCoveredBy({omnibus}));
        QVERIFY(omnibus.isCoveredBy({single(1), single(2), single(3)}));
        QVERIFY(!omnibus.isCoveredBy({single(1), single(3)}));
        QVERIFY(!single(4).isCoveredBy({omnibus}));
    }

    void findsNeighboursAndStandingInASeries()
    {
        const QList<SeriesBook> known = anneBooks(3);
        const SeriesNavigation navigation = navigateOne(known.at(2), known);

        QCOMPARE(navigation.seriesName, QStringLiteral("Anne of Green Gables"));
        QCOMPARE(navigation.sequence, QStringLiteral("3"));
        QCOMPARE(navigation.position, 3);
        QCOMPARE(navigation.highestNumber, 7); // "Book 3 of 7"
        QCOMPARE(navigation.knownCount, 7);
        QCOMPARE(navigation.finishedCount, 3);
        QCOMPARE(navigation.previousKey, QStringLiteral("anne-2"));
        QCOMPARE(navigation.nextKey, QStringLiteral("anne-4"));
        QCOMPARE(navigation.nextUnfinishedKey, QStringLiteral("anne-4"));
        QCOMPARE(navigation.upcomingKeys,
                 (QStringList{QStringLiteral("anne-4"), QStringLiteral("anne-5"),
                              QStringLiteral("anne-6"), QStringLiteral("anne-7")}));
        QCOMPARE(navigation.orderedKeys.size(), 7);
        QVERIFY(navigation.missingNumbers.isEmpty());
        QVERIFY(!navigation.isLastKnown);
        QCOMPARE(navigation.basis, SeriesOrderBasis::Sequence);
        QCOMPARE(navigation.confidence, SeriesConfidence::High);
    }

    void theEndOfASeriesHasNoNextBook()
    {
        const QList<SeriesBook> known = anneBooks(7);
        const SeriesNavigation navigation = navigateOne(known.at(6), known);
        QVERIFY(navigation.nextKey.isEmpty());
        QVERIFY(navigation.isLastKnown);
        QVERIFY(navigation.nextUnfinishedKey.isEmpty());
        QCOMPARE(navigation.finishedCount, 7);
        QCOMPARE(navigation.endOfBookAction, EndOfBookAction::None);
        QCOMPARE(navigation.endOfBookReason, EndOfBookReason::NoNextBook);

        const SeriesNavigation first = navigateOne(known.at(0), known);
        QVERIFY(first.previousKey.isEmpty());
        QCOMPARE(first.position, 1);
    }

    void novellasAreStopsOrSkippedAsConfigured()
    {
        const QList<SeriesBook> known = {
            entry(QStringLiteral("h1"), Holmes, QStringLiteral("1")),
            entry(QStringLiteral("h2"), Holmes, QStringLiteral("2")),
            entry(QStringLiteral("h2.5"), Holmes, QStringLiteral("2.5")),
            entry(QStringLiteral("h3"), Holmes, QStringLiteral("3")),
        };
        QCOMPARE(navigateOne(known.at(1), known).nextKey, QStringLiteral("h2.5"));
        QCOMPARE(navigateOne(known.at(3), known).previousKey, QStringLiteral("h2.5"));

        SeriesNavigatorConfig skip;
        skip.includeNovellas = false;
        const SeriesNavigation skipped = navigateOne(known.at(1), known, skip);
        QCOMPARE(skipped.nextKey, QStringLiteral("h3"));
        QVERIFY(!skipped.orderedKeys.contains(QStringLiteral("h2.5")));
        QCOMPARE(navigateOne(known.at(3), known, skip).previousKey, QStringLiteral("h2"));
        // From the novella itself the way on is still known.
        QCOMPARE(navigateOne(known.at(2), known, skip).nextKey, QStringLiteral("h3"));
    }

    void anOmnibusCountsAsEveryBookInIt()
    {
        const QList<SeriesBook> known = {
            entry(QStringLiteral("omnibus"), Holmes, QStringLiteral("1-3"),
                  ReadingStatus::Finished),
            entry(QStringLiteral("h4"), Holmes, QStringLiteral("4")),
            entry(QStringLiteral("h5"), Holmes, QStringLiteral("5")),
        };
        const SeriesNavigation fromOmnibus = navigateOne(known.at(0), known);
        QCOMPARE(fromOmnibus.nextKey, QStringLiteral("h4"));
        QCOMPARE(fromOmnibus.position, 1);
        QCOMPARE(fromOmnibus.finishedCount, 3);
        QCOMPARE(fromOmnibus.knownCount, 5);

        const SeriesNavigation fromFour = navigateOne(known.at(1), known);
        QCOMPARE(fromFour.previousKey, QStringLiteral("omnibus"));
        QCOMPARE(fromFour.position, 2);
        QCOMPARE(fromFour.nextUnfinishedKey, QStringLiteral("h4"));

        // Single volumes are preferred to an omnibus for the same stop, and a
        // finished omnibus means books 1-3 need not be heard again.
        const QList<SeriesBook> mixed = known
            + QList{entry(QStringLiteral("h1"), Holmes, QStringLiteral("1")),
                    entry(QStringLiteral("h2"), Holmes, QStringLiteral("2")),
                    entry(QStringLiteral("h3"), Holmes, QStringLiteral("3"))};
        const SeriesNavigation fromOne = navigateOne(mixed.at(3), mixed);
        QCOMPARE(fromOne.nextKey, QStringLiteral("h2"));
        QCOMPARE(fromOne.nextUnfinishedKey, QStringLiteral("h4"));
        QCOMPARE(fromOne.orderedKeys.constFirst(), QStringLiteral("h1"));
    }

    void gapsAreReportedAndSkippedOver()
    {
        const QList<SeriesBook> known = {
            entry(QStringLiteral("b1"), Holmes, QStringLiteral("1")),
            entry(QStringLiteral("b2"), Holmes, QStringLiteral("2")),
            entry(QStringLiteral("b4"), Holmes, QStringLiteral("4")),
            entry(QStringLiteral("b6"), Holmes, QStringLiteral("6")),
        };
        const SeriesNavigation navigation = navigateOne(known.at(1), known);
        QCOMPARE(navigation.nextKey, QStringLiteral("b4"));
        QCOMPARE(navigation.missingNumbers, (QList<int>{3, 5}));
        QCOMPARE(navigation.missingBeforeNext, QList<int>{3});
        QCOMPARE(navigation.highestNumber, 6);
        QCOMPARE(navigation.knownCount, 4);
    }

    void prefersTheDownloadedThenSameNarratorThenSameLanguageEdition()
    {
        SeriesBook current =
            entry(QStringLiteral("anne-1"), QStringLiteral("Anne"), QStringLiteral("1"));
        current.narrators = {QStringLiteral("Karen Savage")};
        SeriesBook otherNarrator =
            entry(QStringLiteral("anne-2-a"), QStringLiteral("Anne"), QStringLiteral("2"));
        otherNarrator.narrators = {QStringLiteral("Someone Else")};
        SeriesBook sameNarrator =
            entry(QStringLiteral("anne-2-b"), QStringLiteral("Anne"), QStringLiteral("2"));
        sameNarrator.narrators = {QStringLiteral("karen savage")};
        SeriesBook downloaded =
            entry(QStringLiteral("anne-2-c"), QStringLiteral("Anne"), QStringLiteral("2"));
        downloaded.language = QStringLiteral("fr");
        downloaded.downloaded = true;
        SeriesBook sameNarratorFrench = sameNarrator;
        sameNarratorFrench.key = QStringLiteral("anne-2-d");
        sameNarratorFrench.language = QStringLiteral("fr");

        QCOMPARE(navigateOne(current, {otherNarrator, sameNarrator, downloaded}).nextKey,
                 QStringLiteral("anne-2-c"));
        QCOMPARE(navigateOne(current, {otherNarrator, sameNarrator}).nextKey,
                 QStringLiteral("anne-2-b"));
        QCOMPARE(navigateOne(current, {sameNarratorFrench, sameNarrator}).nextKey,
                 QStringLiteral("anne-2-b"));
        // One edition per stop in the reading order.
        QCOMPARE(navigateOne(current, {otherNarrator, sameNarrator, downloaded}).orderedKeys,
                 (QStringList{QStringLiteral("anne-1"), QStringLiteral("anne-2-c")}));
        // A finished other edition makes the stop finished.
        otherNarrator.status = ReadingStatus::Finished;
        QCOMPARE(navigateOne(current, {otherNarrator, sameNarrator}).finishedCount, 1);
    }

    void withoutSequencesTheOrderIsEstimatedAndFlagged()
    {
        QList<SeriesBook> known;
        for (const Candidate &candidate : oz()) {
            SeriesBook book = seriesBook(candidate);
            book.series.first().sequence.clear();
            known.append(book);
        }
        known[0].status = ReadingStatus::Finished;
        std::reverse(known.begin(), known.end());
        const SeriesBook ozma = known.at(2); // 1907

        const SeriesNavigation byYear = navigateOne(ozma, known);
        QCOMPARE(byYear.basis, SeriesOrderBasis::PublicationYear);
        QCOMPARE(byYear.confidence, SeriesConfidence::Low);
        QCOMPARE(byYear.previousKey, QStringLiteral("oz-2"));
        QCOMPARE(byYear.nextKey, QStringLiteral("oz-4"));
        QCOMPARE(byYear.position, 3);
        QCOMPARE(byYear.knownCount, 5);
        QCOMPARE(byYear.finishedCount, 1);
        QCOMPARE(byYear.nextUnfinishedKey, QStringLiteral("oz-2"));

        // Nothing but titles: natural order ("Part 2" before "Part 10").
        QList<SeriesBook> titled = {
            entry(QStringLiteral("p10"), QStringLiteral("Saga"), {}),
            entry(QStringLiteral("p2"), QStringLiteral("Saga"), {}),
            entry(QStringLiteral("p1"), QStringLiteral("Saga"), {}),
        };
        titled[0].title = QStringLiteral("Saga Part 10");
        titled[1].title = QStringLiteral("Saga Part 2");
        titled[2].title = QStringLiteral("The Saga Part 1");
        const SeriesNavigation byTitle = navigateOne(titled.at(1), titled);
        QCOMPARE(byTitle.basis, SeriesOrderBasis::Title);
        QCOMPARE(byTitle.orderedKeys,
                 (QStringList{QStringLiteral("p1"), QStringLiteral("p2"), QStringLiteral("p10")}));
        QCOMPARE(byTitle.nextKey, QStringLiteral("p10"));
    }

    void booksWithoutAPositionAreListedButNotPlaced()
    {
        QList<SeriesBook> known = anneBooks(1).mid(0, 3);
        known.append(entry(QStringLiteral("anne-extra"), QStringLiteral("Anne of Green Gables"),
                           QStringLiteral("Short stories")));
        const SeriesNavigation navigation = navigateOne(known.at(0), known);
        QCOMPARE(navigation.confidence, SeriesConfidence::Medium);
        QCOMPARE(navigation.unplacedKeys, QStringList{QStringLiteral("anne-extra")});
        QCOMPARE(navigation.nextKey, QStringLiteral("anne-2"));
    }

    void aBookInTwoSeriesIsNavigatedInBoth()
    {
        SeriesBook current = entry(QStringLiteral("hound"), Holmes, QStringLiteral("5"));
        current.series.append({SeriesId(), QStringLiteral("Conan Doyle Universe"), {}});
        current.year = 1902;
        SeriesBook memoirs = entry(QStringLiteral("memoirs"), Holmes, QStringLiteral("4"));
        SeriesBook returned = entry(QStringLiteral("return"), Holmes, QStringLiteral("6"));
        SeriesBook lostWorld =
            entry(QStringLiteral("lost-world"), QStringLiteral("Conan Doyle Universe"), {});
        lostWorld.year = 1912;
        SeriesBook unrelated =
            entry(QStringLiteral("oz-1"), QStringLiteral("Oz"), QStringLiteral("1"));

        const QList<SeriesNavigation> all =
            SeriesNavigator().navigate(current, {lostWorld, returned, unrelated, memoirs, current});
        QCOMPARE(all.size(), 2);
        QCOMPARE(all.at(0).seriesName, Holmes);
        QCOMPARE(all.at(0).previousKey, QStringLiteral("memoirs"));
        QCOMPARE(all.at(0).nextKey, QStringLiteral("return"));
        QCOMPARE(all.at(1).seriesName, QStringLiteral("Conan Doyle Universe"));
        QCOMPARE(all.at(1).nextKey, QStringLiteral("lost-world"));
        QCOMPARE(all.at(1).confidence, SeriesConfidence::Low);
        QVERIFY(!all.at(0).orderedKeys.contains(QStringLiteral("oz-1")));
    }

    void aBookInNoSeriesHasNoNavigation()
    {
        SeriesBook loner;
        loner.key = QStringLiteral("loner");
        QVERIFY(SeriesNavigator().navigate(loner, anneBooks(0)).isEmpty());
    }

    void theEndOfABookOffersTheNextAndAutoplaysOnlyWhenAllowed()
    {
        const QList<SeriesBook> known = anneBooks(2);
        const SeriesBook current = known.at(1);

        // ADR-021 default: offer, do not autoplay.
        SeriesNavigation navigation = navigateOne(current, known);
        QCOMPARE(navigation.endOfBookAction, EndOfBookAction::OfferNext);
        QCOMPARE(navigation.endOfBookReason, EndOfBookReason::AutoplayOff);

        SeriesNavigatorConfig autoplay;
        autoplay.autoplayNextBook = true;
        QCOMPARE(navigateOne(current, known, autoplay).endOfBookAction,
                 EndOfBookAction::AutoplayNext);

        EndOfBookState sleeping;
        sleeping.sleepTimerActive = true;
        navigation = navigateOne(current, known, autoplay, sleeping);
        QCOMPARE(navigation.endOfBookAction, EndOfBookAction::OfferNext);
        QCOMPARE(navigation.endOfBookReason, EndOfBookReason::SleepTimerActive);

        EndOfBookState seriesOff;
        seriesOff.seriesAutoplay = false;
        QCOMPARE(navigateOne(current, known, autoplay, seriesOff).endOfBookAction,
                 EndOfBookAction::OfferNext);
        EndOfBookState seriesOn;
        seriesOn.seriesAutoplay = true;
        QCOMPARE(navigateOne(current, known, {}, seriesOn).endOfBookAction,
                 EndOfBookAction::AutoplayNext);

        SeriesNavigatorConfig limited = autoplay;
        limited.autoplayStopAfterBooks = 2;
        EndOfBookState twoInARow;
        twoInARow.booksAutoplayedInARow = 2;
        navigation = navigateOne(current, known, limited, twoInARow);
        QCOMPARE(navigation.endOfBookReason, EndOfBookReason::AutoplayLimitReached);
        QCOMPARE(navigation.endOfBookAction, EndOfBookAction::OfferNext);

        SeriesNavigatorConfig off;
        off.offerNextBook = false;
        navigation = navigateOne(current, known, off);
        QCOMPARE(navigation.endOfBookAction, EndOfBookAction::None);
        QCOMPARE(navigation.endOfBookReason, EndOfBookReason::OfferDisabled);
        QCOMPARE(navigation.nextKey, QStringLiteral("anne-3")); // Still navigable.

        EndOfBookReason reason = EndOfBookReason::AutoplayOn;
        QCOMPARE(
            SeriesNavigator(autoplay).endOfBookAction(true, SeriesConfidence::Low, {}, &reason),
            EndOfBookAction::OfferNext);
        QCOMPARE(reason, EndOfBookReason::OrderUncertain);
    }

    void recordsAndCandidatesBecomeSeriesBooks()
    {
        Candidate candidate = readBy(anne().at(1), QStringLiteral("Karen Savage"));
        candidate.downloaded = true;
        const SeriesBook fromCandidate = seriesBook(candidate);
        QCOMPARE(fromCandidate.key, QStringLiteral("anne-2"));
        QCOMPARE(fromCandidate.series.constFirst().sequence, QStringLiteral("2"));
        QVERIFY(fromCandidate.downloaded);
        QCOMPARE(fromCandidate.narrators, QStringList{QStringLiteral("Karen Savage")});

        ListeningRecord record = finished(candidate, 3);
        record.status = ReadingStatus::NotStarted; // Restarted after finishing.
        QCOMPARE(seriesBook(record).status, ReadingStatus::Finished);
    }

    void nonsensePositionsDoNotRunAway()
    {
        const QList<SeriesBook> known = {
            entry(QStringLiteral("a"), Holmes, QStringLiteral("1")),
            entry(QStringLiteral("dated"), Holmes, QStringLiteral("20240131")),
        };
        const SeriesNavigation navigation = navigateOne(known.at(0), known);
        QCOMPARE(navigation.nextKey, QStringLiteral("dated"));
        QCOMPARE(navigation.knownCount, 2);
        QVERIFY(navigation.missingNumbers.isEmpty());
    }
};

QTEST_APPLESS_MAIN(TestSeriesNavigator)
#include "tst_seriesnavigator.moc"
