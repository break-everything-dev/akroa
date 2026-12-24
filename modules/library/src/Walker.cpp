// SPDX-License-Identifier: MIT
#include "Walker.h"

#include <akroa/containers/ArchiveFormat.h>
#include <akroa/library/Logging.h>
#include <akroa/metadata/BookGrouping.h>

#include <QCryptographicHash>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace akroa::library::detail {

namespace {

constexpr int MaxDepth = 64;
constexpr QLatin1StringView ManifestSuffix{".akroa.json"}; ///< catalog's DownloadManager

QString urlKey(const QUrl &url)
{
    return url.adjusted(QUrl::StripTrailingSlash | QUrl::NormalizePathSegments)
        .toString(QUrl::FullyEncoded);
}

QString parentPath(const QString &path)
{
    const qsizetype slash = path.lastIndexOf(QLatin1Char('/'));
    return slash < 0 ? QString() : path.left(slash);
}

QString joinPath(const QString &directory, const QString &name)
{
    return directory.isEmpty() ? name : directory + QLatin1Char('/') + name;
}

bool isManifestName(const QString &name)
{
    return name.endsWith(ManifestSuffix, Qt::CaseInsensitive);
}

QString commonDirectory(const QStringList &paths)
{
    if (paths.isEmpty())
        return {};
    QStringList common = parentPath(paths.first()).split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (const QString &path : paths) {
        const QStringList parts = parentPath(path).split(QLatin1Char('/'), Qt::SkipEmptyParts);
        qsizetype same = 0;
        while (same < common.size() && same < parts.size() && common.at(same) == parts.at(same))
            ++same;
        common = common.mid(0, same);
    }
    return common.join(QLatin1Char('/'));
}

QString archiveKey(const QUrl &archive, const QStringList &entryPaths)
{
    const QString inside =
        entryPaths.size() == 1 ? entryPaths.first() : commonDirectory(entryPaths);
    return urlKey(archive) + QLatin1Char('#') + inside;
}

QString fileLine(const CandidateFile &file)
{
    return file.path + QLatin1Char('\t') + QString::number(file.sizeBytes) + QLatin1Char('\t')
        + QString::number(file.modified.isValid() ? file.modified.toMSecsSinceEpoch() : -1);
}

QString folderSignature(const Candidate &candidate)
{
    QStringList lines;
    for (const CandidateFile &file : candidate.audio)
        lines.append(u"a\t"_s + fileLine(file));
    for (const CandidateFile &file : candidate.other)
        lines.append(u"o\t"_s + fileLine(file));
    std::sort(lines.begin(), lines.end());
    lines.prepend(QString::number(int(candidate.kind)));
    const QByteArray digest =
        QCryptographicHash::hash(lines.join(QLatin1Char('\n')).toUtf8(), QCryptographicHash::Sha1);
    return u"f1-"_s + QString::fromLatin1(digest.toHex());
}

CandidateFile candidateFile(const QString &path, const FileEntry &entry)
{
    return CandidateFile{path, entry.url, entry.sizeBytes, entry.modified};
}

std::optional<Candidate> folderCandidate(const metadata::BookCandidate &group,
                                         const QHash<QString, FileEntry> &files,
                                         const QHash<QString, QUrl> &directories,
                                         const QUrl &rootUrl)
{
    if (group.audioFiles.isEmpty())
        return std::nullopt;
    Candidate c;
    if (group.isSingleFile) {
        const QString path = group.audioFiles.first();
        const FileEntry entry = files.value(path);
        c.kind = BookSourceKind::SingleFile;
        c.rootUrl = entry.url;
        c.bookDir = parentPath(path);
        c.pathForParser = path;
        c.containerName = entry.name;
        c.sharedFolder = true;
    } else {
        c.kind = BookSourceKind::Folder;
        c.rootUrl = directories.value(group.rootPath, rootUrl);
        c.bookDir = group.rootPath;
        c.pathForParser = group.rootPath;
        c.containerName = group.rootPath.isEmpty()
            ? rootUrl.adjusted(QUrl::StripTrailingSlash).fileName()
            : group.rootPath.section(QLatin1Char('/'), -1);
    }
    for (const QString &path : group.audioFiles)
        c.audio.append(candidateFile(path, files.value(path)));
    for (const QString &path : group.otherFiles) {
        if (files.contains(path))
            c.other.append(candidateFile(path, files.value(path)));
    }
    c.locationKey = locationKeyFor(c.rootUrl);
    c.signature = folderSignature(c);
    return c;
}

void attachManifests(QList<ArchiveItem> &archives, const QHash<QString, FileEntry> &manifests)
{
    for (ArchiveItem &item : archives) {
        const QString name = item.path + ManifestSuffix;
        if (manifests.contains(name))
            item.manifest = manifests.value(name);
    }
}

} // namespace

QString Candidate::relativeToBook(const QString &path) const
{
    if (bookDir.isEmpty())
        return path;
    if (path.startsWith(bookDir + QLatin1Char('/')))
        return path.mid(bookDir.size() + 1);
    return path;
}

WalkResult walkRoot(const FileAccess &files, const QUrl &rootUrl, const WalkOptions &options,
                    const std::atomic_bool &cancel)
{
    WalkResult result;
    QSet<QString> excludedKeys;
    for (const QUrl &url : options.excluded)
        excludedKeys.insert(urlKey(url));
    QList<QRegularExpression> excludedNames;
    for (const QString &name : options.excludedNames)
        excludedNames.append(
            QRegularExpression(QRegularExpression::wildcardToRegularExpression(name),
                               QRegularExpression::CaseInsensitiveOption));
    const auto isExcludedName = [&excludedNames](const QString &name) {
        return std::any_of(
            excludedNames.cbegin(), excludedNames.cend(),
            [&name](const QRegularExpression &e) { return e.match(name).hasMatch(); });
    };

    QList<metadata::ListingEntry> listing;
    QHash<QString, FileEntry> fileEntries;
    QHash<QString, FileEntry> manifests;
    QHash<QString, QUrl> directories{{QString(), rootUrl}};

    struct Pending {
        QUrl url;
        QString path;
        int depth = 0;
    };
    QList<Pending> stack{Pending{rootUrl, QString(), 0}};
    while (!stack.isEmpty() && !cancel.load()) {
        const Pending directory = stack.takeLast();
        auto entries = files.list(directory.url);
        if (!entries) {
            result.failures.append(
                ScanFailure{directory.url, {}, entries.error().code, entries.error().message});
            result.failedDirectories.append(directory.url);
            continue;
        }
        for (const FileEntry &entry : std::as_const(entries.value())) {
            const QString path = joinPath(directory.path, entry.name);
            if (metadata::BookGrouping::isIgnored(path))
                continue;
            if (entry.isDirectory) {
                if (excludedKeys.contains(urlKey(entry.url)) || directory.depth >= MaxDepth)
                    continue;
                if (isExcludedName(entry.name)) {
                    result.skipped.append(entry.url);
                    continue;
                }
                directories.insert(path, entry.url);
                listing.append(metadata::ListingEntry{path, -1, true, false, {}, -1, -1});
                stack.append(Pending{entry.url, path, directory.depth + 1});
            } else if (isManifestName(entry.name)) {
                manifests.insert(path, entry);
            } else if (containers::looksLikeArchive(entry.name)) {
                if (!options.openArchives) {
                    result.skipped.append(entry.url);
                    continue;
                }
                result.archives.append(ArchiveItem{path, entry, std::nullopt});
            } else {
                fileEntries.insert(path, entry);
                listing.append(
                    metadata::ListingEntry{path,
                                           entry.sizeBytes,
                                           false,
                                           metadata::BookGrouping::isAudioFileName(entry.name),
                                           {},
                                           -1,
                                           -1});
            }
        }
    }
    attachManifests(result.archives, manifests);

    const QList<metadata::BookCandidate> groups = metadata::BookGrouping::group(listing);
    for (const metadata::BookCandidate &group : groups) {
        if (auto candidate = folderCandidate(group, fileEntries, directories, rootUrl))
            result.folderBooks.append(std::move(*candidate));
    }
    qCDebug(lcLibrary) << "walked" << fileEntries.size() << "files," << result.archives.size()
                       << "archives," << result.folderBooks.size() << "loose books";
    return result;
}

QList<Candidate> archiveCandidates(const ArchiveItem &item, const containers::ArchiveReader &reader)
{
    QList<metadata::ListingEntry> listing;
    QHash<QString, containers::ArchiveEntry> byPath;
    for (const containers::ArchiveEntry &entry : reader.entries()) {
        if (metadata::BookGrouping::isIgnored(entry.path))
            continue;
        byPath.insert(entry.path, entry);
        const bool audio = !entry.isDirectory && !entry.isEncrypted
            && metadata::BookGrouping::isAudioFileName(entry.name());
        listing.append(metadata::ListingEntry{
            entry.path, entry.sizeBytes, entry.isDirectory, audio, {}, -1, -1});
    }
    metadata::GroupingOptions options;
    options.isArchive = true;
    const QList<metadata::BookCandidate> groups = metadata::BookGrouping::group(listing, options);

    const auto toFile = [&byPath](const QString &path) {
        const containers::ArchiveEntry entry = byPath.value(path);
        return CandidateFile{path, QUrl(), entry.sizeBytes, entry.modified};
    };
    QList<Candidate> result;
    for (const metadata::BookCandidate &group : groups) {
        if (group.audioFiles.isEmpty())
            continue;
        Candidate c;
        c.kind = BookSourceKind::Archive;
        c.rootUrl = item.entry.url;
        c.bookDir = group.isSingleFile ? parentPath(group.audioFiles.first()) : group.rootPath;
        c.containerName = group.rootPath.isEmpty() ? item.entry.name
                                                   : group.rootPath.section(QLatin1Char('/'), -1);
        c.pathForParser =
            group.rootPath.isEmpty() ? item.path : joinPath(parentPath(item.path), group.rootPath);
        c.sharedFolder = group.isSingleFile;
        c.manifest = item.manifest;
        for (const QString &path : group.audioFiles)
            c.audio.append(toFile(path));
        for (const QString &path : group.otherFiles)
            c.other.append(toFile(path));
        c.locationKey = archiveKey(c.rootUrl, group.audioFiles);
        c.signature = archiveSignature(item);
        result.append(std::move(c));
    }
    return result;
}

QString archiveSignature(const ArchiveItem &item)
{
    const auto stamp = [](const FileEntry &entry) -> QString {
        return QString::number(entry.sizeBytes) + QLatin1Char('|')
            + QString::number(entry.modified.isValid() ? entry.modified.toMSecsSinceEpoch() : -1);
    };
    return u"a1|"_s + stamp(item.entry) + QLatin1Char('|')
        + (item.manifest ? stamp(*item.manifest) : u"-"_s);
}

QString locationKeyFor(const Book &book, const QList<Track> &tracks)
{
    if (book.sourceKind != BookSourceKind::Archive)
        return locationKeyFor(book.rootUrl);
    QStringList paths;
    for (const Track &track : tracks)
        paths.append(track.relativePath);
    return archiveKey(book.rootUrl, paths);
}

QString locationKeyFor(const QUrl &rootUrl)
{
    return urlKey(rootUrl);
}

bool isUnder(const QUrl &url, const QUrl &directory)
{
    const QString key = urlKey(url);
    const QString parent = urlKey(directory);
    return key == parent || key.startsWith(parent + QLatin1Char('/'));
}

} // namespace akroa::library::detail
