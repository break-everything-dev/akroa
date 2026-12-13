// SPDX-License-Identifier: GPL-3.0-or-later
#include "SubrangeDevice.h"

#include "ByteSource.h"

namespace dogear::containers {

SubrangeDevice::SubrangeDevice(std::shared_ptr<ByteSource> source, qint64 offset,
                               qint64 sizeBytes)
    : ArchiveEntryDevice(sizeBytes)
    , m_source(std::move(source))
    , m_offset(offset)
{
}

Result<void> SubrangeDevice::readAt(qint64 position, char *data, qint64 size)
{
    const qint64 count = m_source->readAt(m_offset + position, data, size);
    if (count < 0)
        return makeError(ErrorCode::Io, QStringLiteral("Reading the archive failed"));
    if (count != size) {
        return makeError(ErrorCode::Corrupt,
                         QStringLiteral("Archive ended in the middle of an entry"));
    }
    return ok();
}

} // namespace dogear::containers
