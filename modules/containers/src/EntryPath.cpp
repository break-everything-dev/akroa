// SPDX-License-Identifier: GPL-3.0-or-later
#include "EntryPath.h"

#include <QList>
#include <QStringList>
#include <QTimeZone>

namespace dogear::containers {

namespace {

// Code page 437, upper half (0x80…0xFF). The lower half is ASCII.
constexpr char16_t Cp437UpperHalf[128] = {
    0x00C7, 0x00FC, 0x00E9, 0x00E2, 0x00E4, 0x00E0, 0x00E5, 0x00E7, // 0x80
    0x00EA, 0x00EB, 0x00E8, 0x00EF, 0x00EE, 0x00EC, 0x00C4, 0x00C5,
    0x00C9, 0x00E6, 0x00C6, 0x00F4, 0x00F6, 0x00F2, 0x00FB, 0x00F9, // 0x90
    0x00FF, 0x00D6, 0x00DC, 0x00A2, 0x00A3, 0x00A5, 0x20A7, 0x0192,
    0x00E1, 0x00ED, 0x00F3, 0x00FA, 0x00F1, 0x00D1, 0x00AA, 0x00BA, // 0xA0
    0x00BF, 0x2310, 0x00AC, 0x00BD, 0x00BC, 0x00A1, 0x00AB, 0x00BB,
    0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556, // 0xB0
    0x2555, 0x2563, 0x2551, 0x2557, 0x255D, 0x255C, 0x255B, 0x2510,
    0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x255E, 0x255F, // 0xC0
    0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x2567,
    0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256B, // 0xD0
    0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580,
    0x03B1, 0x00DF, 0x0393, 0x03C0, 0x03A3, 0x03C3, 0x00B5, 0x03C4, // 0xE0
    0x03A6, 0x0398, 0x03A9, 0x03B4, 0x221E, 0x03C6, 0x03B5, 0x2229,
    0x2261, 0x00B1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00F7, 0x2248, // 0xF0
    0x00B0, 0x2219, 0x00B7, 0x221A, 0x207F, 0x00B2, 0x25A0, 0x00A0,
};

constexpr uchar AsciiLimit = 0x80;
constexpr char32_t LastCodePoint = 0x10FFFF;
constexpr char32_t FirstSurrogate = 0xD800;
constexpr char32_t LastSurrogate = 0xDFFF;

bool isAscii(QByteArrayView bytes)
{
    for (const char byte : bytes) {
        if (uchar(byte) >= AsciiLimit)
            return false;
    }
    return true;
}

} // namespace

std::optional<QString> normalisedEntryPath(QStringView raw)
{
    // Twice the limit leaves room for separators that normalisation drops
    // while still bounding the work on absurd input.
    if (raw.size() > 2 * MaxEntryPathLength || raw.contains(QChar(QChar::Null)))
        return std::nullopt;

    QStringList kept;
    const QList<QStringView> segments = raw.split(u'/', Qt::SkipEmptyParts);
    for (const QStringView segment : segments) {
        if (segment == u".")
            continue;
        if (segment == u"..")
            return std::nullopt;
        kept.append(segment.toString());
    }
    QString path = kept.join(QLatin1Char('/'));
    if (path.isEmpty() || path.size() > MaxEntryPathLength)
        return std::nullopt;
    return path;
}

bool isValidUtf8(QByteArrayView bytes)
{
    const qsizetype size = bytes.size();
    qsizetype i = 0;
    while (i < size) {
        const uchar lead = uchar(bytes[i]);
        if (lead < AsciiLimit) {
            ++i;
            continue;
        }
        int continuationBytes = 0;
        char32_t smallestAllowed = 0;
        char32_t codePoint = 0;
        if ((lead & 0xE0) == 0xC0) {
            continuationBytes = 1;
            smallestAllowed = 0x80;
            codePoint = lead & 0x1F;
        } else if ((lead & 0xF0) == 0xE0) {
            continuationBytes = 2;
            smallestAllowed = 0x800;
            codePoint = lead & 0x0F;
        } else if ((lead & 0xF8) == 0xF0) {
            continuationBytes = 3;
            smallestAllowed = 0x10000;
            codePoint = lead & 0x07;
        } else {
            return false;
        }
        if (size - i - 1 < continuationBytes)
            return false;
        for (int k = 1; k <= continuationBytes; ++k) {
            const uchar byte = uchar(bytes[i + k]);
            if ((byte & 0xC0) != 0x80)
                return false;
            codePoint = (codePoint << 6) | (byte & 0x3F);
        }
        if (codePoint < smallestAllowed || codePoint > LastCodePoint
            || (codePoint >= FirstSurrogate && codePoint <= LastSurrogate))
            return false;
        i += continuationBytes + 1;
    }
    return true;
}

QString decodeCp437(QByteArrayView bytes)
{
    QString text;
    text.reserve(bytes.size());
    for (const char byte : bytes) {
        const uchar value = uchar(byte);
        text.append(value < AsciiLimit ? QChar(char16_t(value))
                                       : QChar(Cp437UpperHalf[value - AsciiLimit]));
    }
    return text;
}

QString decodeUndeclaredName(QByteArrayView bytes)
{
    if (isAscii(bytes))
        return QString::fromLatin1(bytes);
    if (isValidUtf8(bytes))
        return QString::fromUtf8(bytes);
    return decodeCp437(bytes);
}

QDateTime utcFromSecsSinceEpoch(qint64 secs)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    return QDateTime::fromSecsSinceEpoch(secs, QTimeZone::UTC);
#else
    return QDateTime::fromSecsSinceEpoch(secs, Qt::UTC);
#endif
}

QDateTime utcDateTime(QDate date, QTime time)
{
    if (!date.isValid() || !time.isValid())
        return {};
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    return QDateTime(date, time, QTimeZone::UTC);
#else
    return QDateTime(date, time, Qt::UTC);
#endif
}

} // namespace dogear::containers
