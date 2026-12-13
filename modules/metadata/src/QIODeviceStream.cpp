// SPDX-License-Identifier: GPL-3.0-or-later
#include "QIODeviceStream.h"

#include <algorithm>

namespace dogear::metadata::detail {

namespace {
/// Upper bound for one read, so a corrupt size field cannot make us allocate
/// gigabytes (bytes).
constexpr qint64 MaxBlockBytes = qint64(256) * 1024 * 1024;
} // namespace

QIODeviceStream::QIODeviceStream(QIODevice &device, const QString &name)
    : m_device(device)
    , m_name(name.toUtf8())
{
}

TagLib::FileName QIODeviceStream::name() const
{
    return TagLib::FileName(m_name.constData());
}

TagLib::ByteVector QIODeviceStream::readBlock(Length length)
{
    const qint64 remaining = std::max<qint64>(0, m_device.size() - m_device.pos());
    const qint64 wanted = std::min({qint64(length), remaining, MaxBlockBytes});
    if (wanted <= 0)
        return {};
    const QByteArray bytes = m_device.read(wanted);
    return TagLib::ByteVector(bytes.constData(), static_cast<unsigned int>(bytes.size()));
}

void QIODeviceStream::writeBlock(const TagLib::ByteVector &) { }

void QIODeviceStream::insert(const TagLib::ByteVector &, EditOffset, Length) { }

void QIODeviceStream::removeBlock(EditOffset, Length) { }

bool QIODeviceStream::readOnly() const
{
    return true;
}

bool QIODeviceStream::isOpen() const
{
    return m_device.isOpen();
}

void QIODeviceStream::seek(Offset offset, Position position)
{
    qint64 target = qint64(offset);
    if (position == Current)
        target += m_device.pos();
    else if (position == End)
        target += m_device.size();
    m_device.seek(std::clamp<qint64>(target, 0, m_device.size()));
}

void QIODeviceStream::clear() { }

QIODeviceStream::Offset QIODeviceStream::tell() const
{
    return static_cast<Offset>(m_device.pos());
}

QIODeviceStream::Offset QIODeviceStream::length()
{
    return static_cast<Offset>(m_device.size());
}

void QIODeviceStream::truncate(Offset) { }

} // namespace dogear::metadata::detail
