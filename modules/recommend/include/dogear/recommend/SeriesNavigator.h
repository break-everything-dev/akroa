// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Book.h>
#include <dogear/core/Progress.h>
#include <dogear/recommend/Candidate.h>
#include <dogear/recommend/ListeningRecord.h>

#include <QList>
#include <QString>
#include <QStringList>

#include <limits>
#include <optional>

namespace dogear::recommend {

/// A series position as real metadata writes it: "3", "2.5", "1-3", "Book 4".
struct SeriesSequence {
    double first = std::numeric_limits<double>::quiet_NaN();
    double last = std::numeric_limits<double>::quiet_NaN();

    /// False for an empty or purely textual sequence ("Prequel").
    [[nodiscard]] bool isValid() const;
    /// Several books in one volume ("1-3").
    [[nodiscard]] bool isOmnibus() const { return isValid() && last > first; }
    /// A novella between two books ("2.5").
    [[nodiscard]] bool isFractional() const;
    /// True when @p position lies within first..last.
    [[nodiscard]] bool covers(double position) const
    {
        return isValid() && first <= position && position <= last;
    }

    /// True when every position of this sequence lies within one of
    /// @p others: book 2 is covered by an omnibus "1-3", and an omnibus "1-3"
    /// by the books 1, 2 and 3.
    [[nodiscard]] bool isCoveredBy(const QList<SeriesSequence> &others) const;

    /// "2,5" is read as 2.5; a leading "Book", "Vol." or "#" is ignored; a
    /// range may use "-", an en or em dash, or "to".
    [[nodiscard]] static SeriesSequence parse(const QString &text);
};

/// What the navigator needs to know about one book of a series.
struct SeriesBook {
    QString key; ///< Same key space as Candidate::key.
    QString title;
    QList<SeriesMembership> series;
    QStringList narrators;
    QString language; ///< BCP 47 or empty.
    int year = 0;     ///< First publication year, 0 when unknown.
    bool downloaded = false;
    ReadingStatus status = ReadingStatus::NotStarted;

    friend bool operator==(const SeriesBook &, const SeriesBook &) = default;
};

[[nodiscard]] SeriesBook seriesBook(const Candidate &candidate,
                                    ReadingStatus status = ReadingStatus::NotStarted);
/// `downloaded` is not known to a record and is left false.
[[nodiscard]] SeriesBook seriesBook(const ListeningRecord &record);

/// The listener's choices (the app maps settings onto this).
struct SeriesNavigatorConfig {
    /// Whether novellas with fractional positions ("2.5") are stops on the
    /// way to the next book or skipped.
    bool includeNovellas = true;
    /// OB-17: offer the next book when one ends. Off switches the feature off.
    bool offerNextBook = true;
    /// ADR-021: starting the next book without asking is off by default.
    bool autoplayNextBook = false;
    /// LR-SER-5: stop continuous play after this many books in a row;
    /// 0 means no limit.
    int autoplayStopAfterBooks = 0;
};

/// What is true at the moment a book ends, as opposed to what is configured.
struct EndOfBookState {
    bool sleepTimerActive = false;
    /// LR-SER-3: the listener's choice for this series, when they made one.
    std::optional<bool> seriesAutoplay;
    int booksAutoplayedInARow = 0;
};

enum class EndOfBookAction {
    None,         ///< Stop. Nothing to offer, or the feature is off.
    OfferNext,    ///< Show "Play next"; start only when the listener asks.
    AutoplayNext, ///< Start the next book.
};

/// Why endOfBookAction is what it is, so the UI can say so.
enum class EndOfBookReason {
    NoNextBook,
    OfferDisabled,
    AutoplayOff,
    SleepTimerActive, ///< Autoplay never runs under a sleep timer (ADR-021).
    AutoplayLimitReached,
    OrderUncertain, ///< The order is a guess; never autoplay a guess.
    AutoplayOn,
};

/// What the reading order is based on.
enum class SeriesOrderBasis {
    Sequence,        ///< The books' series positions.
    PublicationYear, ///< No position on the current book: oldest first.
    Title,           ///< No position and no year: natural title order.
};

enum class SeriesConfidence {
    High,   ///< Every known book has a position.
    Medium, ///< Some known books have none and are left out of the order.
    Low,    ///< The order is estimated from years or titles.
};

/// Where one book stands in one of its series, and where to go from there.
struct SeriesNavigation {
    QString seriesKey;  ///< Normalised; see seriesKey().
    QString seriesName; ///< As written on the current book.
    QString sequence;   ///< The current book's position as written ("3", "1-3", "").

    /// 1-based place of the current book among the known stops.
    int position = 0;
    /// Highest whole book number known ("of 7"); 0 without sequences.
    int highestNumber = 0;
    /// Whole book numbers known (with sequences), or stops (without).
    int knownCount = 0;
    /// Of those, how many the listener has finished. An omnibus "1-3" counts
    /// as 1, 2 and 3.
    int finishedCount = 0;

    QString nextKey;     ///< Empty at the end of the known series.
    QString previousKey; ///< Empty at the beginning.
    /// First book in reading order the listener has not finished (LR-SER-2);
    /// may be the current book. Empty when everything known is finished.
    QString nextUnfinishedKey;
    /// The books after the current one, nearest first.
    QStringList upcomingKeys;
    /// The whole reading order, one preferred edition per stop.
    QStringList orderedKeys;
    /// Books of the series that could not be placed (no position).
    QStringList unplacedKeys;

    /// Whole numbers with no known book between the first and the highest.
    QList<int> missingNumbers;
    /// Those of them the listener would skip by going to nextKey.
    QList<int> missingBeforeNext;

    bool isLastKnown = false; ///< No later book is known.
    SeriesOrderBasis basis = SeriesOrderBasis::Sequence;
    SeriesConfidence confidence = SeriesConfidence::High;

    EndOfBookAction endOfBookAction = EndOfBookAction::None;
    EndOfBookReason endOfBookReason = EndOfBookReason::NoNextBook;

    friend bool operator==(const SeriesNavigation &, const SeriesNavigation &) = default;
};

/// Finds the next and previous book of a series and the listener's standing
/// in it (OB-17). Pure: everything it knows is passed in.
///
/// Reading order. With a position on the current book the order follows the
/// positions: an omnibus "1-3" stands for books 1 to 3, missing numbers are
/// reported, books without a position are left out and listed as unplaced.
/// Without one the order is estimated from publication year, then title, and
/// flagged SeriesConfidence::Low.
///
/// Editions. When several books fill the same stop (two narrations of book 2)
/// one is preferred: the one in progress, then one already downloaded, then
/// the smaller volume, then the current book's narrator, then its language.
class SeriesNavigator
{
public:
    explicit SeriesNavigator(SeriesNavigatorConfig config = {});

    /// One entry per series of @p current, in the order of its memberships
    /// except that series ordered by sequence come before estimated ones. Use
    /// the first for "next book". Empty when the book is in no series.
    /// @param known books that may belong to the same series, from the library
    ///        and/or a catalogue; others are ignored. @p current need not be
    ///        among them.
    [[nodiscard]] QList<SeriesNavigation> navigate(const SeriesBook &current,
                                                   const QList<SeriesBook> &known,
                                                   const EndOfBookState &state = {}) const;

    /// What to do when a book ends, given whether a next book exists and how
    /// sure the order is. Autoplay needs the listener's opt-in and never
    /// happens while a sleep timer is running.
    [[nodiscard]] EndOfBookAction endOfBookAction(bool hasNextBook, SeriesConfidence confidence,
                                                  const EndOfBookState &state,
                                                  EndOfBookReason *reason = nullptr) const;

    [[nodiscard]] const SeriesNavigatorConfig &config() const { return m_config; }

private:
    SeriesNavigatorConfig m_config;
};

} // namespace dogear::recommend
