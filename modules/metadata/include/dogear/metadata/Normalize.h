// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Book.h>

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

/// Text normalisation shared by every evidence source: titles, people,
/// series markers, years, languages and identifiers (research notes §6.2–6.4).
/// All functions are pure and thread-safe.
namespace dogear::metadata::normalize {

/// One person split out of a credit string.
struct PersonName {
    QString name;     ///< Display form: "Jane Austen".
    QString sortName; ///< "Austen, Jane".
    /// Set when the text carried a role suffix such as "(Narrator)".
    std::optional<ContributorRole> role;

    friend bool operator==(const PersonName &, const PersonName &) = default;
};

/// A display title with the noise removed and recorded as flags.
struct CleanTitle {
    QString title;
    bool abridged = false;
    bool unabridged = false;
    QString editionNote; ///< "version 9", "Dramatized" ...
    QString series;      ///< From a trailing "(Series #N)"; empty otherwise.
    QString sequence;    ///< Normalised position for `series`.
};

/// Result of the series patterns of §6.4.
struct SeriesParse {
    QString series;
    QString sequence; ///< Normalised: "03" -> "3", "II" -> "2".
    QString title;    ///< Remaining title for patterns that carry one, else empty.
};

/// NFKC, trimmed, whitespace collapsed.
[[nodiscard]] QString simplify(const QString &text);

/// Values that mean "nothing": empty, "Unknown Artist", "Track 03" ...
[[nodiscard]] bool isPlaceholder(const QString &value);

/// Publisher or producer names that turn up in author slots ("LibriVox").
[[nodiscard]] bool isProducerName(const QString &value);

/// Display cleaning of §6.2: strips "(Unabridged)", "(LibriVox)", bitrate
/// suffixes, disc markers and audio extensions; extracts "(Series #N)".
[[nodiscard]] CleanTitle cleanTitle(const QString &raw);

/// Match key for titles: cleaned, case-folded, no diacritics or punctuation,
/// "&" -> "and", one leading English article dropped.
[[nodiscard]] QString titleKey(const QString &title);

/// Splits a credit string into people (§6.3): separators `;`, ` & `, ` and `,
/// ` with `, `/`; "Last, First" is flipped; role suffixes are recognised.
/// Placeholders are dropped and duplicates removed.
[[nodiscard]] QList<PersonName> splitPeople(const QString &raw);

/// Names only, from splitPeople() applied to every value.
[[nodiscard]] QStringList peopleNames(const QStringList &values);

/// Match key for a person: "J. R. R. Tolkien" == "J.R.R. Tolkien".
[[nodiscard]] QString personKey(const QString &name);

/// "Ursula K. Le Guin" -> "Le Guin, Ursula K."; a single name is returned as is.
[[nodiscard]] QString sortNameFor(const QString &name);

/// The `person(s)` predicate of the path parser specification (§1.3).
[[nodiscard]] bool looksLikePerson(const QString &text);

/// Series patterns of §6.4 ("Oz, Book 2", "Holmes #3", "Title (Oz #2)").
[[nodiscard]] std::optional<SeriesParse> parseSeries(const QString &text);

/// "03" -> "3", "1.0" -> "1", "IV" -> "4", "three" -> "3", "1-3" kept.
/// Other text is returned trimmed ("Prequel").
[[nodiscard]] QString normalizeSequence(const QString &sequence);

/// First plausible year (1000–2099) in a date string, 0 when none.
[[nodiscard]] int parseYear(const QString &date);

/// "English", "eng", "en_US" -> "en" / "en-US"; empty when not recognised.
[[nodiscard]] QString languageCode(const QString &value);

/// Validated ISBN-10/13 without separators, or empty.
[[nodiscard]] QString isbn(const QString &raw);

/// Validated ASIN (upper case), or empty.
[[nodiscard]] QString asin(const QString &raw);

/// Splits a genre string on `/`, `//`, `;` (and `,` when asked); de-duplicated.
[[nodiscard]] QStringList splitGenres(const QString &raw, bool splitOnComma = false);

/// "Audiobook", "Speech", "Spoken Word" ...: a media kind, not a genre.
[[nodiscard]] bool isMediaKindGenre(const QString &genre);

/// Strips tags and decodes entities; paragraphs become blank lines.
[[nodiscard]] QString htmlToPlainText(const QString &html);

/// UTF-8 (with or without BOM) or UTF-16 with BOM; Latin-1 when the bytes
/// are not valid UTF-8.
[[nodiscard]] QString decodeText(const QByteArray &bytes);

/// "H:MM:SS.mmm", "M:SS.mmm" or "SS.mmm" -> milliseconds; -1 when invalid.
[[nodiscard]] qint64 parseClockMs(const QString &text);

/// Sorts by start, re-indexes, makes chapters contiguous and closes the last
/// one at @p durationMs (when known and after its start).
void finalizeChapters(QList<Chapter> &chapters, qint64 durationMs);

} // namespace dogear::metadata::normalize
