// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/containers/ArchiveEntryDevice.h>

namespace dogear::containers {

ArchiveEntryDevice::ArchiveEntryDevice(qint64 sizeBytes)
    : m_size(qMax<qint64>(sizeBytes, 0))
{
    // Unbuffered: QIODevice then keeps no read-ahead of its own, so pos(),
    // bytesAvailable() and atEnd() are exactly what this class says.
    QIODevice::open(QIODevice::ReadOnly | QIODevice::Unbuffered);
}

ArchiveEntryDevice::~ArchiveEntryDevice() = default;

bool ArchiveEntryDevice::isSequential() const
{
    return false;
}

qint64 ArchiveEntryDevice::size() const
{
    return m_size;
}

bool ArchiveEntryDevice::open(QIODevice::OpenMode mode)
{
    const QIODevice::OpenMode allowed = QIODevice::ReadOnly | QIODevice::Unbuffered;
    if (isOpen() || !(mode & QIODevice::ReadOnly) || (mode & ~allowed)) {
        setErrorString(QStringLiteral("Archive entries can only be opened read-only"));
        return false;
    }
    m_position = 0;
    m_lastError.reset();
    return QIODevice::open(QIODevice::ReadOnly | QIODevice::Unbuffered);
}

bool ArchiveEntryDevice::seek(qint64 position)
{
    if (!isOpen() || position < 0 || position > m_size)
        return false;
    if (const Result<void> reachable = prepareSeek(position); !reachable) {
        fail(reachable.error());
        return false;
    }
    m_lastError.reset();
    m_position = position;
    return QIODevice::seek(position);
}

std::optional<Error> ArchiveEntryDevice::lastError() const
{
    return m_lastError;
}

ArchiveEntryDevice::Diagnostics ArchiveEntryDevice::diagnostics() const
{
    return {};
}

Result<void> ArchiveEntryDevice::prepareSeek(qint64)
{
    return ok();
}

qint64 ArchiveEntryDevice::readData(char *data, qint64 maxSize)
{
    const qint64 wanted = qMin(maxSize, m_size - m_position);
    if (wanted <= 0)
        return 0;
    if (const Result<void> filled = readAt(m_position, data, wanted); !filled) {
        fail(filled.error());
        return -1;
    }
    m_lastError.reset();
    m_position += wanted;
    return wanted;
}

qint64 ArchiveEntryDevice::writeData(const char *, qint64)
{
    setErrorString(QStringLiteral("Archive entries are read-only"));
    return -1;
}

void ArchiveEntryDevice::fail(const Error &error)
{
    m_lastError = error;
    setErrorString(error.message);
}

} // namespace dogear::containers
