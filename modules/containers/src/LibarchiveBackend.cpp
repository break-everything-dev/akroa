// SPDX-License-Identifier: GPL-3.0-or-later
// 7z, RAR and tar (plain and compressed) through libarchive. Built only when
// libarchive is found; LibarchiveBackendStub.cpp takes its place otherwise.
#include "LibarchiveBackend.h"

#include "ByteSource.h"
#include "DecodeLimits.h"
#include "EntryPath.h"
#include "Logging.h"

#include <dogear/containers/ArchiveEntryDevice.h>

#include <archive.h>
#include <archive_entry.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <deque>

#ifdef Q_OS_UNIX
#include <clocale>
#include <locale.h>
#ifdef Q_OS_DARWIN
#include <xlocale.h>
#endif
#endif

namespace dogear::containers::libarchivebackend {

namespace {

/// Unit in which the archive is read and entries are decoded and kept.
constexpr qint64 BlockBytes = 64 * KibiByte;

/// libarchive converts entry names through the C library's current locale.
/// In a process that never called setlocale() (tests, early start-up) that
/// is "C", where every non-ASCII name in a 7z archive is lost. Calls into
/// libarchive therefore run with a UTF-8 character type on the calling
/// thread, and the thread's previous locale is restored afterwards. On
/// Windows libarchive keeps names in UTF-16 and this does nothing.
class Utf8Locale
{
public:
    Utf8Locale()
    {
#ifdef Q_OS_UNIX
        static const locale_t utf8 = [] {
            for (const char *name : {"C.UTF-8", "C.utf8", "en_US.UTF-8"}) {
                if (const locale_t locale = newlocale(LC_CTYPE_MASK, name, locale_t{}))
                    return locale;
            }
            return locale_t{};
        }();
        if (utf8)
            m_previous = uselocale(utf8);
#endif
    }
    ~Utf8Locale()
    {
#ifdef Q_OS_UNIX
        if (m_previous)
            uselocale(m_previous);
#endif
    }
    Q_DISABLE_COPY_MOVE(Utf8Locale)

private:
#ifdef Q_OS_UNIX
    locale_t m_previous{};
#endif
};

/// libarchive's view of a ByteSource: a read position and a block buffer.
struct SourceCursor {
    ByteSource *source = nullptr;
    qint64 offset = 0;
    bool ioFailed = false;
    QByteArray buffer = QByteArray(BlockBytes, Qt::Uninitialized);
};

la_ssize_t readCallback(struct archive *archive, void *client, const void **buffer)
{
    auto *cursor = static_cast<SourceCursor *>(client);
    const qint64 count =
        cursor->source->readAt(cursor->offset, cursor->buffer.data(), cursor->buffer.size());
    if (count < 0) {
        cursor->ioFailed = true;
        archive_set_error(archive, EIO, "Reading the archive failed");
        return -1;
    }
    cursor->offset += count;
    *buffer = cursor->buffer.constData();
    return la_ssize_t(count);
}

la_int64_t skipCallback(struct archive *, void *client, la_int64_t request)
{
    auto *cursor = static_cast<SourceCursor *>(client);
    const qint64 step = qBound(qint64(0), qint64(request), cursor->source->size() - cursor->offset);
    cursor->offset += step;
    return step;
}

la_int64_t seekCallback(struct archive *, void *client, la_int64_t offset, int whence)
{
    auto *cursor = static_cast<SourceCursor *>(client);
    const qint64 size = cursor->source->size();
    qint64 base = 0;
    if (whence == SEEK_CUR)
        base = cursor->offset;
    else if (whence == SEEK_END)
        base = size;
    else if (whence != SEEK_SET)
        return ARCHIVE_FATAL;
    if (offset < -base || offset > size - base)
        return ARCHIVE_FATAL; // Before the start or past the end: a corrupt archive.
    cursor->offset = base + offset;
    return cursor->offset;
}

bool enableFormat(struct archive *archive, ArchiveFormat format)
{
    const auto tar = [archive] { return archive_read_support_format_tar(archive) == ARCHIVE_OK; };
    // A filter that is not built in "succeeds" with ARCHIVE_WARN by
    // falling back to an external program. Dogear never runs one.
    const auto filter = [](int status) { return status == ARCHIVE_OK; };
    switch (format) {
    case ArchiveFormat::SevenZip:
        return archive_read_support_format_7zip(archive) == ARCHIVE_OK;
    case ArchiveFormat::Rar4:
    case ArchiveFormat::Rar5:
        return archive_read_support_format_rar(archive) == ARCHIVE_OK
            && archive_read_support_format_rar5(archive) == ARCHIVE_OK;
    case ArchiveFormat::Tar:
        return tar();
    case ArchiveFormat::TarGzip:
        return tar() && filter(archive_read_support_filter_gzip(archive));
    case ArchiveFormat::TarBzip2:
        return tar() && filter(archive_read_support_filter_bzip2(archive));
    case ArchiveFormat::TarXz:
        return tar() && filter(archive_read_support_filter_xz(archive));
    case ArchiveFormat::TarZstd:
        return tar() && filter(archive_read_support_filter_zstd(archive));
    case ArchiveFormat::None:
    case ArchiveFormat::Zip:
        break;
    }
    return false;
}

/// One libarchive reader over a ByteSource, restricted to one format.
/// Calls on it must run inside a Utf8Locale.
class Session
{
public:
    static Result<std::unique_ptr<Session>> open(ByteSource &source, ArchiveFormat format)
    {
        std::unique_ptr<Session> session(new Session);
        session->m_archive = archive_read_new();
        if (!session->m_archive)
            return makeError(ErrorCode::Io, QStringLiteral("Out of memory"));
        session->m_cursor.source = &source;
        struct archive *archive = session->m_archive;
        if (!enableFormat(archive, format)) {
            return makeError(
                ErrorCode::Unsupported,
                QStringLiteral("%1 archives cannot be read by this build").arg(formatName(format)));
        }
        archive_read_set_read_callback(archive, readCallback);
        archive_read_set_skip_callback(archive, skipCallback);
        archive_read_set_seek_callback(archive, seekCallback);
        archive_read_set_callback_data(archive, &session->m_cursor);
        if (archive_read_open1(archive) != ARCHIVE_OK)
            return session->error(QStringLiteral("Cannot open the archive"));
        return session;
    }

    ~Session()
    {
        if (m_archive)
            archive_read_free(m_archive);
    }
    Q_DISABLE_COPY_MOVE(Session)

    [[nodiscard]] struct archive *handle() const { return m_archive; }

    /// The last libarchive failure as an Error.
    [[nodiscard]] Error error(const QString &context) const
    {
        if (m_cursor.ioFailed)
            return makeError(ErrorCode::Io, context + QStringLiteral(": reading failed"));
        const char *raw = archive_error_string(m_archive);
        const QString detail = raw ? QString::fromLocal8Bit(raw) : QStringLiteral("unknown error");
        ErrorCode code = ErrorCode::Corrupt;
        if (detail.contains(QLatin1String("encrypt"), Qt::CaseInsensitive)
            || detail.contains(QLatin1String("passphrase"), Qt::CaseInsensitive))
            code = ErrorCode::PermissionDenied;
        else if (detail.contains(QLatin1String("multivolume"), Qt::CaseInsensitive)
                 || detail.contains(QLatin1String("multi-volume"), Qt::CaseInsensitive))
            code = ErrorCode::Unsupported;
        else if (archive_errno(m_archive) == ENOMEM)
            code = ErrorCode::Io;
        return makeError(code, QStringLiteral("%1: %2").arg(context, detail));
    }

private:
    Session() = default;

    struct archive *m_archive = nullptr;
    SourceCursor m_cursor;
};

bool isHeader(int status)
{
    return status == ARCHIVE_OK || status == ARCHIVE_WARN;
}

bool isCompressedStream(ArchiveFormat format)
{
    return format == ArchiveFormat::TarGzip || format == ArchiveFormat::TarBzip2
        || format == ArchiveFormat::TarXz || format == ArchiveFormat::TarZstd;
}

QString methodName(ArchiveFormat format)
{
    switch (format) {
    case ArchiveFormat::Tar:
        return QStringLiteral("stored");
    case ArchiveFormat::TarGzip:
        return QStringLiteral("gzip");
    case ArchiveFormat::TarBzip2:
        return QStringLiteral("bzip2");
    case ArchiveFormat::TarXz:
        return QStringLiteral("xz");
    case ArchiveFormat::TarZstd:
        return QStringLiteral("zstd");
    case ArchiveFormat::SevenZip:
        return QStringLiteral("7z");
    case ArchiveFormat::Rar4:
    case ArchiveFormat::Rar5:
        return QStringLiteral("rar");
    case ArchiveFormat::None:
    case ArchiveFormat::Zip:
        break;
    }
    return {};
}

std::optional<QString> entryName(struct archive_entry *header)
{
    const char *raw = archive_entry_pathname(header);
    if (raw && isValidUtf8(QByteArrayView(raw)))
        return QString::fromUtf8(raw);
    if (const char *utf8 = archive_entry_pathname_utf8(header))
        return QString::fromUtf8(utf8);
    if (const wchar_t *wide = archive_entry_pathname_w(header))
        return QString::fromWCharArray(wide);
    if (raw)
        return decodeUndeclaredName(QByteArrayView(raw));
    return std::nullopt;
}

void addEntry(struct archive_entry *header, int ordinal, qint64 precedingBytes,
              ArchiveFormat format, ArchiveDirectory &directory)
{
    const auto type = archive_entry_filetype(header);
    const bool isDirectory = type == AE_IFDIR;
    // Links, devices and the like are no book content.
    const bool isPlainFile = type == AE_IFREG && archive_entry_hardlink(header) == nullptr;
    const std::optional<QString> name = entryName(header);
    const std::optional<QString> path = name ? normalisedEntryPath(*name) : std::nullopt;
    if ((!isDirectory && !isPlainFile) || !path) {
        ++directory.skippedEntries;
        return;
    }

    ArchiveEntry entry;
    entry.path = *path;
    entry.isDirectory = isDirectory;
    const qint64 declared = archive_entry_size_is_set(header) ? archive_entry_size(header) : -1;
    entry.sizeBytes = isDirectory ? 0 : qMax<qint64>(declared, -1);
    entry.compressedSizeBytes = format == ArchiveFormat::Tar ? entry.sizeBytes : -1;
    if (archive_entry_mtime_is_set(header))
        entry.modified = utcFromSecsSinceEpoch(archive_entry_mtime(header));
    entry.compressionMethod = methodName(format);
    entry.isEncrypted = archive_entry_is_encrypted(header) != 0;

    EntryRecord record;
    record.ordinal = ordinal;
    record.precedingBytes = precedingBytes;
    directory.add(std::move(entry), record);
}

/// An entry decoded front to back, with the latest decoded bytes kept for
/// backward seeks. See ArchiveReader for the behaviour seen from outside.
class StreamDevice final : public ArchiveEntryDevice
{
public:
    static Result<std::unique_ptr<QIODevice>> create(std::shared_ptr<ByteSource> source,
                                                     ArchiveFormat format,
                                                     const EntryRecord &record, qint64 sizeBytes,
                                                     const Config &config)
    {
        std::unique_ptr<StreamDevice> device(
            new StreamDevice(std::move(source), format, record, sizeBytes, config));
        const Utf8Locale utf8;
        if (const Result<void> started = device->restart(); !started)
            return started.error();
        return std::unique_ptr<QIODevice>(std::move(device));
    }

    [[nodiscard]] Diagnostics diagnostics() const override
    {
        Diagnostics diagnostics;
        diagnostics.bufferedBytes = m_keptBytes;
        diagnostics.peakBufferedBytes = m_peakKeptBytes;
        diagnostics.decodedBytes = m_totalDecodedBytes;
        diagnostics.decoderRestarts = qMax(m_starts - 1, 0);
        return diagnostics;
    }

protected:
    [[nodiscard]] Result<void> prepareSeek(qint64 position) override
    {
        if (!needsRestart(position))
            return ok();
        if (restartCost(position) <= m_maxRedecodeBytes)
            return ok();
        return makeError(ErrorCode::Unsupported,
                         QStringLiteral("Cannot seek back that far: the data is no longer kept "
                                        "in memory and decoding it again would cost too much"));
    }

    [[nodiscard]] Result<void> readAt(qint64 position, char *data, qint64 size) override
    {
        const Utf8Locale utf8;
        if (needsRestart(position)) {
            if (const Result<void> reachable = prepareSeek(position); !reachable)
                return reachable;
            if (const Result<void> started = restart(); !started)
                return started;
        }
        qint64 done = 0;
        while (done < size) {
            const qint64 at = position + done;
            if (at >= m_decodedBytes) {
                if (const Result<void> decoded = decodeChunk(); !decoded) {
                    m_session.reset(); // Unknown state: the next read starts over.
                    return decoded;
                }
                continue;
            }
            const Chunk &chunk = chunkAt(at);
            const qint64 from = at - chunk.offset;
            const qint64 count = qMin(size - done, qint64(chunk.bytes.size()) - from);
            std::memcpy(data + done, chunk.bytes.constData() + from, size_t(count));
            done += count;
        }
        return ok();
    }

private:
    struct Chunk {
        qint64 offset = 0; ///< Entry position of bytes[0].
        QByteArray bytes;
    };

    StreamDevice(std::shared_ptr<ByteSource> source, ArchiveFormat format,
                 const EntryRecord &record, qint64 sizeBytes, const Config &config)
        : ArchiveEntryDevice(sizeBytes)
        , m_source(std::move(source))
        , m_format(format)
        , m_record(record)
        , m_budgetBytes(qMax<qint64>(config.memoryBudgetBytes, 0))
        , m_maxRedecodeBytes(config.maxRedecodeBytes)
    {
    }

    [[nodiscard]] qint64 keptStart() const
    {
        return m_chunks.empty() ? m_decodedBytes : m_chunks.front().offset;
    }

    [[nodiscard]] bool needsRestart(qint64 position) const
    {
        return !m_session || position < keptStart();
    }

    /// Decoded bytes it takes to get back to @p position from scratch. In
    /// a plain tar the entries before are skipped by seeking.
    [[nodiscard]] qint64 restartCost(qint64 position) const
    {
        return m_format == ArchiveFormat::Tar ? position : m_record.precedingBytes + position;
    }

    [[nodiscard]] const Chunk &chunkAt(qint64 position) const
    {
        const auto after =
            std::upper_bound(m_chunks.cbegin(), m_chunks.cend(), position,
                             [](qint64 value, const Chunk &chunk) { return value < chunk.offset; });
        return *(after - 1); // Callers ensure keptStart() <= position.
    }

    /// A fresh decoder positioned at the first byte of the entry.
    Result<void> restart()
    {
        m_session.reset();
        m_chunks.clear();
        m_keptBytes = 0;
        m_decodedBytes = 0;

        Result<std::unique_ptr<Session>> session = Session::open(*m_source, m_format);
        if (!session)
            return session.error();
        struct archive_entry *header = nullptr;
        for (int ordinal = 0; ordinal <= m_record.ordinal; ++ordinal) {
            const int status = archive_read_next_header(session.value()->handle(), &header);
            if (status == ARCHIVE_EOF)
                return makeError(ErrorCode::Corrupt, QStringLiteral("The archive changed"));
            if (!isHeader(status))
                return session.value()->error(QStringLiteral("Cannot reach the entry"));
        }
        if (archive_entry_size(header) != size())
            return makeError(ErrorCode::Corrupt, QStringLiteral("The archive changed"));
        m_session = std::move(session).value();
        ++m_starts;
        return ok();
    }

    Result<void> decodeChunk()
    {
        const qint64 wanted = qMin(BlockBytes, size() - m_decodedBytes);
        QByteArray bytes(wanted, Qt::Uninitialized);
        qint64 filled = 0;
        while (filled < wanted) {
            const la_ssize_t count = archive_read_data(m_session->handle(), bytes.data() + filled,
                                                       size_t(wanted - filled));
            if (count < 0)
                return m_session->error(QStringLiteral("Cannot decode the entry"));
            if (count == 0) {
                return makeError(ErrorCode::Corrupt,
                                 QStringLiteral("The entry is shorter than its header says"));
            }
            filled += count;
        }
        m_chunks.push_back(Chunk{m_decodedBytes, std::move(bytes)});
        m_decodedBytes += wanted;
        m_totalDecodedBytes += wanted;
        m_keptBytes += wanted;
        m_peakKeptBytes = qMax(m_peakKeptBytes, m_keptBytes);
        // The newest chunk always stays: the read in progress copies from it.
        while (m_chunks.size() > 1 && m_keptBytes > m_budgetBytes) {
            m_keptBytes -= m_chunks.front().bytes.size();
            m_chunks.pop_front();
        }
        return ok();
    }

    std::shared_ptr<ByteSource> m_source;
    ArchiveFormat m_format;
    EntryRecord m_record;
    qint64 m_budgetBytes = 0;
    qint64 m_maxRedecodeBytes = 0;

    std::unique_ptr<Session> m_session;
    std::deque<Chunk> m_chunks;
    qint64 m_keptBytes = 0;
    qint64 m_decodedBytes = 0; ///< Entry bytes the current session has produced.

    qint64 m_peakKeptBytes = 0;
    qint64 m_totalDecodedBytes = 0;
    int m_starts = 0;
};

} // namespace

Capabilities capabilities()
{
    static const Capabilities probed = [] {
        Capabilities found;
        struct archive *archive = archive_read_new();
        if (!archive)
            return found;
        found.available = true;
        found.gzip = archive_read_support_filter_gzip(archive) == ARCHIVE_OK;
        found.bzip2 = archive_read_support_filter_bzip2(archive) == ARCHIVE_OK;
        found.xz = archive_read_support_filter_xz(archive) == ARCHIVE_OK;
        found.zstd = archive_read_support_filter_zstd(archive) == ARCHIVE_OK;
        archive_read_free(archive);
        return found;
    }();
    return probed;
}

bool startsWithTarHeader(ByteSource &source, ArchiveFormat format)
{
    const Utf8Locale utf8;
    const Result<std::unique_ptr<Session>> session = Session::open(source, format);
    if (!session)
        return false;
    struct archive_entry *header = nullptr;
    const int status = archive_read_next_header(session.value()->handle(), &header);
    return isHeader(status) || status == ARCHIVE_EOF;
}

Result<ArchiveDirectory> readDirectory(ByteSource &source, ArchiveFormat format,
                                       const Config &config)
{
    const Utf8Locale utf8;
    const Result<std::unique_ptr<Session>> session = Session::open(source, format);
    if (!session)
        return session.error();
    struct archive *archive = session.value()->handle();

    ArchiveDirectory directory;
    directory.format = format;
    directory.sourceSizeBytes = source.size();
    qint64 declaredBytes = 0; // Everything stored before the current header.
    for (int ordinal = 0;; ++ordinal) {
        if (ordinal >= config.maxEntryCount) {
            return makeError(
                ErrorCode::Unsupported,
                QStringLiteral("The archive has more than %1 entries").arg(config.maxEntryCount));
        }
        struct archive_entry *header = nullptr;
        const int status = archive_read_next_header(archive, &header);
        if (status == ARCHIVE_EOF)
            break;
        if (!isHeader(status))
            return session.value()->error(QStringLiteral("Cannot list the archive"));

        addEntry(header, ordinal, declaredBytes, format, directory);
        declaredBytes += qMax<qint64>(archive_entry_size(header), 0);
        // A compressed tar has no directory: moving to the next header
        // decodes this entry. Refuse bombs before that happens.
        if (isCompressedStream(format)) {
            if (const Result<void> sane = checkDecodeLimits(declaredBytes, source.size(), config);
                !sane && declaredBytes > config.compressionRatioFloorBytes)
                return sane.error();
        }
    }
    if (directory.skippedEntries > 0) {
        qCInfo(lcContainers) << formatName(format) << "archive:" << directory.skippedEntries
                             << "entries (links, unusable paths) were skipped";
    }
    return directory;
}

Result<std::unique_ptr<QIODevice>> openEntry(const std::shared_ptr<ByteSource> &source,
                                             const ArchiveDirectory &directory, int index,
                                             const Config &config)
{
    const ArchiveEntry &entry = directory.entries.at(index);
    if (entry.isEncrypted) {
        return makeError(
            ErrorCode::PermissionDenied,
            QStringLiteral("Entry is encrypted; encrypted archives are not supported"));
    }
    if (entry.sizeBytes < 0)
        return makeError(ErrorCode::Unsupported, QStringLiteral("Entry size is unknown"));
    const qint64 encodedBytes =
        entry.compressedSizeBytes >= 0 ? entry.compressedSizeBytes : source->size();
    if (const Result<void> allowed = checkDecodeLimits(entry.sizeBytes, encodedBytes, config);
        !allowed)
        return allowed.error();
    return StreamDevice::create(source, directory.format, directory.records.at(size_t(index)),
                                entry.sizeBytes, config);
}

} // namespace dogear::containers::libarchivebackend
