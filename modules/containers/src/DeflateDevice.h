// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/containers/ArchiveEntryDevice.h>
#include <dogear/containers/Config.h>

#include <QByteArray>

#include <memory>
#include <vector>

namespace dogear::containers {

class ByteSource;

/// A deflated ZIP entry as a seekable device, without unpacking it.
///
/// Deflate can only be decoded front to back, and only with the 32 KiB of
/// output before the current point at hand. The device therefore keeps
/// *access points* (the technique of zlib's examples/zran.c): while it
/// decodes, roughly every span bytes of output and at a block boundary, it
/// notes the position in both streams plus that 32 KiB window. A read then
/// resumes inflating at the closest access point before it, or simply
/// carries on when it follows the previous read.
///
/// Costs:
///  - Sequential reading: plain inflating; an access point costs one
///    32 KiB copy per span.
///  - The first visit to a position decodes everything before it (reading
///    the last bytes of a fresh device inflates the whole entry once).
///  - Later seeks decode at most about one span, plus one deflate block.
///
/// Memory: WorkingMemoryBytes, plus 32 KiB per access point, limited to
/// Config::memoryBudgetBytes by spacing the points further apart in large
/// entries (span = max(Config::deflateIndexSpanBytes, size / points that
/// fit the budget)). With no budget at all it still works: every backward
/// seek then starts over from the beginning of the entry.
///
/// The CRC-32 of the entry is not verified: random access never sees the
/// whole stream in order.
class DeflateDevice final : public ArchiveEntryDevice
{
    Q_OBJECT

public:
    static constexpr qint64 WindowBytes = 32 * KibiByte;
    static constexpr qint64 InputBufferBytes = 64 * KibiByte;
    static constexpr qint64 DiscardBufferBytes = 64 * KibiByte;
    /// Everything but the access points: the two buffers and zlib's state.
    static constexpr qint64 WorkingMemoryBytes
        = InputBufferBytes + DiscardBufferBytes + 64 * KibiByte;

    /// The compressed bytes are [dataOffset, dataOffset + compressedBytes)
    /// of @p source, a range the caller has checked to exist.
    DeflateDevice(std::shared_ptr<ByteSource> source, qint64 dataOffset, qint64 compressedBytes,
                  qint64 uncompressedBytes, const Config &config);
    ~DeflateDevice() override;

    [[nodiscard]] Diagnostics diagnostics() const override;

protected:
    [[nodiscard]] Result<void> readAt(qint64 position, char *data, qint64 size) override;

private:
    /// A place where inflating can resume.
    struct AccessPoint {
        qint64 outputOffset = 0; ///< Uncompressed position of the next byte.
        qint64 inputOffset = 0;  ///< Compressed bytes consumed up to here.
        int unusedBits = 0;      ///< Bits of the last consumed byte that belong to the next block.
        QByteArray window;       ///< Output preceding this point (up to WindowBytes).
    };
    struct Inflater;

    [[nodiscard]] const AccessPoint &pointBefore(qint64 position) const;
    [[nodiscard]] Result<void> startAt(const AccessPoint &point);
    [[nodiscard]] Result<void> moveTo(qint64 position);
    [[nodiscard]] Result<void> decode(char *data, qint64 size);
    [[nodiscard]] Result<void> fillInput();
    void addAccessPoint();
    void notePeak();
    [[nodiscard]] qint64 bufferedBytes() const;

    std::shared_ptr<ByteSource> m_source;
    qint64 m_dataOffset = 0;
    qint64 m_compressedBytes = 0;
    qint64 m_spanBytes = 0;
    qint64 m_nextPointOffset = 0; ///< Output position from which a new access point is wanted.

    std::vector<AccessPoint> m_points; ///< Ordered; the first is the start of the stream.
    std::unique_ptr<Inflater> m_inflater;
    QByteArray m_discard;

    qint64 m_indexBytes = 0;
    qint64 m_peakBufferedBytes = 0;
    qint64 m_decodedBytes = 0;
    int m_starts = 0;
};

} // namespace dogear::containers
