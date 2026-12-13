// SPDX-License-Identifier: GPL-3.0-or-later
#include "ZipArchive.h"

#include "ByteSource.h"
#include "DecodeLimits.h"
#include "DeflateDevice.h"
#include "EntryPath.h"
#include "Logging.h"
#include "SubrangeDevice.h"

#include <QtEndian>

#include <zlib.h>

#include <limits>

namespace dogear::containers::zip {

namespace {

// --- Format constants (APPNOTE section numbers in brackets) -----------------

constexpr quint32 LocalHeaderSignature = 0x04034b50;     // [4.3.7]
constexpr quint32 CentralHeaderSignature = 0x02014b50;   // [4.3.12]
constexpr quint32 EndRecordSignature = 0x06054b50;       // [4.3.16]
constexpr quint32 Zip64EndRecordSignature = 0x06064b50;  // [4.3.14]
constexpr quint32 Zip64LocatorSignature = 0x07064b50;    // [4.3.15]

constexpr qint64 LocalHeaderBytes = 30;
constexpr qint64 CentralHeaderBytes = 46;
constexpr qint64 EndRecordBytes = 22;
constexpr qint64 Zip64LocatorBytes = 20;
constexpr qint64 Zip64EndRecordBytes = 56;
constexpr qint64 MaxCommentBytes = 0xFFFF;
constexpr qsizetype EndRecordCommentLengthOffset = 20;

/// Read first: enough for an end record with a short comment plus the ZIP64
/// records in front of it. Only when nothing is found there is the longest
/// possible comment searched.
constexpr qint64 QuickTailBytes = 1024;

constexpr quint16 Saturated16 = 0xFFFF;     // "see the ZIP64 field instead"
constexpr quint32 Saturated32 = 0xFFFFFFFF;

constexpr quint16 FlagEncrypted = 1U << 0;        // [4.4.4]
constexpr quint16 FlagStrongEncryption = 1U << 6;
constexpr quint16 FlagUtf8Names = 1U << 11;
constexpr quint16 FlagMaskedHeaders = 1U << 13;

constexpr quint16 MethodStored = 0; // [4.4.5]
constexpr quint16 MethodDeflate = 8;
constexpr quint16 MethodAes = 99;

constexpr quint16 ExtraZip64 = 0x0001;             // [4.5.3]
constexpr quint16 ExtraExtendedTimestamp = 0x5455; // Info-ZIP "UT"
constexpr quint16 ExtraUnicodePath = 0x7075;       // [4.6.9]
constexpr quint16 ExtraAes = 0x9901;

constexpr quint8 HostUnix = 3; // upper byte of "version made by" [4.4.2]
constexpr quint8 HostDarwin = 19;
constexpr quint32 DosDirectoryAttribute = 0x10;

Error corrupt(const QString &what)
{
    return makeError(ErrorCode::Corrupt, QStringLiteral("Corrupt ZIP archive: %1").arg(what));
}

Error unsupported(const QString &what)
{
    return makeError(ErrorCode::Unsupported, what);
}

/// Little-endian cursor over a byte range. Reading past the end yields
/// zeros and latches ok() to false; callers check ok() once per record
/// instead of after every field.
class FieldReader
{
public:
    explicit FieldReader(QByteArrayView bytes)
        : m_bytes(bytes)
    {
    }

    [[nodiscard]] bool ok() const { return !m_overrun; }
    [[nodiscard]] qsizetype remaining() const { return m_bytes.size() - m_position; }

    quint16 u16() { return fixed<quint16>(); }
    quint32 u32() { return fixed<quint32>(); }
    quint64 u64() { return fixed<quint64>(); }

    QByteArrayView take(qsizetype count)
    {
        if (count < 0 || count > remaining()) {
            m_overrun = true;
            m_position = m_bytes.size();
            return {};
        }
        const QByteArrayView taken = m_bytes.sliced(m_position, count);
        m_position += count;
        return taken;
    }

    void skip(qsizetype count) { (void)take(count); }

private:
    template <typename T>
    T fixed()
    {
        const QByteArrayView raw = take(qsizetype(sizeof(T)));
        return raw.size() == qsizetype(sizeof(T)) ? qFromLittleEndian<T>(raw.data()) : T{0};
    }

    QByteArrayView m_bytes;
    qsizetype m_position = 0;
    bool m_overrun = false;
};

/// A 64-bit field from the file as a non-negative qint64, or nullopt when it
/// does not fit (no real archive needs more than 2^63 bytes).
std::optional<qint64> toOffset(quint64 value)
{
    if (value > quint64(std::numeric_limits<qint64>::max()))
        return std::nullopt;
    return qint64(value);
}

// --- Locating the central directory ------------------------------------------

struct DirectoryLocation {
    qint64 recordedOffset = 0; ///< Where the end record says the directory starts.
    qint64 bytes = 0;
    qint64 entryCount = 0;
    qint64 end = 0; ///< Offset of the record that follows the directory.
};

/// Position of the last end-of-central-directory record in @p tail, which
/// holds the bytes of the file from @p tailOffset to its end. A record
/// whose comment ends exactly at the end of the file is the real one;
/// @p acceptTrailingBytes also allows junk after the comment.
std::optional<qint64> findEndRecord(QByteArrayView tail, qint64 tailOffset, qint64 fileSize,
                                    bool acceptTrailingBytes)
{
    std::optional<qint64> withTrailingBytes;
    for (qsizetype i = tail.size() - EndRecordBytes; i >= 0; --i) {
        if (qFromLittleEndian<quint32>(tail.data() + i) != EndRecordSignature)
            continue;
        const qint64 commentBytes
            = qFromLittleEndian<quint16>(tail.data() + i + EndRecordCommentLengthOffset);
        const qint64 recordEnd = tailOffset + i + EndRecordBytes + commentBytes;
        if (recordEnd == fileSize)
            return tailOffset + i;
        if (recordEnd < fileSize && !withTrailingBytes)
            withTrailingBytes = tailOffset + i;
    }
    return acceptTrailingBytes ? withTrailingBytes : std::nullopt;
}

struct Tail {
    QByteArray bytes;
    qint64 offset = 0;
    std::optional<qint64> endRecordOffset;
};

Result<Tail> readTail(ByteSource &source)
{
    const qint64 fileSize = source.size();
    Tail tail;
    for (const qint64 window : {QuickTailBytes, EndRecordBytes + MaxCommentBytes}) {
        const qint64 length = qMin(fileSize, window);
        Result<QByteArray> bytes = source.read(fileSize - length, length);
        if (!bytes)
            return bytes.error();
        tail.bytes = std::move(bytes).value();
        tail.offset = fileSize - length;
        const bool lastAttempt = window != QuickTailBytes || length == fileSize;
        tail.endRecordOffset = findEndRecord(tail.bytes, tail.offset, fileSize, lastAttempt);
        if (tail.endRecordOffset || lastAttempt)
            break;
    }
    return tail;
}

/// @p size bytes at @p offset, from the tail already in memory when possible.
Result<QByteArray> readNearEnd(ByteSource &source, const Tail &tail, qint64 offset, qint64 size)
{
    if (offset >= tail.offset && offset + size <= tail.offset + tail.bytes.size())
        return tail.bytes.mid(offset - tail.offset, size);
    return source.read(offset, size);
}

/// The ZIP64 end record, when there is one in front of the end record at
/// @p endRecordOffset. nullopt: plain ZIP.
Result<std::optional<DirectoryLocation>> readZip64Location(ByteSource &source, const Tail &tail,
                                                           qint64 endRecordOffset)
{
    const qint64 locatorOffset = endRecordOffset - Zip64LocatorBytes;
    if (locatorOffset < 0)
        return std::optional<DirectoryLocation>();
    const Result<QByteArray> locatorBytes
        = readNearEnd(source, tail, locatorOffset, Zip64LocatorBytes);
    if (!locatorBytes)
        return locatorBytes.error();
    FieldReader locator(locatorBytes.value());
    if (locator.u32() != Zip64LocatorSignature)
        return std::optional<DirectoryLocation>();
    const quint32 diskOfRecord = locator.u32();
    const std::optional<qint64> recordedOffset = toOffset(locator.u64());
    const quint32 diskCount = locator.u32();
    if (diskOfRecord != 0 || diskCount > 1)
        return unsupported(QStringLiteral("Split (multi-disk) ZIP archives are not supported"));

    // The record normally sits where the locator says; in an archive with
    // prepended data it has moved, but it still directly precedes the
    // locator.
    const qint64 candidates[] = {recordedOffset.value_or(-1), locatorOffset - Zip64EndRecordBytes};
    for (const qint64 recordOffset : candidates) {
        if (recordOffset < 0 || recordOffset > locatorOffset - Zip64EndRecordBytes)
            continue;
        const Result<QByteArray> recordBytes
            = readNearEnd(source, tail, recordOffset, Zip64EndRecordBytes);
        if (!recordBytes)
            return recordBytes.error();
        FieldReader record(recordBytes.value());
        if (record.u32() != Zip64EndRecordSignature)
            continue;
        record.skip(8 + 2 + 2); // record size, version made by, version needed
        const quint32 thisDisk = record.u32();
        const quint32 directoryDisk = record.u32();
        const quint64 entriesOnThisDisk = record.u64();
        const std::optional<qint64> entryCount = toOffset(record.u64());
        const std::optional<qint64> directoryBytes = toOffset(record.u64());
        const std::optional<qint64> directoryOffset = toOffset(record.u64());
        if (!record.ok() || !entryCount || !directoryBytes || !directoryOffset)
            return corrupt(QStringLiteral("bad ZIP64 end record"));
        if (thisDisk != 0 || directoryDisk != 0 || entriesOnThisDisk != quint64(*entryCount)) {
            return unsupported(
                QStringLiteral("Split (multi-disk) ZIP archives are not supported"));
        }
        DirectoryLocation location;
        location.recordedOffset = *directoryOffset;
        location.bytes = *directoryBytes;
        location.entryCount = *entryCount;
        location.end = recordOffset;
        return std::optional<DirectoryLocation>(location);
    }
    return corrupt(QStringLiteral("ZIP64 end record not found"));
}

Result<DirectoryLocation> locateDirectory(ByteSource &source)
{
    if (source.size() < EndRecordBytes)
        return corrupt(QStringLiteral("too short to be a ZIP archive"));
    const Result<Tail> tail = readTail(source);
    if (!tail)
        return tail.error();
    if (!tail->endRecordOffset) {
        return corrupt(QStringLiteral(
            "end of central directory not found (truncated download or not a ZIP archive)"));
    }
    const qint64 endRecordOffset = *tail->endRecordOffset;

    FieldReader record(QByteArrayView(tail->bytes).sliced(endRecordOffset - tail->offset));
    record.skip(4); // signature, checked by findEndRecord()
    const quint16 thisDisk = record.u16();
    const quint16 directoryDisk = record.u16();
    const quint16 entriesOnThisDisk = record.u16();
    const quint16 entryCount = record.u16();
    const quint32 directoryBytes = record.u32();
    const quint32 directoryOffset = record.u32();
    if (!record.ok())
        return corrupt(QStringLiteral("bad end of central directory"));

    Result<std::optional<DirectoryLocation>> zip64
        = readZip64Location(source, tail.value(), endRecordOffset);
    if (!zip64)
        return zip64.error();
    if (zip64.value())
        return *zip64.value();

    if (thisDisk != 0 || directoryDisk != 0 || entriesOnThisDisk != entryCount)
        return unsupported(QStringLiteral("Split (multi-disk) ZIP archives are not supported"));
    if (entryCount == Saturated16 || directoryBytes == Saturated32
        || directoryOffset == Saturated32)
        return corrupt(QStringLiteral("ZIP64 records are missing"));

    DirectoryLocation location;
    location.recordedOffset = directoryOffset;
    location.bytes = directoryBytes;
    location.entryCount = entryCount;
    location.end = endRecordOffset;
    return location;
}

struct LoadedDirectory {
    QByteArray bytes;
    /// Added to every recorded local header offset: the length of whatever
    /// was put in front of the archive after it was made (0 normally).
    qint64 baseOffset = 0;
};

bool startsWithCentralHeader(QByteArrayView bytes)
{
    return bytes.size() >= 4
        && qFromLittleEndian<quint32>(bytes.data()) == CentralHeaderSignature;
}

Result<LoadedDirectory> loadDirectory(ByteSource &source, const DirectoryLocation &location,
                                      const Config &config)
{
    if (location.entryCount > config.maxEntryCount) {
        return unsupported(QStringLiteral("ZIP archive claims %1 entries; the limit is %2")
                               .arg(location.entryCount)
                               .arg(config.maxEntryCount));
    }
    if (location.bytes > config.maxDirectoryBytes) {
        return unsupported(
            QStringLiteral("ZIP central directory of %1 bytes exceeds the limit of %2")
                .arg(location.bytes)
                .arg(config.maxDirectoryBytes));
    }
    if (location.bytes > location.end
        || location.entryCount > location.bytes / CentralHeaderBytes)
        return corrupt(QStringLiteral("central directory size does not fit the archive"));

    LoadedDirectory loaded;
    if (location.entryCount == 0)
        return loaded;

    // Where the end record says, or, for an archive with prepended data,
    // directly in front of the end record.
    const qint64 candidates[] = {location.recordedOffset, location.end - location.bytes};
    for (const qint64 offset : candidates) {
        if (offset < 0 || offset > location.end - location.bytes)
            continue;
        Result<QByteArray> bytes = source.read(offset, location.bytes);
        if (!bytes)
            return bytes.error();
        if (!startsWithCentralHeader(bytes.value()))
            continue;
        loaded.bytes = std::move(bytes).value();
        loaded.baseOffset = offset - location.recordedOffset;
        return loaded;
    }
    return corrupt(QStringLiteral("central directory not found"));
}

// --- Parsing central directory records ----------------------------------------

/// The fixed part of one central directory record, widened to 64 bits where
/// a ZIP64 extra field may override the value.
struct CentralRecord {
    quint8 hostSystem = 0;
    quint16 flags = 0;
    quint16 method = 0;
    quint16 dosTime = 0;
    quint16 dosDate = 0;
    quint32 crc32 = 0;
    quint64 compressedBytes = 0;
    quint64 uncompressedBytes = 0;
    quint64 localHeaderOffset = 0;
    quint32 diskNumber = 0;
    quint32 externalAttributes = 0;
    QByteArrayView rawName;
    QByteArrayView extra;
};

/// What the extra fields of a record contribute.
struct ExtraFields {
    bool zip64Missing = false; ///< A saturated field had no ZIP64 value.
    bool aesEncrypted = false;
    std::optional<QString> unicodePath;
    std::optional<qint64> modifiedSecs;
};

void applyZip64Field(FieldReader field, CentralRecord &record, bool has32BitSizes[3],
                     bool hasSaturatedDisk)
{
    // Only the saturated fields are present, in this fixed order [4.5.3].
    if (has32BitSizes[0])
        record.uncompressedBytes = field.u64();
    if (has32BitSizes[1])
        record.compressedBytes = field.u64();
    if (has32BitSizes[2])
        record.localHeaderOffset = field.u64();
    if (hasSaturatedDisk)
        record.diskNumber = field.u32();
    if (field.ok()) {
        has32BitSizes[0] = has32BitSizes[1] = has32BitSizes[2] = false;
    }
}

ExtraFields readExtraFields(CentralRecord &record)
{
    bool saturated[3] = {record.uncompressedBytes == Saturated32,
                         record.compressedBytes == Saturated32,
                         record.localHeaderOffset == Saturated32};
    const bool saturatedDisk = record.diskNumber == Saturated16;

    ExtraFields result;
    FieldReader extra(record.extra);
    while (extra.remaining() >= 4) {
        const quint16 id = extra.u16();
        const quint16 size = extra.u16();
        const QByteArrayView data = extra.take(size);
        if (!extra.ok())
            break; // A malformed tail; what was read so far still counts.
        FieldReader field(data);
        switch (id) {
        case ExtraZip64:
            applyZip64Field(field, record, saturated, saturatedDisk);
            break;
        case ExtraUnicodePath: {
            // version (1), CRC-32 of the header's name (4), UTF-8 name.
            const quint8 version = data.isEmpty() ? quint8(0) : quint8(data[0]);
            field.skip(1);
            const quint32 nameCrc = field.u32();
            const QByteArrayView utf8 = field.take(field.remaining());
            const quint32 actualCrc
                = quint32(::crc32(0, reinterpret_cast<const Bytef *>(record.rawName.data()),
                                  uInt(record.rawName.size())));
            // The CRC ties the field to this name; a tool that renamed the
            // entry without knowing the field leaves a stale one behind.
            if (version == 1 && field.ok() && nameCrc == actualCrc && isValidUtf8(utf8))
                result.unicodePath = QString::fromUtf8(utf8);
            break;
        }
        case ExtraExtendedTimestamp: {
            constexpr quint8 HasModificationTime = 1;
            const quint8 present = data.isEmpty() ? quint8(0) : quint8(data[0]);
            field.skip(1);
            const qint32 seconds = qint32(field.u32());
            if ((present & HasModificationTime) && field.ok())
                result.modifiedSecs = seconds;
            break;
        }
        case ExtraAes:
            result.aesEncrypted = true;
            break;
        default:
            break;
        }
    }
    result.zip64Missing = saturated[0] || saturated[1] || saturated[2];
    return result;
}

QDateTime dosDateTime(quint16 dosDate, quint16 dosTime)
{
    constexpr int DosEpochYear = 1980;
    const QDate date(((dosDate >> 9) & 0x7F) + DosEpochYear, (dosDate >> 5) & 0x0F,
                     dosDate & 0x1F);
    const QTime time((dosTime >> 11) & 0x1F, (dosTime >> 5) & 0x3F, (dosTime & 0x1F) * 2);
    return utcDateTime(date, time);
}

QString methodName(quint16 method)
{
    switch (method) {
    case MethodStored:
        return QStringLiteral("stored");
    case MethodDeflate:
        return QStringLiteral("deflate");
    case 9:
        return QStringLiteral("deflate64");
    case 12:
        return QStringLiteral("bzip2");
    case 14:
        return QStringLiteral("lzma");
    case 93:
        return QStringLiteral("zstd");
    case 95:
        return QStringLiteral("xz");
    case 98:
        return QStringLiteral("ppmd");
    case MethodAes:
        return QStringLiteral("aes");
    default:
        return QStringLiteral("method-%1").arg(method);
    }
}

QString decodeName(const CentralRecord &record, const ExtraFields &extra)
{
    QString name;
    if (record.flags & FlagUtf8Names)
        name = QString::fromUtf8(record.rawName);
    else if (extra.unicodePath)
        name = *extra.unicodePath;
    else
        name = decodeUndeclaredName(record.rawName);

    // '/' is the only separator the format allows, but tools on DOS-family
    // systems have written '\'. On Unix a backslash is an ordinary character
    // of a file name and must stay one.
    if (record.hostSystem != HostUnix && record.hostSystem != HostDarwin)
        name.replace(QLatin1Char('\\'), QLatin1Char('/'));
    return name;
}

Result<CentralRecord> readCentralRecord(FieldReader &reader)
{
    CentralRecord record;
    const quint32 signature = reader.u32();
    const quint16 versionMadeBy = reader.u16();
    reader.skip(2); // version needed to extract
    record.hostSystem = quint8(versionMadeBy >> 8);
    record.flags = reader.u16();
    record.method = reader.u16();
    record.dosTime = reader.u16();
    record.dosDate = reader.u16();
    record.crc32 = reader.u32();
    record.compressedBytes = reader.u32();
    record.uncompressedBytes = reader.u32();
    const quint16 nameBytes = reader.u16();
    const quint16 extraBytes = reader.u16();
    const quint16 commentBytes = reader.u16();
    record.diskNumber = reader.u16();
    reader.skip(2); // internal attributes
    record.externalAttributes = reader.u32();
    record.localHeaderOffset = reader.u32();
    record.rawName = reader.take(nameBytes);
    record.extra = reader.take(extraBytes);
    reader.skip(commentBytes);
    if (!reader.ok() || signature != CentralHeaderSignature)
        return corrupt(QStringLiteral("bad central directory record"));
    return record;
}

Result<void> addEntry(CentralRecord record, qint64 baseOffset, ArchiveDirectory &directory)
{
    const ExtraFields extra = readExtraFields(record);
    if (extra.zip64Missing)
        return corrupt(QStringLiteral("ZIP64 sizes are missing"));
    if (record.diskNumber != 0)
        return unsupported(QStringLiteral("Split (multi-disk) ZIP archives are not supported"));

    const std::optional<qint64> uncompressed = toOffset(record.uncompressedBytes);
    const std::optional<qint64> compressed = toOffset(record.compressedBytes);
    const std::optional<qint64> headerOffset = toOffset(record.localHeaderOffset);
    if (!uncompressed || !compressed || !headerOffset
        || *headerOffset > std::numeric_limits<qint64>::max() - baseOffset)
        return corrupt(QStringLiteral("entry size or offset out of range"));

    const QString name = decodeName(record, extra);
    const std::optional<QString> path = normalisedEntryPath(name);
    if (!path) {
        ++directory.skippedEntries;
        return ok();
    }

    ArchiveEntry entry;
    entry.path = *path;
    entry.isDirectory = name.endsWith(QLatin1Char('/'))
        || ((record.externalAttributes & DosDirectoryAttribute) && *uncompressed == 0
            && *compressed == 0);
    entry.sizeBytes = entry.isDirectory ? 0 : *uncompressed;
    entry.compressedSizeBytes = entry.isDirectory ? 0 : *compressed;
    if (!entry.isDirectory)
        entry.crc32 = record.crc32;
    entry.modified = extra.modifiedSecs ? utcFromSecsSinceEpoch(*extra.modifiedSecs)
                                        : dosDateTime(record.dosDate, record.dosTime);
    entry.compressionMethod = methodName(record.method);
    entry.isEncrypted = extra.aesEncrypted || record.method == MethodAes
        || (record.flags & (FlagEncrypted | FlagStrongEncryption | FlagMaskedHeaders));
    entry.hasCheapRandomAccess
        = !entry.isDirectory && !entry.isEncrypted && record.method == MethodStored;

    EntryRecord internal;
    internal.zipMethod = record.method;
    internal.zipFlags = record.flags;
    internal.localHeaderOffset = *headerOffset + baseOffset;
    directory.add(std::move(entry), internal);
    return ok();
}

// --- Opening an entry ------------------------------------------------------------

/// Absolute offset of the entry's data, from its local file header.
Result<qint64> locateEntryData(ByteSource &source, const EntryRecord &record,
                               qint64 compressedBytes)
{
    const Result<QByteArray> header = source.read(record.localHeaderOffset, LocalHeaderBytes);
    if (!header)
        return header.error();
    FieldReader reader(header.value());
    const quint32 signature = reader.u32();
    reader.skip(2); // version needed to extract
    const quint16 flags = reader.u16();
    const quint16 method = reader.u16();
    reader.skip(2 + 2 + 4 + 4 + 4); // time, date, CRC, sizes: the directory's values are used
    const quint16 nameBytes = reader.u16();
    const quint16 extraBytes = reader.u16();
    if (!reader.ok() || signature != LocalHeaderSignature)
        return corrupt(QStringLiteral("entry header not found"));
    if (method != record.zipMethod)
        return corrupt(QStringLiteral("entry header contradicts the directory"));
    if (flags & (FlagEncrypted | FlagStrongEncryption))
        return makeError(ErrorCode::PermissionDenied, QStringLiteral("Entry is encrypted"));

    const qint64 dataOffset
        = record.localHeaderOffset + LocalHeaderBytes + nameBytes + extraBytes;
    if (compressedBytes > source.size() || dataOffset > source.size() - compressedBytes)
        return corrupt(QStringLiteral("entry data extends past the end of the archive"));
    return dataOffset;
}

} // namespace

bool hasEndOfCentralDirectory(ByteSource &source)
{
    if (source.size() < EndRecordBytes)
        return false;
    const Result<Tail> tail = readTail(source);
    return tail.ok() && tail->endRecordOffset.has_value();
}

Result<ArchiveDirectory> readDirectory(ByteSource &source, const Config &config)
{
    const Result<DirectoryLocation> location = locateDirectory(source);
    if (!location)
        return location.error();
    const Result<LoadedDirectory> loaded = loadDirectory(source, location.value(), config);
    if (!loaded)
        return loaded.error();

    ArchiveDirectory directory;
    directory.format = ArchiveFormat::Zip;
    directory.sourceSizeBytes = source.size();
    directory.entries.reserve(location->entryCount);
    directory.records.reserve(size_t(location->entryCount));

    FieldReader reader(loaded->bytes);
    for (qint64 i = 0; i < location->entryCount; ++i) {
        Result<CentralRecord> record = readCentralRecord(reader);
        if (!record)
            return record.error();
        if (const Result<void> added
            = addEntry(std::move(record).value(), loaded->baseOffset, directory);
            !added)
            return added.error();
    }
    if (directory.skippedEntries > 0) {
        qCWarning(lcContainers) << "ZIP archive:" << directory.skippedEntries
                                << "entries with unusable paths were skipped";
    }
    return directory;
}

Result<std::unique_ptr<QIODevice>> openEntry(const std::shared_ptr<ByteSource> &source,
                                             const ArchiveDirectory &directory, int index,
                                             const Config &config)
{
    const ArchiveEntry &entry = directory.entries.at(index);
    const EntryRecord &record = directory.records.at(size_t(index));
    if (entry.isEncrypted) {
        return makeError(ErrorCode::PermissionDenied,
                         QStringLiteral("Entry is encrypted; encrypted archives are not supported"));
    }

    const Result<qint64> dataOffset
        = locateEntryData(*source, record, entry.compressedSizeBytes);
    if (!dataOffset)
        return dataOffset.error();

    switch (record.zipMethod) {
    case MethodStored:
        if (entry.compressedSizeBytes != entry.sizeBytes)
            return corrupt(QStringLiteral("stored entry with two different sizes"));
        return std::unique_ptr<QIODevice>(
            std::make_unique<SubrangeDevice>(source, dataOffset.value(), entry.sizeBytes));
    case MethodDeflate:
        if (const Result<void> allowed
            = checkDecodeLimits(entry.sizeBytes, entry.compressedSizeBytes, config);
            !allowed)
            return allowed.error();
        return std::unique_ptr<QIODevice>(std::make_unique<DeflateDevice>(
            source, dataOffset.value(), entry.compressedSizeBytes, entry.sizeBytes, config));
    default:
        return unsupported(
            QStringLiteral("ZIP compression method '%1' is not supported")
                .arg(entry.compressionMethod));
    }
}

} // namespace dogear::containers::zip
