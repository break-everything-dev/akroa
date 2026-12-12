// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Ids.h>
#include <dogear/core/MediaLocator.h>

#include <QDateTime>
#include <QLatin1StringView>
#include <QList>
#include <QMap>
#include <QString>
#include <QUrl>

namespace dogear {

// ---------------------------------------------------------------------------
// Small value types shared by books, people and series
// ---------------------------------------------------------------------------

enum class LinkKind {
    Wikipedia,
    Wikidata,
    Website,
    X,
    Facebook,
    Instagram,
    YouTube,
    Mastodon,
    Goodreads,
    OpenLibrary,
    LibriVox,
    InternetArchive,
    ProjectGutenberg,
    TextSource, ///< The text the recording was read from.
    Other,
};

/// An outbound link shown in the UI (OB-20, OB-21).
struct Link {
    LinkKind kind = LinkKind::Other;
    QUrl url;
    QString label; ///< Optional; the UI falls back to a name for the kind.

    friend bool operator==(const Link &, const Link &) = default;
};

/// Identifiers of the same thing in other systems, keyed by scheme.
/// Use the constants in dogear::externalid for the keys.
using ExternalIds = QMap<QString, QString>;

namespace externalid {
inline constexpr QLatin1StringView LibriVox{"librivox"};  ///< LibriVox book or author id
inline constexpr QLatin1StringView InternetArchive{"ia"}; ///< archive.org identifier
inline constexpr QLatin1StringView Isbn{"isbn"};
inline constexpr QLatin1StringView Asin{"asin"};
inline constexpr QLatin1StringView OpenLibrary{"openlibrary"}; ///< OLxxxW / OLxxxA
inline constexpr QLatin1StringView Wikidata{"wikidata"};       ///< Qxxx
inline constexpr QLatin1StringView Gutenberg{"gutenberg"};
inline constexpr QLatin1StringView MusicBrainz{"musicbrainz"};
} // namespace externalid

enum class TagKind {
    Genre,
    Topic,
    AgeGroup,
    Era,
    Custom, ///< Free-form labels created by the user.
};

struct Tag {
    TagId id;
    TagKind kind = TagKind::Custom;
    QString name;

    friend bool operator==(const Tag &, const Tag &) = default;
};

enum class ContributorRole {
    Author,
    Narrator, ///< The reader / voice artist.
    Translator,
    Editor,
    Other,
};

/// A person's involvement in a book. `name` is denormalised so lists can be
/// shown without loading the Person.
struct Contributor {
    PersonId personId;
    QString name;
    ContributorRole role = ContributorRole::Author;

    friend bool operator==(const Contributor &, const Contributor &) = default;
};

/// A book's place in a series. The sequence is kept as text because real
/// data contains "1", "2.5", "1-3" and "Prequel".
struct SeriesMembership {
    SeriesId seriesId;
    QString name;
    QString sequence;

    /// Numeric key for ordering: "2.5" -> 2.5, "1-3" -> 1, "" or text -> NaN.
    [[nodiscard]] double sequenceSortKey() const;

    friend bool operator==(const SeriesMembership &, const SeriesMembership &) = default;
};

enum class CoverSource {
    None,
    Embedded, ///< Picture stored inside an audio file's tags.
    Sidecar,  ///< cover.jpg / folder.jpg ... next to the audio.
    Catalog,  ///< Fetched from an online catalogue.
    User,     ///< Chosen by the user; never replaced automatically.
};

/// Covers are copied into the app's own cover store; the user's files are
/// never written to (OB-14).
struct CoverRef {
    CoverSource source = CoverSource::None;
    QString storeKey; ///< File name inside the cover store. Empty = no cover.

    [[nodiscard]] bool isNull() const { return storeKey.isEmpty(); }

    friend bool operator==(const CoverRef &, const CoverRef &) = default;
};

// ---------------------------------------------------------------------------
// Book
// ---------------------------------------------------------------------------

/// How the audio of a book is physically organised.
enum class BookSourceKind {
    Folder,     ///< A directory of audio files (OB-1).
    Archive,    ///< A zip/7z/rar/tar... played without unpacking (OB-13).
    SingleFile, ///< One audio file, e.g. an .m4b.
    Stream,     ///< Played from a catalogue over HTTP, nothing stored locally (OB-22).
};

enum class Availability {
    Present,
    Missing, ///< Not found by the last scan. History is kept (OB-10).
};

struct Book {
    BookId id;

    QString title;
    QString subtitle;
    QString sortTitle;   ///< Title without leading articles; filled by the library.
    QString description; ///< Plain text.
    QString language;    ///< BCP 47 tag ("en", "pt-BR") or empty.
    QString publisher;
    int year = 0; ///< First publication year, 0 when unknown.
    qint64 durationMs = 0;

    QList<Contributor> contributors;
    QList<SeriesMembership> series;
    QList<Tag> tags;
    ExternalIds externalIds;
    QList<Link> links;
    CoverRef cover;

    BookSourceKind sourceKind = BookSourceKind::Folder;
    QUrl rootUrl; ///< Folder, archive file, single file or catalogue URL.
    LibraryRootId libraryRootId;
    Availability availability = Availability::Present;

    /// Content identity that survives moving and renaming (OB-11).
    QString fingerprint;

    QDateTime addedAt; ///< UTC.

    [[nodiscard]] QStringList namesWithRole(ContributorRole role) const;
    [[nodiscard]] QStringList authorNames() const { return namesWithRole(ContributorRole::Author); }
    [[nodiscard]] QStringList narratorNames() const
    {
        return namesWithRole(ContributorRole::Narrator);
    }

    friend bool operator==(const Book &, const Book &) = default;
};

/// One audio file of a book, in listening order.
struct Track {
    TrackId id;
    BookId bookId;
    int index = 0;        ///< 0-based position in the book.
    QString relativePath; ///< Path below Book::rootUrl or inside the archive; '/' separated.
    QUrl url;             ///< Directly addressable location; empty for archive entries.
    QString title;
    qint64 durationMs = 0;
    qint64 sizeBytes = 0;
    QString fingerprint; ///< Per-file content identity.

    friend bool operator==(const Track &, const Track &) = default;
};

/// Where the bytes of @p track are, given the book it belongs to.
[[nodiscard]] MediaLocator locatorFor(const Book &book, const Track &track);

enum class ChapterSource {
    Embedded, ///< Chapter marks in the file (MP4 chapters, ID3 CHAP...).
    CueSheet,
    FileBoundary, ///< One chapter per file.
    Catalog,      ///< Sections reported by an online catalogue.
    User,
};

/// A chapter on the book's global timeline (see BookTimeline).
struct Chapter {
    int index = 0;
    QString title;
    qint64 startMs = 0;
    qint64 endMs = 0; ///< Exclusive.
    ChapterSource source = ChapterSource::FileBoundary;

    [[nodiscard]] qint64 durationMs() const { return endMs - startMs; }

    friend bool operator==(const Chapter &, const Chapter &) = default;
};

// ---------------------------------------------------------------------------
// People, series, library roots
// ---------------------------------------------------------------------------

struct Person {
    PersonId id;
    QString name;
    QString sortName; ///< "Austen, Jane"
    int birthYear = 0;
    int deathYear = 0;
    QString biography;
    CoverRef portrait;
    ExternalIds externalIds;
    QList<Link> links;

    friend bool operator==(const Person &, const Person &) = default;
};

struct Series {
    SeriesId id;
    QString name;
    QString description;
    ExternalIds externalIds;
    QList<Link> links;

    friend bool operator==(const Series &, const Series &) = default;
};

/// A place the user asked Dogear to watch for books.
struct LibraryRoot {
    LibraryRootId id;
    QUrl url;
    QString displayName;
    bool managedDownloads = false; ///< The app's own download store.
    bool enabled = true;
    QDateTime lastScanAt; ///< UTC; null when never scanned.

    friend bool operator==(const LibraryRoot &, const LibraryRoot &) = default;
};

} // namespace dogear

Q_DECLARE_METATYPE(dogear::Book)
Q_DECLARE_METATYPE(dogear::Track)
Q_DECLARE_METATYPE(dogear::Chapter)
