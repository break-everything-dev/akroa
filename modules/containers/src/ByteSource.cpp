// SPDX-License-Identifier: GPL-3.0-or-later
#include "ByteSource.h"

#include <QMutexLocker>

namespace dogear::containers {

Result<std::shared_ptr<ByteSource>> ByteSource::adopt(std::unique_ptr<QIODevice> device)
{
    if (!device)
        return makeError(ErrorCode::InvalidArgument, QStringLiteral("No archive device"));
    if (!device->isOpen() && !device->open(QIODevice::ReadOnly)) {
        return makeError(ErrorCode::Io,
                         QStringLiteral("Cannot open archive: %1").arg(device->errorString()));
    }
    if (device->isWritable()) {
        return makeError(ErrorCode::InvalidArgument,
                         QStringLiteral("Archives must be opened read-only"));
    }
    if (!device->isReadable() || device->isSequential()) {
        return makeError(ErrorCode::Unsupported,
                         QStringLiteral("Archives need a readable, seekable device"));
    }
    QIODevice *raw = device.get();
    return std::shared_ptr<ByteSource>(new ByteSource(std::move(device), raw));
}

ByteSource::ByteSource(QIODevice &device)
    : ByteSource(nullptr, &device)
{
}

ByteSource::ByteSource(std::unique_ptr<QIODevice> owned, QIODevice *device)
    : m_owned(std::move(owned))
    , m_device(device)
    , m_size(qMax<qint64>(device->size(), 0))
{
}

qint64 ByteSource::readAt(qint64 offset, char *data, qint64 maxSize)
{
    if (offset < 0 || maxSize < 0)
        return -1;
    const qint64 wanted = qMin(maxSize, m_size - offset);
    if (wanted <= 0)
        return 0;

    const QMutexLocker locker(&m_mutex);
    if (m_device->pos() != offset && !m_device->seek(offset))
        return -1;
    qint64 done = 0;
    while (done < wanted) {
        const qint64 count = m_device->read(data + done, wanted - done);
        if (count < 0)
            return -1;
        if (count == 0)
            break; // The device is shorter than it said.
        done += count;
    }
    return done;
}

Result<QByteArray> ByteSource::read(qint64 offset, qint64 size)
{
    if (offset < 0 || size < 0 || size > m_size || offset > m_size - size) {
        return makeError(ErrorCode::Corrupt,
                         QStringLiteral("Archive refers to data beyond its end"));
    }
    QByteArray bytes(size, Qt::Uninitialized);
    const qint64 count = readAt(offset, bytes.data(), size);
    if (count < 0)
        return makeError(ErrorCode::Io, QStringLiteral("Reading the archive failed"));
    if (count != size)
        return makeError(ErrorCode::Corrupt, QStringLiteral("Archive is shorter than expected"));
    return bytes;
}

} // namespace dogear::containers
