// SPDX-License-Identifier: GPL-3.0-or-later
//
// Helper for tst_storage_crashsafety. Usage: storage_crash_helper <db> <book id>
//
// Saves progress for the book in an endless loop, continuing from what is
// stored, and prints "ACK <position>" after each save() has returned. The
// test kills the process at an arbitrary moment and checks that the database
// still holds at least the last acknowledged position.
#include <dogear/storage/Database.h>
#include <dogear/storage/ProgressRepository.h>

#include <QCoreApplication>
#include <QDateTime>
#include <QStringList>

#include <cstdio>

using namespace dogear;
using namespace dogear::storage;

namespace {

constexpr qint64 StepMs = 1000;

int fail(const QString &message)
{
    std::fprintf(stderr, "crash helper: %s\n", qPrintable(message));
    return 1;
}

} // namespace

int main(int argc, char *argv[])
{
    const QCoreApplication app(argc, argv);
    const QStringList arguments = QCoreApplication::arguments();
    if (arguments.size() != 3)
        return fail(QStringLiteral("usage: storage_crash_helper <database> <book id>"));

    DatabaseConfig config;
    config.filePath = arguments.at(1);
    auto opened = Database::open(config);
    if (!opened)
        return fail(opened.error().message);
    Database &database = *opened.value();
    ProgressRepository repository(database);
    const BookId book(arguments.at(2).toLongLong());

    const auto stored = repository.load(book);
    if (!stored)
        return fail(stored.error().message);
    Progress progress = stored.value().value_or(Progress{});
    progress.bookId = book;
    progress.status = ReadingStatus::InProgress;

    for (;;) {
        const qint64 from = progress.positionMs;
        progress.positionMs += StepMs;
        progress.furthestPositionMs = progress.positionMs;
        progress.lastPlayedAt = QDateTime::currentDateTimeUtc();

        // Some history in a larger transaction, so that kills also land in
        // the middle of multi-statement writes.
        ListeningEvent event;
        event.bookId = book;
        event.fromMs = from;
        event.toMs = progress.positionMs;
        event.startedAt = progress.lastPlayedAt;
        event.endedAt = progress.lastPlayedAt;
        const Result<void> appended = database.transaction([&]() -> Result<void> {
            for (int i = 0; i < 3; ++i) {
                if (const Result<void> done = repository.appendEvent(event); !done)
                    return done;
            }
            return ok();
        });
        if (!appended)
            return fail(appended.error().message);

        if (const Result<void> saved = repository.save(progress); !saved)
            return fail(saved.error().message);
        std::printf("ACK %lld\n", static_cast<long long>(progress.positionMs));
        std::fflush(stdout);
    }
}
