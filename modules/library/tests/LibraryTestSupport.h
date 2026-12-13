// SPDX-License-Identifier: MIT
#pragma once

#include <QCryptographicHash>
#include <QDebug>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QString>

namespace dogear::library::test {

inline QString mediaFixtures()
{
    return QStringLiteral(DOGEAR_FIXTURES_DIR "/media");
}

inline bool copyFile(const QString &from, const QString &to)
{
    return QDir().mkpath(QFileInfo(to).absolutePath()) && QFile::copy(from, to);
}

/// Copies a directory tree; tests only ever work on such copies.
inline bool copyTree(const QString &from, const QString &to)
{
    if (!QDir().mkpath(to))
        return false;
    QDirIterator it(from, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString source = it.next();
        if (!copyFile(source, to + QLatin1Char('/') + QDir(from).relativeFilePath(source)))
            return false;
    }
    return true;
}

/// Size, mtime and SHA-256 of a file; directories have size −1 and no hash.
struct FileState {
    qint64 sizeBytes = -1;
    qint64 modifiedMs = 0;
    QByteArray sha256;

    friend bool operator==(const FileState &, const FileState &) = default;
};

using TreeSnapshot = QMap<QString, FileState>;

/// Everything below @p root (hidden files included), by relative path.
inline TreeSnapshot snapshot(const QString &root)
{
    TreeSnapshot result;
    QDirIterator it(root, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        const QFileInfo info(path);
        FileState state;
        // Directory timestamps are not user data and Windows may move them by
        // itself; files keep the full size, mtime and content check (OB-14).
        if (!info.isDir())
            state.modifiedMs = info.lastModified().toMSecsSinceEpoch();
        if (info.isFile()) {
            state.sizeBytes = info.size();
            QFile file(path);
            if (file.open(QIODevice::ReadOnly)) {
                QCryptographicHash hash(QCryptographicHash::Sha256);
                hash.addData(&file);
                state.sha256 = hash.result();
            }
        }
        result.insert(QDir(root).relativeFilePath(path), state);
    }
    return result;
}

/// True when equal; otherwise logs the first differences.
inline bool sameTree(const TreeSnapshot &before, const TreeSnapshot &after)
{
    if (before == after)
        return true;
    for (auto it = after.cbegin(); it != after.cend(); ++it) {
        if (!before.contains(it.key()))
            qWarning() << "new file:" << it.key();
        else if (before.value(it.key()) != it.value())
            qWarning() << "changed:" << it.key();
    }
    for (auto it = before.cbegin(); it != before.cend(); ++it) {
        if (!after.contains(it.key()))
            qWarning() << "removed:" << it.key();
    }
    return false;
}

} // namespace dogear::library::test
