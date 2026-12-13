// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <dogear/core/Book.h>
#include <dogear/core/Result.h>

#include <QFlags>
#include <QJsonObject>
#include <QLatin1StringView>
#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>

namespace dogear::catalog {

/// Identifies one asynchronous catalogue request, for cancel(). Unique in
/// the process and never 0.
using RequestId = quint64;

/// Stable provider ids (research §4.1).
namespace providerid {
inline constexpr QLatin1StringView LibriVox{"librivox"};
inline constexpr QLatin1StringView InternetArchive{"archive"};
} // namespace providerid

/// What a provider can do. Ask CatalogProvider::capabilities(); never assume
/// (research §4.2).
enum class CatalogCapability : quint32 {
    TitlePrefixSearch = 1U << 0, ///< CatalogQuery::Kind::Title (prefix match)
    FreeTextSearch = 1U << 1,    ///< CatalogQuery::Kind::FreeText
    BrowseGenre = 1U << 2,       ///< exact genre name
    BrowseAuthor = 1U << 3,      ///< LibriVox: exact last name only
    BrowseLanguage = 1U << 4,
    BrowseNewest = 1U << 5,
    TotalCount = 1U << 6, ///< CatalogPage::totalCount is filled
    TrackDurations = 1U << 7,
    ReadersPerTrack = 1U << 8,
    Streaming = 1U << 9, ///< sections carry directly playable URLs (OB-22)
    WholeBookArchive = 1U << 10,
    FileSizes = 1U << 11,         ///< artefacts may carry a size (not always)
    FileChecksums = 1U << 12,     ///< artefacts may carry an MD5 (not always)
    ResumableDownload = 1U << 13, ///< some artefacts can be resumed
    BookReferenceLink = 1U << 14, ///< books may link to an encyclopaedia page
    CoverArt = 1U << 15,
};
Q_DECLARE_FLAGS(CatalogCapabilities, CatalogCapability)
Q_DECLARE_OPERATORS_FOR_FLAGS(CatalogCapabilities)

/// Yes / no / not known (research §4.4: resumable, deterministic).
enum class Knowledge { Unknown, Yes, No };

/// A search or browse request. Each kind needs the matching capability.
struct CatalogQuery {
    enum class Kind {
        Title,    ///< text = title prefix
        Author,   ///< text = author (LibriVox: exact last name)
        Genre,    ///< text = exact genre name
        Language, ///< text = language
        Newest,   ///< text ignored
        FreeText, ///< text = words
    };

    Kind kind = Kind::Title;
    QString text;
    /// Opaque; empty for the first page, else CatalogPage::nextCursor.
    QString cursor;
    /// Books per page; 0 = provider default.
    int pageSize = 0;
};

struct CatalogAuthor {
    QString id; ///< provider's person id
    QString firstName;
    QString lastName;
    QString birthText; ///< free text ("1799", "fl.1909", "")
    QString deathText;
    ExternalIds externalIds;
    QList<Link> links;

    [[nodiscard]] QString displayName() const;
};

struct CatalogReader {
    QString id;
    QString displayName; ///< free text, may contain dates
};

/// One playable part of a book, in play order.
struct CatalogSection {
    int index = 0;  ///< 0-based play order
    int number = 0; ///< the provider's own number; may start at 0
    QString id;
    QString title;
    qint64 durationMs = -1; ///< -1 when unknown
    /// Directly playable; needs redirects followed; supports Range (OB-22).
    QUrl streamUrl;
    /// Basename of streamUrl; matches the entry names in the book's ZIP.
    QString fileName;
    QString language;
    QList<CatalogReader> readers;
};

/// Something downloadable (research §4.4).
struct CatalogArtefact {
    enum class Kind { WholeBookZip, Track, Audiobook, Cover };

    Kind kind = Kind::WholeBookZip;
    QUrl url;
    QString fileName; ///< suggested local name (basename)
    QString mimeType;
    QString quality;                ///< e.g. "64kbps MP3"
    qint64 sizeBytes = -1;          ///< -1 when the provider does not say
    qint64 estimatedSizeBytes = -1; ///< rough guess when sizeBytes is unknown
    QByteArray md5;                 ///< lower-case hex; empty when unknown
    QByteArray sha1;                ///< lower-case hex; empty when unknown
    Knowledge resumable = Knowledge::Unknown;
    Knowledge deterministic = Knowledge::Unknown; ///< same bytes on every download?
};

/// A book as the catalogue describes it. Summaries (search results) leave
/// sections empty; CatalogProvider::bookDetail() fills them.
struct CatalogBook {
    QString provider; ///< providerid
    QString id;       ///< provider's book id
    QString title;
    QString description;     ///< plain text, safe to show
    QString descriptionHtml; ///< as received; untrusted HTML
    QString language;        ///< provider's wording ("English")
    QString copyrightYear;   ///< free text; may be empty
    qint64 durationMs = -1;
    int sectionCount = -1;
    QList<CatalogAuthor> authors;
    QList<CatalogAuthor> translators;
    QStringList genres;
    QList<CatalogSection> sections;
    QUrl pageUrl; ///< the provider's catalogue page
    QUrl coverUrl;
    QUrl coverThumbnailUrl;
    QUrl feedUrl;
    QUrl wholeBookZipUrl;      ///< the provider's own ZIP link, encoded once
    QString archiveIdentifier; ///< Internet Archive item, when known
    /// Encyclopaedia first, then catalogue pages, then the text source.
    QList<Link> links;
    ExternalIds externalIds;
    bool isComplete = true; ///< false for unfinished catalogue projects
};

struct CatalogPage {
    QList<CatalogBook> books;
    QString nextCursor; ///< empty when hasMore is false
    bool hasMore = false;
    qint64 totalCount = -1; ///< -1 unless the provider has TotalCount
};

/// JSON snapshots, used for the download manifest (ADR-011) and the queue.
[[nodiscard]] QJsonObject catalogBookToJson(const CatalogBook &book);
[[nodiscard]] Result<CatalogBook> catalogBookFromJson(const QJsonObject &json);
[[nodiscard]] QJsonObject catalogArtefactToJson(const CatalogArtefact &artefact);
[[nodiscard]] Result<CatalogArtefact> catalogArtefactFromJson(const QJsonObject &json);

} // namespace dogear::catalog
