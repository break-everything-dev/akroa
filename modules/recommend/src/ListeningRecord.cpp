// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/recommend/ListeningRecord.h>

#include <dogear/recommend/Candidate.h>

#include <algorithm>

namespace dogear::recommend {

namespace {

double fraction(qint64 positionMs, qint64 durationMs)
{
    if (durationMs <= 0)
        return 0.0;
    return std::clamp(static_cast<double>(positionMs) / static_cast<double>(durationMs), 0.0, 1.0);
}

} // namespace

double ListeningRecord::furthestFraction() const
{
    const double current = std::clamp(fractionCompleted, 0.0, 1.0);
    return std::max(current, fraction(furthestPositionMs, features.durationMs));
}

QDateTime ListeningRecord::lastActivityAt() const
{
    if (!finishedAt.isValid())
        return lastPlayedAt;
    if (!lastPlayedAt.isValid())
        return finishedAt;
    return std::max(finishedAt, lastPlayedAt);
}

qint64 totalListenedMs(const QList<ListeningEvent> &events)
{
    qint64 total = 0;
    for (const ListeningEvent &event : events) {
        if (event.kind == ListeningEventKind::Played)
            total += std::max<qint64>(0, event.toMs - event.fromMs);
    }
    return total;
}

ListeningRecord makeListeningRecord(const Book &book, const Progress &progress,
                                    qint64 totalListenedMs, const QDateTime &now,
                                    const AbandonmentRule &rule)
{
    ListeningRecord record;
    record.key = localBookKey(book.id);
    record.aliases = aliasKeys(book.externalIds);
    record.features = extractFeatures(book);
    record.status = progress.status;
    record.fractionCompleted = progress.status == ReadingStatus::Finished
        ? 1.0
        : fraction(progress.positionMs, book.durationMs);
    record.furthestPositionMs = progress.furthestPositionMs;
    record.timesFinished = progress.timesFinished;
    record.lastPlayedAt = progress.lastPlayedAt;
    record.finishedAt = progress.finishedAt;
    record.totalListenedMs = totalListenedMs;

    const bool idle = progress.lastPlayedAt.isValid() && now.isValid()
        && progress.lastPlayedAt.daysTo(now) >= rule.idleDays;
    record.abandonedEarly = progress.status == ReadingStatus::InProgress && !record.isFinished()
        && record.furthestFraction() < rule.maxFraction && idle;
    return record;
}

} // namespace dogear::recommend
