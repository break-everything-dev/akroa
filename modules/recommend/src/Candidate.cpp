// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/recommend/Candidate.h>

namespace dogear::recommend {

QString localBookKey(BookId id)
{
    return QStringLiteral("book:%1").arg(id.value());
}

QString externalKey(QStringView scheme, QStringView id)
{
    return scheme + QLatin1Char(':') + id;
}

QStringList aliasKeys(const ExternalIds &externalIds)
{
    QStringList keys;
    keys.reserve(externalIds.size());
    for (auto it = externalIds.cbegin(); it != externalIds.cend(); ++it) {
        if (!it.value().isEmpty())
            keys.append(externalKey(it.key(), it.value()));
    }
    return keys;
}

Candidate candidateFromBook(const Book &book)
{
    Candidate candidate;
    candidate.key = localBookKey(book.id);
    candidate.aliases = aliasKeys(book.externalIds);
    candidate.bookId = book.id;
    candidate.features = extractFeatures(book);
    candidate.downloaded =
        book.sourceKind != BookSourceKind::Stream && book.availability == Availability::Present;
    return candidate;
}

} // namespace dogear::recommend
