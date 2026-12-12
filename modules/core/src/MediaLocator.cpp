// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/core/MediaLocator.h>

namespace dogear {

MediaLocator MediaLocator::fromLocalFile(const QString &path)
{
    return MediaLocator{QUrl::fromLocalFile(path), {}};
}

MediaLocator MediaLocator::fromUrl(const QUrl &url)
{
    return MediaLocator{url, {}};
}

MediaLocator MediaLocator::archiveEntry(const QUrl &archive, const QString &entry)
{
    return MediaLocator{archive, entry};
}

bool MediaLocator::isRemote() const
{
    const QString scheme = container.scheme();
    return scheme == QLatin1String("http") || scheme == QLatin1String("https");
}

QString MediaLocator::fileName() const
{
    if (isArchiveEntry())
        return entryPath.section(QLatin1Char('/'), -1);
    return container.fileName();
}

QString MediaLocator::suffix() const
{
    const QString name = fileName();
    const qsizetype dot = name.lastIndexOf(QLatin1Char('.'));
    if (dot <= 0 || dot == name.size() - 1)
        return {};
    return name.mid(dot + 1).toLower();
}

QDebug operator<<(QDebug debug, const MediaLocator &locator)
{
    QDebugStateSaver saver(debug);
    debug.nospace() << "MediaLocator(" << locator.container.toString();
    if (locator.isArchiveEntry())
        debug << " ! " << locator.entryPath;
    debug << ')';
    return debug;
}

} // namespace dogear
