// SPDX-License-Identifier: MIT
#pragma once

#include <akroa/core/Book.h>
#include <akroa/core/Progress.h>

#include <QString>

#include <optional>

namespace akroa::storage {

enum class LibrarySort {
    Title,  ///< Sort title without leading articles ("The Hobbit" under H).
    Author, ///< First author's sort key; books without an author last.
    AddedAt,
    LastPlayed,   ///< Never-played books last.
    LastFinished, ///< Never-finished books last.
    Duration,
    Progress,       ///< Fraction listened; finished books count as complete.
    SeriesSequence, ///< Numeric sequence, then text ("Prequel") last. Needs LibraryQuery::series.
};

/// Filter, order and page for BookRepository::list() / count(). Every set
/// filter must match (AND). Default: all books by title.
struct LibraryQuery {
    /// Words that must all occur in the title, subtitle, a contributor's name
    /// or a series name. Case and accents are ignored; `%` and `_` are literal.
    QString text;
    std::optional<ReadingStatus> status; ///< Books never opened count as NotStarted.
    std::optional<Availability> availability;
    std::optional<BookSourceKind> sourceKind;
    TagId tag;
    PersonId person;
    std::optional<ContributorRole> personRole; ///< Narrows `person` to one role.
    SeriesId series;
    LibraryRootId libraryRoot;
    bool includeSetAside = true;

    LibrarySort sort = LibrarySort::Title;
    bool descending = false;
    /// LibrarySort::Title only: "The Hobbit" under T, as written, instead of
    /// under H.
    bool titleAsWritten = false;
    int limit = -1; ///< -1: no limit.
    int offset = 0;
};

} // namespace akroa::storage
