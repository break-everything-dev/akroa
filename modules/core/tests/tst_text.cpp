// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/core/Text.h>

#include <QTest>

using namespace dogear;

class TestText : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void formatClock_data()
    {
        QTest::addColumn<qint64>("milliseconds");
        QTest::addColumn<QString>("expected");

        QTest::newRow("zero") << qint64(0) << QStringLiteral("0:00");
        QTest::newRow("negative") << qint64(-500) << QStringLiteral("0:00");
        QTest::newRow("seconds") << qint64(59'999) << QStringLiteral("0:59");
        QTest::newRow("minutes") << qint64(125'000) << QStringLiteral("2:05");
        QTest::newRow("hours") << qint64(3'723'000) << QStringLiteral("1:02:03");
        QTest::newRow("many hours") << qint64(100LL * 3'600'000) << QStringLiteral("100:00:00");
    }

    void formatClock()
    {
        QFETCH(qint64, milliseconds);
        QFETCH(QString, expected);
        QCOMPARE(text::formatClock(milliseconds), expected);
    }

    void sortKeyDropsLeadingArticles()
    {
        QCOMPARE(text::sortKey(QStringLiteral("The Hobbit")), QStringLiteral("hobbit"));
        QCOMPARE(text::sortKey(QStringLiteral("  A  Tale of Two Cities ")),
                 QStringLiteral("tale of two cities"));
        QCOMPARE(text::sortKey(QStringLiteral("Les Misérables")), QStringLiteral("misérables"));
        QCOMPARE(text::sortKey(QStringLiteral("Emma")), QStringLiteral("emma"));
        // An article on its own is a title, not a prefix.
        QCOMPARE(text::sortKey(QStringLiteral("The ")), QStringLiteral("the"));
        QCOMPARE(text::sortKey(QStringLiteral("Theatre")), QStringLiteral("theatre"));
    }

    void naturalSortOrdersNumbersNumerically()
    {
        QStringList names = {
            QStringLiteral("Part 10.mp3"),
            QStringLiteral("part 2.mp3"),
            QStringLiteral("Part 1.mp3"),
            QStringLiteral("Part 02b.mp3"),
        };
        text::naturalSort(names);
        const QStringList expected = {
            QStringLiteral("Part 1.mp3"),
            QStringLiteral("part 2.mp3"),
            QStringLiteral("Part 02b.mp3"),
            QStringLiteral("Part 10.mp3"),
        };
        QCOMPARE(names, expected);
    }
};

QTEST_APPLESS_MAIN(TestText)
#include "tst_text.moc"
