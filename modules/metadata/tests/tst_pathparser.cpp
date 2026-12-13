// SPDX-License-Identifier: GPL-3.0-or-later
#include "TestFixtures.h"

#include <dogear/metadata/PathParser.h>

#include <QtTest>

using namespace dogear;
using namespace dogear::metadata;
using namespace dogear::metadata::testing;
using namespace Qt::StringLiterals;

namespace {
constexpr int ExpectedRows = 77;
constexpr int Columns = 8;
} // namespace

class PathParserTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    /// Every row of tests/fixtures/metadata/folder_name_cases.tsv (the
    /// conformance suite of the research notes, §1.3).
    void matchesFolderNameCases_data()
    {
        QTest::addColumn<QString>("input");
        QTest::addColumn<QString>("author");
        QTest::addColumn<QString>("series");
        QTest::addColumn<QString>("sequence");
        QTest::addColumn<QString>("title");
        QTest::addColumn<QString>("subtitle");
        QTest::addColumn<QString>("year");
        QTest::addColumn<QString>("narrator");

        const QStringList lines =
            QString::fromUtf8(readFixture(u"metadata/folder_name_cases.tsv"_s))
                .split(u'\n', Qt::SkipEmptyParts);
        int rows = 0;
        for (qsizetype i = 1; i < lines.size(); ++i) {
            QStringList cells = lines.at(i).split(u'\t');
            while (cells.size() < Columns)
                cells.append(QString());
            QTest::newRow(qPrintable(cells.at(0)))
                << cells.at(0) << cells.at(1) << cells.at(2) << cells.at(3) << cells.at(4)
                << cells.at(5) << cells.at(6) << cells.at(7).trimmed();
            ++rows;
        }
        QCOMPARE(rows, ExpectedRows);
    }

    void matchesFolderNameCases()
    {
        QFETCH(QString, input);
        QFETCH(QString, author);
        QFETCH(QString, series);
        QFETCH(QString, sequence);
        QFETCH(QString, title);
        QFETCH(QString, subtitle);
        QFETCH(QString, year);
        QFETCH(QString, narrator);
        const PathInfo info = PathParser::parse(input);
        QCOMPARE(info.authors.join(u"; "_s), author);
        QCOMPARE(info.series, series);
        QCOMPARE(info.sequence, sequence);
        QCOMPARE(info.title, title);
        QCOMPARE(info.subtitle, subtitle);
        QCOMPARE(info.year == 0 ? QString() : QString::number(info.year), year);
        QCOMPARE(info.narrators.join(u"; "_s), narrator);
    }

    void flagsAmbiguousPersonPairs()
    {
        QVERIFY(PathParser::parse(u"Mark Twain - Tom Sawyer"_s).ambiguous);
        QVERIFY(!PathParser::parse(u"Pride and Prejudice - Jane Austen"_s).ambiguous);
        QVERIFY(PathParser::parse(u"Discworld/Terry Pratchett - Equal Rites"_s).ambiguous);
    }

    void extractsIdsDiscsAndFlags()
    {
        const PathInfo asin =
            PathParser::parse(u"H.G. Wells - The War of the Worlds [B0EXAMPLE2]"_s);
        QCOMPARE(asin.asin, u"B0EXAMPLE2"_s);
        const PathInfo isbn = PathParser::parse(u"Emma [9780000000002]"_s);
        QCOMPARE(isbn.isbn, u"9780000000002"_s);
        QCOMPARE(PathParser::parse(u"Leo Tolstoy/War and Peace/CD 01"_s).discNumber, 1);
        QVERIFY(PathParser::parse(u"Little Women (Abridged)"_s).abridged);
        QCOMPARE(PathParser::discNumber(u"Disc 004"_s), 4);
        QCOMPARE(PathParser::discNumber(u"Discworld"_s), 0);
        QVERIFY(PathParser::isGenericContainer(u"Hörbücher"_s));
        QVERIFY(PathParser::isGenericContainer(u"#"_s));
        QVERIFY(!PathParser::isGenericContainer(u"Jane Austen"_s));
    }

    void producesLayoutAndPatternEvidence()
    {
        const PathInfo info = PathParser::parse(
            u"Arthur Conan Doyle/Sherlock Holmes/1902 - Book 5 - The Hound of the Baskervilles {Example Reader}"_s);
        const QList<Evidence> evidence = PathParser::toEvidence(info, u"path"_s);
        QCOMPARE(evidence.size(), qsizetype(2));
        QCOMPARE(evidence.at(0).kind, EvidenceKind::PathLayout);
        QCOMPARE(evidence.at(0).authors, QStringList{u"Arthur Conan Doyle"_s});
        QCOMPARE(evidence.at(0).series.first().name, u"Sherlock Holmes"_s);
        QCOMPARE(evidence.at(0).series.first().sequence, u"5"_s);
        QCOMPARE(evidence.at(1).kind, EvidenceKind::PathPattern);
        QCOMPARE(evidence.at(1).title, u"The Hound of the Baskervilles"_s);
        QCOMPARE(evidence.at(1).year, 1902);
        QCOMPARE(evidence.at(1).narrators, QStringList{u"Example Reader"_s});
        QCOMPARE(evidence.at(1).source, MetadataSource::Path);
    }
};

QTEST_GUILESS_MAIN(PathParserTest)
#include "tst_pathparser.moc"
