// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Book.h>
#include <dogear/recommend/Features.h>

#include <QString>
#include <QStringList>

namespace dogear::recommend {

/// A book that could be recommended: an unstarted library book or a book
/// known only from a catalogue.
struct Candidate {
    /// Unique and stable. Use localBookKey() for library books and
    /// externalKey() for catalogue books so history and candidates meet.
    QString key;
    /// Other keys of the same book, e.g. the catalogue key of a download.
    QStringList aliases;
    BookId bookId; ///< Valid for library books only.
    BookFeatures features;

    /// Catalogue the popularity figure comes from; figures are only compared
    /// within one provider. Empty for library books.
    QString provider;
    /// Raw popularity as the catalogue reports it (downloads, favourites...);
    /// larger is more popular; negative when the catalogue has none.
    double popularity = -1.0;
    bool starterPick = false; ///< Curated "good first listen".
    bool downloaded = false;  ///< Playable offline right now.

    friend bool operator==(const Candidate &, const Candidate &) = default;
};

/// "book:<id>": the key of a library book.
[[nodiscard]] QString localBookKey(BookId id);

/// "<scheme>:<id>", e.g. externalKey(externalid::LibriVox, u"253") is
/// "librivox:253". Use the schemes in dogear::externalid.
[[nodiscard]] QString externalKey(QStringView scheme, QStringView id);

/// The external keys of a library book, one per entry of its external ids.
[[nodiscard]] QStringList aliasKeys(const ExternalIds &externalIds);

/// A library book as a candidate. `downloaded` is true unless the book is a
/// stream or missing.
[[nodiscard]] Candidate candidateFromBook(const Book &book);

} // namespace dogear::recommend
