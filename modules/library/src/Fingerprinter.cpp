// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/library/Fingerprinter.h>

#include <QCryptographicHash>
#include <QIODevice>
#include <QtEndian>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace dogear::library {

namespace {

constexpr qint64 Id3HeaderBytes = 10;
constexpr qint64 Id3v1Bytes = 128;
constexpr qint64 ApeFooterBytes = 32;
constexpr quint32 ApeHasHeaderFlag = 0x80000000u;
constexpr qint64 TailTagAllowanceBytes = Id3v1Bytes + ApeFooterBytes;
constexpr int MaxContainerSteps = 4096; ///< FLAC blocks / MP4 atoms walked at most.
constexpr int HexDigits = 32;           ///< 128 bits of the SHA-256.

const uchar *bytes(const QByteArray &data)
{
    return reinterpret_cast<const uchar *>(data.constData());
}

/// Reads exactly @p length bytes at @p position.
bool readAt(QIODevice &device, qint64 position, qint64 length, QByteArray &out)
{
    out.clear();
    if (length <= 0)
        return length == 0;
    if (!device.seek(position))
        return false;
    out.resize(length);
    qint64 done = 0;
    while (done < length) {
        const qint64 got = device.read(out.data() + done, length - done);
        if (got <= 0)
            break;
        done += got;
    }
    out.resize(done);
    return done == length;
}

/// Serves reads from a buffered block when it covers them, else the device.
class Reader
{
public:
    explicit Reader(QIODevice &device)
        : m_device(device)
    {
    }

    bool read(qint64 position, qint64 length, QByteArray &out) const
    {
        if (m_start >= 0 && position >= m_start && position + length <= m_start + m_block.size()) {
            out = m_block.mid(position - m_start, length);
            return true;
        }
        return readAt(m_device, position, length, out);
    }

    bool buffer(qint64 position, qint64 length)
    {
        m_start = -1;
        if (!readAt(m_device, position, length, m_block))
            return false;
        m_start = position;
        return true;
    }

private:
    QIODevice &m_device;
    QByteArray m_block;
    qint64 m_start = -1;
};

qint64 skipId3v2(const Reader &reader, qint64 sizeBytes)
{
    QByteArray head;
    if (sizeBytes < Id3HeaderBytes || !reader.read(0, Id3HeaderBytes, head)
        || !head.startsWith("ID3"))
        return 0;
    const uchar *p = bytes(head);
    const qint64 tagBytes = (qint64(p[6] & 0x7f) << 21) | (qint64(p[7] & 0x7f) << 14)
        | (qint64(p[8] & 0x7f) << 7) | qint64(p[9] & 0x7f);
    const bool hasFooter = (p[5] & 0x10) != 0;
    const qint64 begin = Id3HeaderBytes + tagBytes + (hasFooter ? Id3HeaderBytes : 0);
    return begin < sizeBytes ? begin : 0;
}

qint64 skipFlacMetadata(const Reader &reader, qint64 position, qint64 sizeBytes)
{
    QByteArray header;
    for (int step = 0; step < MaxContainerSteps && position + 4 <= sizeBytes; ++step) {
        if (!reader.read(position, 4, header))
            return -1;
        const uchar *p = bytes(header);
        const bool last = (p[0] & 0x80) != 0;
        position += 4 + ((qint64(p[1]) << 16) | (qint64(p[2]) << 8) | qint64(p[3]));
        if (last)
            return position < sizeBytes ? position : -1;
    }
    return -1;
}

/// The first top-level `mdat` payload, or nullopt.
std::optional<AudioRange> findMdat(const Reader &reader, qint64 sizeBytes)
{
    QByteArray header;
    qint64 position = 0;
    for (int step = 0; step < MaxContainerSteps && position + 8 <= sizeBytes; ++step) {
        if (!reader.read(position, 8, header))
            return std::nullopt;
        qint64 atomBytes = qFromBigEndian<quint32>(header.constData());
        const QByteArray type = header.mid(4, 4);
        qint64 headerBytes = 8;
        if (atomBytes == 1) {
            if (!reader.read(position + 8, 8, header))
                return std::nullopt;
            atomBytes = qint64(qFromBigEndian<quint64>(header.constData()));
            headerBytes = 16;
        } else if (atomBytes == 0) {
            atomBytes = sizeBytes - position;
        }
        if (atomBytes < headerBytes)
            return std::nullopt;
        if (type == "mdat") {
            const qint64 end = std::min(sizeBytes, position + atomBytes);
            if (end <= position + headerBytes)
                return std::nullopt;
            return AudioRange{position + headerBytes, end, end};
        }
        position += atomBytes;
    }
    return std::nullopt;
}

struct Leading {
    AudioRange range;
    bool mayHaveTrailingTags = true; ///< False for MP4: its range is exact.
};

/// Start of the audio and, for MP4, its end. Forward reads only.
Leading leadingRange(const Reader &reader, qint64 sizeBytes)
{
    const AudioRange whole{0, sizeBytes, sizeBytes};
    QByteArray magic;
    if (sizeBytes >= 12 && reader.read(0, 12, magic) && magic.mid(4, 4) == "ftyp")
        return Leading{findMdat(reader, sizeBytes).value_or(whole), false};

    qint64 begin = skipId3v2(reader, sizeBytes);
    if (begin + 4 <= sizeBytes && reader.read(begin, 4, magic) && magic == "fLaC") {
        const qint64 audio = skipFlacMetadata(reader, begin + 4, sizeBytes);
        begin = audio > 0 ? audio : 0;
    }
    return Leading{AudioRange{begin, sizeBytes, sizeBytes}, true};
}

/// End of the audio without ID3v1 and APEv2 tags at the end of the file.
qint64 trailingEnd(const Reader &reader, qint64 begin, qint64 end)
{
    QByteArray tail;
    if (end - begin >= Id3v1Bytes && reader.read(end - Id3v1Bytes, 3, tail) && tail == "TAG")
        end -= Id3v1Bytes;
    if (end - begin >= ApeFooterBytes && reader.read(end - ApeFooterBytes, ApeFooterBytes, tail)
        && tail.startsWith("APETAGEX")) {
        const qint64 tagBytes = qFromLittleEndian<quint32>(tail.constData() + 12);
        const quint32 flags = qFromLittleEndian<quint32>(tail.constData() + 20);
        const qint64 total = tagBytes + ((flags & ApeHasHeaderFlag) ? ApeFooterBytes : 0);
        if (total > 0 && total <= end - begin)
            end -= total;
    }
    return end;
}

} // namespace

Fingerprinter::Fingerprinter(qint64 sampleBytes)
    : m_sampleBytes(sampleBytes > 0 ? sampleBytes : DefaultSampleBytes)
{
}

AudioRange Fingerprinter::audioRange(QIODevice &device, qint64 sizeBytes)
{
    const Reader reader(device);
    const Leading leading = leadingRange(reader, sizeBytes);
    AudioRange range = leading.range;
    if (leading.mayHaveTrailingTags)
        range.endBytes = trailingEnd(reader, range.beginBytes, sizeBytes);
    if (range.beginBytes >= range.endBytes)
        return AudioRange{0, sizeBytes, sizeBytes};
    return range;
}

Result<QString> Fingerprinter::track(QIODevice &device, qint64 sizeBytes) const
{
    if (sizeBytes < 0)
        sizeBytes = device.size();
    if (sizeBytes <= 0)
        return makeError(ErrorCode::InvalidArgument, u"empty audio file"_s);

    const qint64 n = m_sampleBytes;
    Reader reader(device);
    const Leading leading = leadingRange(reader, sizeBytes);
    const AudioRange range = leading.range;
    const bool hasTrailingTags = leading.mayHaveTrailingTags;
    const qint64 begin = range.beginBytes;
    const qint64 span = range.spanEndBytes - begin;
    const auto ioError = [] { return makeError(ErrorCode::Io, u"cannot read audio sample"_s); };

    QList<QByteArray> samples;
    QByteArray sample;
    if (span <= 3 * n + TailTagAllowanceBytes) {
        // Small: read everything once, decide the end from the buffer.
        if (!reader.buffer(begin, span))
            return ioError();
    } else {
        // Large: start and middle first, then one block at the end, so that
        // sequential archive devices only ever move forward.
        const qint64 middle =
            begin + ((span - n) / 2) / MiddleAlignmentBytes * MiddleAlignmentBytes;
        if (!reader.read(begin, n, sample))
            return ioError();
        samples.append(sample);
        if (!reader.read(middle, n, sample))
            return ioError();
        samples.append(sample);
        const qint64 tailStart =
            std::max(middle + n, range.spanEndBytes - n - TailTagAllowanceBytes);
        if (!reader.buffer(tailStart, range.spanEndBytes - tailStart))
            return ioError();
    }
    const qint64 end =
        hasTrailingTags ? trailingEnd(reader, begin, range.endBytes) : range.endBytes;
    const qint64 length = end > begin ? end - begin : 0;
    if (length <= 0)
        return makeError(ErrorCode::InvalidArgument, u"no audio bytes"_s);

    if (length <= 3 * n) {
        samples.clear();
        if (!reader.read(begin, length, sample))
            return ioError();
        samples.append(sample);
    } else if (samples.isEmpty()) {
        const qint64 middle =
            begin + ((span - n) / 2) / MiddleAlignmentBytes * MiddleAlignmentBytes;
        for (const qint64 at : {begin, middle}) {
            if (!reader.read(at, n, sample))
                return ioError();
            samples.append(sample);
        }
    }
    if (samples.size() == 2) {
        if (!reader.read(end - n, n, sample))
            return ioError();
        samples.append(sample);
    }

    QCryptographicHash hash(QCryptographicHash::Sha256);
    const quint32 sampleLe = qToLittleEndian(quint32(n));
    const quint64 lengthLe = qToLittleEndian(quint64(length));
    hash.addData(QByteArrayView(reinterpret_cast<const char *>(&sampleLe), sizeof sampleLe));
    hash.addData(QByteArrayView(reinterpret_cast<const char *>(&lengthLe), sizeof lengthLe));
    for (const QByteArray &s : std::as_const(samples))
        hash.addData(s);
    return QString(u"t1-"_s + QString::fromLatin1(hash.result().toHex().left(HexDigits)));
}

QString Fingerprinter::book(const QStringList &trackFingerprints)
{
    QStringList sorted = trackFingerprints;
    std::sort(sorted.begin(), sorted.end());
    const QByteArray joined = sorted.join(QLatin1Char('\n')).toUtf8();
    const QByteArray digest = QCryptographicHash::hash(joined, QCryptographicHash::Sha256);
    return u"b1-"_s + QString::fromLatin1(digest.toHex().left(HexDigits));
}

} // namespace dogear::library
