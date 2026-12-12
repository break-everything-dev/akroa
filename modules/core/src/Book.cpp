// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/core/Book.h>

#include <QRegularExpression>

#include <limits>

namespace dogear {

double SeriesMembership::sequenceSortKey() const
{
    // Leading number, optionally with a fraction: "2", "2.5", "1-3", "3 (omnibus)".
    static const QRegularExpression leadingNumber(QStringLiteral(R"(^\s*(\d+(?:[.,]\d+)?))"));
    const QRegularExpressionMatch match = leadingNumber.match(sequence);
    if (!match.hasMatch())
        return std::numeric_limits<double>::quiet_NaN();

    QString number = match.captured(1);
    number.replace(QLatin1Char(','), QLatin1Char('.'));
    bool parsed = false;
    const double value = number.toDouble(&parsed);
    return parsed ? value : std::numeric_limits<double>::quiet_NaN();
}

QStringList Book::namesWithRole(ContributorRole role) const
{
    QStringList names;
    for (const Contributor &contributor : contributors) {
        if (contributor.role == role)
            names.append(contributor.name);
    }
    return names;
}

MediaLocator locatorFor(const Book &book, const Track &track)
{
    switch (book.sourceKind) {
    case BookSourceKind::Archive:
        return MediaLocator::archiveEntry(book.rootUrl, track.relativePath);
    case BookSourceKind::Folder:
    case BookSourceKind::SingleFile:
    case BookSourceKind::Stream:
        break;
    }

    if (track.url.isValid() && !track.url.isEmpty())
        return MediaLocator::fromUrl(track.url);

    if (book.sourceKind == BookSourceKind::SingleFile)
        return MediaLocator::fromUrl(book.rootUrl);

    // Folder book without a per-track URL: resolve below the root. This is
    // exact for file:// roots; storage-framework roots always carry track URLs.
    QUrl url = book.rootUrl;
    QString path = url.path();
    if (!path.endsWith(QLatin1Char('/')))
        path.append(QLatin1Char('/'));
    url.setPath(path + track.relativePath);
    return MediaLocator::fromUrl(url);
}

} // namespace dogear
