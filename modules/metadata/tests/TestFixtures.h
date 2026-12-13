// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QFile>
#include <QList>
#include <QPair>
#include <QString>
#include <QtEndian>

/// Helpers shared by the metadata tests. Fixtures are only ever opened
/// read-only.
namespace dogear::metadata::testing {

inline QString fixture(const QString &relative)
{
    return QStringLiteral(DOGEAR_FIXTURES_DIR) + u'/' + relative;
}

inline QByteArray readFixture(const QString &relative)
{
    QFile file(fixture(relative));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return file.readAll();
}

/// Entries (name, bytes) of a zip whose members are stored uncompressed, as
/// the LibriVox fixture is. Lets tests read "archive entries" without the
/// containers module.
inline QList<QPair<QString, QByteArray>> storedZipEntries(const QByteArray &zip)
{
    constexpr quint32 LocalHeader = 0x04034b50;
    constexpr qsizetype HeaderBytes = 30;
    QList<QPair<QString, QByteArray>> out;
    qsizetype pos = 0;
    while (pos + HeaderBytes <= zip.size()
           && qFromLittleEndian<quint32>(zip.constData() + pos) == LocalHeader) {
        const auto *p = reinterpret_cast<const uchar *>(zip.constData() + pos);
        const quint16 method = qFromLittleEndian<quint16>(p + 8);
        const quint32 size = qFromLittleEndian<quint32>(p + 18);
        const quint16 nameLength = qFromLittleEndian<quint16>(p + 26);
        const quint16 extraLength = qFromLittleEndian<quint16>(p + 28);
        const qsizetype data = pos + HeaderBytes + nameLength + extraLength;
        if (method != 0 || data + size > zip.size())
            break;
        out.append(
            {QString::fromUtf8(zip.mid(pos + HeaderBytes, nameLength)), zip.mid(data, size)});
        pos = data + size;
    }
    return out;
}

} // namespace dogear::metadata::testing
