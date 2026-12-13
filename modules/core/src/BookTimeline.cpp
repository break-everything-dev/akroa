// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/core/BookTimeline.h>

#include <algorithm>

namespace dogear {

namespace {

/// Two positions closer than this are considered the same place. Durations
/// reported by tag readers and by decoders differ by a few frames.
constexpr qint64 AgreementToleranceMs = 2000;

} // namespace

BookTimeline::BookTimeline(const QList<Track> &tracks)
{
    m_durations.reserve(tracks.size());
    for (const Track &track : tracks)
        m_durations.append(std::max<qint64>(0, track.durationMs));
    rebuildStarts();
}

qint64 BookTimeline::trackDurationMs(int trackIndex) const
{
    if (trackIndex < 0 || trackIndex >= trackCount())
        return 0;
    return m_durations.at(trackIndex);
}

qint64 BookTimeline::trackStartMs(int trackIndex) const
{
    if (trackIndex <= 0 || isEmpty())
        return 0;
    if (trackIndex >= trackCount())
        return m_total;
    return m_starts.at(trackIndex);
}

void BookTimeline::setTrackDuration(int trackIndex, qint64 durationMs)
{
    if (trackIndex < 0 || trackIndex >= trackCount())
        return;
    m_durations[trackIndex] = std::max<qint64>(0, durationMs);
    rebuildStarts();
}

TrackPosition BookTimeline::toTrackPosition(qint64 globalMs) const
{
    if (isEmpty())
        return {};

    const qint64 clamped = std::clamp<qint64>(globalMs, 0, m_total);
    if (clamped >= m_total) {
        // Tracks of unknown duration after all known content start at the
        // end: the first of them is where listening goes on.
        for (int i = 0; i < trackCount(); ++i) {
            if (m_durations.at(i) <= 0 && m_starts.at(i) >= m_total)
                return TrackPosition{i, 0};
        }
        const int last = trackCount() - 1;
        return TrackPosition{last, m_durations.at(last)};
    }

    // Last track whose start is <= clamped. Zero-length tracks share a start
    // with their successor; upper_bound - 1 picks the one that has content.
    const auto after = std::upper_bound(m_starts.cbegin(), m_starts.cend(), clamped);
    const int index = static_cast<int>(std::distance(m_starts.cbegin(), after)) - 1;
    return TrackPosition{index, clamped - m_starts.at(index)};
}

qint64 BookTimeline::toGlobalMs(TrackPosition position) const
{
    if (isEmpty())
        return 0;
    const int index = std::clamp(position.trackIndex, 0, trackCount() - 1);
    const qint64 offset = std::clamp<qint64>(position.offsetMs, 0, m_durations.at(index));
    return m_starts.at(index) + offset;
}

qint64 BookTimeline::resolve(const Progress &progress, const QStringList &trackFingerprints) const
{
    return toGlobalMs(resolvePosition(progress, trackFingerprints));
}

TrackPosition BookTimeline::resolvePosition(const Progress &progress,
                                            const QStringList &trackFingerprints) const
{
    if (isEmpty())
        return {};

    if (!progress.trackFingerprint.isEmpty()) {
        const qsizetype found = trackFingerprints.indexOf(progress.trackFingerprint);
        if (found >= 0 && found < trackCount())
            return keptOffset(static_cast<int>(found), progress.trackPositionMs);
    }

    const bool pairInRange = progress.trackIndex >= 0 && progress.trackIndex < trackCount()
        && progress.trackPositionMs >= 0
        && progress.trackPositionMs <= m_durations.at(progress.trackIndex) + AgreementToleranceMs;
    if (pairInRange) {
        const qint64 fromPair = toGlobalMs(progress.trackIndex, progress.trackPositionMs);
        if (std::abs(fromPair - progress.positionMs) <= AgreementToleranceMs)
            return keptOffset(progress.trackIndex, progress.trackPositionMs);
    }
    // A track of unknown length cannot be checked against the global
    // position; trust the stored pair rather than land in another track.
    const bool fileUnchecked = progress.trackFingerprint.isEmpty() || trackFingerprints.isEmpty();
    if (fileUnchecked && progress.trackIndex >= 0 && progress.trackIndex < trackCount()
        && m_durations.at(progress.trackIndex) <= 0 && progress.trackPositionMs >= 0)
        return TrackPosition{progress.trackIndex, progress.trackPositionMs};

    return toTrackPosition(std::clamp<qint64>(progress.positionMs, 0, m_total));
}

TrackPosition BookTimeline::keptOffset(int trackIndex, qint64 offsetMs) const
{
    const qint64 duration = m_durations.at(trackIndex);
    if (duration <= 0)
        return TrackPosition{trackIndex, std::max<qint64>(0, offsetMs)};
    return TrackPosition{trackIndex, std::clamp<qint64>(offsetMs, 0, duration)};
}

QList<Chapter> BookTimeline::chaptersFromTracks(const QList<Track> &tracks)
{
    QList<Chapter> chapters;
    chapters.reserve(tracks.size());
    qint64 start = 0;
    for (const Track &track : tracks) {
        Chapter chapter;
        chapter.index = static_cast<int>(chapters.size());
        chapter.title = track.title;
        chapter.startMs = start;
        chapter.endMs = start + std::max<qint64>(0, track.durationMs);
        chapter.source = ChapterSource::FileBoundary;
        start = chapter.endMs;
        chapters.append(chapter);
    }
    return chapters;
}

int BookTimeline::chapterIndexAt(const QList<Chapter> &chapters, qint64 globalMs)
{
    if (chapters.isEmpty())
        return -1;
    const auto after = std::upper_bound(
        chapters.cbegin(), chapters.cend(), globalMs,
        [](qint64 position, const Chapter &chapter) { return position < chapter.startMs; });
    const auto index = std::distance(chapters.cbegin(), after) - 1;
    return static_cast<int>(std::max<qsizetype>(0, index));
}

void BookTimeline::rebuildStarts()
{
    m_starts.resize(m_durations.size());
    qint64 start = 0;
    for (qsizetype i = 0; i < m_durations.size(); ++i) {
        m_starts[i] = start;
        start += m_durations.at(i);
    }
    m_total = start;
}

} // namespace dogear
