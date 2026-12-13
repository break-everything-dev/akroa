// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Result.h>

#include <QByteArray>
#include <QIODevice>
#include <QMutex>

#include <memory>

namespace dogear::containers {

/// The bytes of an archive as positional reads ("read N bytes at offset X")
/// on top of one seekable QIODevice.
///
/// Thread-safe: reads are serialised, so any number of entry devices on any
/// threads can share one source. The size is fixed when the source is
/// created; if the underlying file shrinks afterwards, reads come back
/// short and callers report corruption.
///
/// There is no write path, and adopt() refuses devices that are open for
/// writing: an archive source cannot be modified through this class (OB-14).
class ByteSource
{
public:
    /// Takes ownership of @p device, opening it read-only if it is closed.
    /// Fails for null, sequential, unreadable or writable devices.
    [[nodiscard]] static Result<std::shared_ptr<ByteSource>>
    adopt(std::unique_ptr<QIODevice> device);

    /// Reads through a device somebody else owns, for the length of a call.
    /// @p device must be open, readable and seekable; its position changes.
    explicit ByteSource(QIODevice &device);

    [[nodiscard]] qint64 size() const { return m_size; }

    /// Copies up to @p maxSize bytes from @p offset into @p data. Returns
    /// the number of bytes copied, which is less than asked only at the end
    /// of the source, or -1 when the device fails.
    [[nodiscard]] qint64 readAt(qint64 offset, char *data, qint64 maxSize);

    /// Exactly @p size bytes from @p offset. ErrorCode::Corrupt when the
    /// range is not inside the source, ErrorCode::Io when the device fails.
    /// Allocates @p size bytes: the caller bounds it.
    [[nodiscard]] Result<QByteArray> read(qint64 offset, qint64 size);

private:
    ByteSource(std::unique_ptr<QIODevice> owned, QIODevice *device);

    QMutex m_mutex;
    std::unique_ptr<QIODevice> m_owned;
    QIODevice *m_device = nullptr;
    qint64 m_size = 0;
};

} // namespace dogear::containers
