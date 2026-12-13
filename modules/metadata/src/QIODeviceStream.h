// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <taglib.h>
#include <tiostream.h>

#include <QByteArray>
#include <QIODevice>
#include <QString>

namespace dogear::metadata::detail {

/// A read-only TagLib::IOStream over a random-access QIODevice, so TagLib
/// can read local files, archive entries and buffers alike. Every write
/// operation is a no-op and readOnly() is true, so TagLib's save() fails.
/// Compiles against TagLib 1.13 and 2.x (different offset types).
class QIODeviceStream final : public TagLib::IOStream
{
public:
#if TAGLIB_MAJOR_VERSION >= 2
    using Offset = TagLib::offset_t;
    using Length = size_t;
    using EditOffset = TagLib::offset_t;
#else
    using Offset = long;
    using Length = unsigned long;
    using EditOffset = unsigned long;
#endif

    QIODeviceStream(QIODevice &device, const QString &name);

    TagLib::FileName name() const override;
    TagLib::ByteVector readBlock(Length length) override;
    void writeBlock(const TagLib::ByteVector &data) override;
    void insert(const TagLib::ByteVector &data, EditOffset start, Length replace) override;
    void removeBlock(EditOffset start, Length length) override;
    bool readOnly() const override;
    bool isOpen() const override;
    void seek(Offset offset, Position position) override;
    void clear() override;
    Offset tell() const override;
    Offset length() override;
    void truncate(Offset length) override;

private:
    QIODevice &m_device;
    QByteArray m_name;
};

} // namespace dogear::metadata::detail
