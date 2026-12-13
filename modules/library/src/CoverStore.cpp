// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/library/CoverStore.h>

#include "ScanState.h"

#include <dogear/core/Metadata.h>
#include <dogear/core/ports/FileAccess.h>
#include <dogear/library/Logging.h>
#include <dogear/storage/AppStateRepository.h>
#include <dogear/storage/BookQuery.h>
#include <dogear/storage/BookRepository.h>
#include <dogear/storage/ProvenanceRepository.h>

#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QPainter>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>

using namespace Qt::StringLiterals;

namespace dogear::library {

namespace {

constexpr int HashDigits = 32;
constexpr int ThumbnailJpegQuality = 85;
constexpr QLatin1StringView ThumbnailSuffix{".thumb.jpg"};

/// True only for names this store creates: <32 hex digits>.<ext> and
/// <32 hex digits>.thumb.jpg. Garbage collection never touches anything else,
/// so a misconfigured cover directory cannot cost the user a file (OB-14).
bool isStoreFileName(const QString &name)
{
    static const QRegularExpression pattern(
        QStringLiteral("^[0-9a-f]{%1}\\.(thumb\\.jpg|jpg|png|webp|gif|bmp|img)$").arg(HashDigits));
    return pattern.match(name).hasMatch();
}

QString suffixFor(const QByteArray &format)
{
    if (format == "jpeg" || format == "jpg")
        return u"jpg"_s;
    for (const char *known : {"png", "webp", "gif", "bmp"}) {
        if (format == known)
            return QString::fromLatin1(known);
    }
    return u"img"_s;
}

Result<void> writeAtomically(const QString &path, const QByteArray &bytes)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        return makeError(ErrorCode::Io, u"cannot write cover file"_s);
    return ok();
}

QByteArray thumbnailBytes(const QImage &image, int maxPx)
{
    const QImage scaled = (image.width() > maxPx || image.height() > maxPx)
        ? image.scaled(maxPx, maxPx, Qt::KeepAspectRatio, Qt::SmoothTransformation)
        : image;
    QImage canvas(scaled.size(), QImage::Format_RGB32);
    canvas.fill(Qt::white); // JPEG has no alpha: flatten onto white.
    {
        QPainter painter(&canvas);
        painter.drawImage(0, 0, scaled);
    }
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    canvas.save(&buffer, "JPEG", ThumbnailJpegQuality);
    return bytes;
}

} // namespace

CoverStore::CoverStore(const FileAccess &files, storage::Database &database, LibraryConfig config)
    : m_files(files)
    , m_database(database)
    , m_config(std::move(config))
{
}

Result<CoverRef> CoverStore::store(const QByteArray &imageBytes, CoverSource source) const
{
    if (imageBytes.isEmpty() || imageBytes.size() > m_config.maxCoverBytes)
        return makeError(ErrorCode::InvalidArgument, u"cover image empty or too large"_s);
    QBuffer buffer;
    buffer.setData(imageBytes);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    const QByteArray format = reader.format();
    const QImage image = reader.read();
    if (image.isNull())
        return makeError(ErrorCode::Corrupt, u"cover image does not decode"_s);

    const QString hash = QString::fromLatin1(
        QCryptographicHash::hash(imageBytes, QCryptographicHash::Sha256).toHex().left(HashDigits));
    const QString key = hash + QLatin1Char('.') + suffixFor(format);
    const CoverRef ref{source, key};

    QMutexLocker lock(&m_mutex);
    if (m_config.coverDirectory.isEmpty() || !QDir().mkpath(m_config.coverDirectory))
        return makeError(ErrorCode::Io, u"cover directory unavailable"_s);
    const QString path = imagePath(ref);
    if (!QFileInfo::exists(path)) {
        if (auto written = writeAtomically(path, imageBytes); !written)
            return written.error();
    }
    const QString thumbnail = thumbnailPath(ref);
    if (!QFileInfo::exists(thumbnail)) {
        if (auto written =
                writeAtomically(thumbnail, thumbnailBytes(image, m_config.thumbnailMaxPx));
            !written)
            return written.error();
    }
    return ref;
}

QString CoverStore::imagePath(const CoverRef &cover) const
{
    return cover.isNull() ? QString() : QDir(m_config.coverDirectory).filePath(cover.storeKey);
}

QString CoverStore::thumbnailPath(const CoverRef &cover) const
{
    return cover.isNull() ? QString()
                          : QDir(m_config.coverDirectory).filePath(thumbnailKey(cover.storeKey));
}

QString CoverStore::thumbnailKey(const QString &storeKey)
{
    return storeKey.section(QLatin1Char('.'), 0, 0) + ThumbnailSuffix;
}

Result<CoverRef> CoverStore::setUserCover(BookId book, const QUrl &imageUrl)
{
    auto device = m_files.openRead(imageUrl);
    if (!device)
        return device.error();
    const QByteArray bytes = device.value()->read(m_config.maxCoverBytes + 1);
    auto ref = store(bytes, CoverSource::User);
    if (!ref)
        return ref.error();

    storage::BookRepository books(m_database);
    auto record = books.load(book);
    if (!record)
        return record.error();
    record->book.cover = ref.value();
    if (auto saved = books.save(record.value()); !saved)
        return saved.error();
    const FieldProvenance locked{QString(field::Cover), MetadataSource::User, 1.0, true};
    if (auto set = storage::ProvenanceRepository(m_database).set(book, locked, true); !set)
        return set.error();
    return ref;
}

Result<void> CoverStore::resetToAutomatic(BookId book)
{
    storage::BookRepository books(m_database);
    auto record = books.load(book);
    if (!record)
        return record.error();
    if (record->book.cover.source == CoverSource::User) {
        record->book.cover = CoverRef{};
        if (auto saved = books.save(record.value()); !saved)
            return saved.error();
    }
    if (auto released = storage::ProvenanceRepository(m_database).release(book, field::Cover);
        !released)
        return released.error();
    return storage::AppStateRepository(m_database).remove(detail::scanSignatureKey(book));
}

Result<int> CoverStore::collectGarbage(const QDateTime &now)
{
    QMutexLocker lock(&m_mutex);
    auto entries = storage::BookRepository(m_database).list(storage::LibraryQuery{});
    if (!entries)
        return entries.error();
    QSet<QString> referenced;
    for (const storage::LibraryEntry &entry : std::as_const(entries.value())) {
        if (!entry.book.cover.isNull()) {
            referenced.insert(entry.book.cover.storeKey);
            referenced.insert(thumbnailKey(entry.book.cover.storeKey));
        }
    }
    int deleted = 0;
    const QDir directory(m_config.coverDirectory);
    for (const QFileInfo &file : directory.entryInfoList(QDir::Files | QDir::NoDotAndDotDot)) {
        if (!isStoreFileName(file.fileName()) || referenced.contains(file.fileName())
            || file.lastModified().msecsTo(now) < m_config.coverGarbageGraceMs)
            continue;
        if (QFile::remove(file.absoluteFilePath()))
            ++deleted;
    }
    qCDebug(lcLibrary) << "cover store: removed" << deleted << "unreferenced files";
    return deleted;
}

} // namespace dogear::library
