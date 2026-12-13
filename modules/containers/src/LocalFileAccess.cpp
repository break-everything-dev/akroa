// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/containers/LocalFileAccess.h>

#include "Logging.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace dogear::containers {

namespace {

Error notLocal(const QUrl &url)
{
    return makeError(ErrorCode::InvalidArgument,
                     QStringLiteral("Not a local file URL (scheme '%1')").arg(url.scheme()));
}

FileEntry toEntry(const QFileInfo &info)
{
    FileEntry entry;
    // absoluteFilePath() keeps the link's own location; the type, size and
    // time below are the target's because QFileInfo follows links.
    entry.url = QUrl::fromLocalFile(info.absoluteFilePath());
    entry.name = info.fileName();
    entry.isDirectory = info.isDir();
    entry.sizeBytes = entry.isDirectory ? -1 : info.size();
    entry.modified = info.lastModified().toUTC();
    return entry;
}

/// True when @p link, a symbolic link to a directory found inside
/// @p listedDirectory, resolves to that directory or to one of its
/// ancestors. Descending into it would walk the same tree again, forever.
bool leadsBackToAnAncestor(const QFileInfo &link, const QDir &listedDirectory)
{
    const QString target = link.canonicalFilePath();
    if (target.isEmpty())
        return true; // Unresolvable (dangling or itself a loop): never descend.

    // Check the path as the walker sees it and as the file system sees it:
    // the two differ when the walk itself came through a link.
    const QString views[] = {listedDirectory.absolutePath(), listedDirectory.canonicalPath()};
    for (const QString &view : views) {
        QDir ancestor(view);
        forever {
            const QString canonical = ancestor.canonicalPath();
            if (!canonical.isEmpty() && canonical == target)
                return true;
            if (!ancestor.cdUp())
                break;
        }
    }
    return false;
}

Error openError(const QFile &file, const QFileInfo &info)
{
    if (!info.exists())
        return makeError(ErrorCode::NotFound, QStringLiteral("File does not exist"));
    if (file.error() == QFileDevice::PermissionsError || !info.isReadable())
        return makeError(ErrorCode::PermissionDenied, QStringLiteral("File is not readable"));
    return makeError(ErrorCode::Io,
                     QStringLiteral("Cannot open file: %1").arg(file.errorString()));
}

} // namespace

LocalFileAccess::LocalFileAccess(Options options)
    : m_options(options)
{
}

bool LocalFileAccess::canHandle(const QUrl &url) const
{
    return url.isLocalFile();
}

Result<QList<FileEntry>> LocalFileAccess::list(const QUrl &directory) const
{
    if (!directory.isLocalFile())
        return notLocal(directory);

    const QFileInfo directoryInfo(directory.toLocalFile());
    if (!directoryInfo.exists())
        return makeError(ErrorCode::NotFound, QStringLiteral("Directory does not exist"));
    if (!directoryInfo.isDir())
        return makeError(ErrorCode::InvalidArgument, QStringLiteral("Not a directory"));
    if (!directoryInfo.isReadable())
        return makeError(ErrorCode::PermissionDenied, QStringLiteral("Directory is not readable"));

    const QDir dir(directoryInfo.absoluteFilePath());
    QDir::Filters filters = QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot;
    if (m_options.includeHidden)
        filters |= QDir::Hidden;

    QList<FileEntry> entries;
    const QFileInfoList infos = dir.entryInfoList(filters, QDir::NoSort);
    entries.reserve(infos.size());
    for (const QFileInfo &info : infos) {
        if (!info.exists())
            continue; // Dangling link.
        if (info.isSymbolicLink() && info.isDir() && leadsBackToAnAncestor(info, dir)) {
            qCDebug(lcContainers) << "Skipping directory link that loops:" << info.fileName();
            continue;
        }
        entries.append(toEntry(info));
    }
    return entries;
}

Result<FileEntry> LocalFileAccess::stat(const QUrl &url) const
{
    if (!url.isLocalFile())
        return notLocal(url);

    const QFileInfo info(url.toLocalFile());
    if (!info.exists())
        return makeError(ErrorCode::NotFound, QStringLiteral("File does not exist"));
    return toEntry(info);
}

Result<std::unique_ptr<QIODevice>> LocalFileAccess::openRead(const QUrl &file) const
{
    if (!file.isLocalFile())
        return notLocal(file);

    const QString path = file.toLocalFile();
    const QFileInfo info(path);
    if (info.isDir())
        return makeError(ErrorCode::InvalidArgument, QStringLiteral("Is a directory"));

    auto device = std::make_unique<QFile>(path);
    if (!device->open(QIODevice::ReadOnly))
        return openError(*device, info);
    return std::unique_ptr<QIODevice>(std::move(device));
}

} // namespace dogear::containers
