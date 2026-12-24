// SPDX-License-Identifier: MIT
#include "SafDocuments.h"

#include "../ContentUrls.h"
#include "../Logging.h"
#include "Jni.h"

#include <QDateTime>
#include <QFile>
#include <QTimeZone>

#include <fcntl.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace akroa::platform::android {

namespace {

// Layout of the String[] that Saf.java returns: status, message, then rows of
// document URI, display name, MIME type, size, last modified (ms, UTC).
constexpr qsizetype HeaderFields = 2;
constexpr qsizetype FieldsPerRow = 5;
constexpr QLatin1StringView DirectoryMime{"vnd.android.document/directory"};
// Saf.openFd() failure codes.
constexpr int FdMissing = -1;
constexpr int FdDenied = -2;

Error statusError(const QString &status, const QString &message)
{
    if (status == "missing"_L1)
        return makeError(ErrorCode::NotFound, message);
    if (status == "denied"_L1)
        return makeError(ErrorCode::PermissionDenied,
                         u"Akroa no longer has access to this folder: "_s + message);
    return makeError(ErrorCode::Io, message);
}

FileEntry entryAt(const QStringList &fields, qsizetype row)
{
    const qsizetype at = HeaderFields + row * FieldsPerRow;
    FileEntry entry;
    entry.url = fromAndroidUri(fields.at(at));
    entry.name = fields.at(at + 1);
    entry.isDirectory = fields.at(at + 2) == DirectoryMime;
    bool known = false;
    const qint64 size = fields.at(at + 3).toLongLong(&known);
    entry.sizeBytes = known && !entry.isDirectory ? size : -1;
    const qint64 modifiedMs = fields.at(at + 4).toLongLong(&known);
    if (known && modifiedMs > 0)
        entry.modified = QDateTime::fromMSecsSinceEpoch(modifiedMs, QTimeZone::UTC);
    return entry;
}

/// Calls Saf.<method>(Context, String) -> String[] and checks the status.
Result<QStringList> query(const char *method, const QUrl &url)
{
    QJniEnvironment env;
    const QJniObject uri = QJniObject::fromString(toAndroidUri(url));
    const QJniObject result = QJniObject::callStaticObjectMethod(
        SafClass, method, "(Landroid/content/Context;Ljava/lang/String;)[Ljava/lang/String;",
        androidContext().object(), uri.object<jstring>());
    if (clearException(env, method) || !result.isValid())
        return makeError(ErrorCode::Io, u"the document provider failed"_s);
    QStringList fields = toStringList(env.jniEnv(), result.object<jobjectArray>());
    if (fields.size() < HeaderFields || (fields.size() - HeaderFields) % FieldsPerRow != 0)
        return makeError(ErrorCode::Io, u"unexpected answer from the document provider"_s);
    if (fields.at(0) != "ok"_L1)
        return statusError(fields.at(0), fields.at(1));
    return fields;
}

Result<int> openFd(const QUrl &url, const char *mode)
{
    QJniEnvironment env;
    const QJniObject uri = QJniObject::fromString(toAndroidUri(url));
    const QJniObject javaMode = QJniObject::fromString(QString::fromLatin1(mode));
    const jint fd = QJniObject::callStaticMethod<jint>(
        SafClass, "openFd", "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)I",
        androidContext().object(), uri.object<jstring>(), javaMode.object<jstring>());
    if (clearException(env, "openFd"))
        return makeError(ErrorCode::Io, u"the document provider failed"_s);
    if (fd == FdMissing)
        return makeError(ErrorCode::NotFound, u"the file is gone"_s);
    if (fd == FdDenied)
        return makeError(ErrorCode::PermissionDenied, u"Akroa no longer has access to this file"_s);
    if (fd < 0)
        return makeError(ErrorCode::Io, u"the file could not be opened"_s);
    return int(fd);
}

Result<std::unique_ptr<QIODevice>> fileOn(int fd, QIODevice::OpenMode mode)
{
    auto file = std::make_unique<QFile>();
    if (!file->open(fd, mode, QFileDevice::AutoCloseHandle)) {
        ::close(fd);
        return makeError(ErrorCode::Io, file->errorString());
    }
    return std::unique_ptr<QIODevice>(std::move(file));
}

} // namespace

Result<QList<FileEntry>> SafDocuments::list(const QUrl &directory)
{
    const auto fields = query("list", directory);
    if (!fields)
        return fields.error();
    const qsizetype rows = (fields.value().size() - HeaderFields) / FieldsPerRow;
    QList<FileEntry> entries;
    entries.reserve(rows);
    for (qsizetype row = 0; row < rows; ++row)
        entries.append(entryAt(fields.value(), row));
    return entries;
}

Result<FileEntry> SafDocuments::stat(const QUrl &url)
{
    const auto fields = query("stat", url);
    if (!fields)
        return fields.error();
    if (fields.value().size() != HeaderFields + FieldsPerRow)
        return makeError(ErrorCode::NotFound, u"no such document"_s);
    FileEntry entry = entryAt(fields.value(), 0);
    entry.url = url; // as asked, so that stat(url).url == url
    return entry;
}

Result<std::unique_ptr<QIODevice>> SafDocuments::openRead(const QUrl &file)
{
    const auto fd = openFd(file, "r");
    if (!fd)
        return fd.error();
    if (::lseek(fd.value(), 0, SEEK_CUR) < 0) {
        ::close(fd.value());
        return makeError(ErrorCode::Unsupported,
                         u"this storage provider cannot be read with random access"_s);
    }
    return fileOn(fd.value(), QIODevice::ReadOnly);
}

Result<QUrl> SafDocuments::create(const QUrl &folder, const QString &displayName,
                                  const QString &mimeType)
{
    QJniEnvironment env;
    const QJniObject uri = QJniObject::fromString(toAndroidUri(folder));
    const QJniObject name = QJniObject::fromString(displayName);
    const QJniObject mime = QJniObject::fromString(mimeType);
    const QJniObject created = QJniObject::callStaticObjectMethod(
        SafClass, "createDocument",
        "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)"
        "Ljava/lang/String;",
        androidContext().object(), uri.object<jstring>(), mime.object<jstring>(),
        name.object<jstring>());
    if (clearException(env, "createDocument") || !created.isValid())
        return makeError(ErrorCode::PermissionDenied, u"the folder does not accept new files"_s);
    return fromAndroidUri(created.toString());
}

Result<std::unique_ptr<QIODevice>> SafDocuments::openWrite(const QUrl &document)
{
    const auto fd = openFd(document, "w");
    if (!fd)
        return fd.error();
    return fileOn(fd.value(), QIODevice::WriteOnly);
}

Result<void> SafDocuments::remove(const QUrl &document)
{
    QJniEnvironment env;
    const QJniObject uri = QJniObject::fromString(toAndroidUri(document));
    const jboolean removed = QJniObject::callStaticMethod<jboolean>(
        SafClass, "deleteDocument", "(Landroid/content/Context;Ljava/lang/String;)Z",
        androidContext().object(), uri.object<jstring>());
    if (clearException(env, "deleteDocument") || !removed)
        return makeError(ErrorCode::Io, u"the partial export could not be removed"_s);
    return ok();
}

QList<FolderGrant> SafDocuments::persistedGrants()
{
    // Rows of URI and access: "r", "w" or "rw".
    QJniEnvironment env;
    const QJniObject result = QJniObject::callStaticObjectMethod(
        SafClass, "persistedGrants", "(Landroid/content/Context;)[Ljava/lang/String;",
        androidContext().object());
    if (clearException(env, "persistedGrants") || !result.isValid())
        return {};
    const QStringList fields = toStringList(env.jniEnv(), result.object<jobjectArray>());
    QList<FolderGrant> grants;
    for (qsizetype i = 0; i + 1 < fields.size(); i += 2)
        grants.append(FolderGrant{fields.at(i), fields.at(i + 1).contains(u'r'),
                                  fields.at(i + 1).contains(u'w')});
    return grants;
}

void SafDocuments::releaseGrant(const FolderGrant &grant)
{
    QJniEnvironment env;
    const QJniObject uri = QJniObject::fromString(grant.uri);
    QJniObject::callStaticMethod<void>(SafClass, "releaseGrant",
                                       "(Landroid/content/Context;Ljava/lang/String;ZZ)V",
                                       androidContext().object(), uri.object<jstring>(),
                                       jboolean(grant.read), jboolean(grant.write));
    clearException(env, "releaseGrant");
}

} // namespace akroa::platform::android
