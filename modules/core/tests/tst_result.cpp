// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/core/Result.h>

#include <QTest>

#include <memory>

using namespace dogear;

class TestResult : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void holdsValue()
    {
        const Result<int> result = 42;
        QVERIFY(result.ok());
        QVERIFY(static_cast<bool>(result));
        QCOMPARE(result.value(), 42);
        QCOMPARE(result.valueOr(7), 42);
    }

    void holdsError()
    {
        const Result<int> result = makeError(ErrorCode::NotFound, QStringLiteral("no such book"));
        QVERIFY(!result.ok());
        QCOMPARE(result.error().code, ErrorCode::NotFound);
        QCOMPARE(result.error().message, QStringLiteral("no such book"));
        QCOMPARE(result.valueOr(7), 7);
    }

    void supportsMoveOnlyValues()
    {
        Result<std::unique_ptr<int>> result = std::make_unique<int>(5);
        QVERIFY(result.ok());
        const std::unique_ptr<int> taken = std::move(result).value();
        QCOMPARE(*taken, 5);
    }

    void voidResult()
    {
        const Result<void> success = ok();
        QVERIFY(success.ok());

        const Result<void> failure = makeError(ErrorCode::Io, QStringLiteral("disk on fire"));
        QVERIFY(!failure.ok());
        QCOMPARE(failure.error().code, ErrorCode::Io);
    }

    void arrowOperatorReachesValue()
    {
        Result<QString> result = QStringLiteral("dogear");
        QCOMPARE(result->size(), 6);
    }
};

QTEST_APPLESS_MAIN(TestResult)
#include "tst_result.moc"
