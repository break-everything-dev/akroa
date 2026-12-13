// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/containers/ArchiveEntryDevice.h>

#include <memory>

namespace dogear::containers {

class ByteSource;

/// An entry whose bytes sit in the archive as they are (a stored ZIP entry,
/// a file in a plain tar): every read is one positional read of the source.
/// Opening and seeking are O(1); nothing is buffered.
class SubrangeDevice final : public ArchiveEntryDevice
{
    Q_OBJECT

public:
    /// The range [offset, offset + sizeBytes) must lie inside @p source.
    SubrangeDevice(std::shared_ptr<ByteSource> source, qint64 offset, qint64 sizeBytes);

protected:
    [[nodiscard]] Result<void> readAt(qint64 position, char *data, qint64 size) override;

private:
    std::shared_ptr<ByteSource> m_source;
    qint64 m_offset = 0;
};

} // namespace dogear::containers
