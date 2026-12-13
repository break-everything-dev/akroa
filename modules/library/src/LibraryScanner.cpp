// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/library/LibraryScanner.h>

#include "ScanJob.h"

#include <dogear/core/ports/Clock.h>
#include <dogear/library/Logging.h>

#include <QMutex>
#include <QThread>

#include <atomic>
#include <optional>

namespace dogear::library {

struct LibraryScanner::Private {
    const FileAccess &files;
    storage::Database &database;
    CoverStore &covers;
    SystemClock systemClock;
    const Clock *clock = nullptr;

    mutable QMutex mutex;
    LibraryConfig config;

    std::unique_ptr<QThread> thread;
    std::atomic_bool cancel{false};
    std::atomic_bool running{false};
    std::optional<ScanRequest> pending;

    [[nodiscard]] const Clock &effectiveClock() const { return clock ? *clock : systemClock; }
};

namespace {

/// One request covering both: all roots if either asks for all.
ScanRequest merged(const ScanRequest &a, const ScanRequest &b)
{
    ScanRequest result;
    result.force = a.force || b.force;
    if (!a.roots.isEmpty() && !b.roots.isEmpty()) {
        result.roots = a.roots;
        for (const LibraryRootId id : b.roots) {
            if (!result.roots.contains(id))
                result.roots.append(id);
        }
    }
    return result;
}

} // namespace

LibraryScanner::LibraryScanner(const FileAccess &files, storage::Database &database,
                               CoverStore &covers, LibraryConfig config, const Clock *clock,
                               QObject *parent)
    : QObject(parent)
    , d(new Private{files, database, covers, {}, clock, {}, std::move(config), {}, {}, {}, {}})
{
    qRegisterMetaType<ScanProgress>();
    qRegisterMetaType<ScanSummary>();
    qRegisterMetaType<QList<MissingBook>>();
}

LibraryScanner::~LibraryScanner()
{
    cancel();
    waitForFinished();
}

void LibraryScanner::setConfig(const LibraryConfig &config)
{
    QMutexLocker lock(&d->mutex);
    d->config = config;
}

LibraryConfig LibraryScanner::config() const
{
    QMutexLocker lock(&d->mutex);
    return d->config;
}

void LibraryScanner::start(const ScanRequest &request)
{
    if (d->running.load()) {
        d->pending = d->pending ? merged(*d->pending, request) : request;
        return;
    }
    d->running = true;
    d->cancel = false;
    const LibraryConfig config = this->config();
    d->thread.reset(QThread::create([this, request, config] {
        const auto progress = [this](const ScanProgress &p) {
            QMetaObject::invokeMethod(
                this, [this, p] { Q_EMIT progressChanged(p); }, Qt::QueuedConnection);
        };
        const auto changed = [this] {
            QMetaObject::invokeMethod(
                this, [this] { Q_EMIT libraryChanged(); }, Qt::QueuedConnection);
        };
        detail::ScanJob job(d->files, d->database, d->covers, config, d->effectiveClock(),
                            d->cancel, progress, changed);
        const ScanSummary summary = job.run(request);
        QMetaObject::invokeMethod(
            this,
            [this, summary] {
                waitForFinished();
                d->thread.reset();
                d->running = false;
                if (!summary.missingBooks.isEmpty())
                    Q_EMIT missingBooksFound(summary.missingBooks);
                Q_EMIT finished(summary);
                if (d->pending) {
                    const ScanRequest next = *d->pending;
                    d->pending.reset();
                    start(next);
                }
            },
            Qt::QueuedConnection);
    }));
    Q_EMIT started();
    d->thread->start();
}

void LibraryScanner::cancel()
{
    d->pending.reset();
    d->cancel = true;
}

bool LibraryScanner::isRunning() const
{
    return d->running.load();
}

bool LibraryScanner::waitForFinished(int timeoutMs)
{
    if (!d->thread)
        return true;
    return timeoutMs < 0 ? d->thread->wait() : d->thread->wait(QDeadlineTimer(timeoutMs));
}

ScanSummary LibraryScanner::scanBlocking(const ScanRequest &request)
{
    d->cancel = false;
    detail::ScanJob job(d->files, d->database, d->covers, config(), d->effectiveClock(), d->cancel);
    return job.run(request);
}

} // namespace dogear::library
