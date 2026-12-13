// SPDX-License-Identifier: GPL-3.0-or-later
//
// OB-5 / LR-RES-1 / LR-RES-2: a process kill at any instant leaves a
// database that opens cleanly and holds every acknowledged progress save.
#include "TestSupport.h"

#include <dogear/storage/ProgressRepository.h>

#include <QProcess>
#include <QTemporaryDir>

using namespace dogear;
using namespace dogear::storage;
using namespace dogear::storage::test;
using namespace Qt::StringLiterals;

namespace {

constexpr int ReadTimeoutMs = 30'000;

/// Runs the helper until it has acknowledged @p acknowledgements saves, then
/// kills it without warning. Returns the last acknowledged position, or -1.
qint64 runAndKill(const QString &databasePath, BookId book, int acknowledgements)
{
    QProcess helper;
    helper.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    helper.start(QStringLiteral(DOGEAR_STORAGE_CRASH_HELPER),
                 {databasePath, QString::number(book.value())});
    if (!helper.waitForStarted(ReadTimeoutMs))
        return -1;

    qint64 lastAcknowledged = -1;
    int seen = 0;
    while (seen < acknowledgements) {
        if (!helper.canReadLine() && !helper.waitForReadyRead(ReadTimeoutMs))
            break;
        while (helper.canReadLine()) {
            const QByteArray line = helper.readLine().trimmed();
            if (line.startsWith("ACK ")) {
                lastAcknowledged = line.mid(4).toLongLong();
                ++seen;
            }
        }
    }
    // SIGKILL / TerminateProcess: no destructors, no checkpoint, no flush.
    helper.kill();
    helper.waitForFinished(ReadTimeoutMs);
    // Lines that arrived after the last read were acknowledged too.
    while (helper.canReadLine()) {
        const QByteArray line = helper.readLine().trimmed();
        if (line.startsWith("ACK "))
            lastAcknowledged = line.mid(4).toLongLong();
    }
    return seen >= acknowledgements ? lastAcknowledged : -1;
}

} // namespace

class TestCrashSafety : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void killedWriterLosesNoAcknowledgedProgress()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        DatabaseConfig config;
        config.filePath = directory.filePath(u"dogear.sqlite"_s);

        BookId book;
        {
            const auto created = Database::open(config);
            VERIFY_OK(created);
            book = insertBareBook(*created.value());
        }

        // Different stopping points so the kill lands in different places.
        for (const int acknowledgements : {1, 7, 40, 113, 250}) {
            const qint64 acknowledged = runAndKill(config.filePath, book, acknowledgements);
            QVERIFY2(acknowledged > 0, "the helper did not acknowledge enough saves");

            OpenReport report;
            const auto reopened = Database::open(config, &report);
            VERIFY_OK(reopened);
            QVERIFY(report.quarantinedPath.isEmpty());
            VERIFY_OK(reopened.value()->checkIntegrity(IntegrityCheck::Full));

            const auto progress = ProgressRepository(*reopened.value()).load(book);
            VERIFY_OK(progress);
            QVERIFY(progress.value().has_value());
            const qint64 stored = progress.value()->positionMs;
            QVERIFY2(stored >= acknowledged,
                     qPrintable(u"stored %1 < acknowledged %2"_s.arg(stored).arg(acknowledged)));
            // At most the one save that was under way when the kill came.
            QVERIFY(stored <= acknowledged + 1000);
            QCOMPARE(progress.value()->furthestPositionMs, stored);
        }
    }
};

QTEST_GUILESS_MAIN(TestCrashSafety)
#include "tst_crashsafety.moc"
