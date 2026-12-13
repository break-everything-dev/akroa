// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Result.h>

#include <QIODevice>

#include <optional>

namespace dogear::containers {

/// Base of every device ArchiveReader::openEntry() returns: the bytes of one
/// archive entry as a read-only, random-access QIODevice.
///
/// Contract, relied on by the audio engine:
///  - Created open (ReadOnly | Unbuffered) at position 0. isSequential() is
///    false; size() is the entry's size and never changes; pos(), atEnd()
///    and bytesAvailable() follow from it exactly.
///  - read() returns fewer bytes than asked only at the end of the entry or
///    when it fails. A failed read returns -1; lastError() says why.
///  - seek() accepts 0…size(). It returns false, leaving the position
///    untouched, when the target cannot be reached (see lastError()).
///  - Writing is impossible: write() returns -1 and open() refuses any mode
///    other than ReadOnly.
///  - The device owns everything it needs and stays valid after the
///    ArchiveReader that created it is gone.
///
/// Threading: no thread affinity, timers, signals or event loop are used.
/// A device may be used from any thread, one thread at a time. Different
/// devices, also of the same archive, may be used from different threads
/// concurrently.
class ArchiveEntryDevice : public QIODevice
{
    Q_OBJECT

public:
    /// Counters for tests and diagnostics; none of this is needed to use
    /// the device.
    struct Diagnostics {
        qint64 bufferedBytes = 0;     ///< Entry data and index data held in memory now.
        qint64 peakBufferedBytes = 0; ///< Highest bufferedBytes so far.
        qint64 decodedBytes = 0;      ///< Total bytes decoded, including re-decoding.
        int seekIndexPoints = 0;      ///< Access points of a deflate seek index.
        int decoderRestarts = 0;      ///< Times decoding started over from the entry's start.

        friend bool operator==(const Diagnostics &, const Diagnostics &) = default;
    };

    ~ArchiveEntryDevice() override;

    [[nodiscard]] bool isSequential() const final;
    [[nodiscard]] qint64 size() const final;
    bool seek(qint64 position) final;

    /// Re-opens a closed device at position 0. Only QIODevice::ReadOnly,
    /// optionally with Unbuffered, is accepted.
    bool open(QIODevice::OpenMode mode) final;

    /// Why the most recent read() or seek() failed; empty after a success.
    [[nodiscard]] std::optional<Error> lastError() const;

    [[nodiscard]] virtual Diagnostics diagnostics() const;

protected:
    explicit ArchiveEntryDevice(qint64 sizeBytes);

    /// Fills @p data with exactly @p size bytes starting at @p position.
    /// The range is guaranteed to lie inside the entry and @p size > 0.
    [[nodiscard]] virtual Result<void> readAt(qint64 position, char *data, qint64 size) = 0;

    /// Says whether a following readAt() at @p position can succeed. The
    /// default accepts everything.
    [[nodiscard]] virtual Result<void> prepareSeek(qint64 position);

    qint64 readData(char *data, qint64 maxSize) final;
    qint64 writeData(const char *data, qint64 size) final;

private:
    void fail(const Error &error);

    qint64 m_size = 0;
    qint64 m_position = 0;
    std::optional<Error> m_lastError;
};

} // namespace dogear::containers
