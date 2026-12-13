// SPDX-License-Identifier: GPL-3.0-or-later
#include "Mp4Chapters.h"

#include <dogear/metadata/Normalize.h>

#include <QByteArray>
#include <QStringDecoder>

#include <cstring>
#include <optional>

namespace dogear::metadata::detail {

namespace {

constexpr qint64 MaxMoovBytes = qint64(64) * 1024 * 1024;
constexpr int MaxChapters = 4096;
constexpr int MaxTopLevelBoxes = 4096;
constexpr qint64 MaxTitleBytes = 1024;
constexpr qint64 MsPerSecond = 1000;
constexpr double NeroUnitsPerMs = 10000.0; // chpl times are in 100 ns units

/// A box's payload as a half-open range inside a buffer.
struct Span {
    qsizetype begin = 0;
    qsizetype end = 0;
};

quint32 be32(const QByteArray &b, qsizetype at)
{
    return (quint32(quint8(b.at(at))) << 24) | (quint32(quint8(b.at(at + 1))) << 16)
        | (quint32(quint8(b.at(at + 2))) << 8) | quint32(quint8(b.at(at + 3)));
}

quint64 be64(const QByteArray &b, qsizetype at)
{
    return (quint64(be32(b, at)) << 32) | be32(b, at + 4);
}

bool fits(const Span &s, qsizetype at, qsizetype bytes)
{
    return at >= s.begin && bytes >= 0 && at + bytes <= s.end;
}

/// Children of @p parent with the given type, in file order.
QList<Span> children(const QByteArray &buf, Span parent, const char *type)
{
    QList<Span> out;
    qsizetype pos = parent.begin;
    while (pos + 8 <= parent.end) {
        quint64 size = be32(buf, pos);
        qsizetype header = 8;
        if (size == 1) {
            if (pos + 16 > parent.end)
                break;
            size = be64(buf, pos + 8);
            header = 16;
        } else if (size == 0) {
            size = quint64(parent.end - pos);
        }
        if (size < quint64(header) || size > quint64(parent.end - pos))
            break;
        if (std::memcmp(buf.constData() + pos + 4, type, 4) == 0)
            out.append(Span{pos + header, pos + qsizetype(size)});
        pos += qsizetype(size);
    }
    return out;
}

std::optional<Span> child(const QByteArray &buf, Span parent, const char *type)
{
    const QList<Span> all = children(buf, parent, type);
    return all.isEmpty() ? std::nullopt : std::optional<Span>(all.first());
}

std::optional<Span> path(const QByteArray &buf, Span from,
                         std::initializer_list<const char *> types)
{
    std::optional<Span> current = from;
    for (const char *type : types) {
        current = child(buf, *current, type);
        if (!current)
            return std::nullopt;
    }
    return current;
}

/// Loads the payload of the top-level `moov` box.
std::optional<QByteArray> loadMoov(QIODevice &device)
{
    const qint64 size = device.size();
    qint64 pos = 0;
    for (int i = 0; i < MaxTopLevelBoxes && pos + 8 <= size; ++i) {
        if (!device.seek(pos))
            return std::nullopt;
        const QByteArray header = device.read(16);
        if (header.size() < 8)
            return std::nullopt;
        quint64 boxSize = be32(header, 0);
        qint64 headerLength = 8;
        if (boxSize == 1 && header.size() == 16) {
            boxSize = be64(header, 8);
            headerLength = 16;
        } else if (boxSize == 0) {
            boxSize = quint64(size - pos);
        }
        if (boxSize < quint64(headerLength) || boxSize > quint64(size - pos))
            return std::nullopt;
        if (header.mid(4, 4) == "moov") {
            const qint64 payload = qint64(boxSize) - headerLength;
            if (payload > MaxMoovBytes || !device.seek(pos + headerLength))
                return std::nullopt;
            QByteArray moov = device.read(payload);
            if (moov.size() != payload)
                return std::nullopt;
            return moov;
        }
        pos += qint64(boxSize);
    }
    return std::nullopt;
}

quint32 trackId(const QByteArray &buf, Span trak)
{
    const auto tkhd = child(buf, trak, "tkhd");
    if (!tkhd || !fits(*tkhd, tkhd->begin, 1))
        return 0;
    const qsizetype at = tkhd->begin + (buf.at(tkhd->begin) == 1 ? 20 : 12);
    return fits(*tkhd, at, 4) ? be32(buf, at) : 0;
}

QList<quint32> chapterTrackRefs(const QByteArray &buf, Span trak)
{
    QList<quint32> ids;
    const auto chap = path(buf, trak, {"tref", "chap"});
    if (!chap)
        return ids;
    for (qsizetype at = chap->begin; at + 4 <= chap->end; at += 4)
        ids.append(be32(buf, at));
    return ids;
}

/// Table of a full box: entry count at +4, entries of @p entryBytes after it.
std::optional<quint32> entryCount(const QByteArray &buf, Span box, qsizetype entryBytes)
{
    if (!fits(box, box.begin + 4, 4))
        return std::nullopt;
    const quint32 count = be32(buf, box.begin + 4);
    if (!fits(box, box.begin + 8, qsizetype(count) * entryBytes))
        return std::nullopt;
    return count;
}

QString decodeTitle(const QByteArray &bytes)
{
    if (bytes.startsWith("\xFE\xFF")) {
        QStringDecoder decoder(QStringConverter::Utf16BE);
        return decoder.decode(bytes.mid(2));
    }
    return QString::fromUtf8(bytes);
}

QList<Chapter> readTextTrack(QIODevice &device, const QByteArray &buf, Span trak)
{
    const auto mdhd = path(buf, trak, {"mdia", "mdhd"});
    const auto stbl = path(buf, trak, {"mdia", "minf", "stbl"});
    if (!mdhd || !stbl || !fits(*mdhd, mdhd->begin, 1))
        return {};
    const qsizetype tsAt = mdhd->begin + (buf.at(mdhd->begin) == 1 ? 20 : 12);
    if (!fits(*mdhd, tsAt, 4) || be32(buf, tsAt) == 0)
        return {};
    const quint64 timescale = be32(buf, tsAt);

    const auto stts = child(buf, *stbl, "stts");
    const auto stsz = child(buf, *stbl, "stsz");
    const auto stsc = child(buf, *stbl, "stsc");
    auto stco = child(buf, *stbl, "stco");
    const auto co64 = child(buf, *stbl, "co64");
    if (!stts || !stsz || !stsc || (!stco && !co64))
        return {};

    // Sample sizes.
    if (!fits(*stsz, stsz->begin + 4, 8))
        return {};
    const quint32 uniformSize = be32(buf, stsz->begin + 4);
    const quint32 sampleCount = std::min<quint32>(be32(buf, stsz->begin + 8), MaxChapters);
    if (uniformSize == 0 && !fits(*stsz, stsz->begin + 12, qsizetype(sampleCount) * 4))
        return {};
    const auto sizeOf = [&](quint32 i) {
        return uniformSize != 0 ? uniformSize : be32(buf, stsz->begin + 12 + qsizetype(i) * 4);
    };

    // Chunk offsets.
    QList<quint64> chunkOffsets;
    const bool wide = !stco;
    const Span offsets = wide ? *co64 : *stco;
    const auto chunkCount = entryCount(buf, offsets, wide ? 8 : 4);
    if (!chunkCount)
        return {};
    for (quint32 i = 0; i < *chunkCount && i < quint32(MaxChapters); ++i) {
        const qsizetype at = offsets.begin + 8 + qsizetype(i) * (wide ? 8 : 4);
        chunkOffsets.append(wide ? be64(buf, at) : be32(buf, at));
    }

    // Sample -> file offset via sample-to-chunk.
    const auto stscCount = entryCount(buf, *stsc, 12);
    if (!stscCount)
        return {};
    QList<quint64> sampleOffsets;
    for (quint32 e = 0; e < *stscCount && quint32(sampleOffsets.size()) < sampleCount; ++e) {
        const qsizetype at = stsc->begin + 8 + qsizetype(e) * 12;
        const quint32 firstChunk = be32(buf, at);
        const quint32 perChunk = be32(buf, at + 4);
        const quint32 nextFirst =
            e + 1 < *stscCount ? be32(buf, at + 12) : quint32(chunkOffsets.size()) + 1;
        for (quint32 c = firstChunk; c < nextFirst && c >= 1 && c <= quint32(chunkOffsets.size());
             ++c) {
            quint64 offset = chunkOffsets.at(c - 1);
            for (quint32 s = 0; s < perChunk && quint32(sampleOffsets.size()) < sampleCount; ++s) {
                sampleOffsets.append(offset);
                offset += sizeOf(quint32(sampleOffsets.size() - 1));
            }
        }
    }

    // Sample times.
    const auto sttsCount = entryCount(buf, *stts, 8);
    if (!sttsCount)
        return {};
    QList<Chapter> chapters;
    quint64 time = 0;
    quint32 sample = 0;
    for (quint32 e = 0; e < *sttsCount && sample < quint32(sampleOffsets.size()); ++e) {
        const qsizetype at = stts->begin + 8 + qsizetype(e) * 8;
        const quint32 count = be32(buf, at);
        const quint32 delta = be32(buf, at + 4);
        for (quint32 k = 0; k < count && sample < quint32(sampleOffsets.size()); ++k, ++sample) {
            const quint64 offset = sampleOffsets.at(sample);
            const quint32 size = sizeOf(sample);
            QString title;
            if (size >= 2 && offset + size <= quint64(device.size())
                && device.seek(qint64(offset))) {
                const QByteArray data = device.read(std::min<qint64>(size, MaxTitleBytes + 2));
                if (data.size() >= 2) {
                    const qsizetype length =
                        (qsizetype(quint8(data.at(0))) << 8) | quint8(data.at(1));
                    title = decodeTitle(data.mid(2, std::min(length, data.size() - 2)));
                }
            }
            Chapter chapter;
            chapter.title = title.trimmed();
            chapter.startMs = qint64(time * MsPerSecond / timescale);
            chapter.endMs = qint64((time + delta) * MsPerSecond / timescale);
            chapter.source = ChapterSource::Embedded;
            chapters.append(chapter);
            time += delta;
        }
    }
    return chapters;
}

QList<Chapter> readNero(const QByteArray &buf, Span moov)
{
    const auto chpl = path(buf, moov, {"udta", "chpl"});
    if (!chpl || !fits(*chpl, chpl->begin, 5))
        return {};
    qsizetype at = chpl->begin + 4;
    if (buf.at(chpl->begin) != 0)
        at += 4; // version 1 has a reserved word before the count
    if (!fits(*chpl, at, 1))
        return {};
    const int count = quint8(buf.at(at++));
    QList<Chapter> chapters;
    for (int i = 0; i < count; ++i) {
        if (!fits(*chpl, at, 9))
            break;
        const quint64 start = be64(buf, at);
        const qsizetype length = quint8(buf.at(at + 8));
        at += 9;
        if (!fits(*chpl, at, length))
            break;
        Chapter chapter;
        chapter.title = QString::fromUtf8(buf.mid(at, length)).trimmed();
        chapter.startMs = qint64(double(start) / NeroUnitsPerMs);
        chapter.source = ChapterSource::Embedded;
        chapters.append(chapter);
        at += length;
    }
    return chapters;
}

} // namespace

Mp4Chapters readMp4Chapters(QIODevice &device, qint64 durationMs)
{
    Mp4Chapters result;
    const std::optional<QByteArray> moov = loadMoov(device);
    if (!moov)
        return result;
    const Span root{0, moov->size()};
    const QList<Span> traks = children(*moov, root, "trak");

    QList<quint32> referenced;
    for (const Span &trak : traks)
        referenced += chapterTrackRefs(*moov, trak);
    for (const Span &trak : traks) {
        if (!referenced.contains(trackId(*moov, trak)))
            continue;
        QList<Chapter> chapters = readTextTrack(device, *moov, trak);
        if (!chapters.isEmpty()) {
            normalize::finalizeChapters(chapters, durationMs);
            result.chapters = chapters;
            result.kind = ChapterKind::Mp4QuickTime;
            return result;
        }
    }
    QList<Chapter> nero = readNero(*moov, root);
    if (!nero.isEmpty()) {
        normalize::finalizeChapters(nero, durationMs);
        result.chapters = nero;
        result.kind = ChapterKind::Mp4Nero;
    }
    return result;
}

} // namespace dogear::metadata::detail
