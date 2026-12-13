// SPDX-License-Identifier: MIT
// Helpers shared by the containers tests.
#pragma once

#include <dogear/containers/ArchiveReader.h>

#include <QBuffer>
#include <QByteArray>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QProcess>
#include <QStandardPaths>
#include <QString>
#include <QUrl>
#include <QtEndian>

#include <array>
#include <cstring>
#include <optional>

namespace dogear::containers::test {

// --- Fixtures ------------------------------------------------------------------

inline QString fixturesDir()
{
    return QString::fromUtf8(DOGEAR_FIXTURES_DIR);
}

inline QString mediaDir()
{
    return fixturesDir() + QStringLiteral("/media");
}

inline QString archivePath(const QString &name)
{
    return mediaDir() + QStringLiteral("/archives/") + name;
}

/// The folder that every `pride*` archive fixture was made from.
inline QString folderBookName()
{
    return QStringLiteral("Jane Austen - Pride and Prejudice");
}

inline QString folderBookDir()
{
    return mediaDir() + QStringLiteral("/folder-book/") + folderBookName();
}

inline QByteArray readFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return file.readAll();
}

inline bool writeFile(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

inline QByteArray sha256(const QByteArray &bytes)
{
    return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex();
}

inline quint32 crc32Of(QByteArrayView bytes)
{
    static const std::array<quint32, 256> table = [] {
        std::array<quint32, 256> values{};
        for (quint32 i = 0; i < 256; ++i) {
            quint32 value = i;
            for (int bit = 0; bit < 8; ++bit)
                value = (value & 1U) ? (0xEDB88320U ^ (value >> 1)) : (value >> 1);
            values[i] = value;
        }
        return values;
    }();
    quint32 crc = 0xFFFFFFFFU;
    for (const char byte : bytes)
        crc = table[(crc ^ uchar(byte)) & 0xFFU] ^ (crc >> 8);
    return ~crc;
}

/// Size, modification time and content hash of every file below a
/// directory, and the set of its subdirectories. Two equal snapshots prove
/// that no file was modified, added or removed in between (OB-14).
struct TreeSnapshot {
    struct File {
        qint64 sizeBytes = 0;
        qint64 modifiedMs = 0;
        QByteArray sha256;
        bool isDirectory = false;
        friend bool operator==(const File &, const File &) = default;
    };
    QMap<QString, File> files; ///< Keyed by path relative to the root.

    static TreeSnapshot take(const QString &root)
    {
        TreeSnapshot snapshot;
        const QDir rootDir(root);
        QDirIterator it(root, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            const QFileInfo info = it.fileInfo();
            File file;
            file.isDirectory = info.isDir();
            // A directory's own timestamp is not user data, and Windows may
            // move it by itself (seen intermittently on CI, never a file).
            // Every file keeps its full check; directories are checked for
            // being added, removed or turned into files.
            if (!file.isDirectory)
                file.modifiedMs = info.lastModified().toMSecsSinceEpoch();
            if (info.isFile()) {
                file.sizeBytes = info.size();
                file.sha256 = test::sha256(readFile(info.absoluteFilePath()));
            }
            snapshot.files.insert(rootDir.relativeFilePath(info.absoluteFilePath()), file);
        }
        return snapshot;
    }

    /// " (directory|file: size a -> b, mtime a -> b, sha256 differs)" for a changed entry.
    static QString describe(const File &before, const File &after)
    {
        QStringList what;
        if (before.isDirectory != after.isDirectory)
            what << QStringLiteral("kind changed");
        if (before.sizeBytes != after.sizeBytes)
            what << QStringLiteral("size %1 -> %2").arg(before.sizeBytes).arg(after.sizeBytes);
        if (before.modifiedMs != after.modifiedMs)
            what
                << QStringLiteral("mtime %1 -> %2 ms").arg(before.modifiedMs).arg(after.modifiedMs);
        if (before.sha256 != after.sha256)
            what << QStringLiteral("sha256 differs");
        return QStringLiteral(" (%1: %2)")
            .arg(after.isDirectory ? QStringLiteral("directory") : QStringLiteral("file"),
                 what.join(QStringLiteral(", ")));
    }

    /// Human-readable list of differences; empty when identical.
    [[nodiscard]] QStringList differencesTo(const TreeSnapshot &later) const
    {
        QStringList differences;
        for (auto it = files.cbegin(); it != files.cend(); ++it) {
            const auto other = later.files.constFind(it.key());
            if (other == later.files.cend())
                differences << QStringLiteral("removed: ") + it.key();
            else if (!(other.value() == it.value()))
                differences << QStringLiteral("changed: ") + it.key()
                        + describe(it.value(), *other);
        }
        for (auto it = later.files.cbegin(); it != later.files.cend(); ++it) {
            if (!files.contains(it.key()))
                differences << QStringLiteral("added: ") + it.key();
        }
        return differences;
    }
};

// --- Opening archives ------------------------------------------------------------

inline Result<ArchiveReader> openArchiveFile(const QString &path, const Config &config = {})
{
    auto file = std::make_unique<QFile>(path);
    if (!file->open(QIODevice::ReadOnly))
        return makeError(ErrorCode::Io, QStringLiteral("test: cannot open ") + path);
    return ArchiveReader::open(std::move(file), config, QFileInfo(path).fileName());
}

inline Result<ArchiveReader> openArchiveBytes(const QByteArray &bytes, const Config &config = {},
                                              const QString &fileName = {})
{
    auto buffer = std::make_unique<QBuffer>();
    buffer->setData(bytes);
    buffer->open(QIODevice::ReadOnly);
    return ArchiveReader::open(std::move(buffer), config, fileName);
}

/// Runs a command line tool; false when it is missing or fails.
inline bool runTool(const QString &program, const QStringList &arguments,
                    const QString &workingDirectory)
{
    QProcess process;
    process.setWorkingDirectory(workingDirectory);
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(program, arguments);
    if (!process.waitForFinished(60'000))
        return false;
    return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}

inline bool hasTool(const QString &program)
{
    return !QStandardPaths::findExecutable(program).isEmpty();
}

/// Deterministic bytes that deflate to roughly a third of their size and
/// never repeat exactly, so a read at the wrong offset cannot go unnoticed.
inline QByteArray compressibleBytes(qint64 size, quint32 seed = 1)
{
    QByteArray bytes(size, Qt::Uninitialized);
    quint32 state = seed;
    char *out = bytes.data();
    for (qint64 i = 0; i < size; ++i) {
        state = state * 1664525U + 1013904223U;
        // Eight symbols with a position marker mixed in every 64 bytes.
        out[i] = (i % 64 == 0) ? char(i / 64) : char('a' + ((state >> 24) & 7U));
    }
    return bytes;
}

/// Deterministic bytes that do not compress.
inline QByteArray noiseBytes(qint64 size, quint32 seed = 7)
{
    QByteArray bytes(size, Qt::Uninitialized);
    quint32 state = seed;
    char *out = bytes.data();
    for (qint64 i = 0; i < size; ++i) {
        state = state * 1664525U + 1013904223U;
        out[i] = char(state >> 24);
    }
    return bytes;
}

/// A raw deflate stream, as stored in ZIP entries with method 8.
inline QByteArray rawDeflate(const QByteArray &bytes, int level = 9)
{
    // qCompress() output: 4-byte length, 2-byte zlib header, deflate data,
    // 4-byte Adler-32.
    const QByteArray wrapped = qCompress(bytes, level);
    return wrapped.mid(6, wrapped.size() - 6 - 4);
}

// --- Synthetic archives ------------------------------------------------------------

/// A file image that is mostly zeros: only the listed segments take memory.
/// Lets tests describe multi-gigabyte archives.
struct SparseImage {
    struct Segment {
        qint64 offset = 0;
        QByteArray bytes;
    };
    QList<Segment> segments;
    qint64 size = 0;

    void append(const QByteArray &bytes)
    {
        if (!bytes.isEmpty())
            segments.append({size, bytes});
        size += bytes.size();
    }
    void appendZeros(qint64 count) { size += count; }

    [[nodiscard]] QByteArray toByteArray() const
    {
        QByteArray out(size, '\0');
        for (const Segment &segment : segments)
            std::memcpy(out.data() + segment.offset, segment.bytes.constData(),
                        size_t(segment.bytes.size()));
        return out;
    }
};

/// Read-only random-access device over a SparseImage that counts what is
/// read from it.
class SparseDevice final : public QIODevice
{
public:
    explicit SparseDevice(SparseImage image)
        : m_image(std::move(image))
    {
        QIODevice::open(QIODevice::ReadOnly | QIODevice::Unbuffered);
    }

    bool isSequential() const override { return false; }
    qint64 size() const override { return m_image.size; }

    qint64 bytesRead = 0;
    int readCalls = 0;

protected:
    qint64 readData(char *data, qint64 maxSize) override
    {
        const qint64 start = pos();
        const qint64 count = qMin(maxSize, m_image.size - start);
        if (count <= 0)
            return 0;
        std::memset(data, 0, size_t(count));
        for (const SparseImage::Segment &segment : m_image.segments) {
            const qint64 from = qMax(start, segment.offset);
            const qint64 to = qMin(start + count, segment.offset + segment.bytes.size());
            if (from < to)
                std::memcpy(data + (from - start),
                            segment.bytes.constData() + (from - segment.offset), size_t(to - from));
        }
        bytesRead += count;
        ++readCalls;
        return count;
    }
    qint64 writeData(const char *, qint64) override { return -1; }

private:
    SparseImage m_image;
};

/// Writes ZIP archives field by field, including ones no well-behaved tool
/// would produce.
class ZipBuilder
{
public:
    struct Entry {
        QByteArray name;             ///< Raw bytes as they go into the headers.
        QByteArray data;             ///< Bytes in the archive (already compressed if method != 0).
        qint64 zeroPaddingBytes = 0; ///< Zeros appended to data without taking memory.
        quint16 method = 0;
        quint16 flags = 0;
        quint16 madeBy = (3U << 8) | 20; ///< Unix, version 2.0.
        quint32 externalAttributes = 0;
        quint16 dosDate = 0x5021; ///< 2020-01-01.
        quint16 dosTime = 0;
        bool zip64 = false; ///< Sizes and offset go through a ZIP64 extra field.
        QByteArray centralExtra;
        std::optional<quint32> crc;              ///< Default: CRC of data (when not padded).
        std::optional<quint64> uncompressedSize; ///< Default: data + padding.
        std::optional<quint64> compressedSize;   ///< Default: data + padding.
        std::optional<quint16> localMethod;      ///< Default: method.
        std::optional<quint16> diskNumber;
    };

    QByteArray prefix; ///< Put in front of the archive without adjusting offsets.
    QByteArray comment;
    QByteArray trailer; ///< Junk after the end record.
    bool zip64End = false;
    std::optional<quint64> claimedEntryCount;
    std::optional<quint64> claimedDirectoryBytes;
    quint16 diskNumber = 0;

    ZipBuilder &add(Entry entry)
    {
        m_entries.append(std::move(entry));
        return *this;
    }

    ZipBuilder &addStored(const QByteArray &name, const QByteArray &data)
    {
        Entry entry;
        entry.name = name;
        entry.data = data;
        return add(std::move(entry));
    }

    ZipBuilder &addDeflated(const QByteArray &name, const QByteArray &content, int level = 9)
    {
        Entry entry;
        entry.name = name;
        entry.data = rawDeflate(content, level);
        entry.method = 8;
        entry.crc = crc32Of(content);
        entry.uncompressedSize = quint64(content.size());
        return add(std::move(entry));
    }

    ZipBuilder &addDirectory(const QByteArray &name)
    {
        Entry entry;
        entry.name = name;
        entry.externalAttributes = 0x10;
        return add(std::move(entry));
    }

    [[nodiscard]] QByteArray build() const { return buildImage().toByteArray(); }

    [[nodiscard]] SparseImage buildImage() const
    {
        constexpr quint32 Saturated = 0xFFFFFFFFU;
        SparseImage image;
        image.append(prefix);
        const qint64 base = image.size;

        QList<quint64> localOffsets;
        for (const Entry &entry : m_entries) {
            localOffsets.append(quint64(image.size - base));
            const quint64 stored = quint64(entry.data.size() + entry.zeroPaddingBytes);
            const quint64 compressed = entry.compressedSize.value_or(stored);
            const quint64 uncompressed = entry.uncompressedSize.value_or(stored);
            QByteArray header;
            put32(header, 0x04034b50U);
            put16(header, entry.zip64 ? 45 : 20);
            put16(header, entry.flags);
            put16(header, entry.localMethod.value_or(entry.method));
            put16(header, entry.dosTime);
            put16(header, entry.dosDate);
            put32(header, crcOf(entry));
            put32(header, entry.zip64 ? Saturated : quint32(compressed));
            put32(header, entry.zip64 ? Saturated : quint32(uncompressed));
            put16(header, quint16(entry.name.size()));
            put16(header, entry.zip64 ? 20 : 0);
            header.append(entry.name);
            if (entry.zip64) {
                put16(header, 0x0001);
                put16(header, 16);
                put64(header, uncompressed);
                put64(header, compressed);
            }
            image.append(header);
            image.append(entry.data);
            image.appendZeros(entry.zeroPaddingBytes);
        }

        const qint64 directoryStart = image.size;
        for (qsizetype i = 0; i < m_entries.size(); ++i) {
            const Entry &entry = m_entries.at(i);
            const quint64 stored = quint64(entry.data.size() + entry.zeroPaddingBytes);
            const quint64 compressed = entry.compressedSize.value_or(stored);
            const quint64 uncompressed = entry.uncompressedSize.value_or(stored);
            QByteArray extra;
            if (entry.zip64) {
                put16(extra, 0x0001);
                put16(extra, 24);
                put64(extra, uncompressed);
                put64(extra, compressed);
                put64(extra, localOffsets.at(i));
            }
            extra.append(entry.centralExtra);

            QByteArray header;
            put32(header, 0x02014b50U);
            put16(header, entry.madeBy);
            put16(header, entry.zip64 ? 45 : 20);
            put16(header, entry.flags);
            put16(header, entry.method);
            put16(header, entry.dosTime);
            put16(header, entry.dosDate);
            put32(header, crcOf(entry));
            put32(header, entry.zip64 ? Saturated : quint32(compressed));
            put32(header, entry.zip64 ? Saturated : quint32(uncompressed));
            put16(header, quint16(entry.name.size()));
            put16(header, quint16(extra.size()));
            put16(header, 0); // comment length
            put16(header, entry.diskNumber.value_or(0));
            put16(header, 0); // internal attributes
            put32(header, entry.externalAttributes);
            put32(header, entry.zip64 ? Saturated : quint32(localOffsets.at(i)));
            header.append(entry.name);
            header.append(extra);
            image.append(header);
        }
        const quint64 directoryBytes =
            claimedDirectoryBytes.value_or(quint64(image.size - directoryStart));
        const quint64 directoryOffset = quint64(directoryStart - base);
        const quint64 entryCount = claimedEntryCount.value_or(quint64(m_entries.size()));

        if (zip64End) {
            const quint64 recordOffset = quint64(image.size - base);
            QByteArray record;
            put32(record, 0x06064b50U);
            put64(record, 44);
            put16(record, 45);
            put16(record, 45);
            put32(record, 0);
            put32(record, 0);
            put64(record, entryCount);
            put64(record, entryCount);
            put64(record, directoryBytes);
            put64(record, directoryOffset);
            put32(record, 0x07064b50U);
            put32(record, 0);
            put64(record, recordOffset);
            put32(record, 1);
            image.append(record);
        }

        QByteArray end;
        put32(end, 0x06054b50U);
        put16(end, diskNumber);
        put16(end, 0);
        put16(end, zip64End ? quint16(0xFFFF) : quint16(entryCount));
        put16(end, zip64End ? quint16(0xFFFF) : quint16(entryCount));
        put32(end, zip64End ? Saturated : quint32(directoryBytes));
        put32(end, zip64End ? Saturated : quint32(directoryOffset));
        put16(end, quint16(comment.size()));
        end.append(comment);
        image.append(end);
        image.append(trailer);
        return image;
    }

    static void put16(QByteArray &out, quint16 value) { putLe(out, value); }
    static void put32(QByteArray &out, quint32 value) { putLe(out, value); }
    static void put64(QByteArray &out, quint64 value) { putLe(out, value); }

private:
    template <typename T>
    static void putLe(QByteArray &out, T value)
    {
        char raw[sizeof(T)];
        qToLittleEndian<T>(value, raw);
        out.append(raw, qsizetype(sizeof(T)));
    }

    static quint32 crcOf(const Entry &entry)
    {
        if (entry.crc)
            return *entry.crc;
        return entry.zeroPaddingBytes == 0 ? crc32Of(entry.data) : 0;
    }

    QList<Entry> m_entries;
};

} // namespace dogear::containers::test
