// SPDX-License-Identifier: MIT
#include <akroa/platform/FolderAccess.h>

#include "ContentUrls.h"
#include "Logging.h"

#if defined(Q_OS_ANDROID)
#include "android/SafDocuments.h"
#endif

#include <QSet>

namespace akroa::platform {

namespace {

/// Two spellings of one content:// URI (percent-encoding, trailing slash)
/// have to compare equal: releasing a library folder's access by mistake
/// would take its books away.
QString keyOf(const QUrl &url)
{
    const QUrl clean = url.adjusted(QUrl::StripTrailingSlash);
    return clean.scheme() + QLatin1Char('|') + clean.host() + QLatin1Char('|')
        + clean.path(QUrl::FullyDecoded);
}

QSet<QString> keysOf(const QList<QUrl> &urls)
{
    QSet<QString> keys;
    for (const QUrl &url : urls)
        keys.insert(keyOf(url));
    return keys;
}

} // namespace

QList<FolderGrant> surplusGrants(const QList<FolderGrant> &held, const QList<QUrl> &readable,
                                 const QList<QUrl> &writable)
{
    const QSet<QString> toWrite = keysOf(writable);
    const QSet<QString> toRead = keysOf(readable) + toWrite;
    QList<FolderGrant> surplus;
    for (const FolderGrant &grant : held) {
        const QString key = keyOf(fromAndroidUri(grant.uri));
        const FolderGrant drop{grant.uri, grant.read && !toRead.contains(key),
                               grant.write && !toWrite.contains(key)};
        if (drop.read || drop.write)
            surplus.append(drop);
    }
    return surplus;
}

void retainFolderAccess(const QList<QUrl> &readable, const QList<QUrl> &writable)
{
#if defined(Q_OS_ANDROID)
    const QList<FolderGrant> surplus =
        surplusGrants(android::SafDocuments::persistedGrants(), readable, writable);
    for (const FolderGrant &grant : surplus)
        android::SafDocuments::releaseGrant(grant);
    if (!surplus.isEmpty())
        qCInfo(lcPlatform) << "Gave back access to" << surplus.size() << "folder(s)";
#else
    Q_UNUSED(readable)
    Q_UNUSED(writable)
#endif
}

} // namespace akroa::platform
