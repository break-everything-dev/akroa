// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/catalog/Exporter.h>

#include <dogear/catalog/DownloadManager.h>

#include "FileHash.h"
#include "Logging.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QIODevice>
#include <QSaveFile>

namespace dogear::catalog {

using namespace Qt::StringLiterals;

namespace {

Result<QString> localPath(const QUrl &url)
{
    if (!url.isLocalFile())
        return makeError(ErrorCode::InvalidArgument, u"export needs local file URLs"_s);
    return url.toLocalFile();
}

/// The MD5 the copy must have: the caller's, else the manifest's catalogue
/// MD5, else the MD5 recorded when the download finished.
QByteArray expectedMd5(const QUrl &source, const ExportOptions &options)
{
    if (!options.expectedMd5.isEmpty())
        return options.expectedMd5.trimmed().toLower();
    const Result<QJsonObject> manifest = DownloadManager::readManifest(source);
    if (!manifest)
        return {};
    QByteArray md5 = manifest->value(u"catalogueMd5"_s).toString().toLatin1();
    if (md5.isEmpty())
        md5 = manifest->value(u"md5"_s).toString().toLatin1();
    return md5.trimmed().toLower();
}

bool writeAll(QIODevice &out, const QByteArray &chunk)
{
    qint64 written = 0;
    while (written < chunk.size()) {
        const qint64 n = out.write(chunk.constData() + written, chunk.size() - written);
        if (n <= 0)
            return false;
        written += n;
    }
    return true;
}

/// Streams @p in to @p out, hashing what was read.
Result<ExportOutcome> copyStream(QFile &in, QIODevice &out, const QByteArray &expected,
                                 const ExportOptions &options)
{
    QCryptographicHash hash(QCryptographicHash::Md5);
    const qint64 total = in.size();
    ExportOutcome outcome;
    while (!in.atEnd()) {
        if (options.cancel && options.cancel->load())
            return makeError(ErrorCode::Cancelled, u"cancelled"_s);
        const QByteArray chunk = in.read(FileChunkBytes);
        if (chunk.isEmpty() && in.error() != QFileDevice::NoError)
            return makeError(ErrorCode::Io, u"reading the download failed"_s);
        if (!writeAll(out, chunk))
            return makeError(ErrorCode::Io, u"writing the export failed"_s);
        hash.addData(chunk);
        outcome.bytes += chunk.size();
        if (options.progress)
            options.progress(outcome.bytes, total);
    }
    if (outcome.bytes != total)
        return makeError(ErrorCode::Io, u"the download changed while it was exported"_s);
    outcome.md5 = hash.result().toHex();
    if (!expected.isEmpty()) {
        if (expected != outcome.md5)
            return makeError(ErrorCode::Corrupt, u"the download does not match its checksum"_s);
        outcome.matchedExpectedMd5 = true;
    }
    return outcome;
}

Result<QByteArray> readBackMd5(QIODevice &device, qint64 start, qint64 bytes)
{
    if (!device.seek(start))
        return makeError(ErrorCode::Io, u"cannot re-read the export"_s);
    QCryptographicHash hash(QCryptographicHash::Md5);
    qint64 remaining = bytes;
    while (remaining > 0) {
        const QByteArray chunk = device.read(std::min(remaining, FileChunkBytes));
        if (chunk.isEmpty())
            return makeError(ErrorCode::Io, u"the export is shorter than the download"_s);
        hash.addData(chunk);
        remaining -= chunk.size();
    }
    return hash.result().toHex();
}

} // namespace

Result<ExportOutcome> Exporter::exportToDevice(const QUrl &source, QIODevice &destination,
                                               const ExportOptions &options)
{
    const Result<QString> path = localPath(source);
    if (!path)
        return path.error();
    QFile in(path.value());
    if (!in.open(QIODevice::ReadOnly))
        return makeError(ErrorCode::NotFound, u"cannot open the download"_s);
    if (!destination.isOpen() && !destination.open(QIODevice::WriteOnly))
        return makeError(ErrorCode::Io, u"cannot open the export destination"_s);
    if (!destination.isWritable())
        return makeError(ErrorCode::InvalidArgument, u"the export destination is not writable"_s);

    const qint64 start = destination.isSequential() ? 0 : destination.pos();
    Result<ExportOutcome> outcome =
        copyStream(in, destination, expectedMd5(source, options), options);
    if (!outcome)
        return outcome;
    if (auto *fileDevice = qobject_cast<QFileDevice *>(&destination)) {
        if (!fileDevice->flush())
            return makeError(ErrorCode::Io, u"writing the export failed"_s);
    }
    if (destination.isReadable() && !destination.isSequential()) {
        const qint64 end = destination.pos();
        const Result<QByteArray> copy = readBackMd5(destination, start, outcome->bytes);
        if (!copy)
            return copy.error();
        if (copy.value() != outcome->md5)
            return makeError(ErrorCode::Corrupt, u"the export differs from the download"_s);
        outcome->readBackVerified = true;
        if (!destination.seek(end))
            return makeError(ErrorCode::Io, u"cannot restore the export position"_s);
    }
    return outcome;
}

Result<ExportOutcome> Exporter::exportToFile(const QUrl &source, const QUrl &destination,
                                             const ExportOptions &options)
{
    const Result<QString> from = localPath(source);
    if (!from)
        return from.error();
    const Result<QString> to = localPath(destination);
    if (!to)
        return to.error();
    const QFileInfo target(to.value());
    if (target.absoluteFilePath() == QFileInfo(from.value()).absoluteFilePath())
        return makeError(ErrorCode::InvalidArgument, u"cannot export a file onto itself"_s);
    if (target.exists() && !options.overwrite)
        return makeError(ErrorCode::Conflict, u"the export destination already exists"_s);

    QFile in(from.value());
    if (!in.open(QIODevice::ReadOnly))
        return makeError(ErrorCode::NotFound, u"cannot open the download"_s);
    QSaveFile out(to.value());
    if (!out.open(QIODevice::WriteOnly))
        return makeError(ErrorCode::Io, u"cannot create the export file"_s);
    Result<ExportOutcome> outcome = copyStream(in, out, expectedMd5(source, options), options);
    if (!outcome) {
        out.cancelWriting();
        return outcome;
    }
    if (!out.commit())
        return makeError(ErrorCode::Io, u"cannot complete the export file"_s);

    const Result<QByteArray> copy =
        hashFileHex(to.value(), QCryptographicHash::Md5, options.cancel);
    if (!copy || copy.value() != outcome->md5) {
        QFile::remove(to.value()); // our own, unverifiable output
        qCWarning(lcCatalog) << "export verification failed";
        return copy ? makeError(ErrorCode::Corrupt, u"the export differs from the download"_s)
                    : copy.error();
    }
    outcome->readBackVerified = true;
    return outcome;
}

} // namespace dogear::catalog
