// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/containers/ArchiveFormat.h>

#include "ByteSource.h"
#include "FormatDetection.h"
#include "LibarchiveBackend.h"
#include "Logging.h"
#include "ZipArchive.h"

#include <zlib.h>

#include <algorithm>
#include <atomic>
#include <iterator>

namespace dogear::containers {

namespace {

constexpr qint64 TarBlockBytes = 512;
constexpr qsizetype TarChecksumOffset = 148;
constexpr qsizetype TarChecksumBytes = 8;

struct Suffix {
    QLatin1String text;
    ArchiveFormat format;
};

// Longest first where one suffix ends another (".tar.gz" before ".gz"-less ".tar").
const Suffix KnownSuffixes[] = {
    {QLatin1String(".tar.gz"), ArchiveFormat::TarGzip},
    {QLatin1String(".tgz"), ArchiveFormat::TarGzip},
    {QLatin1String(".tar.bz2"), ArchiveFormat::TarBzip2},
    {QLatin1String(".tbz2"), ArchiveFormat::TarBzip2},
    {QLatin1String(".tbz"), ArchiveFormat::TarBzip2},
    {QLatin1String(".tar.xz"), ArchiveFormat::TarXz},
    {QLatin1String(".txz"), ArchiveFormat::TarXz},
    {QLatin1String(".tar.zst"), ArchiveFormat::TarZstd},
    {QLatin1String(".tzst"), ArchiveFormat::TarZstd},
    {QLatin1String(".tar"), ArchiveFormat::Tar},
    {QLatin1String(".zip"), ArchiveFormat::Zip},
    {QLatin1String(".7z"), ArchiveFormat::SevenZip},
    // The name cannot tell RAR 4 from RAR 5; the content does.
    {QLatin1String(".rar"), ArchiveFormat::Rar5},
};

const ArchiveFormat AllFormats[] = {
    ArchiveFormat::Zip,      ArchiveFormat::SevenZip, ArchiveFormat::Rar4,
    ArchiveFormat::Rar5,     ArchiveFormat::Tar,      ArchiveFormat::TarGzip,
    ArchiveFormat::TarBzip2, ArchiveFormat::TarXz,    ArchiveFormat::TarZstd,
};

bool startsWith(QByteArrayView head, QByteArrayView magic)
{
    return head.size() >= magic.size() && head.first(magic.size()) == magic;
}

/// The first tar block inside a gzip stream, or fewer bytes when the stream
/// is shorter or broken. Needs zlib only, so ".tar.gz" is recognised even
/// in a build that cannot read it.
QByteArray firstBlockOfGzip(ByteSource &source)
{
    constexpr qint64 InputStepBytes = 4096;
    constexpr qint64 MaxInputBytes = 256 * 1024; // A gzip header may carry a long name.
    constexpr int GzipWrapper = 15 + 16;         // zlib: 32 KiB window, gzip header

    z_stream stream = {};
    if (inflateInit2(&stream, GzipWrapper) != Z_OK)
        return {};
    QByteArray block(TarBlockBytes, Qt::Uninitialized);
    stream.next_out = reinterpret_cast<Bytef *>(block.data());
    stream.avail_out = uInt(block.size());

    QByteArray input(InputStepBytes, Qt::Uninitialized);
    qint64 offset = 0;
    while (stream.avail_out > 0 && offset < MaxInputBytes) {
        const qint64 count = source.readAt(offset, input.data(), input.size());
        if (count <= 0)
            break;
        offset += count;
        stream.next_in = reinterpret_cast<Bytef *>(input.data());
        stream.avail_in = uInt(count);
        const int status = inflate(&stream, Z_NO_FLUSH);
        if (status != Z_OK)
            break; // End of stream or an error: keep what was produced.
    }
    block.truncate(block.size() - qsizetype(stream.avail_out));
    inflateEnd(&stream);
    return block;
}

bool isZeroBlock(QByteArrayView block)
{
    return block.size() >= TarBlockBytes
        && std::all_of(block.cbegin(), block.cbegin() + TarBlockBytes,
                       [](char byte) { return byte == 0; });
}

/// A compressed stream: a tar archive, or just one compressed file?
ArchiveFormat compressedTar(ByteSource &source, ArchiveFormat format, QStringView fileNameHint)
{
    const ArchiveFormat hinted = formatFromFileName(fileNameHint);
    if (format == ArchiveFormat::TarGzip) {
        const QByteArray block = firstBlockOfGzip(source);
        if (isTarHeader(block) || (hinted == format && isZeroBlock(block)))
            return format;
        return ArchiveFormat::None;
    }
    if (isFormatSupported(format))
        return libarchivebackend::startsWithTarHeader(source, format) ? format
                                                                      : ArchiveFormat::None;
    // Cannot look inside: the name is all there is.
    return hinted == format ? format : ArchiveFormat::None;
}

} // namespace

bool looksLikeArchive(QStringView fileName)
{
    return formatFromFileName(fileName) != ArchiveFormat::None;
}

ArchiveFormat formatFromFileName(QStringView fileName)
{
    for (const Suffix &suffix : KnownSuffixes) {
        if (fileName.endsWith(suffix.text, Qt::CaseInsensitive))
            return suffix.format;
    }
    return ArchiveFormat::None;
}

bool isTarHeader(QByteArrayView block)
{
    if (block.size() < TarBlockBytes)
        return false;

    // The checksum field: octal digits, padded with spaces and NULs.
    qsizetype i = TarChecksumOffset;
    const qsizetype fieldEnd = TarChecksumOffset + TarChecksumBytes;
    while (i < fieldEnd && block[i] == ' ')
        ++i;
    quint32 recorded = 0;
    int digits = 0;
    for (; i < fieldEnd && block[i] >= '0' && block[i] <= '7'; ++i, ++digits)
        recorded = recorded * 8 + quint32(block[i] - '0');
    if (digits == 0)
        return false;

    // Sum of the header with the checksum field read as spaces. Old tars
    // summed signed chars, so both sums are valid.
    quint32 unsignedSum = 0;
    qint32 signedSum = 0;
    for (qsizetype k = 0; k < TarBlockBytes; ++k) {
        const bool inField = k >= TarChecksumOffset && k < fieldEnd;
        const char byte = inField ? ' ' : block[k];
        unsignedSum += uchar(byte);
        signedSum += static_cast<signed char>(byte);
    }
    return recorded == unsignedSum || qint64(recorded) == qint64(signedSum);
}

ArchiveFormat detectFormat(ByteSource &source, QStringView fileNameHint)
{
    char headBuffer[TarBlockBytes];
    const qint64 headBytes = source.readAt(0, headBuffer, TarBlockBytes);
    if (headBytes <= 0)
        return ArchiveFormat::None;
    const QByteArrayView head(headBuffer, qsizetype(headBytes));

    // "PK": a local file header, an empty archive's end record, or the
    // marker that opens a split archive.
    if (startsWith(head, "PK\x03\x04") || startsWith(head, "PK\x05\x06")
        || startsWith(head, "PK\x07\x08"))
        return ArchiveFormat::Zip;
    if (startsWith(head, QByteArrayView("7z\xBC\xAF\x27\x1C", 6)))
        return ArchiveFormat::SevenZip;
    if (startsWith(head, QByteArrayView("Rar!\x1A\x07\x01\x00", 8)))
        return ArchiveFormat::Rar5;
    if (startsWith(head, QByteArrayView("Rar!\x1A\x07\x00", 7)))
        return ArchiveFormat::Rar4;
    if (startsWith(head, "\x1F\x8B\x08"))
        return compressedTar(source, ArchiveFormat::TarGzip, fileNameHint);
    if (startsWith(head, "BZh") && head.size() >= 10
        && head.sliced(4, 6) == QByteArrayView("\x31\x41\x59\x26\x53\x59", 6))
        return compressedTar(source, ArchiveFormat::TarBzip2, fileNameHint);
    if (startsWith(head, QByteArrayView("\xFD\x37\x7A\x58\x5A\x00", 6)))
        return compressedTar(source, ArchiveFormat::TarXz, fileNameHint);
    if (startsWith(head, "\x28\xB5\x2F\xFD"))
        return compressedTar(source, ArchiveFormat::TarZstd, fileNameHint);
    if (isTarHeader(head))
        return ArchiveFormat::Tar;

    // The beginning says nothing. Two archives look like that: a ZIP with
    // something in front of it (a self-extractor), and an empty tar.
    const ArchiveFormat hinted = formatFromFileName(fileNameHint);
    if ((hinted == ArchiveFormat::Zip || fileNameHint.isEmpty())
        && zip::hasEndOfCentralDirectory(source))
        return ArchiveFormat::Zip;
    if (hinted == ArchiveFormat::Tar && isZeroBlock(head) && source.size() % TarBlockBytes == 0)
        return ArchiveFormat::Tar;
    return ArchiveFormat::None;
}

ArchiveFormat detectFormat(QIODevice &device, QStringView fileNameHint)
{
    if (!device.isReadable() || device.isSequential())
        return ArchiveFormat::None;
    const qint64 position = device.pos();
    ByteSource source(device);
    const ArchiveFormat format = detectFormat(source, fileNameHint);
    device.seek(position);
    return format;
}

bool isFormatSupported(ArchiveFormat format)
{
    const libarchivebackend::Capabilities libarchive = libarchivebackend::capabilities();
    switch (format) {
    case ArchiveFormat::None:
        return false;
    case ArchiveFormat::Zip:
        return true;
    case ArchiveFormat::SevenZip:
        // Practically every 7z archive uses LZMA or LZMA2.
        return libarchive.available && libarchive.xz;
    case ArchiveFormat::Rar4:
    case ArchiveFormat::Rar5:
    case ArchiveFormat::Tar:
        return libarchive.available;
    case ArchiveFormat::TarGzip:
        return libarchive.available && libarchive.gzip;
    case ArchiveFormat::TarBzip2:
        return libarchive.available && libarchive.bzip2;
    case ArchiveFormat::TarXz:
        return libarchive.available && libarchive.xz;
    case ArchiveFormat::TarZstd:
        return libarchive.available && libarchive.zstd;
    }
    return false;
}

QList<ArchiveFormat> supportedFormats()
{
    QList<ArchiveFormat> formats;
    for (const ArchiveFormat format : AllFormats) {
        if (isFormatSupported(format))
            formats.append(format);
    }
    return formats;
}

QString formatName(ArchiveFormat format)
{
    switch (format) {
    case ArchiveFormat::None:
        return QStringLiteral("none");
    case ArchiveFormat::Zip:
        return QStringLiteral("ZIP");
    case ArchiveFormat::SevenZip:
        return QStringLiteral("7z");
    case ArchiveFormat::Rar4:
        return QStringLiteral("RAR");
    case ArchiveFormat::Rar5:
        return QStringLiteral("RAR5");
    case ArchiveFormat::Tar:
        return QStringLiteral("tar");
    case ArchiveFormat::TarGzip:
        return QStringLiteral("tar.gz");
    case ArchiveFormat::TarBzip2:
        return QStringLiteral("tar.bz2");
    case ArchiveFormat::TarXz:
        return QStringLiteral("tar.xz");
    case ArchiveFormat::TarZstd:
        return QStringLiteral("tar.zst");
    }
    return QStringLiteral("none");
}

QDebug operator<<(QDebug debug, ArchiveFormat format)
{
    QDebugStateSaver saver(debug);
    debug.nospace().noquote() << formatName(format);
    return debug;
}

void warnUnsupportedFormatOnce(ArchiveFormat format)
{
    static std::atomic<quint32> warned{0};
    const quint32 bit = 1U << quint32(format);
    if (warned.fetch_or(bit) & bit)
        return;
    qCWarning(lcContainers).noquote()
        << formatName(format)
        << "archives cannot be read by this build (support was not compiled in);"
        << "they are skipped. Readable here:" << supportedFormats();
}

} // namespace dogear::containers
