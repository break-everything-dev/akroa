// SPDX-License-Identifier: GPL-3.0-or-later
#include "DeflateDevice.h"

#include "ByteSource.h"

#include <zlib.h>

#include <algorithm>

namespace dogear::containers {

namespace {

constexpr int RawDeflate = -15; // zlib windowBits: no header or trailer, 32 KiB window.

/// Output asked of zlib per call; its counters are 32 bits wide.
constexpr qint64 MaxInflateStepBytes = 256 * MebiByte;

// z_stream::data_type after inflate(Z_BLOCK), see zlib.h.
constexpr int UnusedBitsMask = 0x07;
constexpr int BlockStateMask = 0xC0;
constexpr int BetweenBlocks = 0x80; // A block just ended and it was not the last one.

Error corrupt(const QString &what)
{
    return makeError(ErrorCode::Corrupt, QStringLiteral("Corrupt deflated entry: %1").arg(what));
}

} // namespace

/// One zlib inflate stream and the positions it has reached.
struct DeflateDevice::Inflater {
    z_stream stream = {};
    QByteArray input;
    qint64 inputOffset = 0;  ///< Compressed bytes fetched from the archive so far.
    qint64 outputOffset = 0; ///< Uncompressed position of the next byte to produce.
    bool initialised = false;
    bool finished = false;

    Inflater()
        : input(InputBufferBytes, Qt::Uninitialized)
    {
    }
    ~Inflater()
    {
        if (initialised)
            inflateEnd(&stream);
    }
    Q_DISABLE_COPY_MOVE(Inflater)

    /// Compressed bytes zlib has actually taken.
    [[nodiscard]] qint64 consumedOffset() const { return inputOffset - qint64(stream.avail_in); }
};

DeflateDevice::DeflateDevice(std::shared_ptr<ByteSource> source, qint64 dataOffset,
                             qint64 compressedBytes, qint64 uncompressedBytes,
                             const Config &config)
    : ArchiveEntryDevice(uncompressedBytes)
    , m_source(std::move(source))
    , m_dataOffset(dataOffset)
    , m_compressedBytes(compressedBytes)
{
    const qint64 affordablePoints = qMax<qint64>(config.memoryBudgetBytes / WindowBytes, 1);
    const qint64 spanForBudget = (size() + affordablePoints - 1) / affordablePoints;
    m_spanBytes = std::max({config.deflateIndexSpanBytes, qint64(WindowBytes), spanForBudget});
    // Without a budget even one window is too much: never add a point.
    m_nextPointOffset = config.memoryBudgetBytes >= WindowBytes ? m_spanBytes : size() + 1;
    m_points.push_back(AccessPoint{}); // The start of the stream needs no window.
}

DeflateDevice::~DeflateDevice() = default;

qint64 DeflateDevice::bufferedBytes() const
{
    return m_indexBytes + (m_inflater ? InputBufferBytes : 0) + m_discard.size();
}

void DeflateDevice::notePeak()
{
    m_peakBufferedBytes = qMax(m_peakBufferedBytes, bufferedBytes());
}

ArchiveEntryDevice::Diagnostics DeflateDevice::diagnostics() const
{
    Diagnostics diagnostics;
    diagnostics.bufferedBytes = bufferedBytes();
    diagnostics.peakBufferedBytes = m_peakBufferedBytes;
    diagnostics.decodedBytes = m_decodedBytes;
    diagnostics.seekIndexPoints = int(m_points.size()) - 1;
    diagnostics.decoderRestarts = qMax(m_starts - 1, 0);
    return diagnostics;
}

const DeflateDevice::AccessPoint &DeflateDevice::pointBefore(qint64 position) const
{
    const auto after = std::upper_bound(m_points.cbegin(), m_points.cend(), position,
                                        [](qint64 value, const AccessPoint &point) {
                                            return value < point.outputOffset;
                                        });
    return *(after - 1); // Never before begin(): the first point is at offset 0.
}

Result<void> DeflateDevice::startAt(const AccessPoint &point)
{
    auto inflater = std::make_unique<Inflater>();
    if (inflateInit2(&inflater->stream, RawDeflate) != Z_OK)
        return makeError(ErrorCode::Io, QStringLiteral("Cannot start inflating (out of memory?)"));
    inflater->initialised = true;
    inflater->inputOffset = point.inputOffset;
    inflater->outputOffset = point.outputOffset;

    if (point.unusedBits > 0) {
        // The block starts in the middle of the byte before inputOffset:
        // hand zlib the bits of that byte that belong to it.
        char straddled = 0;
        if (m_source->readAt(m_dataOffset + point.inputOffset - 1, &straddled, 1) != 1)
            return corrupt(QStringLiteral("the archive is shorter than expected"));
        const int bits = uchar(straddled) >> (8 - point.unusedBits);
        if (inflatePrime(&inflater->stream, point.unusedBits, bits) != Z_OK)
            return corrupt(QStringLiteral("cannot resume at an access point"));
    }
    if (!point.window.isEmpty()
        && inflateSetDictionary(&inflater->stream,
                                reinterpret_cast<const Bytef *>(point.window.constData()),
                                uInt(point.window.size()))
            != Z_OK)
        return corrupt(QStringLiteral("cannot resume at an access point"));

    m_inflater = std::move(inflater);
    ++m_starts;
    notePeak();
    return ok();
}

void DeflateDevice::addAccessPoint()
{
    Inflater &inflater = *m_inflater;
    AccessPoint point;
    point.outputOffset = inflater.outputOffset;
    point.inputOffset = inflater.consumedOffset();
    point.unusedBits = inflater.stream.data_type & UnusedBitsMask;
    point.window.resize(WindowBytes);
    uInt windowBytes = 0;
    if (inflateGetDictionary(&inflater.stream, reinterpret_cast<Bytef *>(point.window.data()),
                             &windowBytes)
        != Z_OK)
        return;
    point.window.resize(qsizetype(windowBytes));

    m_indexBytes += WindowBytes; // What was allocated, not what is filled.
    m_nextPointOffset = point.outputOffset + m_spanBytes;
    m_points.push_back(std::move(point));
    notePeak();
}

Result<void> DeflateDevice::fillInput()
{
    Inflater &inflater = *m_inflater;
    const qint64 wanted = qMin<qint64>(InputBufferBytes, m_compressedBytes - inflater.inputOffset);
    if (wanted <= 0)
        return corrupt(QStringLiteral("the compressed data ends too early"));
    const qint64 count
        = m_source->readAt(m_dataOffset + inflater.inputOffset, inflater.input.data(), wanted);
    if (count < 0)
        return makeError(ErrorCode::Io, QStringLiteral("Reading the archive failed"));
    if (count != wanted)
        return corrupt(QStringLiteral("the archive is shorter than expected"));
    inflater.inputOffset += count;
    inflater.stream.next_in = reinterpret_cast<Bytef *>(inflater.input.data());
    inflater.stream.avail_in = uInt(count);
    return ok();
}

/// Produces the next @p size bytes of output into @p data, or throws them
/// away when @p data is null. Adds access points on the way.
Result<void> DeflateDevice::decode(char *data, qint64 size)
{
    Inflater &inflater = *m_inflater;
    if (!data && m_discard.isEmpty()) {
        m_discard.resize(DiscardBufferBytes);
        notePeak();
    }

    qint64 remaining = size;
    while (remaining > 0) {
        if (inflater.finished)
            return corrupt(QStringLiteral("the entry is shorter than its header says"));
        if (inflater.stream.avail_in == 0) {
            if (const Result<void> filled = fillInput(); !filled)
                return filled;
        }

        const qint64 step = qMin(remaining, data ? MaxInflateStepBytes : DiscardBufferBytes);
        char *target = data ? data + (size - remaining) : m_discard.data();
        inflater.stream.next_out = reinterpret_cast<Bytef *>(target);
        inflater.stream.avail_out = uInt(step);

        // Z_BLOCK makes inflate() stop at the next block boundary, the only
        // place an access point can be. Asked for only when one is due.
        const bool pointIsDue = inflater.outputOffset >= m_nextPointOffset;
        const uInt inputBefore = inflater.stream.avail_in;
        const int status = inflate(&inflater.stream, pointIsDue ? Z_BLOCK : Z_NO_FLUSH);
        const qint64 produced = step - qint64(inflater.stream.avail_out);
        inflater.outputOffset += produced;
        m_decodedBytes += produced;
        remaining -= produced;

        if (status == Z_STREAM_END) {
            inflater.finished = true;
            continue;
        }
        if (status == Z_BUF_ERROR) {
            // No progress was possible. Fine when the input ran out (the
            // next round fetches more); anything else is a broken stream.
            if (inflater.stream.avail_in == 0)
                continue;
            return corrupt(QStringLiteral("inflating stalled"));
        }
        if (status != Z_OK) {
            return corrupt(inflater.stream.msg ? QString::fromLatin1(inflater.stream.msg)
                                               : QStringLiteral("invalid deflate data"));
        }
        if (produced == 0 && inflater.stream.avail_in == inputBefore)
            return corrupt(QStringLiteral("inflating stalled"));
        if (pointIsDue && (inflater.stream.data_type & BlockStateMask) == BetweenBlocks)
            addAccessPoint();
    }
    return ok();
}

Result<void> DeflateDevice::moveTo(qint64 position)
{
    const AccessPoint &point = pointBefore(position);
    const bool mustGoBack = !m_inflater || position < m_inflater->outputOffset;
    const bool pointIsCloser = m_inflater && point.outputOffset > m_inflater->outputOffset;
    if (mustGoBack || pointIsCloser) {
        if (const Result<void> started = startAt(point); !started)
            return started;
    }
    if (position > m_inflater->outputOffset)
        return decode(nullptr, position - m_inflater->outputOffset);
    return ok();
}

Result<void> DeflateDevice::readAt(qint64 position, char *data, qint64 size)
{
    Result<void> result = moveTo(position);
    if (result)
        result = decode(data, size);
    if (!result)
        m_inflater.reset(); // Its state is unknown now; the next read starts from a point.
    return result;
}

} // namespace dogear::containers
