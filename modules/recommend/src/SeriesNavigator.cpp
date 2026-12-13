// SPDX-License-Identifier: GPL-3.0-or-later
#include <dogear/recommend/SeriesNavigator.h>

#include <dogear/core/Text.h>
#include <dogear/recommend/Features.h>

#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <map>

namespace dogear::recommend {

namespace {

/// Upper bound on the whole numbers examined for one series, so that a
/// nonsense position ("20240131") cannot make the scan run away.
constexpr int MaxNumbersScanned = 2000;

constexpr double NoPosition = std::numeric_limits<double>::quiet_NaN();
constexpr double BeforeEverything = -std::numeric_limits<double>::infinity();

struct Entry {
    const SeriesBook *book = nullptr;
    SeriesSequence sequence;
    bool isCurrent = false;
    bool sameNarrator = false;
    bool sameLanguage = false;
};

const SeriesMembership *membershipIn(const SeriesBook &book, const QString &key)
{
    for (const SeriesMembership &membership : book.series) {
        if (seriesKey(membership) == key)
            return &membership;
    }
    return nullptr;
}

QSet<QString> narratorKeys(const SeriesBook &book)
{
    QSet<QString> keys;
    for (const QString &narrator : book.narrators) {
        const QString key = normalizedKey(narrator);
        if (!key.isEmpty())
            keys.insert(key);
    }
    return keys;
}

QList<Entry> collectEntries(const SeriesBook &current, const SeriesMembership &membership,
                            const QString &key, const QList<SeriesBook> &known)
{
    const QSet<QString> currentNarrators = narratorKeys(current);
    const QString currentLanguage = languageKey(current.language);

    QList<Entry> entries;
    entries.append({&current, SeriesSequence::parse(membership.sequence), true, true, true});
    QSet<QString> seen = {current.key};
    for (const SeriesBook &book : known) {
        const SeriesMembership *other = membershipIn(book, key);
        if (!other || seen.contains(book.key))
            continue;
        seen.insert(book.key);
        Entry entry;
        entry.book = &book;
        entry.sequence = SeriesSequence::parse(other->sequence);
        entry.sameNarrator = currentNarrators.intersects(narratorKeys(book));
        entry.sameLanguage =
            !currentLanguage.isEmpty() && languageKey(book.language) == currentLanguage;
        entries.append(entry);
    }
    return entries;
}

/// Which of two books filling the same stop to send the listener to.
bool isPreferred(const Entry &left, const Entry &right)
{
    if (left.isCurrent != right.isCurrent)
        return left.isCurrent;
    const bool leftInProgress = left.book->status == ReadingStatus::InProgress;
    const bool rightInProgress = right.book->status == ReadingStatus::InProgress;
    if (leftInProgress != rightInProgress)
        return leftInProgress;
    if (left.book->downloaded != right.book->downloaded)
        return left.book->downloaded;
    const double leftSpan =
        left.sequence.isValid() ? left.sequence.last - left.sequence.first : 0.0;
    const double rightSpan =
        right.sequence.isValid() ? right.sequence.last - right.sequence.first : 0.0;
    if (leftSpan != rightSpan)
        return leftSpan < rightSpan;
    if (left.sameNarrator != right.sameNarrator)
        return left.sameNarrator;
    if (left.sameLanguage != right.sameLanguage)
        return left.sameLanguage;
    return left.book->key < right.book->key;
}

/// The first position @p sequence offers after @p after, or NoPosition. An
/// omnibus that overlaps what was already heard still offers its later books.
double firstNewPosition(const SeriesSequence &sequence, double after)
{
    if (sequence.first > after)
        return sequence.first;
    if (sequence.last > after)
        return std::min(sequence.last, std::floor(after) + 1.0);
    return NoPosition;
}

double lastEarlierPosition(const SeriesSequence &sequence, double before)
{
    if (sequence.last < before)
        return sequence.last;
    if (sequence.first < before)
        return std::max(sequence.first, std::ceil(before) - 1.0);
    return NoPosition;
}

const Entry *nextAfter(const QList<Entry> &placed, double after, bool includeNovellas)
{
    const Entry *best = nullptr;
    double bestPosition = NoPosition;
    for (const Entry &entry : placed) {
        if (!includeNovellas && entry.sequence.isFractional())
            continue;
        const double position = firstNewPosition(entry.sequence, after);
        if (std::isnan(position))
            continue;
        if (!best || position < bestPosition
            || (position == bestPosition && isPreferred(entry, *best))) {
            best = &entry;
            bestPosition = position;
        }
    }
    return best;
}

const Entry *previousBefore(const QList<Entry> &placed, double before, bool includeNovellas)
{
    const Entry *best = nullptr;
    double bestPosition = NoPosition;
    for (const Entry &entry : placed) {
        if (!includeNovellas && entry.sequence.isFractional())
            continue;
        const double position = lastEarlierPosition(entry.sequence, before);
        if (std::isnan(position))
            continue;
        if (!best || position > bestPosition
            || (position == bestPosition && isPreferred(entry, *best))) {
            best = &entry;
            bestPosition = position;
        }
    }
    return best;
}

/// The stops after @p after in reading order, one preferred edition each.
QList<const Entry *> chainAfter(const QList<Entry> &placed, double after, bool includeNovellas)
{
    QList<const Entry *> chain;
    while (chain.size() < placed.size()) {
        const Entry *next = nextAfter(placed, after, includeNovellas);
        if (!next)
            break;
        chain.append(next);
        after = std::max(after, next->sequence.last);
    }
    return chain;
}

QStringList keysOf(const QList<const Entry *> &entries)
{
    QStringList keys;
    keys.reserve(entries.size());
    for (const Entry *entry : entries)
        keys.append(entry->book->key);
    return keys;
}

QList<SeriesSequence> finishedSequences(const QList<Entry> &placed)
{
    QList<SeriesSequence> finished;
    for (const Entry &entry : placed) {
        if (entry.book->status == ReadingStatus::Finished)
            finished.append(entry.sequence);
    }
    return finished;
}

bool anyCovers(const QList<Entry> &placed, double position)
{
    return std::any_of(placed.cbegin(), placed.cend(),
                       [position](const Entry &entry) { return entry.sequence.covers(position); });
}

/// Fills the counts that are defined on whole book numbers.
void countWholeNumbers(SeriesNavigation &navigation, const QList<Entry> &placed,
                       const QList<SeriesSequence> &finished, double currentLast,
                       double nextPosition)
{
    double highest = 0.0;
    for (const Entry &entry : placed)
        highest = std::max(highest, entry.sequence.last);
    const int lowest = anyCovers(placed, 0.0) ? 0 : 1;
    if (highest - lowest > MaxNumbersScanned) {
        navigation.knownCount = static_cast<int>(placed.size());
        return;
    }
    navigation.highestNumber = static_cast<int>(std::floor(highest));

    for (int number = lowest; number <= navigation.highestNumber; ++number) {
        const SeriesSequence single{static_cast<double>(number), static_cast<double>(number)};
        if (!anyCovers(placed, number)) {
            navigation.missingNumbers.append(number);
            if (number > currentLast && number < nextPosition)
                navigation.missingBeforeNext.append(number);
            continue;
        }
        ++navigation.knownCount;
        if (single.isCoveredBy(finished))
            ++navigation.finishedCount;
    }
}

void navigateBySequence(SeriesNavigation &navigation, const QList<Entry> &entries,
                        bool includeNovellas)
{
    const SeriesSequence current = entries.constFirst().sequence;
    QList<Entry> placed;
    QList<const Entry *> unplaced;
    for (const Entry &entry : entries) {
        if (entry.sequence.isValid())
            placed.append(entry);
        else
            unplaced.append(&entry);
    }
    std::sort(unplaced.begin(), unplaced.end(), [](const Entry *left, const Entry *right) {
        const int byTitle = text::naturalCompare(left->book->title, right->book->title);
        return byTitle != 0 ? byTitle < 0 : left->book->key < right->book->key;
    });

    const QList<SeriesSequence> finished = finishedSequences(placed);
    const QList<const Entry *> order = chainAfter(placed, BeforeEverything, includeNovellas);
    const QList<const Entry *> upcoming = chainAfter(placed, current.last, includeNovellas);
    const Entry *previous = previousBefore(placed, current.first, includeNovellas);

    navigation.basis = SeriesOrderBasis::Sequence;
    navigation.confidence = unplaced.isEmpty() ? SeriesConfidence::High : SeriesConfidence::Medium;
    navigation.orderedKeys = keysOf(order);
    navigation.unplacedKeys = keysOf(unplaced);
    navigation.upcomingKeys = keysOf(upcoming);
    navigation.nextKey = upcoming.isEmpty() ? QString() : upcoming.constFirst()->book->key;
    navigation.previousKey = previous ? previous->book->key : QString();

    navigation.position = 1;
    for (const Entry *stop : order) {
        if (stop->sequence.last < current.first)
            ++navigation.position;
        if (navigation.nextUnfinishedKey.isEmpty() && !stop->sequence.isCoveredBy(finished))
            navigation.nextUnfinishedKey = stop->book->key;
    }

    const double nextPosition = upcoming.isEmpty()
        ? NoPosition
        : firstNewPosition(upcoming.constFirst()->sequence, current.last);
    countWholeNumbers(navigation, placed, finished, current.last, nextPosition);
}

/// One work of a series whose order has to be estimated.
struct Stop {
    const Entry *preferred = nullptr;
    int year = 0;
    bool finished = false;
    bool holdsCurrent = false;
};

QList<Stop> stopsByYearThenTitle(const QList<Entry> &entries)
{
    // Recordings of the same title are one stop.
    std::map<QString, Stop> byTitle;
    for (const Entry &entry : entries) {
        QString titleKey = workKey(entry.book->title, QString());
        if (titleKey.isEmpty())
            titleKey = QLatin1Char('#') + entry.book->key;
        Stop &stop = byTitle[titleKey];
        if (!stop.preferred || isPreferred(entry, *stop.preferred))
            stop.preferred = &entry;
        if (entry.book->year > 0 && (stop.year == 0 || entry.book->year < stop.year))
            stop.year = entry.book->year;
        stop.finished = stop.finished || entry.book->status == ReadingStatus::Finished;
        stop.holdsCurrent = stop.holdsCurrent || entry.isCurrent;
    }

    QList<Stop> stops;
    for (const auto &[titleKey, stop] : byTitle)
        stops.append(stop);
    std::sort(stops.begin(), stops.end(), [](const Stop &left, const Stop &right) {
        if ((left.year == 0) != (right.year == 0))
            return right.year == 0; // Undated books go last.
        if (left.year != right.year)
            return left.year < right.year;
        const int byTitleOrder = text::naturalCompare(text::sortKey(left.preferred->book->title),
                                                      text::sortKey(right.preferred->book->title));
        if (byTitleOrder != 0)
            return byTitleOrder < 0;
        return left.preferred->book->key < right.preferred->book->key;
    });
    return stops;
}

void navigateByEstimate(SeriesNavigation &navigation, const QList<Entry> &entries)
{
    const QList<Stop> stops = stopsByYearThenTitle(entries);
    qsizetype currentIndex = 0;
    for (qsizetype i = 0; i < stops.size(); ++i) {
        const Stop &stop = stops.at(i);
        navigation.orderedKeys.append(stop.preferred->book->key);
        if (stop.holdsCurrent)
            currentIndex = i;
        if (stop.finished)
            ++navigation.finishedCount;
        else if (navigation.nextUnfinishedKey.isEmpty())
            navigation.nextUnfinishedKey = stop.preferred->book->key;
    }

    navigation.basis = stops.at(currentIndex).year > 0 ? SeriesOrderBasis::PublicationYear
                                                       : SeriesOrderBasis::Title;
    navigation.confidence = SeriesConfidence::Low;
    navigation.position = static_cast<int>(currentIndex) + 1;
    navigation.knownCount = static_cast<int>(stops.size());
    navigation.upcomingKeys = navigation.orderedKeys.mid(currentIndex + 1);
    navigation.nextKey = navigation.upcomingKeys.value(0);
    if (currentIndex > 0)
        navigation.previousKey = navigation.orderedKeys.at(currentIndex - 1);
}

} // namespace

bool SeriesSequence::isValid() const
{
    return std::isfinite(first) && std::isfinite(last);
}

bool SeriesSequence::isFractional() const
{
    return isValid() && !isOmnibus() && first != std::floor(first);
}

bool SeriesSequence::isCoveredBy(const QList<SeriesSequence> &others) const
{
    if (!isValid() || last - first > MaxNumbersScanned)
        return false;
    const auto covered = [&others](double position) {
        return std::any_of(others.cbegin(), others.cend(), [position](const SeriesSequence &other) {
            return other.covers(position);
        });
    };
    if (!covered(first) || !covered(last))
        return false;
    for (double number = std::floor(first) + 1.0; number < last; number += 1.0) {
        if (!covered(number))
            return false;
    }
    return true;
}

SeriesSequence SeriesSequence::parse(const QString &text)
{
    // Optional words, a number, and optionally a range end: "Book 1 - 3".
    static const QRegularExpression pattern(
        QStringLiteral(
            R"(^\D*?(\d+(?:[.,]\d+)?)(?:\s*(?:[-\x{2013}\x{2014}]|to)\s*(\d+(?:[.,]\d+)?))?)"),
        QRegularExpression::CaseInsensitiveOption);

    const auto toNumber = [](QString digits) {
        digits.replace(QLatin1Char(','), QLatin1Char('.'));
        bool parsed = false;
        const double value = digits.toDouble(&parsed);
        return parsed ? value : NoPosition;
    };

    const QRegularExpressionMatch match = pattern.match(text);
    if (!match.hasMatch())
        return {};
    SeriesSequence sequence;
    sequence.first = toNumber(match.captured(1));
    sequence.last = sequence.first;
    if (match.hasCaptured(2)) {
        const double end = toNumber(match.captured(2));
        if (end > sequence.first)
            sequence.last = end;
    }
    return sequence;
}

SeriesBook seriesBook(const Candidate &candidate, ReadingStatus status)
{
    SeriesBook book;
    book.key = candidate.key;
    book.title = candidate.features.title;
    book.series = candidate.features.series;
    book.narrators = candidate.features.narrators;
    book.language = candidate.features.language;
    book.year = candidate.features.year;
    book.downloaded = candidate.downloaded;
    book.status = status;
    return book;
}

SeriesBook seriesBook(const ListeningRecord &record)
{
    SeriesBook book;
    book.key = record.key;
    book.title = record.features.title;
    book.series = record.features.series;
    book.narrators = record.features.narrators;
    book.language = record.features.language;
    book.year = record.features.year;
    book.status = record.isFinished() ? ReadingStatus::Finished : record.status;
    return book;
}

SeriesNavigator::SeriesNavigator(SeriesNavigatorConfig config)
    : m_config(config)
{
}

QList<SeriesNavigation> SeriesNavigator::navigate(const SeriesBook &current,
                                                  const QList<SeriesBook> &known,
                                                  const EndOfBookState &state) const
{
    QList<SeriesNavigation> navigations;
    QSet<QString> seen;
    for (const SeriesMembership &membership : current.series) {
        const QString key = seriesKey(membership);
        if (key.isEmpty() || seen.contains(key))
            continue;
        seen.insert(key);

        SeriesNavigation navigation;
        navigation.seriesKey = key;
        navigation.seriesName = membership.name.simplified();
        navigation.sequence = membership.sequence.trimmed();

        const QList<Entry> entries = collectEntries(current, membership, key, known);
        if (entries.constFirst().sequence.isValid())
            navigateBySequence(navigation, entries, m_config.includeNovellas);
        else
            navigateByEstimate(navigation, entries);

        navigation.isLastKnown = navigation.nextKey.isEmpty();
        navigation.endOfBookAction =
            endOfBookAction(!navigation.nextKey.isEmpty(), navigation.confidence, state,
                            &navigation.endOfBookReason);
        navigations.append(navigation);
    }

    std::stable_sort(navigations.begin(), navigations.end(),
                     [](const SeriesNavigation &left, const SeriesNavigation &right) {
                         return left.basis == SeriesOrderBasis::Sequence
                             && right.basis != SeriesOrderBasis::Sequence;
                     });
    return navigations;
}

EndOfBookAction SeriesNavigator::endOfBookAction(bool hasNextBook, SeriesConfidence confidence,
                                                 const EndOfBookState &state,
                                                 EndOfBookReason *reason) const
{
    const auto decide = [reason](EndOfBookAction action, EndOfBookReason why) {
        if (reason)
            *reason = why;
        return action;
    };

    if (!hasNextBook)
        return decide(EndOfBookAction::None, EndOfBookReason::NoNextBook);
    if (!m_config.offerNextBook)
        return decide(EndOfBookAction::None, EndOfBookReason::OfferDisabled);
    if (!state.seriesAutoplay.value_or(m_config.autoplayNextBook))
        return decide(EndOfBookAction::OfferNext, EndOfBookReason::AutoplayOff);
    if (state.sleepTimerActive)
        return decide(EndOfBookAction::OfferNext, EndOfBookReason::SleepTimerActive);
    if (m_config.autoplayStopAfterBooks > 0
        && state.booksAutoplayedInARow >= m_config.autoplayStopAfterBooks)
        return decide(EndOfBookAction::OfferNext, EndOfBookReason::AutoplayLimitReached);
    if (confidence == SeriesConfidence::Low)
        return decide(EndOfBookAction::OfferNext, EndOfBookReason::OrderUncertain);
    return decide(EndOfBookAction::AutoplayNext, EndOfBookReason::AutoplayOn);
}

} // namespace dogear::recommend
